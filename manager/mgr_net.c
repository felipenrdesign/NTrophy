/*
 * Rede do gerenciador (M6, docs/DECISOES.md, D-043 e D-044): Wi-Fi, DNS,
 * SNTP, TCP e os trabalhos com o RA (teste de conexão, login e download de
 * conjuntos e ícones). O TLS, o HTTP e a API do RA são do core (nt_tls,
 * nt_http, nt_ra); aqui só entra o que depende do PSP.
 *
 * Cada trabalho roda numa thread própria: a interface não trava. O laço
 * principal acompanha pelo mgr_net_job_poll e, se a rede parar de
 * responder, fecha os sockets (mgr_net_job_abort) e a thread sai com erro.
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
 *  - sceKernelCreateThread, StartThread, ExitDeleteThread, CreateSema,
 *    WaitSema, SignalSema: src/user/pspthreadman.h:164,183,197 e a seção de semáforos
 *  - sctrlKernelRand (gerador do KIRK, modo usuário): ARK-4
 *    common/include/systemctrl.h:123, core/systemctrl/src/sctrl.c:239;
 *    SystemCtrlForUser 0xB364FBB4 (libs/SystemCtrlForUser/SystemCtrlForUser.S:48)
 *  - stb_image (third_party/stb): PNG dos ícones, em manager/stb_png.c
 */
#include <pspkernel.h>
#include <pspnet.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <pspnet_resolver.h>
#include <psprtc.h>
#include <psputility.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

#include "mgr.h"
#include "nt/nt_http.h"
#include "nt/nt_ra.h"
#include "nt/nt_set.h"
#include "nt/nt_tls.h"
#include "nt/nt_version.h"

unsigned int sctrlKernelRand(void);
unsigned char *mgr_png_decode(const unsigned char *data, int len, int *w, int *h);   /* stb_png.c */
void mgr_png_free(void *p);

#define RA_HOST "retroachievements.org"
#define NTP_HOST "pool.ntp.org"
#define UA "NTrophy/" NT_VERSION_STRING " (PSP; rcheevos/12.5.0)"
#define TEST_TIMEOUT_US (45u * 1000u * 1000u)
#define IDLE_TIMEOUT_US (45u * 1000u * 1000u)   /* sem progresso por 45 s: desiste */
#define ICON_BYTES (NT_RA_ICON * NT_RA_ICON * 4)

static int g_inited;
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
 * Bytes do KIRK pelo ARK, misturados com o relógio de alta resolução.
 * Recusa se o gerador repetir valores (ARK ausente: a função não existe e o
 * stub devolve sempre o mesmo número).
 */
int mgr_random(uint8_t *buf, size_t n)
{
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

static int io_entropy(void *u, uint8_t *buf, size_t n)
{
    (void)u;
    return mgr_random(buf, n);
}

/* Uma conexão TLS por host, reaproveitada entre pedidos (keep-alive). */
typedef struct {
    const char *host;
    volatile int sock;
    nt_tls_t *tls;
    nt_net_io_t io;
    int reused;              /* já atendeu um pedido: se cair, vale tentar de novo */
    unsigned tcp_ms, tls_ms; /* da última abertura */
    nt_tls_info_t info;
} conn_t;

static conn_t g_api = { RA_HOST, -1, NULL, { 0 }, 0, 0, 0, { 0 } };
static conn_t g_media = { NT_RA_IMAGE_HOST, -1, NULL, { 0 }, 0, 0, 0, { 0 } };

static int io_send(void *u, const uint8_t *b, size_t n)
{
    int s = ((conn_t *)u)->sock;
    if (s < 0 || g_aborted)
        return -1;
    return (int)sceNetInetSend(s, b, n, 0);
}

static int io_recv(void *u, uint8_t *b, size_t n)
{
    int s = ((conn_t *)u)->sock;
    if (s < 0 || g_aborted)
        return -1;
    return (int)sceNetInetRecv(s, b, n, 0);
}

static void sock_close(conn_t *c)
{
    int s = c->sock;
    c->sock = -1;
    if (s >= 0)
        sceNetInetClose(s);
}

static void conn_close(conn_t *c)
{
    if (c->tls != NULL) {
        nt_tls_close(c->tls);
        c->tls = NULL;
    }
    sock_close(c);
    c->reused = 0;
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
    g_api.sock = s;   /* para o abort fechar */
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
    sock_close(&g_api);
    return t;
}

/* Relógio: o certificado só é verificado com a data certa. NULL se falhou. */
static const char *fix_clock(void)
{
    g_clock_offset = 0;
    if (nt_clock_plausible(rtc_utc()))
        return "relógio ok";
    int64_t t = sntp_query();
    if (t < 0 || !nt_clock_plausible(t))
        return NULL;
    g_clock_offset = t - rtc_utc();
    return "relógio pelo NTP";
}

static unsigned ms_since(unsigned t0)
{
    return (sceKernelGetSystemTimeLow() - t0) / 1000u;
}

/* Raízes: PSP/COMMON/NTROPHY/cacert.pem, se existir, ou as embutidas. */
static char *g_ca_file;
static size_t g_ca_len;
static const char *g_dev;

static void load_ca(void)
{
    free(g_ca_file);
    g_ca_file = NULL;
    char p[96];
    mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/cacert.pem");
    g_ca_file = mgr_read_file(p, 512 * 1024, &g_ca_len);
    if (g_ca_file != NULL)
        g_ca_len++;   /* mgr_read_file termina em 0 */
}

/* Abre TCP + TLS. 0, ou um erro (texto em err). */
static int conn_open(conn_t *c, char *err, size_t cap)
{
    conn_close(c);
    struct in_addr ip;
    if (resolve(c->host, &ip) != 0) {
        mgr_text(err, cap, "DNS não achou ", c->host, NULL);
        return -1;
    }
    unsigned t0 = sceKernelGetSystemTimeLow();
    int s = sceNetInetSocket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        mgr_text(err, cap, "Não abriu o socket", NULL);
        return -1;
    }
    c->sock = s;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(443);
    a.sin_addr = ip;
    if (sceNetInetConnect(s, (struct sockaddr *)&a, sizeof a) < 0) {
        mgr_textf(err, cap, "Não conectou em %s (erro %d)", c->host, sceNetInetGetErrno());
        sock_close(c);
        return -1;
    }
    c->tcp_ms = ms_since(t0);
    c->io.send = io_send;
    c->io.recv = io_recv;
    c->io.entropy = io_entropy;
    c->io.now = io_now;
    c->io.user = c;
    t0 = sceKernelGetSystemTimeLow();
    int e = nt_tls_open(&c->tls, &c->io, c->host, g_ca_file != NULL ? g_ca_file : nt_ca_roots_pem,
                        g_ca_file != NULL ? g_ca_len : nt_ca_roots_len, &c->info);
    c->tls_ms = ms_since(t0);
    if (e != 0) {
        char m[96];
        nt_tls_strerror(e, m, sizeof m);
        mgr_text(err, cap, g_aborted ? "Tempo esgotado" : "Conexão segura falhou", ": ", m, NULL);
        sock_close(c);
        return e;
    }
    return 0;
}

static conn_t *g_cur;
static int s_write(void *u, const void *b, size_t n) { (void)u; return nt_tls_write(g_cur->tls, b, n); }
static int s_read(void *u, void *b, size_t n) { (void)u; return nt_tls_read(g_cur->tls, b, n); }

/*
 * Um pedido na conexão do host, abrindo se preciso. Se a conexão
 * reaproveitada tiver caído, reabre e tenta uma vez mais.
 */
static int conn_request(conn_t *c, const char *req, size_t n, char *buf, size_t cap, nt_http_resp_t *resp,
                        char *err, size_t ecap)
{
    for (int attempt = 0; attempt < 2; attempt++) {
        if (g_aborted) {
            mgr_text(err, ecap, "Cancelado", NULL);
            return -1;
        }
        if (c->tls == NULL && conn_open(c, err, ecap) != 0)
            return -1;
        g_cur = c;
        nt_stream_t st = { s_write, s_read, NULL };
        int r = nt_http_exchange(&st, req, n, buf, cap, resp);
        if (r == 0) {
            c->reused = 1;
            if (resp->closed)
                conn_close(c);
            return 0;
        }
        int retry = c->reused && (r == NT_HTTP_E_READ || r == NT_HTTP_E_WRITE);
        conn_close(c);
        if (!retry) {
            if (r == NT_HTTP_E_TOO_BIG)
                mgr_text(err, ecap, "Resposta grande demais", NULL);
            else
                mgr_textf(err, ecap, "%s não respondeu direito (erro %d)", c->host, r);
            return -1;
        }
    }
    mgr_textf(err, ecap, "%s fechou a conexão", c->host);
    return -1;
}

/* POST na API do RA. */
static int api_post(const char *form, char *buf, size_t cap, nt_http_resp_t *resp, char *err, size_t ecap)
{
    static char req[1024];
    int n = nt_http_build(req, sizeof req, RA_HOST, "/dorequest.php", UA, form, strlen(form), 1);
    if (n < 0) {
        mgr_text(err, ecap, "Pedido grande demais", NULL);
        return -1;
    }
    int r = conn_request(&g_api, req, (size_t)n, buf, cap, resp, err, ecap);
    memset(req, 0, sizeof req);   /* pode ter a senha */
    return r;
}

/* ------------------------------------------------------------ trabalhos */

typedef enum { JOB_TEST = 1, JOB_LOGIN, JOB_SYNC } job_t;

static mgr_net_report_t g_rep;     /* lido pelo laço principal sob g_sema */
static SceUID g_sema = -1;
static volatile int g_running;
static volatile unsigned g_progress_at;
static unsigned g_started;
static job_t g_job;

/* Parâmetros (copiados antes de a thread começar). */
static char g_user[32], g_secret[64];
static mgr_net_game_t *g_games;
static uint32_t g_ngames;
static char *g_buf;               /* resposta HTTP */
static size_t g_buf_cap;

static void lock(void) { if (g_sema >= 0) sceKernelWaitSema(g_sema, 1, NULL); }
static void unlock(void) { if (g_sema >= 0) sceKernelSignalSema(g_sema, 1); }

static void set_status(const char *s)
{
    lock();
    mgr_text(g_rep.status, sizeof g_rep.status, s, NULL);
    g_rep.seq++;
    unlock();
    g_progress_at = sceKernelGetSystemTimeLow();
}

static void set_line(int i, const char *s)
{
    lock();
    mgr_text(g_rep.line[i], sizeof g_rep.line[i], s, NULL);
    g_rep.seq++;
    unlock();
}

static const char *net_header(char *line, size_t cap)
{
    SceNetApctlInfo info;
    memset(&info, 0, sizeof info);
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SSID, &info);
    char ssid[33];
    memcpy(ssid, info.ssid, 32);
    ssid[32] = '\0';
    memset(&info, 0, sizeof info);
    sceNetApctlGetInfo(PSP_NET_APCTL_INFO_IP, &info);
    info.ip[15] = '\0';
    mgr_text(line, cap, "Rede ", ssid, ", IP ", info.ip, NULL);
    return line;
}

static void job_test(void)
{
    char line[112], err[128];
    set_line(0, net_header(line, sizeof line));
    const char *clock = fix_clock();
    if (clock == NULL) {
        set_status("Relógio do PSP errado e o NTP não respondeu");
        return;
    }
    nt_tls_mem_reset();
    if (conn_open(&g_api, err, sizeof err) != 0) {
        uint32_t now, peak;
        nt_tls_mem_stats(&now, &peak);
        mgr_textf(line, sizeof line, "TCP %u ms, TLS %u ms, memória %u KB", g_api.tcp_ms, g_api.tls_ms,
                  (unsigned)(peak / 1024));
        set_line(1, line);
        if (g_api.info.verify_flags) {
            mgr_textf(line, sizeof line, "Raízes %s: %u. Motivo 0x%x", g_ca_file ? "cacert.pem" : "embutidas",
                      (unsigned)g_api.info.ca_count, (unsigned)g_api.info.verify_flags);
            set_line(2, line);
        }
        set_status(err);
        return;
    }
    uint32_t now, peak;
    nt_tls_mem_stats(&now, &peak);
    mgr_textf(line, sizeof line, "TCP %u ms, TLS %u ms a %d MHz, memória %u KB, %s", g_api.tcp_ms,
              g_api.tls_ms, scePowerGetCpuClockFrequencyInt(), (unsigned)(peak / 1024), clock);
    set_line(1, line);
    mgr_textf(line, sizeof line, "%s, raiz %s", g_api.info.ciphersuite, g_api.info.root);
    set_line(2, line);

    /* Um pedido sem conta, que só confirma que a API responde. */
    char form[96];
    size_t fl = 0;
    nt_form_add(form, sizeof form, &fl, "r", "gameid");
    nt_form_add(form, sizeof form, &fl, "m", "00000000000000000000000000000000");
    nt_http_resp_t hr;
    unsigned t0 = sceKernelGetSystemTimeLow();
    if (api_post(form, g_buf, g_buf_cap, &hr, err, sizeof err) != 0) {
        set_status(err);
        return;
    }
    mgr_textf(line, sizeof line, "RA: HTTP %d em %u ms, %u bytes", hr.status, ms_since(t0), (unsigned)hr.body_len);
    set_line(3, line);
    if (hr.status == 200 && strstr(hr.body, "\"Success\":true") != NULL) {
        g_rep.ok = 1;
        set_status("Conexão com o RetroAchievements funcionando.");
    } else {
        mgr_textf(err, sizeof err, "O RA respondeu HTTP %d", hr.status);
        set_status(err);
    }
}

static void job_login(void)
{
    char line[112], err[128];
    set_line(0, net_header(line, sizeof line));
    if (fix_clock() == NULL) {
        set_status("Relógio do PSP errado e o NTP não respondeu");
        return;
    }
    set_status("Entrando no RetroAchievements...");
    static char form[256];
    int n = nt_ra_login_form(form, sizeof form, g_user, g_secret);
    memset(g_secret, 0, sizeof g_secret);
    if (n < 0) {
        memset(form, 0, sizeof form);
        set_status("Usuário ou senha grandes demais");
        return;
    }
    nt_http_resp_t hr;
    int r = api_post(form, g_buf, g_buf_cap, &hr, err, sizeof err);
    memset(form, 0, sizeof form);
    if (r != 0) {
        set_status(err);
        return;
    }
    nt_ra_login_t l;
    if (nt_ra_login_parse(hr.body, hr.body_len, hr.status, &l) != 0) {
        mgr_text(err, sizeof err, "O RA recusou: ", l.err, NULL);
        set_status(err);
        return;
    }
    lock();
    mgr_text(g_rep.user, sizeof g_rep.user, l.user, NULL);
    mgr_text(g_rep.token, sizeof g_rep.token, l.token, NULL);
    unlock();
    memset(&l, 0, sizeof l);
    g_rep.ok = 1;
    mgr_text(line, sizeof line, "Login ok como ", g_rep.user, ".", NULL);
    set_status(line);
}

/* Grava em tmp e troca, para nunca deixar um arquivo pela metade. */
static int write_atomic(const char *path, const void *data, size_t len)
{
    char tmp[112];
    mgr_text(tmp, sizeof tmp, path, ".tmp", NULL);
    if (mgr_write_file(tmp, data, len) != 0)
        return -1;
    sceIoRemove(path);
    return sceIoRename(tmp, path) < 0 ? -1 : 0;
}

static int file_size(const char *path)
{
    SceIoStat st;
    memset(&st, 0, sizeof st);
    return sceIoGetstat(path, &st) < 0 ? -1 : (int)st.st_size;
}

/* icons/<name>.raw a partir de GET <path> no host de imagens. 1 se baixou, 0 se já tinha, -1 erro. */
static int fetch_icon(const char *path, const char *name, char *err, size_t ecap)
{
    char out[112];
    mgr_path(out, sizeof out, g_dev, "/PSP/COMMON/NTROPHY/icons/");
    mgr_text(out + strlen(out), sizeof out - strlen(out), name, ".raw", NULL);
    if (file_size(out) == ICON_BYTES)
        return 0;
    static char req[512];
    int n = nt_http_build(req, sizeof req, NT_RA_IMAGE_HOST, path, UA, NULL, 0, 1);
    nt_http_resp_t hr;
    if (n < 0 || conn_request(&g_media, req, (size_t)n, g_buf, g_buf_cap < 1024u * 1024u ? g_buf_cap : 1024u * 1024u, &hr, err, ecap) != 0)
        return -1;
    if (hr.status != 200) {
        mgr_textf(err, ecap, "ícone %s: HTTP %d", name, hr.status);
        return -1;
    }
    int w = 0, h = 0;
    unsigned char *rgba = mgr_png_decode((const unsigned char *)hr.body, (int)hr.body_len, &w, &h);
    if (rgba == NULL) {
        mgr_text(err, ecap, "ícone ", name, ": PNG inválido", NULL);
        return -1;
    }
    static uint8_t icon[ICON_BYTES];
    nt_ra_icon_resize(rgba, w, h, icon);
    mgr_png_free(rgba);
    return write_atomic(out, icon, sizeof icon) == 0 ? 1 : -1;
}

/* Hash da linha G do .set que já existe (o pc_sync põe o hash do RA ali). */
static void old_hash(const char *path, char hash[NT_SET_HASH_MAX])
{
    hash[0] = '\0';
    size_t len = 0;
    char *t = mgr_read_file(path, 2 * 1024 * 1024, &len);
    if (t == NULL)
        return;
    nt_set_game_t g;
    nt_set_stats_t st;
    if (nt_set_parse(t, len, &g, NULL, NULL, &st) == 0 && st.has_game && g.hash[0] && strcmp(g.hash, "-") != 0)
        mgr_text(hash, NT_SET_HASH_MAX, g.hash, NULL);
    free(t);
}

static void job_sync(void)
{
    char line[112], err[128], msg[128];
    set_line(0, net_header(line, sizeof line));
    if (fix_clock() == NULL) {
        set_status("Relógio do PSP errado e o NTP não respondeu");
        return;
    }
    unsigned t_all = sceKernelGetSystemTimeLow();
    char p[112];

    /* 1. Catálogo de hashes: o plugin reconhece sozinho os jogos de PSP do RA. */
    set_status("Baixando o catálogo de jogos do RA...");
    char form[160];
    nt_http_resp_t hr;
    uint32_t nhash = 0;
    if (nt_ra_hashlib_form(form, sizeof form) < 0 || api_post(form, g_buf, g_buf_cap, &hr, err, sizeof err) != 0) {
        set_status(err);
        return;
    }
    char *text = NULL, raerr[NT_RA_ERR_MAX];
    size_t tl = 0;
    if (nt_ra_hashes_from_library(hr.body, hr.body_len, hr.status, &text, &tl, &nhash, raerr) == 0) {
        mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/hashes.dat");
        if (write_atomic(p, text, tl) != 0)
            nhash = 0;
        free(text);
    } else {
        mgr_text(msg, sizeof msg, "Catálogo: ", raerr, NULL);
        set_line(3, msg);
    }

    /* 2. Conjuntos e ícones dos jogos já associados ao RA. */
    uint32_t sets = 0, icons = 0, failed = 0;
    int stopped = 0;
    for (uint32_t i = 0; i < g_ngames && !g_aborted; i++) {
        const mgr_net_game_t *gm = &g_games[i];
        mgr_textf(msg, sizeof msg, "Conjunto %u de %u: %s", (unsigned)(i + 1), (unsigned)g_ngames, gm->title);
        set_status(msg);
        if (nt_ra_patch_form(form, sizeof form, g_user, g_secret, gm->game_id) < 0
            || api_post(form, g_buf, g_buf_cap, &hr, err, sizeof err) != 0) {
            set_status(err);
            stopped = 1;
            break;   /* rede caiu: para aqui; o que já foi gravado fica */
        }
        nt_ra_set_t s;
        if (nt_ra_set_from_patch(hr.body, hr.body_len, hr.status, NULL, &s) != 0) {
            if (hr.status == 401 || strstr(s.err, "oken") != NULL) {
                set_status("O RA recusou o login. Entre na conta de novo.");
                lock();
                g_rep.relogin = 1;
                unlock();
                break;
            }
            mgr_textf(msg, sizeof msg, "%s: %s", gm->title, s.err);
            set_line(3, msg);
            failed++;
            continue;
        }
        char hash[NT_SET_HASH_MAX];
        mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/sets/");
        mgr_textf(p + strlen(p), sizeof p - strlen(p), "%u.set", (unsigned)s.game_id);
        old_hash(p, hash);
        if (hash[0]) {
            /* Mantém o hash do RA na linha G: refaz o texto com ele. */
            nt_ra_set_t again;
            if (nt_ra_set_from_patch(hr.body, hr.body_len, hr.status, hash, &again) == 0) {
                nt_ra_set_free(&s);
                s = again;
            }
        }
        if (write_atomic(p, s.text, s.len) == 0)
            sets++;
        else
            failed++;
        for (uint32_t b = 0; b < s.nbadges && !g_aborted; b++) {
            mgr_textf(msg, sizeof msg, "Ícones de %s: %u de %u", gm->title, (unsigned)(b + 1), (unsigned)s.nbadges);
            set_status(msg);
            char path[48];
            mgr_text(path, sizeof path, "/Badge/", s.badges[b], ".png", NULL);
            int r = fetch_icon(path, s.badges[b], err, sizeof err);
            if (r > 0)
                icons++;
            else if (r < 0)
                set_line(3, err);
        }
        if (s.image[0] && !g_aborted) {
            char path[48], name[16];
            mgr_text(path, sizeof path, "/Images/", s.image, ".png", NULL);
            mgr_textf(name, sizeof name, "g%u", (unsigned)s.game_id);
            if (fetch_icon(path, name, err, sizeof err) > 0)
                icons++;
        }
        nt_ra_set_free(&s);
    }
    memset(g_secret, 0, sizeof g_secret);
    conn_close(&g_media);
    conn_close(&g_api);

    mgr_textf(line, sizeof line, "Catálogo: %u jogos de PSP. Conjuntos: %u de %u%s", (unsigned)nhash,
              (unsigned)sets, (unsigned)g_ngames, failed ? ", com falhas" : "");
    set_line(1, line);
    mgr_textf(line, sizeof line, "Ícones novos: %u. Tempo total: %u s", (unsigned)icons, ms_since(t_all) / 1000u);
    set_line(2, line);
    if (g_rep.relogin)
        return;
    if (g_aborted) {
        set_status("Sincronização interrompida. O que já foi baixado ficou gravado.");
        return;
    }
    if (stopped)
        return;   /* o status já tem o erro de rede */
    if (sets == g_ngames && nhash > 0) {
        g_rep.ok = 1;
        set_status(g_ngames ? "Conjuntos e ícones atualizados." : "Catálogo atualizado. Jogue para o NTrophy reconhecer.");
    } else {
        set_status("Sincronização terminou com falhas (detalhes em net.log).");
    }
}

static int job_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    load_ca();
    nt_tls_mem_reset();
    if (g_job == JOB_TEST)
        job_test();
    else if (g_job == JOB_LOGIN)
        job_login();
    else
        job_sync();
    conn_close(&g_media);
    conn_close(&g_api);
    memset(g_secret, 0, sizeof g_secret);

    /* net.log: o mesmo texto da tela, para o relato. Nunca tem senha nem token. */
    char log[640], p[96];
    lock();
    mgr_textf(log, sizeof log, "%s\n%s\n%s\n%s\n%s\n", g_rep.line[0], g_rep.line[1], g_rep.line[2],
              g_rep.line[3], g_rep.status);
    unlock();
    mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/net.log");
    mgr_write_file(p, log, strlen(log));
    free(g_buf);
    g_buf = NULL;
    free(g_games);
    g_games = NULL;
    g_running = 0;
    sceKernelExitDeleteThread(0);
    return 0;
}

static int job_start(job_t job, const char *dev, const char *first_status)
{
    if (g_running)
        return -1;
    if (g_sema < 0)
        g_sema = sceKernelCreateSema("ntrophy_net", 0, 1, 1, NULL);
    memset(&g_rep, 0, sizeof g_rep);
    mgr_text(g_rep.status, sizeof g_rep.status, first_status, NULL);
    g_dev = dev;
    g_job = job;
    g_aborted = 0;
    g_buf_cap = job == JOB_SYNC ? 4u * 1024u * 1024u : 64u * 1024u;   /* conjunto grande passa de 1 MB em JSON */
    g_buf = malloc(g_buf_cap);
    if (g_buf == NULL && job == JOB_SYNC) {
        g_buf_cap = 2u * 1024u * 1024u;
        g_buf = malloc(g_buf_cap);
    }
    if (g_buf == NULL) {
        mgr_text(g_rep.status, sizeof g_rep.status, "Sem memória para a rede.", NULL);
        return -1;
    }
    g_running = 1;
    g_started = g_progress_at = sceKernelGetSystemTimeLow();
    SceUID th = sceKernelCreateThread("ntrophy_net", job_thread, 0x30, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    if (th < 0 || sceKernelStartThread(th, 0, NULL) < 0) {
        g_running = 0;
        free(g_buf);
        g_buf = NULL;
        mgr_text(g_rep.status, sizeof g_rep.status, "Não foi possível iniciar.", NULL);
        return -1;
    }
    return 0;
}

int mgr_net_test_start(const char *dev)
{
    return job_start(JOB_TEST, dev, "Testando a conexão...");
}

int mgr_net_login_start(const char *dev, const char *user, const char *password)
{
    mgr_text(g_user, sizeof g_user, user, NULL);
    mgr_text(g_secret, sizeof g_secret, password, NULL);
    int r = job_start(JOB_LOGIN, dev, "Conectando...");
    if (r != 0)
        memset(g_secret, 0, sizeof g_secret);
    return r;
}

int mgr_net_sync_start(const char *dev, const char *user, const char *token,
                       const mgr_net_game_t *games, uint32_t n)
{
    if (g_running)
        return -1;
    g_games = malloc((n ? n : 1) * sizeof *g_games);
    if (g_games == NULL)
        return -1;
    memcpy(g_games, games, n * sizeof *g_games);
    g_ngames = n;
    mgr_text(g_user, sizeof g_user, user, NULL);
    mgr_text(g_secret, sizeof g_secret, token, NULL);
    int r = job_start(JOB_SYNC, dev, "Conectando...");
    if (r != 0) {
        free(g_games);
        g_games = NULL;
        memset(g_secret, 0, sizeof g_secret);
    }
    return r;
}

void mgr_net_job_abort(void)
{
    if (g_running) {
        g_aborted = 1;
        sock_close(&g_api);
        sock_close(&g_media);
    }
}

int mgr_net_job_poll(mgr_net_report_t *copy)
{
    unsigned now = sceKernelGetSystemTimeLow();
    if (g_running && (now - g_progress_at > IDLE_TIMEOUT_US
                      || (g_job == JOB_TEST && now - g_started > TEST_TIMEOUT_US)))
        mgr_net_job_abort();
    int done = !g_running;
    lock();
    *copy = g_rep;
    if (done) {
        memset(g_rep.token, 0, sizeof g_rep.token);   /* só uma cópia sai daqui */
    }
    unlock();
    return done;
}

int mgr_net_job_running(void)
{
    return g_running;
}
