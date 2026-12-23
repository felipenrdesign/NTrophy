/* HTTP mínimo, formulário, SNTP, relógio e raízes embutidas (M6.1). */
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "mbedtls/platform_time.h"
#include "nt/nt_http.h"
#include "nt/nt_tls.h"
#include "nt_test.h"

struct tm *mbedtls_platform_gmtime_r(const mbedtls_time_t *tt, struct tm *out);

static char buf[4096];

static int parse(const char *text, nt_http_resp_t *r)
{
    size_t n = strlen(text);
    memcpy(buf, text, n + 1);
    return nt_http_parse(buf, n, r);
}

/* Stream que devolve a resposta em pedaços de 3 bytes e guarda o pedido. */
typedef struct { const char *resp; size_t pos; char sent[512]; size_t sent_len; } fake_t;
static int f_write(void *u, const void *b, size_t n)
{
    fake_t *f = u;
    if (f->sent_len + n > sizeof f->sent) return -1;
    memcpy(f->sent + f->sent_len, b, n);
    f->sent_len += n;
    return 0;
}
static int f_read(void *u, void *b, size_t n)
{
    fake_t *f = u;
    size_t left = strlen(f->resp) - f->pos, k = n < 3 ? n : 3;
    if (k > left) k = left;
    memcpy(b, f->resp + f->pos, k);
    f->pos += k;
    return (int)k;
}

/* Servidor keep-alive: cada pedido libera a próxima resposta, entregue de 3 em 3 bytes. */
typedef struct { const char *resp[3]; int cur; size_t pos; } ka_t;
static int ka_write(void *u, const void *b, size_t n)
{
    (void)b; (void)n;
    ka_t *k = u;
    k->cur++;
    k->pos = 0;
    return 0;
}
static int ka_read(void *u, void *b, size_t n)
{
    ka_t *k = u;
    const char *r = k->resp[k->cur];
    size_t left = strlen(r) - k->pos, m = n < 3 ? n : 3;
    if (m > left) m = left;
    memcpy(b, r + k->pos, m);
    k->pos += m;
    return (int)m;
}

int main(void)
{
    nt_http_resp_t r;
    /* Content-Length. */
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\ncontent-length: 4\r\n\r\n{}xx", &r) == 0);
    NT_CHECK(r.status == 200 && r.body_len == 4 && strcmp(r.body, "{}xx") == 0);
    /* Chunked, com extensão e maiúsculas. */
    NT_CHECK(parse("HTTP/1.1 401 Unauthorized\r\nTransfer-Encoding: chunked\r\n\r\n"
                   "3;x=1\r\n{\"a\r\nA\r\n\":12345678\r\n1\r\n}\r\n0\r\n\r\n", &r) == 0);
    NT_CHECK(r.status == 401 && strcmp(r.body, "{\"a\":12345678}") == 0 && r.body_len == 14);
    /* Sem tamanho: até o fim da conexão. */
    NT_CHECK(parse("HTTP/1.0 200 OK\r\n\r\nabc", &r) == 0 && strcmp(r.body, "abc") == 0);
    /* Erros: redirecionamento, truncada, chunk ruim, gzip, sem fim de cabeçalho, status ruim. */
    NT_CHECK(parse("HTTP/1.1 302 Found\r\nLocation: http://x/\r\n\r\n", &r) == NT_HTTP_E_REDIRECT);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nabc", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nab\r\n0\r\n\r\n", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nContent-Length: 1", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 2x0 OK\r\n\r\n", &r) == NT_HTTP_E_BAD);
    NT_CHECK(parse("HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999999\r\n\r\n", &r) == NT_HTTP_E_BAD);

    /* Formulário escapado e pedido completo. */
    char form[128];
    size_t fl = 0;
    NT_CHECK(nt_form_add(form, sizeof form, &fl, "r", "gameid") == 0);
    NT_CHECK(nt_form_add(form, sizeof form, &fl, "u", "a b&c=ç") == 0);
    NT_CHECK(strcmp(form, "r=gameid&u=a%20b%26c%3D%C3%A7") == 0);
    char small[8];
    size_t sl = 0;
    NT_CHECK(nt_form_add(small, sizeof small, &sl, "chave", "valor") == -1);
    char req[512];
    int n = nt_http_build_post(req, sizeof req, "retroachievements.org", "/dorequest.php", "NTrophy/0.9", form, fl);
    NT_CHECK(n > 0);
    NT_CHECK(strstr(req, "POST /dorequest.php HTTP/1.1\r\nHost: retroachievements.org\r\n") == req);
    NT_CHECK(strstr(req, "Content-Length: 29\r\n\r\nr=gameid") != NULL);
    NT_CHECK(nt_http_build_post(req, sizeof req, "x\r\nEvil: 1", "/", "ua", "", 0) == NT_HTTP_E_ARG);
    NT_CHECK(nt_http_build_post(req, sizeof req, "x", "sem-barra", "ua", "", 0) == NT_HTTP_E_ARG);
    NT_CHECK(nt_http_build_post(req, 20, "x", "/", "ua", "", 0) == NT_HTTP_E_TOO_BIG);

    /* Troca completa por um stream em pedaços. */
    fake_t f;
    memset(&f, 0, sizeof f);
    f.resp = "HTTP/1.1 200 OK\r\nContent-Length: 27\r\n\r\n{\"Success\":true,\"GameID\":0}";
    nt_stream_t st = { f_write, f_read, &f };
    char rb[256];
    NT_CHECK(nt_http_exchange(&st, req, (size_t)n, rb, sizeof rb, &r) == 0);
    NT_CHECK(f.sent_len == (size_t)n && r.status == 200 && strstr(r.body, "\"GameID\":0") != NULL);
    f.pos = 0;
    NT_CHECK(nt_http_exchange(&st, req, (size_t)n, rb, 64, &r) == NT_HTTP_E_TOO_BIG);   /* 67 bytes */

    /* Resposta completa sem esperar o fim da conexão (keep-alive, D-044). */
    {
        static const char *const ok[] = {
            "HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc",
            "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n",
            "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\nX-T: 1\r\n\r\n",
        };
        for (size_t k = 0; k < 3; k++) {
            size_t full = strlen(ok[k]);
            for (size_t cut = 0; cut < full; cut++)
                NT_CHECK(nt_http_complete(ok[k], cut) == 0);
            NT_CHECK(nt_http_complete(ok[k], full) == (long)full);
        }
        /* Bytes a mais depois do fim não entram. */
        { const char *x = "HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nab"; NT_CHECK(nt_http_complete(x, strlen(x)) == (long)strlen(x) - 1); }
        NT_CHECK(nt_http_complete("HTTP/1.1 200 OK\r\n\r\nabc", 24) == 0);          /* só o fim delimita */
        { const char *x = "HTTP/1.1 204 No Content\r\n\r\n"; NT_CHECK(nt_http_complete(x, strlen(x)) == (long)strlen(x)); }
        { const char *x = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n"; NT_CHECK(nt_http_complete(x, strlen(x)) == NT_HTTP_E_BAD); }
        NT_CHECK(parse("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 0\r\n\r\n", &r) == 0 && r.closed);
        NT_CHECK(parse("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", &r) == 0 && !r.closed);
        NT_CHECK(parse("HTTP/1.0 200 OK\r\nContent-Length: 0\r\n\r\n", &r) == 0 && r.closed);

        /* Duas respostas seguidas na mesma conexão. */
        ka_t k2 = { { "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nP1",
                      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nP2\r\n0\r\n\r\n", "" }, -1, 0 };
        nt_stream_t s2 = { ka_write, ka_read, &k2 };
        char g[256];
        int gl = nt_http_build(g, sizeof g, "media.retroachievements.org", "/Badge/1.png", "ua", NULL, 0, 1);
        NT_CHECK(gl > 0 && strstr(g, "GET /Badge/1.png HTTP/1.1\r\n") == g && strstr(g, "Connection: keep-alive\r\n\r\n") != NULL);
        NT_CHECK(strstr(g, "Content-Length") == NULL);
        NT_CHECK(nt_http_exchange(&s2, g, (size_t)gl, rb, sizeof rb, &r) == 0 && strcmp(r.body, "P1") == 0);
        NT_CHECK(nt_http_exchange(&s2, g, (size_t)gl, rb, sizeof rb, &r) == 0 && strcmp(r.body, "P2") == 0);
        NT_CHECK(nt_http_exchange(&s2, g, (size_t)gl, rb, sizeof rb, &r) == NT_HTTP_E_READ);   /* fechou */
    }

    /* SNTP. */
    uint8_t pkt[NT_SNTP_PACKET];
    nt_sntp_request(pkt);
    NT_CHECK(pkt[0] == 0x23 && pkt[1] == 0);
    memset(pkt, 0, sizeof pkt);
    pkt[0] = 0x24;   /* v4, servidor */
    pkt[1] = 2;
    uint32_t ntp = (uint32_t)(1766400000LL + 2208988800LL);   /* 22/12/2025 */
    pkt[40] = (uint8_t)(ntp >> 24); pkt[41] = (uint8_t)(ntp >> 16); pkt[42] = (uint8_t)(ntp >> 8); pkt[43] = (uint8_t)ntp;
    NT_CHECK(nt_sntp_parse(pkt, sizeof pkt) == 1766400000LL);
    ntp = (uint32_t)(2240611200LL + 2208988800LL - 4294967296LL);   /* 2041, era 1 */
    pkt[40] = (uint8_t)(ntp >> 24); pkt[41] = (uint8_t)(ntp >> 16); pkt[42] = (uint8_t)(ntp >> 8); pkt[43] = (uint8_t)ntp;
    NT_CHECK(nt_sntp_parse(pkt, sizeof pkt) == 2240611200LL);
    pkt[1] = 0;   /* "kiss of death" */
    NT_CHECK(nt_sntp_parse(pkt, sizeof pkt) == -1);
    pkt[1] = 2;
    pkt[0] = 0x23;   /* modo cliente: não é resposta */
    NT_CHECK(nt_sntp_parse(pkt, sizeof pkt) == -1);
    NT_CHECK(nt_sntp_parse(pkt, 47) == -1);

    /* Relógio plausível e gmtime_r próprio contra o da libc. */
    NT_CHECK(!nt_clock_plausible(946684800) && nt_clock_plausible(1766400000) && !nt_clock_plausible(4102444800LL));
    for (int64_t t = -86400 * 400LL; t < 4200000000LL; t += 86400LL * 37 + 3601) {
        mbedtls_time_t tt = (mbedtls_time_t)t;
        time_t lt = (time_t)t;
        struct tm a, b;
        mbedtls_platform_gmtime_r(&tt, &a);
        gmtime_r(&lt, &b);
        NT_CHECK(a.tm_year == b.tm_year && a.tm_mon == b.tm_mon && a.tm_mday == b.tm_mday
                 && a.tm_hour == b.tm_hour && a.tm_min == b.tm_min && a.tm_sec == b.tm_sec);
    }

    /* Raízes embutidas. */
    NT_CHECK(nt_ca_roots_count == 9 && nt_ca_roots_len == strlen(nt_ca_roots_pem) + 1);
    NT_CHECK(strstr(nt_ca_roots_pem, "# ISRG Root X1\n-----BEGIN CERTIFICATE-----") != NULL);
    return NT_TEST_RESULT();
}
