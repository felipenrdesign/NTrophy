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
 *  - sceDisplayGetCurrentHcount: pspsdk src/display/pspdisplay.h:148,
 *    sceDisplay_driver 0x773DD3A3 (sceDisplay_driver.S:81), remapeado
 *    (nid_660_data.c:481). Linha de varredura atual, usada como diagnóstico.
 *  - sceDisplayGetVcount: pspsdk src/display/pspdisplay.h:118, sceDisplay_driver
 *    0x9C6EAAD7, remapeado (nid_660_data.c:474)
 *  - sceGeDrawSync / sceGeListSync (usuário): biblioteca "sceGe_user" do
 *    módulo "sceGE_Manager", NIDs 0xB287BD61 e 0x03444EB4 (ARK-4
 *    contrib/psplibdoc_660.xml:4255,4404,4448; pspsdk src/ge/sceGe_user.S:45,48)
 *  - sceGeGetCmd: pspsdk src/ge/pspge.h:99, sceGe_driver 0xDC93CFEF
 *    (src/ge/sceGe_driver.S:30), remapeado (nid_660_data.c:607). Comandos
 *    0x9C (FRAME_BUF_PTR), 0x9D (FRAME_BUF_WIDTH) e 0xD2 (FRAMEBUF_PIX_FORMAT):
 *    pspsdk src/gu/guInternal.h:396,398,505; codificação do endereço em
 *    src/gu/sceGuDrawBuffer.c:33-34.
 *  - pspSdkSetK1: pspsdk src/sdk/pspsdk.h:276. Zerar o k1 dentro de um hook
 *    chamado pelo jogo, para funções de driver aceitarem ponteiros do kernel
 *    (mesmo padrão do ARK-4 em core/compat/pentazemin/io_patch.c:238).
 *  - Técnica do modo de buffer único (desenhar no vblank e de novo perto do
 *    fim do quadro) vem do PSP-HUD, hud/main.c:1140-1180
 *    (https://github.com/ErikPshat/PSP-HUD, commit 0f1396e). Código próprio.
 *  - sceKernelExitGame: LoadExecForUser 0x05572A5F (pspsdk
 *    src/user/LoadExecForUser.S:15), no módulo "sceLoadExec". Mesma busca no
 *    ARK-4: core/compat/vita/syspatch.c:183.
 *
 * Regras do hook: sem I/O, sem alocação, sempre chama a original. A única
 * espera é sceGeDrawSync, e só enquanto um popup está na tela (D-016).
 */
#include "hook.h"
#include "ge_draw.h"

#include <pspkernel.h>
#include <pspthreadman.h>
#include <pspge.h>
#include <psputils.h>
#include <pspdisplay.h>
#include <pspsdk.h>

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
#define NT_GE_DRAWSYNC_NID 0xB287BD61
#define NT_GE_LISTSYNC_NID 0x03444EB4
#define GE_CMD_FBP         0x9C
#define GE_CMD_FBW         0x9D
#define GE_CMD_PSM         0xD2

typedef int (*set_frame_buf_t)(void *topaddr, int bufferwidth, int pixelformat, int sync);
typedef void (*exit_game_t)(void);

/* 1 quando o jogo está fechando: nenhum desenho a partir daí (D-019). */
volatile int g_stopping;
int g_exit_hook_ok;
/* 1 enquanto a thread de vblank está mexendo no framebuffer. */
static volatile int g_draw_busy;
static exit_game_t g_orig_exit;

typedef int (*ge_draw_sync_t)(int sync_type);
typedef int (*ge_list_sync_t)(int qid, int sync_type);
static ge_draw_sync_t g_orig_drawsync;
static ge_list_sync_t g_orig_listsync;
int g_ge_hook_ok;

/* Buffers que o jogo já mandou para a tela (endereços sem os bits de cache). */
#define NT_KNOWN_FB 4
static volatile uint32_t g_known_fb[NT_KNOWN_FB];
static int g_known_next;

static void remember_fb(void *topaddr)
{
    uint32_t a = (uint32_t)topaddr & 0x1FFFFFFFu;
    if (a == 0)
        return;
    for (int i = 0; i < NT_KNOWN_FB; i++)
        if (g_known_fb[i] == a)
            return;
    g_known_fb[g_known_next] = a;
    g_known_next = (g_known_next + 1) % NT_KNOWN_FB;
}

static int is_known_fb(uint32_t a)
{
    for (int i = 0; i < NT_KNOWN_FB; i++)
        if (g_known_fb[i] == a)
            return 1;
    return 0;
}

nt_draw_stats_t g_draw_stats;

static set_frame_buf_t g_orig;
static const nt_overlay_t *g_ov;
volatile int g_draw_mode = NT_DRAW_AUTO;

/*
 * Modo automático: 1 se o jogo troca de buffer com frequência (como o GTA
 * VCS), e aí vale o desenho no vblank; 0 em jogos de buffer único (como o
 * Midnight Club), e aí vale o desenho no fim do GE. Medido pela thread de
 * vblank a cada 500 ms.
 */
volatile int g_auto_swap;
/* Modo automático: 1 se o jogo espera o GE com frequência (hook de sync ativo). */
volatile int g_auto_sync;
static volatile uint32_t g_sync_calls;

static int vblank_active(void)
{
    int m = g_draw_mode;
    return m == NT_DRAW_VBLANK || (m == NT_DRAW_AUTO && g_auto_swap);
}

static int ge_end_active(void)
{
    return g_draw_mode == NT_DRAW_GE_END;
}

static int gpu_active(void)
{
    int m = g_draw_mode;
    /* Só no modo 7 até o desenho pelo GE ser validado no hardware (D-025). */
    return g_ge_hook_ok && m == NT_DRAW_GPU;
}

static int hud_active(void)
{
    int m = g_draw_mode;
    return m == NT_DRAW_HUD || (m == NT_DRAW_AUTO && !g_auto_swap && !gpu_active());
}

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
    remember_fb(topaddr);
    int mode = g_draw_mode;
    if (!g_stopping && ov != 0 && ov->active && topaddr != 0
        && (mode == NT_DRAW_FRAME || mode == NT_DRAW_FRAME_GE)) {
        unsigned int k1 = pspSdkSetK1(0);
        draw_overlay(ov, topaddr, bufferwidth, pixelformat, mode == NT_DRAW_FRAME_GE);
        pspSdkSetK1(k1);
    }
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

static nt_tracked_fb_t g_tracked[NT_TRACKED];
static int g_tracked_next;

/*
 * Desenha (ou redesenha) o popup no buffer addr, se ele ainda não tem o
 * popup deste instante. need_ge_idle: só desenha com o GE parado.
 */
static void draw_if_needed(void *addr, int bw, int fmt, int need_ge_idle, int is_repair)
{
    nt_tracked_fb_t *tracked = g_tracked;
    int *next_slot = &g_tracked_next;
    const nt_overlay_t *ov = g_ov;
    if (ov == 0 || !ov->active || addr == 0)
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
    if (is_repair)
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
static void draw_on_screen_buffer(int need_ge_idle, int is_repair)
{
    void *addr = 0;
    int bw = 0, fmt = 0;
    if (sceDisplayGetFrameBuf(&addr, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || addr == 0)
        return;
    draw_if_needed(addr, bw, fmt, need_ge_idle, is_repair);
}

/* ---------------------------------------------- modo de buffer único (HUD) */

/* Área de marcas: o popup em repouso mais o deslize vertical das posições centrais. */
#define NT_MARK_W  NT_POPUP_W
#define NT_MARK_H  (NT_POPUP_H + 2 * 12)
static uint16_t g_mark_buf[NT_MARK_W * NT_MARK_H];
static nt_marks_t g_marks = { g_mark_buf, 0, 0, NT_MARK_W, NT_MARK_H };

static void marks_reset(const nt_overlay_t *ov)
{
    int x, y;
    nt_overlay_rest_pos(ov->position, &x, &y);
    g_marks.box_x = x;
    g_marks.box_y = y - 12;
    for (int i = 0; i < NT_MARK_W * NT_MARK_H; i++)
        g_mark_buf[i] = 0;
}

/* Desenha f no buffer em tela, só onde o jogo apagou o popup. Retorna o tempo gasto. */
static uint32_t hud_draw(const nt_overlay_t *ov, const nt_overlay_frame_t *f)
{
    void *addr = 0;
    int bw = 0, fmt = 0;
    if (sceDisplayGetFrameBuf(&addr, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || addr == 0)
        return 0;
    int bpp = nt_pixfmt_bpp(fmt);
    void *fb = (bpp != 0 && bw >= NT_SCREEN_W && bw <= 1024) ? cached_fb(addr, bw, bpp) : 0;
    if (fb == 0) {
        g_draw_stats.skipped++;
        return 0;
    }
    uint32_t t0 = sceKernelGetSystemTimeLow();
    sceKernelDcacheWritebackInvalidateAll();
    nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, bw, fmt };
    int n = nt_canvas_blend_marked(&cv, f->x, f->y, &ov->image, f->opacity, &g_marks);
    sceKernelDcacheWritebackInvalidateAll();
    uint32_t dt = sceKernelGetSystemTimeLow() - t0;
    if (n > 0) {
        g_draw_stats.frames++;
        g_draw_stats.sum_us += dt;
        if (dt > g_draw_stats.max_us)
            g_draw_stats.max_us = dt;
        g_draw_stats.hud_pixels += (uint32_t)n;
    }
    g_draw_stats.hud_passes++;
    return dt;
}

/*
 * Um quadro no modo HUD: desenha no início do vblank e de novo perto do fim
 * do quadro, como o PSP-HUD. O mesmo instante da animação vale para as duas
 * passadas, para as marcas continuarem válidas dentro do quadro.
 */
static void hud_frame(void)
{
    static int last_x = -10000, last_y = -10000;
    static unsigned last_op = 0;
    const nt_overlay_t *ov = g_ov;

    sceDisplayWaitVblankStart();
    if (g_stopping || ov == 0 || !ov->active)
        return;
    nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
    if (!f.visible)
        return;
    if (f.x != last_x || f.y != last_y || f.opacity != last_op) {
        /* Posição ou opacidade nova: as marcas do quadro anterior não valem. */
        for (int i = 0; i < NT_MARK_W * NT_MARK_H; i++)
            g_mark_buf[i] = 0;
        last_x = f.x;
        last_y = f.y;
        last_op = f.opacity;
    }

    g_draw_busy = 1;
    uint32_t h0 = (uint32_t)sceDisplayGetCurrentHcount();
    uint32_t dt = g_stopping ? 0 : hud_draw(ov, &f);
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
        hud_draw(ov, &f);
    g_draw_busy = 0;
}

/*
 * Modo 7 (GPU), na thread do plugin: depois do vblank, a cada 1 ms, se o
 * GE está parado, tenta enviar a lista (que só sai se o jogo apagou o popup
 * ou se a animação mudou).
 */
static void gpu_frame(void)
{
    const nt_overlay_t *ov = g_ov;
    sceDisplayWaitVblankStart();
    unsigned vc = sceDisplayGetVcount();
    do {
        if (g_stopping || ov == 0 || !ov->active)
            return;
        g_draw_busy = 1;
        if (!g_stopping && sceGeDrawSync(1) == PSP_GE_LIST_DONE) {
            nt_overlay_frame_t f = nt_overlay_frame(ov, sceKernelGetSystemTimeLow());
            if (f.visible)
                nt_ge_try_draw(ov, &f);
        }
        g_draw_busy = 0;
        sceKernelDelayThread(1000);
    } while (sceDisplayGetVcount() == vc);
}

static void update_auto_swap(void)
{
    static uint32_t last_t, last_calls;
    uint32_t now = sceKernelGetSystemTimeLow();
    if (now - last_t < 500000u)
        return;
    static uint32_t last_syncs;
    uint32_t calls = g_draw_stats.calls;
    uint32_t syncs = g_sync_calls;
    /* 5 ou mais trocas em 500 ms: o jogo troca de buffer a cada quadro. */
    g_auto_swap = (calls - last_calls) >= 5u;
    /* 10 ou mais esperas pelo GE em 500 ms: dá para desenhar pelo GE nelas. */
    g_auto_sync = (syncs - last_syncs) >= 10u;
    last_t = now;
    last_calls = calls;
    last_syncs = syncs;
}

int nt_vblank_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int was_active = 0;
    while (!g_stopping) {
        update_auto_swap();
        const nt_overlay_t *ov = g_ov;
        if (ov != 0 && ov->active && !was_active)
            marks_reset(ov);
        was_active = (ov != 0 && ov->active);
        if (ov != 0 && ov->active && hud_active()) {
            hud_frame();
            continue;
        }
        if (ov != 0 && ov->active && gpu_active()) {
            gpu_frame();
            continue;
        }
        if (ov == 0 || !ov->active || !vblank_active()) {
            if (ov == 0 || !ov->active)
                for (int i = 0; i < NT_TRACKED; i++)
                    g_tracked[i].addr = 0;
            sceKernelDelayThread(10000);
            continue;
        }
        sceDisplayWaitVblankStart();
        unsigned vc = sceDisplayGetVcount();

        g_draw_busy = 1;
        if (!g_stopping)
            draw_on_screen_buffer(0, 0);
        g_draw_busy = 0;

        while (!g_stopping && sceDisplayGetVcount() == vc) {
            sceKernelDelayThread(1000);
            g_draw_busy = 1;
            if (!g_stopping && sceDisplayGetVcount() == vc)
                draw_on_screen_buffer(1, 1);
            g_draw_busy = 0;
        }
    }
    sceKernelExitDeleteThread(0);
    return 0;
}

/*
 * Modo 4 (fim do GE): o jogo esperou o GE terminar. Se o GE está parado, o
 * quadro que ele desenhou está completo e ainda não foi mostrado (ou, em
 * jogos de buffer único, acabou de ser copiado para a tela). Desenha ali:
 *  - no buffer de desenho do GE, se for um dos buffers que o jogo já mandou
 *    para a tela (troca de buffer, como no GTA VCS);
 *  - senão, no buffer em tela (buffer único, como no Midnight Club).
 * Roda na thread do jogo, que espera os cerca de 1,5 ms do desenho.
 */
static volatile int g_ge_end_busy;

static void after_ge_sync(void)
{
    const nt_overlay_t *ov = g_ov;
    g_sync_calls++;
    if (g_stopping || ov == 0 || !ov->active || g_ge_end_busy)
        return;
    if (!ge_end_active())
        return;
    g_ge_end_busy = 1;
    g_draw_busy = 1;
    /* Chamado pelo jogo: k1 de usuário faria o driver recusar ponteiros do kernel. */
    unsigned int k1 = pspSdkSetK1(0);
    if (!g_stopping && sceGeDrawSync(1) == PSP_GE_LIST_DONE) {
        uint32_t fbp = sceGeGetCmd(GE_CMD_FBP) & 0xFFFFFFu;
        uint32_t fbw = sceGeGetCmd(GE_CMD_FBW) & 0xFFFFFFu;
        uint32_t psm = sceGeGetCmd(GE_CMD_PSM) & 0x3u;
        uint32_t addr = fbp | ((fbw & 0xFF0000u) << 8);
        if (addr < 0x00200000u)
            addr += 0x04000000u;   /* o GU usa endereços relativos à VRAM */
        addr &= 0x1FFFFFFFu;
        if (is_known_fb(addr)) {
            g_draw_stats.ge_end_back++;
            draw_if_needed((void *)addr, (int)(fbw & 0x7FFu), (int)psm, 0, 0);
        } else {
            g_draw_stats.ge_end_screen++;
            draw_on_screen_buffer(0, 0);
        }
    }
    pspSdkSetK1(k1);
    g_draw_busy = 0;
    g_ge_end_busy = 0;
}

static int hook_GeDrawSync(int sync_type)
{
    int r = g_orig_drawsync(sync_type);
    if (sync_type == 0)
        after_ge_sync();
    return r;
}

static int hook_GeListSync(int qid, int sync_type)
{
    int r = g_orig_listsync(qid, sync_type);
    if (sync_type == 0)
        after_ge_sync();
    return r;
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

    unsigned int ds = sctrlHENFindFunction("sceGE_Manager", "sceGe_user", NT_GE_DRAWSYNC_NID);
    unsigned int ls = sctrlHENFindFunction("sceGE_Manager", "sceGe_user", NT_GE_LISTSYNC_NID);
    if (ds != 0 && ls != 0) {
        g_orig_drawsync = (ge_draw_sync_t)ds;
        g_orig_listsync = (ge_list_sync_t)ls;
        sctrlHENPatchSyscall((void *)ds, (void *)hook_GeDrawSync);
        sctrlHENPatchSyscall((void *)ls, (void *)hook_GeListSync);
        g_ge_hook_ok = 1;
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
    g_draw_stats.ge_end_back = 0;
    g_draw_stats.ge_end_screen = 0;
    g_draw_stats.hud_passes = 0;
    g_draw_stats.hud_pixels = 0;
    g_draw_stats.hc_start_sum = 0;
    g_draw_stats.hc_end_sum = 0;
    g_draw_stats.hc_end_max = 0;
    g_draw_stats.hc_samples = 0;
    nt_ge_reset_stats();
}
