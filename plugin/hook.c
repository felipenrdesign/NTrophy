/*
 * Desenho do popup no jogo (ESPECIFICACAO.md, seção 6; docs/DECISOES.md,
 * D-013 a D-027).
 *
 * Uma thread de prioridade alta desenha o popup pela CPU, com duas
 * estratégias escolhidas sozinhas:
 *  - jogo que troca de buffer a cada quadro (GTA VCS): no início do vblank,
 *    no buffer que acabou de entrar na tela, com reparo se o jogo apagar;
 *  - jogo de buffer único (Midnight Club): duas passadas por quadro, no
 *    vblank e perto do fim do quadro, só nos pixels que o jogo apagou.
 * O hook de sceDisplaySetFrameBuf só conta as trocas de buffer.
 *
 * Referências:
 *  - sceDisplaySetFrameBuf(void *topaddr, int bufferwidth, int pixelformat, int sync):
 *    pspsdk src/display/pspdisplay.h:101; NID 0x289D82FE na biblioteca
 *    "sceDisplay" do módulo "sceDisplay_Service". Mesmo uso no ARK-4:
 *    extras/modules/bsod/kernel/main.c:59 e core/systemctrl/src/syspatch.c:120.
 *  - sctrlHENFindFunction: ARK-4 common/include/systemctrl.h:400,
 *    SystemCtrlForKernel 0x159AF5CC (libs/SystemCtrlForKernel/SystemCtrlForKernel.S:30)
 *  - sctrlHENPatchSyscall: ARK-4 common/include/systemctrl.h:499,
 *    SystemCtrlForKernel 0xF988C1DC (SystemCtrlForKernel.S:33). Padrão de uso
 *    em core/compat/vita/filesystem.c:146.
 *  - sceKernelExitGame: LoadExecForUser 0x05572A5F (pspsdk
 *    src/user/LoadExecForUser.S:15), no módulo "sceLoadExec". Mesma busca no
 *    ARK-4: core/compat/vita/syspatch.c:183.
 *  - sceKernelGetSystemTimeLow: pspsdk src/user/pspthreadman.h:1605,
 *    ThreadManForKernel 0x369ED59D (src/kernel/ThreadManForKernel.S:249)
 *  - sceGeDrawSync(1) para consultar o GE sem esperar: pspsdk src/ge/pspge.h:238,
 *    sceGe_driver 0xB287BD61 (src/ge/sceGe_driver.S:57), remapeado no 6.60
 *    pelo ARK (core/systemctrl/src/nid_660_data.c:616)
 *  - sceKernelDcacheWritebackInvalidateAll: pspsdk src/user/psputils.h:68,
 *    UtilsForKernel 0xB435DEC5 (src/kernel/UtilsForKernel.S:72)
 *  - sceDisplayWaitVblankStart: pspsdk src/display/pspdisplay.h:123,
 *    sceDisplay_driver 0x984C27E7 (src/display/sceDisplay_driver.S:75),
 *    remapeado (nid_660_data.c:479)
 *  - sceDisplayGetFrameBuf: pspsdk src/display/pspdisplay.h:113,
 *    sceDisplay_driver 0xEEDA2E54 (sceDisplay_driver.S:45), remapeado
 *    (nid_660_data.c:470). sync 0 (PSP_DISPLAY_SETBUF_IMMEDIATE) = buffer na tela.
 *  - sceDisplayGetVcount: pspsdk src/display/pspdisplay.h:118, sceDisplay_driver
 *    0x9C6EAAD7, remapeado (nid_660_data.c:474)
 *  - sceDisplayGetCurrentHcount: pspsdk src/display/pspdisplay.h:148,
 *    sceDisplay_driver 0x773DD3A3 (sceDisplay_driver.S:81), remapeado
 *    (nid_660_data.c:481). Linha de varredura, usada como diagnóstico.
 *  - Técnica do buffer único (desenhar no vblank e de novo perto do fim do
 *    quadro) vem do PSP-HUD, hud/main.c:1140-1180
 *    (https://github.com/ErikPshat/PSP-HUD, commit 0f1396e). Código próprio.
 */
#include "hook.h"

#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspge.h>
#include <psputils.h>
#include <pspdisplay.h>

/*
 * Declarações copiadas de ARK-4 common/include/systemctrl.h:400 e :499.
 * O header inteiro não é incluído porque a linha 163 declara
 * sceKernelQuerySystemCall com um tipo diferente do pspsdk atual
 * (docs/DECISOES.md, D-013).
 */
unsigned int sctrlHENFindFunction(char *modname, char *libname, unsigned int nid);
void sctrlHENPatchSyscall(void *addr, void *newaddr);

#define NT_SETFRAMEBUF_NID 0x289D82FE
#define NT_EXITGAME_NID    0x05572A5F

typedef int (*set_frame_buf_t)(void *topaddr, int bufferwidth, int pixelformat, int sync);
typedef void (*exit_game_t)(void);

nt_draw_stats_t g_draw_stats;
volatile int g_stopping;     /* jogo fechando: nenhum desenho a partir daí (D-019) */
volatile int g_swap_mode;    /* 1 = jogo troca de buffer a cada quadro */
int g_exit_hook_ok;

static set_frame_buf_t g_orig;
static exit_game_t g_orig_exit;
static const nt_overlay_t *g_ov;
static volatile int g_draw_busy;   /* 1 enquanto a thread mexe no framebuffer */

/* ------------------------------------------------------------- comum */

/*
 * Aceita só framebuffers na VRAM (0x04000000, 2 MB) ou na RAM de usuário
 * (0x08800000 até 0x0C000000), nunca na RAM do kernel, e devolve o endereço
 * com cache. Ler a VRAM sem cache pixel a pixel custava mais de 4 ms.
 */
static void *cached_fb(void *topaddr, int stride, int fmt)
{
    int bpp = nt_pixfmt_bpp(fmt);
    if (bpp == 0 || stride < NT_SCREEN_W || stride > 1024)
        return 0;
    uint32_t a = (uint32_t)topaddr & 0x1FFFFFFFu;
    uint32_t bytes = (uint32_t)stride * NT_SCREEN_H * (uint32_t)bpp;
    int in_vram = a >= 0x04000000u && a + bytes <= 0x04200000u;
    int in_ram  = a >= 0x08800000u && a + bytes <= 0x0C000000u;
    return (in_vram || in_ram) ? (void *)a : 0;
}

static void count_draw(uint32_t dt)
{
    g_draw_stats.frames++;
    g_draw_stats.sum_us += dt;
    if (dt > g_draw_stats.max_us)
        g_draw_stats.max_us = dt;
}

/*
 * Mistura no framebuffer pelo cache: writeback+invalidate do cache inteiro
 * (16 KB) antes, para não ler linhas antigas, e depois, para a escrita
 * chegar à VRAM. marks != NULL usa a mistura idempotente (D-022).
 */
static int blend_cached(void *fb, int bw, int fmt, const nt_overlay_t *ov,
                        const nt_overlay_frame_t *f, nt_marks_t *marks)
{
    uint32_t t0 = sceKernelGetSystemTimeLow();
    sceKernelDcacheWritebackInvalidateAll();
    nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, bw, fmt };
    int n = marks ? nt_canvas_blend_marked(&cv, f->x, f->y, &ov->image, f->opacity, marks)
                  : nt_canvas_blend(&cv, f->x, f->y, &ov->image, f->opacity);
    sceKernelDcacheWritebackInvalidateAll();
    if (n > 0)
        count_draw(sceKernelGetSystemTimeLow() - t0);
    return n;
}

static int screen_buffer(void **addr, int *bw, int *fmt)
{
    *addr = 0;
    if (sceDisplayGetFrameBuf(addr, bw, fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || *addr == 0)
        return -1;
    return 0;
}

/* ------------------------------------- troca de buffer (GTA VCS, D-019) */

/*
 * Para não misturar o popup duas vezes no mesmo buffer, cada buffer guarda
 * 4 pixels de controle depois do desenho. Se continuam iguais e o popup não
 * mudou, o jogo não redesenhou o buffer e o popup já está lá.
 */
#define NT_PROBES  4
#define NT_TRACKED 4

typedef struct {
    uint32_t addr;
    int x, y;
    unsigned opacity;
    uint32_t px[NT_PROBES];
} nt_tracked_fb_t;

static const int k_probe_xy[NT_PROBES][2] = { { 60, 6 }, { 130, 22 }, { 200, 38 }, { 245, 12 } };
static nt_tracked_fb_t g_tracked[NT_TRACKED];
static int g_tracked_next;

static uint32_t read_px(void *fb, int stride, int fmt, int x, int y)
{
    if (x < 0 || y < 0 || x >= NT_SCREEN_W || y >= NT_SCREEN_H)
        return 0;
    /* Espelho sem cache: o valor que está mesmo na VRAM. */
    uint32_t a = ((uint32_t)fb & 0x1FFFFFFFu) | 0x40000000u;
    if (fmt == NT_PF_8888)
        return ((volatile uint32_t *)a)[(size_t)y * (size_t)stride + (size_t)x];
    return ((volatile uint16_t *)a)[(size_t)y * (size_t)stride + (size_t)x];
}

static void read_probes(void *fb, int stride, int fmt, int x, int y, uint32_t out[NT_PROBES])
{
    for (int i = 0; i < NT_PROBES; i++)
        out[i] = read_px(fb, stride, fmt, x + k_probe_xy[i][0], y + k_probe_xy[i][1]);
}

/* need_ge_idle: reparo no meio do quadro, só com o GE parado. */
static void swap_draw(int need_ge_idle)
{
    const nt_overlay_t *ov = g_ov;
    void *addr;
    int bw = 0, fmt = 0;
    if (ov == 0 || !ov->active || screen_buffer(&addr, &bw, &fmt) < 0)
        return;
    nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
    if (!f.visible)
        return;

    nt_tracked_fb_t *t = 0;
    for (int i = 0; i < NT_TRACKED; i++)
        if (g_tracked[i].addr == (uint32_t)addr) { t = &g_tracked[i]; break; }
    if (t != 0 && t->x == f.x && t->y == f.y && t->opacity == f.opacity) {
        uint32_t now[NT_PROBES];
        read_probes(addr, bw, fmt, f.x, f.y, now);
        int same = 1;
        for (int i = 0; i < NT_PROBES; i++)
            if (now[i] != t->px[i]) { same = 0; break; }
        if (same)
            return;
    }
    if (need_ge_idle && sceGeDrawSync(1) != PSP_GE_LIST_DONE)
        return;

    void *fb = cached_fb(addr, bw, fmt);
    if (fb == 0) {
        g_draw_stats.skipped++;
        return;
    }
    if (blend_cached(fb, bw, fmt, ov, &f, 0) <= 0)
        return;
    if (need_ge_idle)
        g_draw_stats.repairs++;
    if (t == 0) {
        t = &g_tracked[g_tracked_next];
        g_tracked_next = (g_tracked_next + 1) % NT_TRACKED;
    }
    t->addr = (uint32_t)addr;
    t->x = f.x;
    t->y = f.y;
    t->opacity = f.opacity;
    read_probes(addr, bw, fmt, f.x, f.y, t->px);
}

static void swap_frame(void)
{
    sceDisplayWaitVblankStart();
    unsigned vc = sceDisplayGetVcount();
    g_draw_busy = 1;
    if (!g_stopping)
        swap_draw(0);
    g_draw_busy = 0;
    while (!g_stopping && sceDisplayGetVcount() == vc) {
        sceKernelDelayThread(1000);
        g_draw_busy = 1;
        if (!g_stopping && sceDisplayGetVcount() == vc)
            swap_draw(1);
        g_draw_busy = 0;
    }
}

/* ----------------------------------- buffer único (Midnight Club, D-022) */

/* Marcas: o popup em repouso mais o deslize vertical das posições centrais. */
#define NT_MARK_W NT_POPUP_W
#define NT_MARK_H (NT_POPUP_H + 2 * 12)
static uint16_t g_mark_buf[NT_MARK_W * NT_MARK_H];
static nt_marks_t g_marks = { g_mark_buf, 0, 0, NT_MARK_W, NT_MARK_H };

static void marks_clear(void)
{
    for (int i = 0; i < NT_MARK_W * NT_MARK_H; i++)
        g_mark_buf[i] = 0;
}

static uint32_t single_draw(const nt_overlay_t *ov, const nt_overlay_frame_t *f)
{
    void *addr;
    int bw = 0, fmt = 0;
    if (screen_buffer(&addr, &bw, &fmt) < 0)
        return 0;
    void *fb = cached_fb(addr, bw, fmt);
    if (fb == 0) {
        g_draw_stats.skipped++;
        return 0;
    }
    uint32_t t0 = sceKernelGetSystemTimeLow();
    int n = blend_cached(fb, bw, fmt, ov, f, &g_marks);
    if (n > 0)
        g_draw_stats.pixels += (uint32_t)n;
    g_draw_stats.passes++;
    return sceKernelGetSystemTimeLow() - t0;
}

/*
 * Duas passadas por quadro, como o PSP-HUD: no início do vblank e perto do
 * fim do quadro. O mesmo instante da animação vale para as duas, para as
 * marcas continuarem válidas dentro do quadro.
 */
static void single_frame(void)
{
    static int last_x = -10000, last_y = -10000;
    static unsigned last_op;
    const nt_overlay_t *ov = g_ov;

    sceDisplayWaitVblankStart();
    if (g_stopping || ov == 0 || !ov->active)
        return;
    nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
    if (!f.visible)
        return;
    if (f.x != last_x || f.y != last_y || f.opacity != last_op) {
        marks_clear();   /* posição ou opacidade nova: marcas antigas não valem */
        last_x = f.x;
        last_y = f.y;
        last_op = f.opacity;
    }

    g_draw_busy = 1;
    uint32_t h0 = (uint32_t)sceDisplayGetCurrentHcount();
    uint32_t dt = g_stopping ? 0 : single_draw(ov, &f);
    uint32_t h1 = (uint32_t)sceDisplayGetCurrentHcount();
    g_draw_busy = 0;
    g_draw_stats.hc_start_sum += h0;
    g_draw_stats.hc_end_sum += h1;
    g_draw_stats.hc_samples++;
    if (h1 > g_draw_stats.hc_end_max)
        g_draw_stats.hc_end_max = h1;

    /* Mesma conta do PSP-HUD: espera o quadro quase inteiro e redesenha. */
    const int period = 16683;   /* 59,94 Hz */
    int delay = period - (int)dt * 3;
    if (delay < period / 10) delay = period / 10;
    if (delay > period - period / 10) delay = period - period / 10;
    sceKernelDelayThread((SceUInt)delay);

    g_draw_busy = 1;
    if (!g_stopping && ov->active)
        single_draw(ov, &f);
    g_draw_busy = 0;
}

/* ------------------------------------------------------------- thread */

/* 5 ou mais trocas de buffer em 500 ms: o jogo troca a cada quadro. */
static void update_swap_mode(void)
{
    static uint32_t last_t, last_calls;
    uint32_t now = sceKernelGetSystemTimeLow();
    if (now - last_t < 500000u)
        return;
    uint32_t calls = g_draw_stats.calls;
    g_swap_mode = (calls - last_calls) >= 5u;
    last_t = now;
    last_calls = calls;
}

int nt_vblank_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int was_active = 0;
    while (!g_stopping) {
        update_swap_mode();
        const nt_overlay_t *ov = g_ov;
        int active = ov != 0 && ov->active;
        if (active && !was_active) {
            int x, y;
            nt_overlay_rest_pos(ov->position, &x, &y);
            g_marks.box_x = x;
            g_marks.box_y = y - 12;
            marks_clear();
        }
        if (!active)
            for (int i = 0; i < NT_TRACKED; i++)
                g_tracked[i].addr = 0;
        was_active = active;

        if (!active)
            sceKernelDelayThread(10000);
        else if (g_swap_mode)
            swap_frame();
        else
            single_frame();
    }
    sceKernelExitDeleteThread(0);
    return 0;
}

/* -------------------------------------------------------------- hooks */

/* Só conta as trocas de buffer; não desenha (sem I/O, sem espera). */
static int hook_SetFrameBuf(void *topaddr, int bufferwidth, int pixelformat, int sync)
{
    g_draw_stats.calls++;
    g_draw_stats.last_addr = (uint32_t)topaddr;
    g_draw_stats.last_stride = (uint32_t)bufferwidth;
    g_draw_stats.last_fmt = (uint32_t)pixelformat;
    g_draw_stats.last_sync = (uint32_t)sync;
    return g_orig(topaddr, bufferwidth, pixelformat, sync);
}

/* Jogo fechando: para de desenhar e espera a thread sair do framebuffer (até 100 ms). */
static void hook_ExitGame(void)
{
    g_stopping = 1;
    for (int i = 0; i < 100 && g_draw_busy; i++)
        sceKernelDelayThread(1000);
    g_orig_exit();
}

int nt_hook_install(const nt_overlay_t *ov)
{
    unsigned int addr = sctrlHENFindFunction("sceDisplay_Service", "sceDisplay", NT_SETFRAMEBUF_NID);
    if (addr == 0)
        return -1;
    g_orig = (set_frame_buf_t)addr;
    g_ov = ov;
    sctrlHENPatchSyscall((void *)addr, (void *)hook_SetFrameBuf);

    unsigned int ex = sctrlHENFindFunction("sceLoadExec", "LoadExecForUser", NT_EXITGAME_NID);
    if (ex != 0) {
        g_orig_exit = (exit_game_t)ex;
        sctrlHENPatchSyscall((void *)ex, (void *)hook_ExitGame);
        g_exit_hook_ok = 1;
    }
    return 0;
}

void nt_hook_reset_stats(void)
{
    g_draw_stats.frames = 0;
    g_draw_stats.sum_us = 0;
    g_draw_stats.max_us = 0;
    g_draw_stats.skipped = 0;
    g_draw_stats.repairs = 0;
    g_draw_stats.passes = 0;
    g_draw_stats.pixels = 0;
    g_draw_stats.hc_start_sum = 0;
    g_draw_stats.hc_end_sum = 0;
    g_draw_stats.hc_end_max = 0;
    g_draw_stats.hc_samples = 0;
}
