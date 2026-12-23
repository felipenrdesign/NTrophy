/*
 * Cliente de teste do nt_tls + nt_http no host (tests/test_tls.py).
 *
 *   tls_cli <porta | servidor:porta> <ca.pem | -> <host> <hora unix> [limite de memória]
 *
 * "-" usa as raízes embutidas. Conecta em 127.0.0.1, faz o POST do teste de
 * conexão do gerenciador e imprime uma linha "chave=valor" por resultado.
 */
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "nt/nt_http.h"
#include "nt/nt_tls.h"

static int g_fd;
static int64_t g_time;

static int s_send(void *u, const uint8_t *b, size_t n) { (void)u; return (int)send(g_fd, b, n, 0); }
static int s_recv(void *u, uint8_t *b, size_t n) { (void)u; return (int)recv(g_fd, b, n, 0); }
static int64_t s_now(void *u) { (void)u; return g_time; }
static int s_entropy(void *u, uint8_t *b, size_t n)
{
    (void)u;
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return -1;
    size_t got = fread(b, 1, n, f);
    fclose(f);
    return got == n ? 0 : -1;
}

static nt_tls_t *g_tls;
static int t_write(void *u, const void *b, size_t n) { (void)u; return nt_tls_write(g_tls, b, n); }
static int t_read(void *u, void *b, size_t n) { (void)u; return nt_tls_read(g_tls, b, n); }

int main(int argc, char **argv)
{
    if (argc < 5)
        return 2;
    g_time = atoll(argv[4]);
    if (argc > 5)
        nt_tls_mem_limit((uint32_t)atol(argv[5]));
    static char ca[65536];
    size_t ca_len;
    if (strcmp(argv[2], "-") == 0) {
        memcpy(ca, nt_ca_roots_pem, nt_ca_roots_len);
        ca_len = nt_ca_roots_len;
    } else {
        FILE *f = fopen(argv[2], "rb");
        if (!f) return 2;
        ca_len = fread(ca, 1, sizeof ca - 1, f);
        fclose(f);
        ca[ca_len++] = '\0';
    }
    char *colon = strchr(argv[1], ':');
    if (colon != NULL) {   /* servidor de verdade (job "ca" do CI) */
        *colon = '\0';
        struct addrinfo hints, *res;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(argv[1], colon + 1, &hints, &res) != 0)
            return 3;
        g_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (connect(g_fd, res->ai_addr, res->ai_addrlen) != 0)
            return 3;
        freeaddrinfo(res);
    } else {
        g_fd = socket(AF_INET, SOCK_STREAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)atoi(argv[1]));
        a.sin_addr.s_addr = htonl(0x7F000001);
        if (connect(g_fd, (struct sockaddr *)&a, sizeof a) != 0)
            return 3;
    }

    nt_net_io_t io = { s_send, s_recv, s_entropy, s_now, NULL };
    nt_tls_info_t info;
    nt_tls_mem_reset();
    int r = nt_tls_open(&g_tls, &io, argv[3], ca, ca_len, &info);
    uint32_t now, peak;
    nt_tls_mem_stats(&now, &peak);
    char err[128] = "";
    if (r != 0)
        nt_tls_strerror(r, err, sizeof err);
    printf("open=%d\nerro=%s\nverify=%u\nsuite=%s\nraiz=%s\nraizes=%u\npico_handshake=%u\n",
           r, err, info.verify_flags, info.ciphersuite, info.root, info.ca_count, peak);
    if (r == 0) {
        char form[128], req[512];
        size_t fl = 0;
        nt_form_add(form, sizeof form, &fl, "r", "gameid");
        nt_form_add(form, sizeof form, &fl, "m", "00000000000000000000000000000000");
        int n = nt_http_build_post(req, sizeof req, argv[3], "/dorequest.php", "NTrophy/0.9.0 (PSP; rcheevos/12.5.0)", form, fl);
        static char resp[65536];
        nt_stream_t st = { t_write, t_read, NULL };
        nt_http_resp_t hr;
        int h = nt_http_exchange(&st, req, (size_t)n, resp, sizeof resp, &hr);
        printf("http=%d\nstatus=%d\ncorpo=%s\n", h, hr.status, h == 0 ? hr.body : "");
        nt_tls_close(g_tls);
    }
    nt_tls_mem_stats(&now, &peak);
    printf("pico=%u\nvazamento=%u\n", peak, now);
    close(g_fd);
    return 0;
}
