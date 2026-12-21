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
 *  - sceKernelDcacheInvalidateRange / sceKernelDcacheWritebackInvalidateRange:
 *    pspsdk src/user/psputils.h:83,78, UtilsForKernel 0xBFA98062 e 0x34B9FA9E
 *    (src/kernel/UtilsForKernel.S:84,81). O ARK usa a segunda em
 *    core/systemctrl/src/hooknids.c:155.
 *  - sceDisplayWaitVblankStart: pspsdk src/display/pspdisplay.h:123,
 *    sceDisplay_driver 0x984C27E7 (src/display/sceDisplay_driver.S:75),
 *    remapeado no 6.60 pelo ARK (core/systemctrl/src/nid_660_data.c:479)
 *  - sceDisplayGetFrameBuf: pspsdk src/display/pspdisplay.h:113,
 *    sceDisplay_driver 0xEEDA2E54 (sceDisplay_driver.S:45), remapeado
 *    (nid_660_data.c:470). sync 0 (PSP_DISPLAY_SETBUF_IMMEDIATE) = buffer na tela.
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

typedef int (*set_frame_buf_t)(void *topaddr, int bufferwidth, int pixelformat, int sync);

nt_draw_stats_t g_draw_stats;

static set_frame_buf_t g_orig;
static const nt_overlay_t *g_ov;
volatile int g_draw_mode = NT_DRAW_VBLANK;

/*
 * Aceita só framebuffers na VRAM (0x04000000, 2 MB) ou na RAM principal
 * (0x08000000, até 64 MB) e devolve o endereço com cache. O desenho lê e
 * escreve pelo cache, porque ler a VRAM sem cache pixel a pixel custava
 * mais de 4 ms por quadro no PSP-3000.
 */
static void *cached_fb(void *topaddr, int stride, int bpp)
{
    uint32_t a = (uint32_t)topaddr & 0x1FFFFFFFu;
    uint32_t bytes = (uint32_t)stride * NT_SCREEN_H * (uint32_t)bpp;
    int in_vram = a >= 0x04000000u && a + bytes <= 0x04200000u;
    int in_ram  = a >= 0x08000000u && a + bytes <= 0x0C000000u;
    if (!in_vram && !in_ram)
        return 0;
    return (void *)a;
}

/* Linhas [y0, y1) e colunas [x0, x1) do framebuffer, alinhadas à linha de cache de 64 bytes. */
static void cache_rows(uint8_t *base, int stride_bytes, int bpp, int x0, int x1, int y0, int y1,
                       int writeback)
{
    for (int y = y0; y < y1; y++) {
        uint32_t start = (uint32_t)(base + (size_t)y * (size_t)stride_bytes + (size_t)x0 * (size_t)bpp);
        uint32_t end = (uint32_t)(base + (size_t)y * (size_t)stride_bytes + (size_t)x1 * (size_t)bpp);
        start &= ~63u;
        end = (end + 63u) & ~63u;
        if (writeback)
            sceKernelDcacheWritebackInvalidateRange((void *)start, end - start);
        else
            sceKernelDcacheInvalidateRange((void *)start, end - start);
    }
}

static void draw_overlay(const nt_overlay_t *ov, void *topaddr, int bufferwidth, int pixelformat,
                         int wait_ge)
{
    int bpp = nt_pixfmt_bpp(pixelformat);
    void *fb = (bpp != 0 && bufferwidth >= NT_SCREEN_W && bufferwidth <= 1024)
                   ? cached_fb(topaddr, bufferwidth, bpp) : 0;
    if (fb == 0) {
        g_draw_stats.skipped++;
        return;
    }

    uint32_t t0 = sceKernelGetSystemTimeLow();
    nt_overlay_frame_t f = nt_overlay_frame(ov, t0);
    if (!f.visible)
        return;

    /*
     * Espera o GE terminar: o jogo pode entregar o buffer antes de o GE
     * acabar de desenhar nele, e o GE apagaria o popup (GTA VCS, D-016).
     * Fora de contexto de thread a chamada falha e o quadro é pulado.
     */
    if (wait_ge && sceGeDrawSync(PSP_GE_LIST_DONE) < 0) {
        g_draw_stats.skipped++;
        return;
    }
    uint32_t t1 = sceKernelGetSystemTimeLow();

    int x0 = f.x < 0 ? 0 : f.x;
    int x1 = f.x + NT_POPUP_W > NT_SCREEN_W ? NT_SCREEN_W : f.x + NT_POPUP_W;
    int y0 = f.y < 0 ? 0 : f.y;
    int y1 = f.y + NT_POPUP_H > NT_SCREEN_H ? NT_SCREEN_H : f.y + NT_POPUP_H;
    if (x0 >= x1 || y0 >= y1)
        return;

    const int stride_bytes = bufferwidth * bpp;
    cache_rows((uint8_t *)fb, stride_bytes, bpp, x0, x1, y0, y1, 0);
    nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, bufferwidth, pixelformat };
    int n = nt_canvas_blend(&cv, f.x, f.y, &ov->image, f.opacity);
    cache_rows((uint8_t *)fb, stride_bytes, bpp, x0, x1, y0, y1, 1);

    if (n > 0) {
        uint32_t t2 = sceKernelGetSystemTimeLow();
        uint32_t dt = t2 - t1;
        g_draw_stats.frames++;
        g_draw_stats.sum_us += dt;
        if (dt > g_draw_stats.max_us)
            g_draw_stats.max_us = dt;
        g_draw_stats.ge_wait_sum_us += t1 - t0;
    }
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
    if (ov != 0 && ov->active && topaddr != 0 && mode != NT_DRAW_VBLANK)
        draw_overlay(ov, topaddr, bufferwidth, pixelformat, mode == NT_DRAW_FRAME_GE);
    return g_orig(topaddr, bufferwidth, pixelformat, sync);
}

/*
 * Modo vblank: logo no início do retraço vertical, desenha no buffer que
 * acabou de entrar na tela. O GE já terminou esse buffer (o jogo só troca
 * para um buffer pronto) e ainda não voltou a desenhar nele. Cada buffer
 * recebe o popup uma vez: se o jogo não trocou de buffer, não redesenha,
 * para não somar a translucidez duas vezes.
 */
int nt_vblank_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    void *last_addr = 0;
    uint32_t last_calls = 0;
    for (;;) {
        const nt_overlay_t *ov = g_ov;
        if (ov == 0 || !ov->active || g_draw_mode != NT_DRAW_VBLANK) {
            last_addr = 0;
            sceKernelDelayThread(10000);
            continue;
        }
        sceDisplayWaitVblankStart();
        void *addr = 0;
        int bw = 0, fmt = 0;
        if (sceDisplayGetFrameBuf(&addr, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || addr == 0)
            continue;
        uint32_t calls = g_draw_stats.calls;
        if (addr == last_addr && calls == last_calls)
            continue;
        last_addr = addr;
        last_calls = calls;
        draw_overlay(ov, addr, bw, fmt, 0);
    }
    return 0;
}

int nt_hook_install(const nt_overlay_t *ov)
{
    unsigned int addr = sctrlHENFindFunction("sceDisplay_Service", "sceDisplay", NT_SETFRAMEBUF_NID);
    if (addr == 0)
        return -1;
    g_orig = (set_frame_buf_t)addr;
    g_ov = ov;
    sctrlHENPatchSyscall((void *)addr, (void *)hook_SetFrameBuf);
    return 0;
}

void nt_hook_reset_stats(void)
{
    g_draw_stats.frames = 0;
    g_draw_stats.sum_us = 0;
    g_draw_stats.max_us = 0;
    g_draw_stats.skipped = 0;
    g_draw_stats.ge_wait_sum_us = 0;
}
