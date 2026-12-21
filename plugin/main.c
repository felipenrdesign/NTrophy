/*
 * NTrophy - plugin de kernel (marco M1).
 *
 * Instala o hook de vídeo e mostra popups de teste com L + R + baixo (direcional).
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
 *  - SceCtrlData.Buttons, PSP_CTRL_*: src/ctrl/pspctrl.h:55,61,63,132
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspthreadman.h>
#include <pspctrl.h>

#include "hook.h"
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

static void push_test(int i)
{
    nt_popup_content_t c;
    uint8_t *p = (uint8_t *)&c;
    for (unsigned k = 0; k < sizeof c; k++)
        p[k] = 0;
    c.kind = k_tests[i].kind;
    c.tier = k_tests[i].tier;
    c.lang = NT_LANG_PT;
    const char *s = k_tests[i].title;
    for (int k = 0; s[k] != '\0' && k < NT_TITLE_MAX - 1; k++)
        c.title[k] = s[k];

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

static void log_stats(void)
{
    nt_draw_stats_t s = g_draw_stats;
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, "popup: quadros ");
    nt_line_uint(&l, s.frames);
    nt_line_str(&l, ", media ");
    nt_line_uint(&l, s.frames ? s.sum_us / s.frames : 0);
    nt_line_str(&l, " us, max ");
    nt_line_uint(&l, s.max_us);
    nt_line_str(&l, " us, recusados ");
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
    nt_line_uint(&l, (uint32_t)(model + 1));
    nt_line_str(&l, "g, hook ");
    nt_line_str(&l, g_hook_ok ? "ok" : "FALHOU");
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

    unsigned prev_buttons = 0;
    int next_test = 0;
    uint32_t was_active = 0;
    for (;;) {
        SceCtrlData pad;
        unsigned buttons = 0;
        if (sceCtrlPeekBufferPositive(&pad, 1) > 0)
            buttons = pad.Buttons;
        if ((buttons & NT_TEST_COMBO) == NT_TEST_COMBO
            && (prev_buttons & NT_TEST_COMBO) != NT_TEST_COMBO) {
            push_test(next_test);
            next_test = (next_test + 1) % NT_TEST_COUNT;
        }
        prev_buttons = buttons;

        nt_overlay_service(&g_overlay, sceKernelGetSystemTimeLow());

        /* Popup terminou: registra o custo do desenho. */
        if (was_active && !g_overlay.active) {
            log_stats();
            nt_hook_reset_stats();
        }
        if (!was_active && g_overlay.active)
            nt_hook_reset_stats();
        was_active = g_overlay.active;

        sceKernelDelayThread(NT_TICK_US);
    }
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
    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    return 0;
}
