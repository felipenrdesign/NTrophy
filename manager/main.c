/*
 * NTrophy - gerenciador (marco M4).
 *
 * Ao abrir: incorpora o journal do plugin ao TROPHY.BIN, varre PSP/SAVEDATA
 * para achar os jogos sem precisar abrir um por um, cruza com o index.dat e
 * os conjuntos e mostra a interface (core/src/nt_ui.c). A sincronização com
 * o RA (envio dos troféus, conjuntos e amigos) entra no M5 e no M6.
 *
 * Referências (pspsdk 9ca69fab):
 *  - PSP_MODULE_INFO, PSP_MAIN_THREAD_ATTR, PSP_HEAP_SIZE_KB:
 *    src/user/pspmoduleinfo.h:49,80,95
 *  - Callback de saída: src/user/psploadexec.h:41-58, pspthreadman.h:1073
 *  - GU e teclado na tela: samples/utility/osk/main.c (mesma sequência de
 *    sceGuInit, sceGuStart, sceGuDrawBuffer, sceGuDispBuffer,
 *    sceUtilityOskInitStart, Update e ShutdownStart)
 *  - sceGuCopyImage: src/gu/pspgu.h:1246
 *  - sceUtilityGetSystemParamInt e PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP:
 *    src/utility/psputility_sysparam.h:41,128; PSP_UTILITY_ACCEPT_CIRCLE /
 *    CROSS em src/utility/psputility.h:51-52
 *  - sceCtrlReadBufferPositive, PSP_CTRL_*: src/ctrl/pspctrl.h:53-77
 *  - scePowerGetCpuClockFrequencyInt: src/power/psppower.h:189
 *  - sceRtcGetCurrentClockLocalTime / sceRtcGetTime_t: src/rtc/psprtc.h:63,237
 *  - Diálogo de Wi-Fi: sceUtilityNetconfInitStart, Update, GetStatus,
 *    ShutdownStart e pspUtilityNetconfData com PSP_NETCONF_ACTION_CONNECTAP:
 *    src/utility/psputility_netconf.h:23,34-43,51-73; mesma sequência de
 *    samples/utility/netdialog/main.c:193-240
 *  - Dispositivo: o EBOOT roda de onde foi aberto. "ms0:" se tiver a pasta
 *    PSP, senão "ef0:" (memória interna do PSP Go). Assim não precisa do
 *    modelo, que em modo usuário exige o KUBridge do ARK.
 */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <psprtc.h>
#include <psputility.h>
#include <psputility_netconf.h>
#include <psppower.h>
#include <pspiofilemgr.h>
#include <stdlib.h>
#include <string.h>

#include "mgr.h"
#include "nt/nt_overlay.h"
#include "nt/nt_journal.h"
#include "nt/nt_store.h"
#include "nt/nt_version.h"

PSP_MODULE_INFO("NTrophy Manager", PSP_MODULE_USER, NT_VERSION_MAJOR, NT_VERSION_MINOR);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);   /* toda a RAM de usuário menos 1 MB */


#define BUF_W   512
#define SCR_W   480
#define SCR_H   272
#define FRAME   (BUF_W * SCR_H * 4)

static unsigned int __attribute__((aligned(16))) g_list[262144];
static uint32_t __attribute__((aligned(64))) g_canvas[BUF_W * SCR_H];
static volatile int g_exit;

static int exit_cb(int a, int b, void *c) { (void)a; (void)b; (void)c; g_exit = 1; return 0; }
static int cb_thread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_cb, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

/* ----------------------------------------------------------------- vídeo */

static void gu_init(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT, g_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)FRAME, BUF_W);
    sceGuDepthBuffer((void *)(FRAME * 2), BUF_W);
    sceGuOffset(2048 - SCR_W / 2, 2048 - SCR_H / 2);
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

/*
 * Copia o canvas (RAM) para o buffer de desenho na VRAM e troca. O GU começa
 * desenhando no deslocamento 0 e alterna com FRAME a cada sceGuSwapBuffers,
 * que devolve o novo buffer de desenho (relativo à VRAM).
 */
static void *g_draw_buf = (void *)0;

static void present(void)
{
    sceKernelDcacheWritebackAll();
    sceGuStart(GU_DIRECT, g_list);
    sceGuCopyImage(GU_PSM_8888, 0, 0, SCR_W, SCR_H, BUF_W, g_canvas, 0, 0, BUF_W,
                   (void *)(0x04000000u + (uint32_t)g_draw_buf));
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    g_draw_buf = sceGuSwapBuffers();
}

/* --------------------------------------------------------------- estado */

static const char *g_dev = "ms0:";
static nt_platform_t g_plat;
static nt_library_t g_lib;
static nt_ui_t g_ui;
static mgr_config_t g_cfg;
static nt_trophy_rec_t *g_recs;
static uint32_t g_nrecs;
static uint8_t *g_work;
#define MAX_RECS 8192
#define WORK_SIZE (NT_TROPHY_HEADER_SIZE + MAX_RECS * NT_TROPHY_RECORD_SIZE + 512 * 1024)
static char g_status[128];

static void status(const char *a, const char *b)
{
    size_t n = 0;
    for (const char *s = a; s && *s && n < sizeof g_status - 1; s++) g_status[n++] = *s;
    for (const char *s = b; s && *s && n < sizeof g_status - 1; s++) g_status[n++] = *s;
    g_status[n] = '\0';
    g_ui.status = g_status;
}

static char *ui_load_set(void *user, uint32_t game_id, size_t *len)
{
    (void)user;
    char rest[64], p[96];
    char num[12];
    int k = 0;
    uint32_t v = game_id;
    do { num[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    size_t n = 0;
    const char *pre = "/PSP/COMMON/NTROPHY/sets/";
    for (const char *s = pre; *s; s++) rest[n++] = *s;
    while (k) rest[n++] = num[--k];
    memcpy(rest + n, ".set", 5);
    mgr_path(p, sizeof p, g_dev, rest);
    return mgr_read_file(p, 256 * 1024, len);
}

static void ui_free(void *user, void *p) { (void)user; free(p); }

static int ui_load_icon(void *user, const char *badge, uint8_t *rgba)
{
    (void)user;
    char rest[64], p[96];
    size_t n = 0;
    const char *pre = "/PSP/COMMON/NTROPHY/icons/";
    for (const char *s = pre; *s; s++) rest[n++] = *s;
    for (const char *s = badge; *s && n < 50; s++) rest[n++] = *s;
    memcpy(rest + n, ".raw", 5);
    mgr_path(p, sizeof p, g_dev, rest);
    size_t len = 0;
    char *b = mgr_read_file(p, NT_ICON_BYTES, &len);
    if (b == NULL || len != NT_ICON_BYTES) {
        free(b);
        return -1;
    }
    memcpy(rgba, b, NT_ICON_BYTES);
    free(b);
    return 0;
}

static uint64_t rtc_now(void)
{
    ScePspDateTime t;
    time_t v = 0;
    if (sceRtcGetCurrentClockLocalTime(&t) < 0 || sceRtcGetTime_t(&t, &v) < 0)
        return 0;
    return (uint64_t)(uint32_t)v;
}

/*
 * Jogos que o plugin identificou pelo hash (entrada "jogo" do journal) entram
 * no index.dat, para o plugin não recalcular o hash da próxima vez.
 */
typedef struct { char *index; size_t len; int changed; } idx_ctx_t;

static void on_game_entry(void *user, const nt_je_game_t *g)
{
    idx_ctx_t *c = (idx_ctx_t *)user;
    uint32_t known;
    char file[NT_SET_FILE_MAX];
    if (g->game_id == 0 || g->serial[0] == '\0')
        return;
    if (c->index != NULL && nt_index_lookup(c->index, c->len, g->serial, &known, file) == 0)
        return;
    char id[12], line[80];
    int k = 0;
    uint32_t v = g->game_id;
    char rev[12];
    do { rev[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    for (int i = 0; i < k; i++) id[i] = rev[k - 1 - i];
    id[k] = '\0';
    size_t n = 0;
    const char *parts[] = { "I\t", g->serial, "\t", id, "\t", id, ".set\n" };
    for (unsigned p = 0; p < sizeof parts / sizeof parts[0]; p++)
        for (const char *t = parts[p]; *t && n < sizeof line - 1; t++)
            line[n++] = *t;
    char *grown = realloc(c->index, c->len + n + 8);
    if (grown == NULL)
        return;
    c->index = grown;
    if (c->len == 0) {
        memcpy(c->index, "V\t1\n", 4);
        c->len = 4;
    } else if (c->index[c->len - 1] != '\n') {
        c->index[c->len++] = '\n';
    }
    memcpy(c->index + c->len, line, n);
    c->len += n;
    c->index[c->len] = '\0';
    c->changed = 1;
}

static void fold_identified_games(void)
{
    char jp[96], ip[96];
    mgr_path(jp, sizeof jp, g_dev, "/PSP/COMMON/NTROPHY/journal.old");
    mgr_path(ip, sizeof ip, g_dev, "/PSP/COMMON/NTROPHY/index.dat");
    size_t jl = 0;
    char *j = mgr_read_file(jp, 1024 * 1024, &jl);
    if (j == NULL)
        return;
    idx_ctx_t c = { NULL, 0, 0 };
    c.index = mgr_read_file(ip, 64 * 1024, &c.len);
    nt_journal_visitor_t v = { NULL, NULL, &c, on_game_entry };
    nt_journal_scan((const uint8_t *)j, jl, &v);
    if (c.changed)
        mgr_write_file(ip, c.index, c.len);
    free(c.index);
    free(j);
}

/* Incorpora o journal, varre os saves e remonta a biblioteca. */
static void load_all(void)
{
    nt_store_t st;
    char save_dir[96], common_dir[96];
    mgr_path(save_dir, sizeof save_dir, g_dev, "/PSP/SAVEDATA/NTRO00001DATA");
    mgr_path(common_dir, sizeof common_dir, g_dev, "/PSP/COMMON/NTROPHY");
    g_nrecs = 0;
    if (nt_store_init(&st, &g_plat, save_dir, common_dir, g_work, WORK_SIZE, g_recs, MAX_RECS) == NT_OK) {
        nt_store_report_t rep;
        nt_err_t e = nt_store_incorporate(&st, &rep);
        if (e != NT_OK) {
            status("Erro ao gravar os troféus: ", nt_err_str(e));
            nt_store_load(&st, &rep);   /* mostra o que já existe */
        } else if (rep.merge.added > 0) {
            static char msg[48];
            char *p = msg;
            uint32_t v = rep.merge.added;
            char num[12];
            int k = 0;
            do { num[k++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (k) *p++ = num[--k];
            *p = '\0';
            status(msg, " troféus novos incorporados do jogo.");
        } else if (rep.source == NT_SRC_BAK || rep.source == NT_SRC_REBUILT || rep.source == NT_SRC_TMP) {
            status("TROPHY.BIN estava danificado e foi recuperado.", NULL);
        }
        g_nrecs = st.set.count;
        fold_identified_games();
    }

    nt_lib_init(&g_lib);
    mgr_scan_saves(&g_lib, g_dev);
    char p[96];
    size_t len = 0;
    mgr_path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/index.dat");
    char *index = mgr_read_file(p, 64 * 1024, &len);
    if (index != NULL) {
        nt_lib_apply_index(&g_lib, index, len);
        free(index);
    }
    for (uint32_t i = 0; i < g_lib.count; i++) {
        uint32_t id = g_lib.games[i].game_id;
        if (id == 0 || (g_lib.games[i].flags & NT_GF_SET))
            continue;
        char *set = ui_load_set(NULL, id, &len);
        if (set != NULL) {
            nt_lib_apply_set(&g_lib, id, set, len);
            free(set);
        }
    }
    nt_lib_apply_trophies(&g_lib, g_recs, g_nrecs);
    nt_lib_sort(&g_lib);
    nt_ui_reload(&g_ui, g_recs, g_nrecs);
}

static void apply_config_to_ui(void)
{
    /* "Conta" mostra o usuário só com login neste PSP (token guardado). */
    size_t k = 0;
    for (; g_cfg.ra_token[0] && g_cfg.ra_user[k] && k < sizeof g_ui.ra_user - 1; k++)
        g_ui.ra_user[k] = g_cfg.ra_user[k];
    g_ui.ra_user[k] = '\0';
    g_ui.send_enabled = g_cfg.send_enabled;
    g_ui.has_api_key = g_cfg.api_key[0] != '\0';
    g_ui.position = g_cfg.position;
    g_ui.lang = g_cfg.lang;
    g_ui.plugin_installed = mgr_plugin_status(g_dev) == 1;
}

static void save_config(void)
{
    if (mgr_config_save(&g_cfg, g_dev) != 0)
        status("Não foi possível gravar as configurações.", NULL);
    apply_config_to_ui();
}

/* ------------------------------------------------------------ Wi-Fi */

static int g_net_testing;

int mgr_netconf(void)
{
    pspUtilityNetconfData data;
    memset(&data, 0, sizeof data);
    data.base.size = sizeof data;
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &data.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &data.base.buttonSwap);
    data.base.graphicsThread = 17;
    data.base.accessThread = 19;
    data.base.fontThread = 18;
    data.base.soundThread = 16;
    data.action = PSP_NETCONF_ACTION_CONNECTAP;
    struct pspUtilityNetconfAdhoc adhoc;
    memset(&adhoc, 0, sizeof adhoc);
    data.adhocparam = &adhoc;
    if (sceUtilityNetconfInitStart(&data) < 0)
        return -1;
    for (int running = 1; running && !g_exit; ) {
        sceGuStart(GU_DIRECT, g_list);
        sceGuClearColor(0xFF120D0B);
        sceGuClear(GU_COLOR_BUFFER_BIT);
        sceGuFinish();
        sceGuSync(0, 0);
        switch (sceUtilityNetconfGetStatus()) {
        case PSP_UTILITY_DIALOG_VISIBLE: sceUtilityNetconfUpdate(1); break;
        case PSP_UTILITY_DIALOG_QUIT: sceUtilityNetconfShutdownStart(); break;
        case PSP_UTILITY_DIALOG_FINISHED:
        case PSP_UTILITY_DIALOG_NONE: running = 0; break;
        default: break;
        }
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    return mgr_net_connected() ? 0 : -1;
}

/* Wi-Fi pronto? Se não, abre o diálogo do sistema. 0 se conectou. */
static int net_ready(void)
{
    int r = mgr_net_init();
    if (r < 0) {
        static char e[64];
        mgr_textf(e, sizeof e, "Rede indisponível (0x%08X). PSP Street não tem Wi-Fi.", (unsigned)r);
        status(e, NULL);
        return -1;
    }
    if (!mgr_net_connected() && mgr_netconf() != 0) {
        status("Sem conexão Wi-Fi.", NULL);
        return -1;
    }
    return 0;
}

static void clear_report(void)
{
    for (int i = 0; i < NT_UI_REPORT_LINES; i++)
        g_ui.report[i] = 0;
}

static mgr_net_report_t g_rep;
static unsigned g_rep_seq;

static void job_started(int r)
{
    clear_report();
    mgr_net_job_poll(&g_rep);
    g_rep_seq = g_rep.seq;
    status(g_rep.status, NULL);
    if (r == 0)
        g_net_testing = 1;
}

static void net_test(void)
{
    if (net_ready() == 0)
        job_started(mgr_net_test_start(g_dev));
}

static void net_login(void)
{
    char user[32], pass[64];
    if (mgr_osk("Usuário do RetroAchievements", g_cfg.ra_user, user, sizeof user, 0) != 0 || !user[0])
        return;
    if (mgr_osk("Senha do RetroAchievements (não fica guardada)", "", pass, sizeof pass, 1) != 0 || !pass[0]) {
        memset(pass, 0, sizeof pass);
        return;
    }
    if (net_ready() == 0)
        job_started(mgr_net_login_start(g_dev, user, pass));
    memset(pass, 0, sizeof pass);
}

/* Jogos já associados ao RA (index.dat ou reconhecidos pelo plugin). */
static void net_sync(void)
{
    if (!g_cfg.ra_token[0]) {
        status("Entre na conta do RetroAchievements primeiro.", NULL);
        return;
    }
    static mgr_net_game_t games[NT_LIB_MAX_GAMES];
    uint32_t n = 0;
    for (uint32_t i = 0; i < g_lib.count; i++) {
        const nt_lib_game_t *g = &g_lib.games[i];
        int dup = 0;
        for (uint32_t k = 0; k < n && !dup; k++)
            dup = games[k].game_id == g->game_id;
        if (g->game_id == 0 || dup)
            continue;
        games[n].game_id = g->game_id;
        mgr_text(games[n].title, sizeof games[n].title, g->title[0] ? g->title : g->serial, NULL);
        n++;
    }
    if (net_ready() == 0)
        job_started(mgr_net_sync_start(g_dev, g_cfg.ra_user, g_cfg.ra_token, games, n));
}

/* Chamado a cada quadro: 1 se a tela precisa ser redesenhada. */
static int net_job_service(void)
{
    if (!g_net_testing)
        return 0;
    int done = mgr_net_job_poll(&g_rep);
    if (!done) {
        if (g_rep.seq == g_rep_seq)
            return 0;
        g_rep_seq = g_rep.seq;
        status(g_rep.status, NULL);
        return 1;
    }
    g_net_testing = 0;
    for (int i = 0; i < NT_UI_REPORT_LINES; i++)
        g_ui.report[i] = g_rep.line[i][0] ? g_rep.line[i] : 0;
    status(g_rep.status, g_rep.ok ? "" : " (detalhes em net.log)");
    if (g_rep.token[0]) {
        /* Login: guarda o nome certo e o token, cifrado com a chave do console. */
        mgr_text(g_cfg.ra_user, sizeof g_cfg.ra_user, g_rep.user, NULL);
        mgr_text(g_cfg.ra_token, sizeof g_cfg.ra_token, g_rep.token, NULL);
        memset(g_rep.token, 0, sizeof g_rep.token);
        g_cfg.secrets_lost = 0;
        if (mgr_config_save(&g_cfg, g_dev) != 0)
            status("Login ok, mas não foi possível gravar o perfil.", NULL);
        else if (!g_cfg.secrets_ok)
            status("Login ok só até fechar o NTrophy: o PSP não deu a chave para guardar.", NULL);
        apply_config_to_ui();
    }
    if (g_rep.relogin) {
        g_cfg.ra_token[0] = '\0';
        mgr_config_save(&g_cfg, g_dev);
        apply_config_to_ui();
    }
    mgr_net_disconnect();
    load_all();   /* conjuntos e ícones novos */
    return 1;
}

static int run_action(nt_ui_action_t act)
{
    char text[64];
    switch (act) {
    case NT_ACT_SCAN:
        load_all();
        status("Jogos procurados de novo.", NULL);
        break;
    case NT_ACT_LOGIN:
        if (!g_net_testing)
            net_login();
        break;
    case NT_ACT_API_KEY:
        if (mgr_osk("Web API Key do RetroAchievements", "", text, sizeof text, 1) == 0 && text[0]) {
            size_t k = 0;
            for (; text[k] && k < sizeof g_cfg.api_key - 1; k++) g_cfg.api_key[k] = text[k];
            g_cfg.api_key[k] = '\0';
            save_config();
            status("Web API Key salva.", NULL);
        }
        break;
    case NT_ACT_TOGGLE_SEND:
        g_cfg.send_enabled = !g_cfg.send_enabled;
        save_config();
        status(g_cfg.send_enabled ? "Envio ligado. Use só depois da aprovação do RA."
                                  : "Envio desligado: os troféus ficam só no PSP.", NULL);
        break;
    case NT_ACT_SYNC_NOW:
    case NT_ACT_NET_TEST:
        if (g_net_testing)
            mgr_net_job_abort();   /* X de novo cancela */
        else if (act == NT_ACT_SYNC_NOW)
            net_sync();
        else
            net_test();
        break;
    case NT_ACT_INSTALL_PLUGIN: {
        int r = mgr_plugin_install(g_dev);
        status(r == 0 ? "Plugin adicionado ao PLUGINS.TXT (backup em PLUGINS.BAK). Reinicie o PSP."
               : r == 1 ? "O plugin já está instalado."
                        : "Não foi possível alterar o PLUGINS.TXT.", NULL);
        apply_config_to_ui();
        break;
    }
    case NT_ACT_SET_POSITION:
        g_cfg.position = (g_cfg.position + 1) & 3;
        save_config();
        break;
    case NT_ACT_SET_LANGUAGE:
        g_cfg.lang = g_cfg.lang == NT_LANG_EN ? NT_LANG_PT : NT_LANG_EN;
        save_config();
        break;
    case NT_ACT_EXIT:
        return 1;
    default:
        break;
    }
    return 0;
}

/* ------------------------------------------------------------ controles */

static nt_ui_key_t read_key(int swap)
{
    static unsigned prev, held_since, repeat_at;
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(&pad, 1);
    unsigned b = pad.Buttons, now = sceKernelGetSystemTimeLow();
    unsigned pressed = b & ~prev;
    /* Repetição no direcional: 300 ms, depois a cada 60 ms. */
    unsigned dirs = PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT;
    if (b & dirs & prev) {
        if (now - held_since > 300000u && now - repeat_at > 60000u) {
            pressed |= b & dirs;
            repeat_at = now;
        }
    } else {
        held_since = now;
    }
    prev = b;
    unsigned confirm = swap ? PSP_CTRL_CIRCLE : PSP_CTRL_CROSS;
    unsigned back = swap ? PSP_CTRL_CROSS : PSP_CTRL_CIRCLE;
    if (pressed & PSP_CTRL_UP) return NT_KEY_UP;
    if (pressed & PSP_CTRL_DOWN) return NT_KEY_DOWN;
    if (pressed & PSP_CTRL_LEFT) return NT_KEY_LEFT;
    if (pressed & PSP_CTRL_RIGHT) return NT_KEY_RIGHT;
    if (pressed & confirm) return NT_KEY_CONFIRM;
    if (pressed & back) return NT_KEY_BACK;
    if (pressed & PSP_CTRL_TRIANGLE) return NT_KEY_MENU;
    if (pressed & PSP_CTRL_LTRIGGER) return NT_KEY_L;
    if (pressed & PSP_CTRL_RTRIGGER) return NT_KEY_R;
    return NT_KEY_NONE;
}

/* ------------------------------------------------------- teclado na tela */

static void utf16_from(unsigned short *out, size_t cap, const char *s)
{
    size_t n = 0;
    while (*s && n < cap - 1) {
        unsigned char c = (unsigned char)*s++;
        if (c < 0x80) out[n++] = c;
        else if ((c & 0xE0) == 0xC0 && *s) out[n++] = (unsigned short)(((c & 0x1F) << 6) | (*s++ & 0x3F));
        else out[n++] = '?';
    }
    out[n] = 0;
}

int mgr_osk(const char *title, const char *initial, char *out, size_t out_size, int password)
{
    (void)password;
    static unsigned short desc[64], intext[64], outtext[64];
    utf16_from(desc, 64, title);
    utf16_from(intext, 64, initial);
    memset(outtext, 0, sizeof outtext);
    SceUtilityOskData data;
    memset(&data, 0, sizeof data);
    data.language = PSP_UTILITY_OSK_LANGUAGE_DEFAULT;
    data.lines = 1;
    data.unk_24 = 1;
    data.inputtype = PSP_UTILITY_OSK_INPUTTYPE_ALL;
    data.desc = desc;
    data.intext = intext;
    data.outtextlength = 64;
    data.outtextlimit = (int)(out_size - 1 < 63 ? out_size - 1 : 63);
    data.outtext = outtext;
    SceUtilityOskParams params;
    memset(&params, 0, sizeof params);
    params.base.size = sizeof params;
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE, &params.base.language);
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &params.base.buttonSwap);
    params.base.graphicsThread = 17;
    params.base.accessThread = 19;
    params.base.fontThread = 18;
    params.base.soundThread = 16;
    params.datacount = 1;
    params.data = &data;
    if (sceUtilityOskInitStart(&params) < 0)
        return -1;
    for (int running = 1; running && !g_exit; ) {
        sceGuStart(GU_DIRECT, g_list);
        sceGuClearColor(0xFF120D0B);
        sceGuClear(GU_COLOR_BUFFER_BIT);
        sceGuFinish();
        sceGuSync(0, 0);
        switch (sceUtilityOskGetStatus()) {
        case PSP_UTILITY_DIALOG_VISIBLE: sceUtilityOskUpdate(1); break;
        case PSP_UTILITY_DIALOG_QUIT: sceUtilityOskShutdownStart(); break;
        case PSP_UTILITY_DIALOG_NONE: running = 0; break;
        default: break;
        }
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    if (data.result != PSP_UTILITY_OSK_RESULT_CHANGED)
        return -1;
    /* UTF-16 para UTF-8 (só o plano básico, que é o que o teclado gera). */
    size_t n = 0;
    for (int i = 0; outtext[i] && n + 4 < out_size; i++) {
        unsigned c = outtext[i];
        if (c < 0x80) out[n++] = (char)c;
        else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
        else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    }
    out[n] = '\0';
    return 0;
}

/* ----------------------------------------------------------------- main */

int main(void)
{
    int th = sceKernelCreateThread("update_thread", cb_thread, 0x11, 0xFA0, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);

    {
        SceUID d = sceIoDopen("ms0:/PSP");
        if (d >= 0) {
            sceIoDclose(d);
        } else if ((d = sceIoDopen("ef0:/PSP")) >= 0) {
            sceIoDclose(d);
            g_dev = "ef0:";   /* PSP Go sem cartão */
        }
    }
    mgr_platform(&g_plat);
    mgr_mkdirs(g_dev);
    g_recs = malloc(MAX_RECS * sizeof(nt_trophy_rec_t));
    g_work = malloc(WORK_SIZE);

    nt_ui_init(&g_ui, &g_lib, g_recs, 0);
    g_ui.load_set = ui_load_set;
    g_ui.free_mem = ui_free;
    g_ui.load_icon = ui_load_icon;
    g_ui.now_rtc = rtc_now();
    mgr_config_load(&g_cfg, g_dev);
    apply_config_to_ui();
    if (g_cfg.secrets_lost)
        status("O login guardado é de outro PSP. Entre na conta de novo.", NULL);

    gu_init();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);
    int swap = PSP_UTILITY_ACCEPT_CROSS;
    sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP, &swap);
    int circle_confirms = (swap == PSP_UTILITY_ACCEPT_CIRCLE);

    nt_canvas_t cv = { g_canvas, SCR_W, SCR_H, BUF_W, NT_PF_8888 };
    if (g_recs == NULL || g_work == NULL) {
        status("Sem memória.", NULL);
    } else {
        /* Tela de "carregando" enquanto incorpora e varre. */
        nt_ui_draw(&g_ui, &cv);
        present();
        load_all();
    }

    /*
     * Só redesenha quando algo muda (tecla ou ação). Sem mudança, a tela
     * continua no último buffer e o laço só espera o vblank e lê os botões.
     */
    int dirty = 1;
    while (!g_exit) {
        if (net_job_service())
            dirty = 1;
        nt_ui_key_t k = read_key(circle_confirms);
        if (k != NT_KEY_NONE) {
            if (run_action(nt_ui_key(&g_ui, k)))
                break;
            dirty = 1;
        }
        if (dirty) {
            /* Versão, clock e o tempo do último desenho no canto da tela. */
            static char id[64];
            static uint32_t last_us;
            char *p = id;
            const char *v = "v" NT_VERSION_STRING " " NT_BUILD_ID " \xC2\xB7 ";
            while (*v) *p++ = *v++;
            int mhz = scePowerGetCpuClockFrequencyInt();
            char num[12];
            int k = 0;
            unsigned u = mhz > 0 ? (unsigned)mhz : 0;
            do { num[k++] = (char)('0' + u % 10); u /= 10; } while (u);
            while (k) *p++ = num[--k];
            v = " MHz \xC2\xB7 ";
            while (*v) *p++ = *v++;
            u = last_us / 100;   /* décimos de ms */
            k = 0;
            do { num[k++] = (char)('0' + u % 10); u /= 10; } while (u);
            if (k == 1) num[k++] = '0';
            while (k > 1) *p++ = num[--k];
            *p++ = ',';
            *p++ = num[0];
            v = " ms";
            while (*v) *p++ = *v++;
            *p = '\0';
            nt_ui_set_build_id(id);
            uint32_t t0 = sceKernelGetSystemTimeLow();
            nt_ui_draw(&g_ui, &cv);
            last_us = sceKernelGetSystemTimeLow() - t0;
            present();
            dirty = 0;
        } else {
            sceDisplayWaitVblankStart();
        }
    }
    mgr_net_job_abort();
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
