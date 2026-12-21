/*
 * NTrophy - plugin de kernel (marco M1).
 *
 * Instala o hook de vídeo e mostra popups de teste com L + R + baixo (direcional).
 * L + R + cima troca o modo de desenho (diagnóstico, D-017, D-020 a D-022).
 * Ainda não lê a RAM do jogo nem grava troféus. Ver docs/TESTE_M1.md.
 *
 * Referências (pspsdk 9ca69fab, ARK-4 7c03c373):
 *  - PSP_MODULE_INFO: src/user/pspmoduleinfo.h:49. Atributo 0x1007 (kernel e
 *    sem descarregamento, porque o hook fica na tabela de syscalls), como em
 *    ARK-4 extras/modules/bsod/kernel/main.c:14.
 *  - sceKernelCreateThread/StartThread/DelayThread/ExitDeleteThread:
 *    src/user/pspthreadman.h:164,183,318,197 (ThreadManForKernel)
 *  - sceKernelGetSystemTimeLow: src/user/pspthreadman.h:1605
 *  - sceKernelGetModel: src/kernel/pspsysmem_kernel.h:264, NID remapeado no
 *    6.60 pelo ARK (core/systemctrl/src/nid_660_data.c:39)
 *  - sceCtrlPeekBufferPositive: src/ctrl/pspctrl.h:264, sceCtrl_driver
 *    0x3A622550 (src/ctrl/sceCtrl_driver.S:36), remapeado no 6.60 pelo ARK
 *    (core/systemctrl/src/nid_660_data.c:435)
 *  - SceCtrlData.Buttons, PSP_CTRL_*: src/ctrl/pspctrl.h:53,57,61,63,132
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspthreadman.h>
#include <pspctrl.h>

#include "hook.h"
#include "ge_draw.h"
#include "nt_log.h"
#include "nt/nt_overlay.h"
#include "nt/nt_version.h"

PSP_MODULE_INFO("NTrophy", 0x1007, NT_VERSION_MAJOR, NT_VERSION_MINOR);

/* Número maior = prioridade menor. Jogos costumam usar 0x10 a 0x40. */
#define NT_THREAD_PRIORITY 0x60
#define NT_THREAD_STACK    0x4000
#define NT_TICK_US         10000   /* a thread acorda a cada 10 ms */

/* L + R + baixo: START e SELECT costumam ser usados por outros plugins. */
#define NT_TEST_COMBO (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_DOWN)
/* L + R + cima: troca o modo de desenho (diagnóstico do M1, D-017). */
#define NT_MODE_COMBO (PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_UP)

/* Thread do modo vblank: precisa acordar antes das threads do jogo. */
#define NT_VBLANK_PRIORITY 0x11
#define NT_VBLANK_STACK    0x2000

static const char *const k_mode_names[NT_DRAW_MODES] = { "quadro", "quadro+GE", "vblank", "fim do GE", "auto", "HUD", "GPU" };

static uint8_t g_popup_image[NT_POPUP_BYTES] __attribute__((aligned(16)));
static nt_overlay_t g_overlay;
static int g_hook_ok;

/* Popups de teste: os 3 tiers, a platina e um nome longo, em sequência. */
static const struct {
    uint8_t kind, tier;
    const char *title;
} k_tests[] = {
    { NT_POPUP_TROPHY,   NT_TIER_BRONZE,   "Primeira Vit\xC3\xB3ria" },
    { NT_POPUP_TROPHY,   NT_TIER_SILVER,   "M\xC3\xA3o no Volante" },
    { NT_POPUP_TROPHY,   NT_TIER_GOLD,     "Ningu\xC3\xA9m Alcan\xC3\xA7" "a" },
    { NT_POPUP_PLATINUM, NT_TIER_PLATINUM, "Jogo de Teste" },
    { NT_POPUP_TROPHY,   NT_TIER_BRONZE,   "Conclua a Campanha Completa sem Perder Nenhuma Corrida" },
};
#define NT_TEST_COUNT ((int)(sizeof k_tests / sizeof k_tests[0]))

static int pressed(unsigned buttons, unsigned prev, unsigned combo)
{
    return (buttons & combo) == combo && (prev & combo) != combo;
}

static void push_test(int i)
{
    nt_popup_content_t c;
    uint8_t *p = (uint8_t *)&c;
    for (unsigned k = 0; k < sizeof c; k++)
        p[k] = 0;
    c.kind = k_tests[i].kind;
    c.tier = k_tests[i].tier;
    c.lang = NT_LANG_PT;
    /* "Modo N: <título>", para o modo aparecer na tela. */
    int n = 0;
    const char *pre = "Modo ";
    while (*pre != '\0') c.title[n++] = *pre++;
    c.title[n++] = (char)('1' + g_draw_mode);
    if (g_draw_mode == NT_DRAW_AUTO) {
        c.title[n++] = g_auto_swap ? 'v' : 'h';
    }
    c.title[n++] = ':';
    c.title[n++] = ' ';
    const char *s = k_tests[i].title;
    for (int k = 0; s[k] != '\0' && n < NT_TITLE_MAX - 1; k++)
        c.title[n++] = s[k];

    nt_line_t l;
    nt_line_start(&l);
    if (nt_overlay_push(&g_overlay, &c) == 0) {
        nt_line_str(&l, "teste: popup ");
        nt_line_uint(&l, (uint32_t)i + 1);
        nt_line_str(&l, " enfileirado");
    } else {
        nt_line_str(&l, "teste: fila cheia, popup descartado");
    }
    nt_log_write(&l);
}

/*
 * Diagnóstico (M1): registra cada combinação nova de framebuffer que o jogo
 * usa (endereço, stride, formato, sync). Jogos com troca de buffer mostram
 * 2 ou 3 endereços; uma mudança entre menu e jogo aparece aqui.
 */
#define NT_FB_SEEN_MAX 12
static uint32_t g_seen[NT_FB_SEEN_MAX][4];
static int g_seen_count;
static int g_seen_full_logged;

static void watch_framebuffers(void)
{
    uint32_t cur[4] = { g_draw_stats.last_addr, g_draw_stats.last_stride,
                        g_draw_stats.last_fmt, g_draw_stats.last_sync };
    if (g_draw_stats.calls == 0)
        return;
    for (int i = 0; i < g_seen_count; i++)
        if (g_seen[i][0] == cur[0] && g_seen[i][1] == cur[1]
            && g_seen[i][2] == cur[2] && g_seen[i][3] == cur[3])
            return;
    nt_line_t l;
    nt_line_start(&l);
    if (g_seen_count >= NT_FB_SEEN_MAX) {
        if (!g_seen_full_logged) {
            nt_line_str(&l, "fb: mais de 12 combinacoes, parei de registrar");
            nt_log_write(&l);
            g_seen_full_logged = 1;
        }
        return;
    }
    for (int k = 0; k < 4; k++)
        g_seen[g_seen_count][k] = cur[k];
    g_seen_count++;
    nt_line_str(&l, "fb novo: ");
    nt_line_hex(&l, cur[0]);
    nt_line_str(&l, " stride ");
    nt_line_uint(&l, cur[1]);
    nt_line_str(&l, " formato ");
    nt_line_uint(&l, cur[2]);
    nt_line_str(&l, " sync ");
    nt_line_uint(&l, cur[3]);
    nt_line_str(&l, ", chamadas ate agora ");
    nt_line_uint(&l, g_draw_stats.calls);
    nt_log_write(&l);
}

static uint32_t g_calls_at_start;

static void log_stats(void)
{
    nt_draw_stats_t s = g_draw_stats;
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, "popup (modo ");
    nt_line_uint(&l, (uint32_t)g_draw_mode + 1);
    nt_line_str(&l, " ");
    nt_line_str(&l, k_mode_names[g_draw_mode]);
    if (g_draw_mode == NT_DRAW_AUTO)
        nt_line_str(&l, g_auto_swap ? ", usando vblank" : ", usando HUD");
    nt_line_str(&l, "): chamadas do jogo ");
    nt_line_uint(&l, s.calls - g_calls_at_start);
    nt_line_str(&l, ", quadros desenhados ");
    nt_line_uint(&l, s.frames);
    nt_line_str(&l, ", media ");
    nt_line_uint(&l, s.frames ? s.sum_us / s.frames : 0);
    nt_line_str(&l, " us, max ");
    nt_line_uint(&l, s.max_us);
    nt_line_str(&l, " us, espera GE media ");
    nt_line_uint(&l, s.frames ? s.ge_wait_sum_us / s.frames : 0);
    nt_line_str(&l, " us, reparos ");
    nt_line_uint(&l, s.repairs);
    nt_line_str(&l, ", HUD passadas/pixels ");
    nt_line_uint(&l, s.hud_passes);
    nt_line_str(&l, "/");
    nt_line_uint(&l, s.hud_pixels);
    nt_line_str(&l, ", linha inicio/fim/max ");
    nt_line_uint(&l, s.hc_samples ? s.hc_start_sum / s.hc_samples : 0);
    nt_line_str(&l, "/");
    nt_line_uint(&l, s.hc_samples ? s.hc_end_sum / s.hc_samples : 0);
    nt_line_str(&l, "/");
    nt_line_uint(&l, s.hc_end_max);
    nt_line_str(&l, ", GPU listas/ocupado/intacto/erros ");
    nt_line_uint(&l, g_ge_stats.enqueued);
    nt_line_str(&l, "/");
    nt_line_uint(&l, g_ge_stats.busy);
    nt_line_str(&l, "/");
    nt_line_uint(&l, g_ge_stats.unchanged);
    nt_line_str(&l, "/");
    nt_line_uint(&l, g_ge_stats.errors);
    if (g_ge_stats.errors) {
        nt_line_str(&l, " (");
        nt_line_hex(&l, g_ge_stats.last_error);
        nt_line_str(&l, ")");
    }
    nt_line_str(&l, ", controle ");
    nt_line_uint(&l, g_ge_stats.probes);
    nt_line_str(&l, ", fim do GE troca/tela ");
    nt_line_uint(&l, s.ge_end_back);
    nt_line_str(&l, "/");
    nt_line_uint(&l, s.ge_end_screen);
    nt_line_str(&l, ", recusados ");
    nt_line_uint(&l, s.skipped);
    nt_line_str(&l, ", fb ");
    nt_line_hex(&l, s.last_addr);
    nt_line_str(&l, " stride ");
    nt_line_uint(&l, s.last_stride);
    nt_line_str(&l, " formato ");
    nt_line_uint(&l, s.last_fmt);
    nt_log_write(&l);
}

static void log_boot(int model)
{
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, "NTrophy " NT_VERSION_STRING " " NT_MILESTONE " carregado, modelo ");
    if (model + 1 < 10)
        nt_line_str(&l, "0");
    nt_line_uint(&l, (uint32_t)(model + 1));
    nt_line_str(&l, "g, hook ");
    nt_line_str(&l, g_hook_ok ? "ok" : "FALHOU");
    nt_line_str(&l, ", saida ");
    nt_line_str(&l, g_exit_hook_ok ? "ok" : "FALHOU");
    nt_line_str(&l, ", ge ");
    nt_line_str(&l, g_ge_hook_ok ? "ok" : "FALHOU");
    nt_line_str(&l, ", modo inicial ");
    nt_line_uint(&l, (uint32_t)g_draw_mode + 1);
    nt_line_str(&l, " ");
    nt_line_str(&l, k_mode_names[g_draw_mode]);
    nt_log_write(&l);
}

static int nt_main(SceSize args, void *argp)
{
    (void)args;
    (void)argp;

    /* Dá tempo ao jogo de terminar de iniciar antes de tocar no Memory Stick. */
    sceKernelDelayThread(2 * 1000 * 1000);

    int model = sceKernelGetModel();
    nt_log_open(model);
    log_boot(model);
    if (!g_hook_ok) {
        sceKernelExitDeleteThread(0);
        return 0;
    }

    {
        int cb = nt_ge_init();
        nt_line_t l;
        nt_line_start(&l);
        nt_line_str(&l, "ge: callback ");
        if (cb < 0) {
            nt_line_str(&l, "FALHOU ");
            nt_line_hex(&l, (uint32_t)cb);
        } else {
            nt_line_str(&l, "ok ");
            nt_line_uint(&l, (uint32_t)cb);
        }
        nt_log_write(&l);
    }

    unsigned prev_buttons = 0;
    int ge_logged_result = 0, ge_logged_done = 0;
    int next_test = 0;
    uint32_t was_active = 0;
    while (!g_stopping) {
        SceCtrlData pad;
        unsigned buttons = 0;
        if (sceCtrlPeekBufferPositive(&pad, 1) > 0)
            buttons = pad.Buttons;
        if (pressed(buttons, prev_buttons, NT_TEST_COMBO)) {
            push_test(next_test);
            next_test = (next_test + 1) % NT_TEST_COUNT;
        }
        if (pressed(buttons, prev_buttons, NT_MODE_COMBO) && !g_overlay.active) {
            g_draw_mode = (g_draw_mode + 1) % NT_DRAW_MODES;
            nt_line_t l;
            nt_line_start(&l);
            nt_line_str(&l, "modo de desenho: ");
            nt_line_uint(&l, (uint32_t)g_draw_mode + 1);
            nt_line_str(&l, " ");
            nt_line_str(&l, k_mode_names[g_draw_mode]);
            nt_log_write(&l);
            /* Mostra um popup para confirmar o modo escolhido. */
            push_test(next_test);
            next_test = (next_test + 1) % NT_TEST_COUNT;
        }
        prev_buttons = buttons;

        watch_framebuffers();

        /* Diagnóstico do GE em passos (D-026): grava antes de liberar. */
        {
            int st = g_ge_step;
            const char *msg = 0;
            if (st == NT_GE_STEP_NOOP_ASK) { msg = "ge: passo 1, vou enviar lista vazia"; g_ge_step = NT_GE_STEP_NOOP_GO; }
            else if (st == NT_GE_STEP_NOOP_DONE) { msg = "ge: passo 1 ok, lista vazia terminou; passo 2, vou enviar o desenho"; g_ge_step = NT_GE_STEP_DRAW_GO; }
            else if (st == NT_GE_STEP_DRAW_DONE && !ge_logged_done) { msg = "ge: passo 2 ok, desenho terminou"; ge_logged_done = 1; }
            else if (st == NT_GE_STEP_FAILED && !ge_logged_result) {
                nt_line_t l;
                nt_line_start(&l);
                nt_line_str(&l, "ge: envio recusado ");
                nt_line_hex(&l, (uint32_t)g_ge_result);
                nt_log_write(&l);
                ge_logged_result = 1;
            }
            if (msg != 0) {
                nt_line_t l;
                nt_line_start(&l);
                nt_line_str(&l, msg);
                nt_log_write(&l);
            }
        }
        nt_overlay_service(&g_overlay, sceKernelGetSystemTimeLow());

        /* Popup terminou: registra o custo do desenho. */
        if (was_active && !g_overlay.active) {
            log_stats();
            nt_hook_reset_stats();
        }
        if (!was_active && g_overlay.active) {
            nt_hook_reset_stats();
            g_calls_at_start = g_draw_stats.calls;
        }
        was_active = g_overlay.active;

        sceKernelDelayThread(NT_TICK_US);
    }
    sceKernelExitDeleteThread(0);
    return 0;
}

int module_start(SceSize args, void *argp)
{
    (void)args;
    (void)argp;

    nt_overlay_init(&g_overlay, g_popup_image);
    /* Qualquer falha deixa o jogo seguir sem overlay. */
    g_hook_ok = (nt_hook_install(&g_overlay) == 0);

    SceUID th = sceKernelCreateThread("ntrophy", nt_main, NT_THREAD_PRIORITY,
                                      NT_THREAD_STACK, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);
    if (g_hook_ok) {
        SceUID vb = sceKernelCreateThread("ntrophy_vblank", nt_vblank_thread, NT_VBLANK_PRIORITY,
                                          NT_VBLANK_STACK, 0, NULL);
        if (vb >= 0)
            sceKernelStartThread(vb, 0, NULL);
    }
    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    return 0;
}
