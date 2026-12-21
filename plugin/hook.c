/*
 * Hook de vídeo (ESPECIFICACAO.md, seção 6).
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
 *  - sceKernelGetSystemTimeLow: pspsdk src/user/pspthreadman.h:1605,
 *    ThreadManForKernel 0x369ED59D (src/kernel/ThreadManForKernel.S:249)
 *  - sceGeDrawSync(int syncType): pspsdk src/ge/pspge.h:238, sceGe_driver
 *    0xB287BD61 (src/ge/sceGe_driver.S:57), remapeado no 6.60 pelo ARK
 *    (core/systemctrl/src/nid_660_data.c:616)
 *  - sceKernelDcacheWritebackInvalidateAll: pspsdk src/user/psputils.h:68,
 *    UtilsForKernel 0xB435DEC5 (src/kernel/UtilsForKernel.S:72)
 *  - sceDisplayWaitVblankStart: pspsdk src/display/pspdisplay.h:123,
 *    sceDisplay_driver 0x984C27E7 (src/display/sceDisplay_driver.S:75),
 *    remapeado no 6.60 pelo ARK (core/systemctrl/src/nid_660_data.c:479)
 *  - sceDisplayGetFrameBuf: pspsdk src/display/pspdisplay.h:113,
 *    sceDisplay_driver 0xEEDA2E54 (sceDisplay_driver.S:45), remapeado
 *    (nid_660_data.c:470). sync 0 (PSP_DISPLAY_SETBUF_IMMEDIATE) = buffer na tela.
 *  - sceDisplayGetVcount: pspsdk src/display/pspdisplay.h:118, sceDisplay_driver
 *    0x9C6EAAD7, remapeado (nid_660_data.c:474)
 *  - sceKernelExitGame: LoadExecForUser 0x05572A5F (pspsdk
 *    src/user/LoadExecForUser.S:15), no módulo "sceLoadExec". Mesma busca no
 *    ARK-4: core/compat/vita/syspatch.c:183.
 *
 * Regras do hook: sem I/O, sem alocação, sempre chama a original. A única
 * espera é sceGeDrawSync, e só enquanto um popup está na tela (D-016).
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

/* 1 quando o jogo está fechando: nenhum desenho a partir daí (D-019). */
volatile int g_stopping;
int g_exit_hook_ok;
/* 1 enquanto a thread de vblank está mexendo no framebuffer. */
static volatile int g_draw_busy;
static exit_game_t g_orig_exit;

nt_draw_stats_t g_draw_stats;

static set_frame_buf_t g_orig;
static const nt_overlay_t *g_ov;
volatile int g_draw_mode = NT_DRAW_VBLANK;

/*
 * Aceita só framebuffers na VRAM (0x04000000, 2 MB) ou na RAM de usuário
 * (0x08800000 até 0x0C000000), nunca na RAM do kernel, e devolve o endereço
 * com cache. O desenho lê e escreve pelo cache, porque ler a VRAM sem cache
 * pixel a pixel custava mais de 4 ms por quadro no PSP-3000.
 */
static void *cached_fb(void *topaddr, int stride, int bpp)
{
    uint32_t a = (uint32_t)topaddr & 0x1FFFFFFFu;
    uint32_t bytes = (uint32_t)stride * NT_SCREEN_H * (uint32_t)bpp;
    int in_vram = a >= 0x04000000u && a + bytes <= 0x04200000u;
    int in_ram  = a >= 0x08800000u && a + bytes <= 0x0C000000u;
    if (!in_vram && !in_ram)
        return 0;
    return (void *)a;
}

/*
 * Desenha o quadro f do popup no framebuffer. Retorna os pixels alterados,
 * ou -1 se o framebuffer foi recusado.
 *
 * Cache: um writeback+invalidate do cache inteiro (16 KB) antes, para não ler
 * linhas antigas da VRAM, e outro depois, para a escrita chegar à VRAM. São
 * 2 chamadas, contra 88 quando era feito linha a linha.
 */
static int draw_frame(const nt_overlay_t *ov, const nt_overlay_frame_t *f,
                      void *topaddr, int bufferwidth, int pixelformat, int wait_ge)
{
    int bpp = nt_pixfmt_bpp(pixelformat);
    void *fb = (bpp != 0 && bufferwidth >= NT_SCREEN_W && bufferwidth <= 1024)
                   ? cached_fb(topaddr, bufferwidth, bpp) : 0;
    if (fb == 0)
        return -1;

    uint32_t t0 = sceKernelGetSystemTimeLow();
    /*
     * Espera o GE terminar (modo 2, D-016). Fora de contexto de thread a
     * chamada falha e o quadro é recusado.
     */
    if (wait_ge && sceGeDrawSync(PSP_GE_LIST_DONE) < 0)
        return -1;
    uint32_t t1 = sceKernelGetSystemTimeLow();

    sceKernelDcacheWritebackInvalidateAll();
    nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, bufferwidth, pixelformat };
    int n = nt_canvas_blend(&cv, f->x, f->y, &ov->image, f->opacity);
    sceKernelDcacheWritebackInvalidateAll();

    if (n > 0) {
        uint32_t dt = sceKernelGetSystemTimeLow() - t1;
        g_draw_stats.frames++;
        g_draw_stats.sum_us += dt;
        if (dt > g_draw_stats.max_us)
            g_draw_stats.max_us = dt;
        g_draw_stats.ge_wait_sum_us += t1 - t0;
    }
    return n;
}

static void draw_overlay(const nt_overlay_t *ov, void *topaddr, int bufferwidth, int pixelformat,
                         int wait_ge)
{
    nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
    if (!f.visible)
        return;
    if (draw_frame(ov, &f, topaddr, bufferwidth, pixelformat, wait_ge) < 0)
        g_draw_stats.skipped++;
}

static int hook_SetFrameBuf(void *topaddr, int bufferwidth, int pixelformat, int sync)
{
    const nt_overlay_t *ov = g_ov;
    g_draw_stats.calls++;
    g_draw_stats.last_addr = (uint32_t)topaddr;
    g_draw_stats.last_stride = (uint32_t)bufferwidth;
    g_draw_stats.last_fmt = (uint32_t)pixelformat;
    g_draw_stats.last_sync = (uint32_t)sync;
    int mode = g_draw_mode;
    if (!g_stopping && ov != 0 && ov->active && topaddr != 0 && mode != NT_DRAW_VBLANK)
        draw_overlay(ov, topaddr, bufferwidth, pixelformat, mode == NT_DRAW_FRAME_GE);
    return g_orig(topaddr, bufferwidth, pixelformat, sync);
}

/*
 * Modo vblank: no início de cada vblank, desenha no buffer que acabou de
 * entrar na tela, lido com sceDisplayGetFrameBuf. Funciona com troca de
 * buffer (GTA VCS) e com buffer único, sem chamadas de troca (Midnight Club).
 *
 * Para não misturar o popup duas vezes no mesmo buffer (o que deixaria a
 * translucidez mais escura), cada buffer guarda 4 pixels de controle
 * depois do desenho. Se no vblank seguinte os 4 continuam iguais e o popup
 * não mudou, o jogo não redesenhou o buffer e o popup já está lá.
 */
#define NT_PROBES     4
#define NT_TRACKED    4

typedef struct {
    uint32_t addr;
    int x, y;
    unsigned opacity;
    uint32_t px[NT_PROBES];
} nt_tracked_fb_t;

static const int k_probe_xy[NT_PROBES][2] = { { 60, 6 }, { 130, 22 }, { 200, 38 }, { 245, 12 } };

static uint32_t read_px(void *fb, int stride, int fmt, int x, int y)
{
    if (x < 0 || y < 0 || x >= NT_SCREEN_W || y >= NT_SCREEN_H)
        return 0;
    /* Leitura pelo espelho sem cache: o valor que está mesmo na VRAM. */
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

/* Desenha (ou redesenha) o popup no buffer em tela, se for preciso. */
static void vblank_pass(nt_tracked_fb_t *tracked, int *next_slot, int need_ge_idle)
{
    const nt_overlay_t *ov = g_ov;
    if (ov == 0 || !ov->active)
        return;
    void *addr = 0;
    int bw = 0, fmt = 0;
    if (sceDisplayGetFrameBuf(&addr, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || addr == 0)
        return;
    nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
    if (!f.visible)
        return;

    nt_tracked_fb_t *t = 0;
    for (int i = 0; i < NT_TRACKED; i++)
        if (tracked[i].addr == (uint32_t)addr) { t = &tracked[i]; break; }
    if (t != 0 && t->x == f.x && t->y == f.y && t->opacity == f.opacity) {
        uint32_t now[NT_PROBES];
        read_probes(addr, bw, fmt, f.x, f.y, now);
        int same = 1;
        for (int i = 0; i < NT_PROBES; i++)
            if (now[i] != t->px[i]) { same = 0; break; }
        if (same)
            return;   /* o popup continua lá */
    }
    /* Reparo no meio do quadro: só com o GE parado, para não ser apagado de novo. */
    if (need_ge_idle && sceGeDrawSync(1) != PSP_GE_LIST_DONE)
        return;

    int n = draw_frame(ov, &f, addr, bw, fmt, 0);
    if (n < 0) {
        g_draw_stats.skipped++;
        return;
    }
    if (need_ge_idle)
        g_draw_stats.repairs++;
    if (t == 0) {
        t = &tracked[*next_slot];
        *next_slot = (*next_slot + 1) % NT_TRACKED;
    }
    t->addr = (uint32_t)addr;
    t->x = f.x;
    t->y = f.y;
    t->opacity = f.opacity;
    read_probes(addr, bw, fmt, f.x, f.y, t->px);
}

/*
 * No início do vblank, desenha no buffer em tela. Até o próximo vblank,
 * confere a cada 1 ms se o jogo apagou o popup (jogos de buffer único, como
 * o Midnight Club, escrevem na tela depois do vblank) e redesenha assim que
 * o GE para.
 */
int nt_vblank_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    static nt_tracked_fb_t tracked[NT_TRACKED];
    int next_slot = 0;
    while (!g_stopping) {
        const nt_overlay_t *ov = g_ov;
        if (ov == 0 || !ov->active || g_draw_mode != NT_DRAW_VBLANK) {
            for (int i = 0; i < NT_TRACKED; i++)
                tracked[i].addr = 0;
            sceKernelDelayThread(10000);
            continue;
        }
        sceDisplayWaitVblankStart();
        unsigned vc = sceDisplayGetVcount();

        g_draw_busy = 1;
        if (!g_stopping)
            vblank_pass(tracked, &next_slot, 0);
        g_draw_busy = 0;

        while (!g_stopping && sceDisplayGetVcount() == vc) {
            sceKernelDelayThread(1000);
            g_draw_busy = 1;
            if (!g_stopping && sceDisplayGetVcount() == vc)
                vblank_pass(tracked, &next_slot, 1);
            g_draw_busy = 0;
        }
    }
    sceKernelExitDeleteThread(0);
    return 0;
}

/*
 * Jogo fechando: para de desenhar e espera a thread de vblank sair do
 * framebuffer antes de seguir com o encerramento (até 100 ms).
 */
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
    g_draw_stats.ge_wait_sum_us = 0;
    g_draw_stats.repairs = 0;
}
