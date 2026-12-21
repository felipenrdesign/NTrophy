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
 *
 * Regras do hook: sem I/O, sem alocação, sem bloqueio, sempre chama a original.
 */
#include "hook.h"

#include <pspkernel.h>
#include <pspthreadman.h>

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

/*
 * Aceita só framebuffers na VRAM (0x04000000, 2 MB) ou na RAM principal
 * (0x08000000, até 64 MB), e devolve o endereço no espelho sem cache
 * (bit 0x40000000), para que o display veja a escrita sem writeback.
 */
static void *uncached_fb(void *topaddr, int stride)
{
    uint32_t a = (uint32_t)topaddr & 0x1FFFFFFFu;
    uint32_t bytes = (uint32_t)stride * NT_SCREEN_H * 4u;
    int in_vram = a >= 0x04000000u && a + bytes <= 0x04200000u;
    int in_ram  = a >= 0x08000000u && a + bytes <= 0x0C000000u;
    if (!in_vram && !in_ram)
        return 0;
    return (void *)(a | 0x40000000u);
}

static int hook_SetFrameBuf(void *topaddr, int bufferwidth, int pixelformat, int sync)
{
    const nt_overlay_t *ov = g_ov;
    g_draw_stats.calls++;
    g_draw_stats.last_addr = (uint32_t)topaddr;
    g_draw_stats.last_stride = (uint32_t)bufferwidth;
    g_draw_stats.last_fmt = (uint32_t)pixelformat;
    g_draw_stats.last_sync = (uint32_t)sync;
    if (ov != 0 && ov->active && topaddr != 0) {
        void *fb = (bufferwidth >= NT_SCREEN_W && bufferwidth <= 1024)
                       ? uncached_fb(topaddr, bufferwidth) : 0;
        if (fb != 0 && pixelformat >= NT_PF_565 && pixelformat <= NT_PF_8888) {
            nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, bufferwidth, pixelformat };
            uint32_t t0 = sceKernelGetSystemTimeLow();
            int n = nt_overlay_draw(ov, &cv, t0);
            if (n > 0) {
                uint32_t dt = sceKernelGetSystemTimeLow() - t0;
                g_draw_stats.frames++;
                g_draw_stats.sum_us += dt;
                if (dt > g_draw_stats.max_us)
                    g_draw_stats.max_us = dt;
            }
        } else {
            g_draw_stats.skipped++;
        }
    }
    return g_orig(topaddr, bufferwidth, pixelformat, sync);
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
}
