#include "nt/nt_tls.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/net_sockets.h"   /* só os códigos MBEDTLS_ERR_NET_* */
#include "mbedtls/platform.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

struct nt_tls {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    const nt_net_io_t *io;
    nt_tls_info_t *info;
    int root_depth;
};

/* ---------------------------------------------------------- memória */

/* Cabeçalho com o tamanho, para contar o que está em uso. */
#define HDR 16u
static uint32_t g_now, g_peak, g_limit;

static void *nt_calloc(size_t n, size_t size)
{
    if (size != 0 && n > (SIZE_MAX - HDR) / size)
        return NULL;
    size_t bytes = n * size;
    if (g_limit != 0 && g_now + bytes > g_limit)
        return NULL;
    unsigned char *p = calloc(1, bytes + HDR);
    if (p == NULL)
        return NULL;
    memcpy(p, &bytes, sizeof bytes);
    g_now += (uint32_t)bytes;
    if (g_now > g_peak)
        g_peak = g_now;
    return p + HDR;
}

static void nt_free(void *ptr)
{
    if (ptr == NULL)
        return;
    unsigned char *p = (unsigned char *)ptr - HDR;
    size_t bytes;
    memcpy(&bytes, p, sizeof bytes);
    g_now -= (uint32_t)bytes;
    free(p);
}

void nt_tls_mem_stats(uint32_t *now, uint32_t *peak)
{
    *now = g_now;
    *peak = g_peak;
}

void nt_tls_mem_reset(void)
{
    g_peak = g_now;
}

void nt_tls_mem_limit(uint32_t bytes)
{
    g_limit = bytes;
}

/* ------------------------------------------------------- hora e data */

static const nt_net_io_t *g_clock_io;

static mbedtls_time_t clock_now(mbedtls_time_t *t)
{
    mbedtls_time_t v = g_clock_io != NULL ? (mbedtls_time_t)g_clock_io->now(g_clock_io->user) : 0;
    if (t != NULL)
        *t = v;
    return v;
}

/* MBEDTLS_PLATFORM_MS_TIME_ALT: milissegundos, pelo mesmo relógio. */
mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)clock_now(NULL) * 1000;
}

int nt_clock_plausible(int64_t t)
{
    return t >= 1735689600LL && t < 4102444800LL;   /* 2025-01-01 a 2100-01-01 */
}

/*
 * gmtime_r sem a libc (MBEDTLS_PLATFORM_GMTIME_R_ALT): a newlib do PSP não
 * tem gmtime_r garantido e usaria o fuso. Algoritmo de dias para data civil
 * de H. Hinnant (domínio público).
 */
struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *tt, struct tm *out)
{
    int64_t t = (int64_t)*tt;
    int64_t days = t / 86400, rem = t % 86400;
    if (rem < 0) {
        rem += 86400;
        days--;
    }
    days += 719468;
    int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    int64_t doe = days - era * 146097;
    int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = yoe + era * 400;
    int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int64_t mp = (5 * doy + 2) / 153;
    int64_t d = doy - (153 * mp + 2) / 5 + 1;
    int64_t m = mp < 10 ? mp + 3 : mp - 9;
    if (m <= 2)
        y++;
    memset(out, 0, sizeof *out);
    out->tm_year = (int)(y - 1900);
    out->tm_mon = (int)(m - 1);
    out->tm_mday = (int)d;
    out->tm_hour = (int)(rem / 3600);
    out->tm_min = (int)(rem % 3600 / 60);
    out->tm_sec = (int)(rem % 60);
    return out;
}

/* ------------------------------------------------------------- E/S */

static int bio_send(void *ctx, const unsigned char *buf, size_t n)
{
    const nt_net_io_t *io = ((nt_tls_t *)ctx)->io;
    int r = io->send(io->user, buf, n);
    if (r < 0)
        return MBEDTLS_ERR_NET_SEND_FAILED;
    if (r == 0)
        return MBEDTLS_ERR_NET_CONN_RESET;
    return r;
}

static int bio_recv(void *ctx, unsigned char *buf, size_t n)
{
    const nt_net_io_t *io = ((nt_tls_t *)ctx)->io;
    int r = io->recv(io->user, buf, n);
    if (r < 0)
        return MBEDTLS_ERR_NET_RECV_FAILED;
    return r;   /* 0 = fechou */
}

static int entropy_src(void *ctx, unsigned char *out, size_t n, size_t *olen)
{
    const nt_net_io_t *io = (const nt_net_io_t *)ctx;
    if (io->entropy(io->user, out, n) != 0)
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    *olen = n;
    return 0;
}

/* Guarda a raiz: o mbedTLS chama do topo da cadeia (maior profundidade) para baixo. */
static int on_verify(void *ctx, mbedtls_x509_crt *crt, int depth, uint32_t *flags)
{
    nt_tls_t *t = (nt_tls_t *)ctx;
    (void)flags;
    if (t->info != NULL && (t->info->root[0] == '\0' || depth > t->root_depth)) {
        t->root_depth = depth;
        if (mbedtls_x509_dn_gets(t->info->root, sizeof t->info->root, &crt->subject) < 0)
            t->info->root[0] = '\0';
    }
    return 0;
}

/* AEAD com ECDHE; o servidor escolhe entre estas. */
static const int k_suites[] = {
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
    0
};

static const uint16_t k_groups[] = {
    MBEDTLS_SSL_IANA_TLS_GROUP_X25519,
    MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1,
    MBEDTLS_SSL_IANA_TLS_GROUP_SECP384R1,
    MBEDTLS_SSL_IANA_TLS_GROUP_NONE
};

static const char k_pers[] = "NTrophy";

int nt_tls_open(nt_tls_t **out, const nt_net_io_t *io, const char *host,
                const char *ca_pem, size_t ca_len, nt_tls_info_t *info)
{
    if (out == NULL)
        return NT_TLS_E_ARG;
    *out = NULL;
    if (io == NULL || io->send == NULL || io->recv == NULL || io->entropy == NULL
        || io->now == NULL || host == NULL || ca_pem == NULL || ca_len == 0)
        return NT_TLS_E_ARG;
    if (info != NULL)
        memset(info, 0, sizeof *info);
    if (!nt_clock_plausible(io->now(io->user)))
        return NT_TLS_E_CLOCK;

    mbedtls_platform_set_calloc_free(nt_calloc, nt_free);
    g_clock_io = io;
    mbedtls_platform_set_time(clock_now);

    nt_tls_t *t = nt_calloc(1, sizeof *t);
    if (t == NULL)
        return NT_TLS_E_MEM;
    t->io = io;
    t->info = info;
    mbedtls_ssl_init(&t->ssl);
    mbedtls_ssl_config_init(&t->conf);
    mbedtls_x509_crt_init(&t->ca);
    mbedtls_entropy_init(&t->entropy);
    mbedtls_ctr_drbg_init(&t->drbg);

    int r;
    if (mbedtls_entropy_add_source(&t->entropy, entropy_src, (void *)io, 32,
                                   MBEDTLS_ENTROPY_SOURCE_STRONG) != 0
        || mbedtls_ctr_drbg_seed(&t->drbg, mbedtls_entropy_func, &t->entropy,
                                 (const unsigned char *)k_pers, sizeof k_pers - 1) != 0) {
        r = NT_TLS_E_ENTROPY;
        goto fail;
    }
    /* Raízes: aceita o bundle se ao menos uma for lida (r > 0 = quantas falharam). */
    r = mbedtls_x509_crt_parse(&t->ca, (const unsigned char *)ca_pem, ca_len);
    if (r < 0 || t->ca.version == 0) {
        r = NT_TLS_E_CA;
        goto fail;
    }
    if (info != NULL)
        for (const mbedtls_x509_crt *c = &t->ca; c != NULL && c->version != 0; c = c->next)
            info->ca_count++;

    if ((r = mbedtls_ssl_config_defaults(&t->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                         MBEDTLS_SSL_PRESET_DEFAULT)) != 0)
        goto fail;
    mbedtls_ssl_conf_authmode(&t->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&t->conf, &t->ca, NULL);
    mbedtls_ssl_conf_rng(&t->conf, mbedtls_ctr_drbg_random, &t->drbg);
    mbedtls_ssl_conf_verify(&t->conf, on_verify, t);
    mbedtls_ssl_conf_min_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_max_tls_version(&t->conf, MBEDTLS_SSL_VERSION_TLS1_2);
    mbedtls_ssl_conf_ciphersuites(&t->conf, k_suites);
    mbedtls_ssl_conf_groups(&t->conf, k_groups);
    if ((r = mbedtls_ssl_setup(&t->ssl, &t->conf)) != 0)
        goto fail;
    if ((r = mbedtls_ssl_set_hostname(&t->ssl, host)) != 0)
        goto fail;
    mbedtls_ssl_set_bio(&t->ssl, t, bio_send, bio_recv, NULL);

    while ((r = mbedtls_ssl_handshake(&t->ssl)) != 0) {
        if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE)
            break;
    }
    if (r != 0) {
        uint32_t flags = mbedtls_ssl_get_verify_result(&t->ssl);
        if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED || (flags != 0 && flags != (uint32_t)-1)) {
            if (info != NULL)
                info->verify_flags = flags;
            r = NT_TLS_E_VERIFY;
        }
        goto fail;
    }
    if (info != NULL) {
        const char *cs = mbedtls_ssl_get_ciphersuite(&t->ssl);
        strncpy(info->ciphersuite, cs != NULL ? cs : "?", sizeof info->ciphersuite - 1);
    }
    *out = t;
    return 0;

fail:
    t->info = NULL;
    nt_tls_close(t);
    return r;
}

int nt_tls_write(nt_tls_t *t, const void *buf, size_t n)
{
    const unsigned char *p = buf;
    while (n > 0) {
        int r = mbedtls_ssl_write(&t->ssl, p, n);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (r < 0)
            return r;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

int nt_tls_read(nt_tls_t *t, void *buf, size_t n)
{
    for (;;) {
        int r = mbedtls_ssl_read(&t->ssl, buf, n);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
            continue;
        if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
            return 0;
        return r;
    }
}

void nt_tls_close(nt_tls_t *t)
{
    if (t == NULL)
        return;
    if (t->info != NULL)
        mbedtls_ssl_close_notify(&t->ssl);
    mbedtls_ssl_free(&t->ssl);
    mbedtls_ssl_config_free(&t->conf);
    mbedtls_x509_crt_free(&t->ca);
    mbedtls_ctr_drbg_free(&t->drbg);
    mbedtls_entropy_free(&t->entropy);
    nt_free(t);
}

void nt_tls_strerror(int err, char *buf, size_t n)
{
    const char *s = 0;
    switch (err) {
    case NT_TLS_E_ARG:     s = "argumento invalido"; break;
    case NT_TLS_E_MEM:     s = "sem memoria para o TLS"; break;
    case NT_TLS_E_CA:      s = "certificados raiz ilegiveis (cacert.pem?)"; break;
    case NT_TLS_E_ENTROPY: s = "sem gerador de numeros aleatorios (ARK?)"; break;
    case NT_TLS_E_VERIFY:  s = "certificado do servidor recusado"; break;
    case NT_TLS_E_CLOCK:   s = "relogio do PSP fora de 2025 a 2099"; break;
    default: break;
    }
    if (n == 0)
        return;
    if (s != 0) {
        strncpy(buf, s, n - 1);
        buf[n - 1] = '\0';
        return;
    }
    mbedtls_strerror(err, buf, n);
}
