/*
 * Rede do gerenciador: Wi-Fi, DNS, SNTP, TCP e o teste de conexão com o RA
 * (M6.1, docs/DECISOES.md, D-043). O TLS e o HTTP são do core (nt_tls,
 * nt_http); aqui só entra o que depende do PSP.
 *
 * O teste roda numa thread própria: a interface não trava. Se a rede parar
 * de responder, o laço principal fecha o socket (mgr_net_test_abort) e a
 * thread sai com erro.
 *
 * Referências (pspsdk 9ca69fab, ARK-4 7c03c373):
 *  - sceUtilityLoadNetModule, PSP_NET_MODULE_COMMON/INET:
 *    src/utility/psputility_netmodules.h:20,22,40
 *  - sceNetInit/Term: src/net/pspnet.h:41,48. Parâmetros do exemplo
 *    samples/utility/netdialog/main.c (netInit)
 *  - sceNetInetInit, Socket, Connect, Send, Recv, Sendto, Close, GetErrno:
 *    src/net/pspnet_inet.h:53-71
 *  - sceNetResolverInit, Create, StartNtoA, Delete: src/net/pspnet_resolver.h:30,41,63,50;
 *    uso como em samples/net/resolver/main.c:77-89
 *  - sceNetApctlInit, GetState, GetInfo, Disconnect, PSP_NET_APCTL_STATE_GOT_IP,
 *    PSP_NET_APCTL_INFO_SSID/IP, SceNetApctlInfo: src/net/pspnet_apctl.h:27,44,50,66-88,101,119,155,164
 *  - sceRtcGetCurrentTick (UTC, microssegundos desde o ano 1): src/rtc/psprtc.h:46
 *  - sceKernelCreateThread, StartThread, DeleteThread: src/user/pspthreadman.h:164,183,174
 *  - sctrlKernelRand (gerador do KIRK, modo usuário): ARK-4
 *    common/include/systemctrl.h:123, core/systemctrl/src/sctrl.c:239;
 *    SystemCtrlForUser 0xB364FBB4 (libs/SystemCtrlForUser/SystemCtrlForUser.S:48)
 */
#include <pspkernel.h>
#include <pspnet.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <pspnet_resolver.h>
#include <psprtc.h>
#include <psputility.h>
#include <psppower.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

#include "mgr.h"
#include "nt/nt_http.h"
#include "nt/nt_tls.h"
#include "nt/nt_version.h"

unsigned int sctrlKernelRand(void);

#define RA_HOST "retroachievements.org"
#define NTP_HOST "pool.ntp.org"
#define UA "NTrophy/" NT_VERSION_STRING " (PSP; rcheevos/12.5.0)"
#define TEST_TIMEOUT_US (45u * 1000u * 1000u)

static int g_inited;
static volatile int g_sock = -1;
static volatile int g_aborted;

/* ------------------------------------------------------------- início */

int mgr_net_init(void)
{
    if (g_inited)
        return 0;
    int r;
    if ((r = sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON)) < 0
        || (r = sceUtilityLoadNetModule(PSP_NET_MODULE_INET)) < 0
        || (r = sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024)) < 0
        || (r = sceNetInetInit()) < 0
        || (r = sceNetResolverInit()) < 0
        || (r = sceNetApctlInit(0x8000, 48)) < 0)
        return r;
    g_inited = 1;
    return 0;
}

int mgr_net_connected(void)
{
    int st = 0;
    return g_inited && sceNetApctlGetState(&st) == 0 && st == PSP_NET_APCTL_STATE_GOT_IP;
}

void mgr_net_disconnect(void)
{
    if (g_inited)
        sceNetApctlDisconnect();
}

/* -------------------------------------------------------- plataforma */

static int64_t rtc_utc(void)
{
    u64 tick = 0;
    if (sceRtcGetCurrentTick(&tick) < 0)
        return 0;
    return (int64_t)(tick / 1000000ull) - 62135596800LL;   /* ano 1 até 1970 */
}

static int64_t g_clock_offset;   /* NTP menos RTC, quando o RTC está fora da faixa */

static int64_t io_now(void *u)
{
    (void)u;
    return rtc_utc() + g_clock_offset;
}

/*
 * 32 bytes do KIRK pelo ARK, misturados com o relógio de alta resolução.
 * Recusa se o gerador repetir valores (ARK ausente: a função não existe e o
 * stub devolve sempre o mesmo número).
 */
static int io_entropy(void *u, uint8_t *buf, size_t n)
{
    (void)u;
    unsigned int prev = 0, same = 0;
    for (size_t i = 0; i < n; i += 4) {
        unsigned int r = sctrlKernelRand();
        if (i > 0 && r == prev)
            same++;
        prev = r;
        r ^= sceKernelGetSystemTimeLow() * 2654435761u;
        for (size_t k = 0; k < 4 && i + k < n; k++)
            buf[i + k] = (uint8_t)(r >> (8 * k));
    }
    return (n >= 8 && same >= n / 8) ? -1 : 0;
}

static int io_send(void *u, const uint8_t *b, size_t n)
{
    (void)u;
    int s = g_sock;
    if (s < 0 || g_aborted)
        return -1;
    return (int)sceNetInetSend(s, b, n, 0);
}

static int io_recv(void *u, uint8_t *b, size_t n)
{
    (void)u;
    int s = g_sock;
    if (s < 0 || g_aborted)
        return -1;
    return (int)sceNetInetRecv(s, b, n, 0);
}

static void close_sock(void)
{
    int s = g_sock;
    g_sock = -1;
    if (s >= 0)
        sceNetInetClose(s);
}

static int resolve(const char *host, struct in_addr *addr)
{
    static char buf[1024];
    int rid = -1;
    if (sceNetResolverCreate(&rid, buf, sizeof buf) < 0)
        return -1;
    int r = sceNetResolverStartNtoA(rid, host, addr, 2, 3);
    sceNetResolverDelete(rid);
    return r < 0 ? -1 : 0;
}

/* SNTP por UDP (porta 123). Retorna a hora UTC, ou -1. */
static int64_t sntp_query(void)
{
    struct in_addr ip;
    if (resolve(NTP_HOST, &ip) != 0)
        return -1;
    int s = sceNetInetSocket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return -1;
    g_sock = s;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(123);
    a.sin_addr = ip;
    uint8_t pkt[NT_SNTP_PACKET];
    nt_sntp_request(pkt);
    int64_t t = -1;
    if ((int)sceNetInetSendto(s, pkt, sizeof pkt, 0, (struct sockaddr *)&a, sizeof a) == (int)sizeof pkt) {
        int n = (int)sceNetInetRecv(s, pkt, sizeof pkt, 0);
        if (n > 0)
            t = nt_sntp_parse(pkt, (size_t)n);
    }
    close_sock();
    return t;
}

/* ----------------------------------------------------- teste do RA */

static mgr_net_report_t g_rep;
static volatile int g_running;
static unsigned g_started;
static SceUID g_thread = -1;
static const char *g_dev;

static nt_tls_t *g_tls;
static int s_write(void *u, const void *b, size_t n) { (void)u; return nt_tls_write(g_tls, b, n); }
static int s_read(void *u, void *b, size_t n) { (void)u; return nt_tls_read(g_tls, b, n); }

static unsigned ms_since(unsigned t0)
{
    return (sceKernelGetSystemTimeLow() - t0) / 1000u;
}

static void fail(const char *what, int err)
{
    char e[96];
    e[0] = '\0';
    if (err != 0)
        nt_tls_strerror(err, e, sizeof e);
    mgr_text(g_rep.status, sizeof g_rep.status, what, e[0] ? ": " : "", e, NULL);
}

static int test_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    mgr_net_report_t *r = &g_rep;
    SceNetApctlInfo info;
    memset(&info, 0, sizeof info);
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SSID, &info);
    char ssid[33];
    memcpy(ssid, info.ssid, 32);
    ssid[32] = '\0';
    memset(&info, 0, sizeof info);
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &info);
    info.ip[15] = '\0';

    /* DNS. */
    unsigned t0 = sceKernelGetSystemTimeLow();
    struct in_addr ip;
    if (resolve(RA_HOST, &ip) != 0) {
        mgr_text(r->line[0], sizeof r->line[0], "Rede ", ssid, ", IP ", info.ip, NULL);
        fail("DNS não achou " RA_HOST, 0);
        goto done;
    }
    unsigned dns_ms = ms_since(t0);
    mgr_textf(r->line[0], sizeof r->line[0], "Rede %s, IP %s, DNS %u ms", ssid, info.ip, dns_ms);

    /* Relógio: o certificado só é verificado com a data certa. */
    g_clock_offset = 0;
    const char *clock = "relógio ok";
    if (!nt_clock_plausible(rtc_utc())) {
        int64_t t = sntp_query();
        if (t < 0 || !nt_clock_plausible(t)) {
            fail("Relógio do PSP errado e o NTP não respondeu", 0);
            goto done;
        }
        g_clock_offset = t - rtc_utc();
        clock = "relógio pelo NTP";
    }

    /* TCP. */
    t0 = sceKernelGetSystemTimeLow();
    int s = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        fail("Não abriu o socket", 0);
        goto done;
    }
    g_sock = s;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(443);
    a.sin_addr = ip;
    if (sceNetInetConnect(s, (struct sockaddr *)&a, sizeof a) < 0) {
        mgr_textf(r->status, sizeof r->status, "Não conectou em %s:443 (erro %d)", inet_ntoa(ip), sceNetInetGetErrno());
        close_sock();
        goto done;
    }
    unsigned tcp_ms = ms_since(t0);

    /* TLS: raízes do cartão (cacert.pem) ou as embutidas. */
    char p[96];
    mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/cacert.pem");
    size_t ca_len = 0;
    char *ca = mgr_read_file(p, 512 * 1024, &ca_len);
    const char *ca_src = "embutidas";
    if (ca != NULL) {
        ca_len++;   /* mgr_read_file termina em 0 */
        ca_src = "cacert.pem";
    }
    nt_net_io_t io = { io_send, io_recv, io_entropy, io_now, NULL };
    nt_tls_info_t ti;
    nt_tls_mem_reset();
    t0 = sceKernelGetSystemTimeLow();
    int e = nt_tls_open(&g_tls, &io, RA_HOST, ca != NULL ? ca : nt_ca_roots_pem,
                        ca != NULL ? ca_len : nt_ca_roots_len, &ti);
    unsigned tls_ms = ms_since(t0);
    free(ca);
    uint32_t mem_now, mem_peak;
    nt_tls_mem_stats(&mem_now, &mem_peak);
    mgr_textf(r->line[1], sizeof r->line[1], "TCP %u ms, TLS %u ms a %d MHz, memória %u KB, %s",
              tcp_ms, tls_ms, scePowerGetCpuClockFrequencyInt(), (unsigned)(mem_peak / 1024), clock);
    if (e != 0) {
        if (e == NT_TLS_E_VERIFY)
            mgr_textf(r->line[2], sizeof r->line[2], "Raízes %s: %u. Motivo 0x%x", ca_src, (unsigned)ti.ca_count, (unsigned)ti.verify_flags);
        fail(g_aborted ? "Tempo esgotado" : "Conexão segura falhou", e);
        close_sock();
        goto done;
    }
    mgr_textf(r->line[2], sizeof r->line[2], "%s, raiz %s", ti.ciphersuite, ti.root);

    /* HTTP: um pedido sem conta, que só confirma que a API responde. */
    char form[96], req[512];
    size_t fl = 0;
    nt_form_add(form, sizeof form, &fl, "r", "gameid");
    nt_form_add(form, sizeof form, &fl, "m", "00000000000000000000000000000000");
    int n = nt_http_build_post(req, sizeof req, RA_HOST, "/dorequest.php", UA, form, fl);
    static char resp[16384];
    nt_stream_t st = { s_write, s_read, NULL };
    nt_http_resp_t hr;
    t0 = sceKernelGetSystemTimeLow();
    int h = n > 0 ? nt_http_exchange(&st, req, (size_t)n, resp, sizeof resp, &hr) : NT_HTTP_E_ARG;
    unsigned http_ms = ms_since(t0);
    nt_tls_close(g_tls);
    g_tls = NULL;
    close_sock();
    if (h != 0) {
        mgr_textf(r->status, sizeof r->status, "A API do RA não respondeu direito (erro %d)", h);
        goto done;
    }
    mgr_textf(r->line[3], sizeof r->line[3], "RA: HTTP %d em %u ms, %u bytes", hr.status, http_ms, (unsigned)hr.body_len);
    if (hr.status == 200 && strstr(hr.body, "\"Success\":true") != NULL) {
        r->ok = 1;
        mgr_text(r->status, sizeof r->status, "Conexão com o RetroAchievements funcionando.", NULL, NULL);
    } else {
        mgr_textf(r->status, sizeof r->status, "O RA respondeu HTTP %d", hr.status);
    }

done:
    {
        /* net.log: o mesmo texto da tela, para o relato. */
        char log[640];
        mgr_textf(log, sizeof log, "%s\n%s\n%s\n%s\n%s\n", r->line[0], r->line[1], r->line[2], r->line[3], r->status);
        mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/net.log");
        mgr_write_file(p, log, strlen(log));
    }
    g_running = 0;
    sceKernelExitDeleteThread(0);
    return 0;
}

int mgr_net_test_start(const char *dev)
{
    if (g_running)
        return -1;
    memset(&g_rep, 0, sizeof g_rep);
    mgr_text(g_rep.status, sizeof g_rep.status, "Testando a conexão...", NULL, NULL);
    g_dev = dev;
    g_aborted = 0;
    g_running = 1;
    g_started = sceKernelGetSystemTimeLow();
    g_thread = sceKernelCreateThread("ntrophy_net", test_thread, 0x30, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    if (g_thread < 0 || sceKernelStartThread(g_thread, 0, NULL) < 0) {
        g_running = 0;
        mgr_text(g_rep.status, sizeof g_rep.status, "Não foi possível iniciar o teste.", NULL, NULL);
        return -1;
    }
    return 0;
}

void mgr_net_test_abort(void)
{
    if (g_running) {
        g_aborted = 1;
        close_sock();
    }
}

int mgr_net_test_poll(const mgr_net_report_t **rep)
{
    *rep = &g_rep;
    if (g_running && sceKernelGetSystemTimeLow() - g_started > TEST_TIMEOUT_US)
        mgr_net_test_abort();
    return g_running ? 0 : 1;
}
