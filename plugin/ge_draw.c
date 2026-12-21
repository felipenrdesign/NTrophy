/*
 * Desenho do popup pelo GE (D-024).
 *
 * Referências (pspsdk 9ca69fab, ARK-4 7c03c373, PPSSPP master de 21/12/2026):
 *  - sceGeListEnQueue(list, stall, cbid, PspGeListArgs *): pspsdk
 *    src/ge/pspge.h:177; PspGeListArgs e PspGeContext em pspge.h:23-60.
 *    sceGe_driver 0xAB49E76A (src/ge/sceGe_driver.S:42), remapeado no 6.60
 *    pelo ARK (core/systemctrl/src/nid_660_data.c:611).
 *  - sceGeListSync(qid, 1) para consultar sem esperar: pspge.h:229,
 *    sceGe_driver 0x03444EB4, remapeado (nid_660_data.c:615).
 *  - Contexto salvo no início e restaurado no fim da lista quando
 *    args->context é válido: PPSSPP GPU/GPUCommon.cpp:652-653, 1014, 1461-1462.
 *  - cbid -1 = sem callback: PPSSPP Core/HLE/sceGe.cpp:426-434 e
 *    GPU/GPUCommon.cpp ("dl.subIntrBase = std::max(subIntrBase, -1)").
 *  - Comandos do GE: pspsdk src/gu/guInternal.h:95-599. Codificações
 *    copiadas de src/gu/sceGuTexImage.c, sceGuTexMode.c, sceGuTexFunc.c,
 *    sceGuBlendFunc.c, sceGuScissor.c, sceGuPixelMask.c, sceGuDrawArray.c e
 *    sceGuFinishId.c.
 *  - Modo 2D (GU_TRANSFORM_2D): coordenadas de vértice são de tela, sem
 *    offset. PPSSPP GPU/Software/TransformUnit.cpp:826-831.
 *  - Desenho normal preserva o alfa/stencil do framebuffer: PPSSPP
 *    GPU/Software/DrawPixel.cpp:709 e 752. Por isso o canal de alfa não
 *    serve de marca, e a detecção de redesenho é por pixels de controle.
 *  - sceKernelDcacheWritebackRange: pspsdk src/user/psputils.h:73,
 *    UtilsForKernel 0x3EE30821 (src/kernel/UtilsForKernel.S:78)
 *  - sceGeSetCallback(PspGeCallbackData *): pspsdk src/ge/pspge.h:247,
 *    sceGe_driver 0xA4FC06A4 (src/ge/sceGe_driver.S:66), remapeado
 *    (nid_660_data.c:619). O plugin registra callbacks vazios para não
 *    depender de cbid -1 no hardware.
 *  - sceDisplayGetFrameBuf: ver hook.c.
 */
#include "ge_draw.h"

#include <pspkernel.h>
#include <pspge.h>
#include <psputils.h>
#include <pspdisplay.h>

nt_ge_stats_t g_ge_stats;
volatile int g_ge_step;
volatile int g_ge_result;
static int g_cbid = -1;

static void ge_cb_dummy(int id, void *arg)
{
    (void)id;
    (void)arg;
}

int nt_ge_init(void)
{
    PspGeCallbackData cb;
    cb.signal_func = ge_cb_dummy;
    cb.signal_arg = 0;
    cb.finish_func = ge_cb_dummy;
    cb.finish_arg = 0;
    g_cbid = sceGeSetCallback(&cb);
    return g_cbid;
}

/* Comandos (guInternal.h). */
enum {
    CMD_VADDR = 0x01, CMD_PRIM = 0x04, CMD_END = 0x0C, CMD_FINISH = 0x0F,
    CMD_BASE = 0x10, CMD_VTYPE = 0x12, CMD_REGION1 = 0x15, CMD_REGION2 = 0x16,
    CMD_LTE = 0x17, CMD_CLIPE = 0x1C, CMD_BCE = 0x1D, CMD_TME = 0x1E,
    CMD_FGE = 0x1F, CMD_DTE = 0x20, CMD_ABE = 0x21, CMD_ATE = 0x22,
    CMD_ZTE = 0x23, CMD_STE = 0x24, CMD_AAE = 0x25, CMD_CTE = 0x27,
    CMD_LOE = 0x28, CMD_SHADE = 0x50, CMD_FBP = 0x9C, CMD_FBW = 0x9D,
    CMD_TBP0 = 0xA0, CMD_TBW0 = 0xA8, CMD_TSIZE0 = 0xB8, CMD_TMAP = 0xC0,
    CMD_TMODE = 0xC2, CMD_TPSM = 0xC3, CMD_TFLT = 0xC6, CMD_TWRAP = 0xC7,
    CMD_TLEVEL = 0xC8, CMD_TFUNC = 0xC9, CMD_TFLUSH = 0xCB, CMD_PSM = 0xD2,
    CMD_CLEAR = 0xD3, CMD_SCISSOR1 = 0xD4, CMD_SCISSOR2 = 0xD5,
    CMD_BLEND = 0xDF, CMD_FIXA = 0xE0, CMD_FIXB = 0xE1, CMD_ZMSK = 0xE7,
    CMD_PMSKC = 0xE8, CMD_PMSKA = 0xE9
};

/* pspgu.h:37, 73, 81, 92, 114, 233, 241, 244, 255, 262. */
#define VT_TEXTURE_16BIT  (2 << 0)
#define VT_COLOR_8888     (7 << 2)
#define VT_VERTEX_16BIT   (2 << 7)
#define VT_TRANSFORM_2D   (1 << 23)
#define PRIM_SPRITES      6
#define BLEND_FIX         10
#define BLEND_ONE_MINUS_SRC_ALPHA 3

/* Textura: a imagem do popup (256 x 44) dentro de 256 x 64. */
#define TEX_W_LOG2 8
#define TEX_H_LOG2 6

typedef struct {
    uint16_t u, v;
    uint32_t color;
    int16_t x, y, z;
    uint16_t pad;
} ge_vertex_t;

static uint32_t g_list[64] __attribute__((aligned(64)));
static ge_vertex_t g_verts[2] __attribute__((aligned(64)));
static PspGeContext g_ctx __attribute__((aligned(64)));
static int g_qid = -1;

/* Pixels de controle: texto e ícone opacos e claros do popup atual. */
#define NT_GE_PROBES 16
static int g_probe_n;
static int16_t g_probe_x[NT_GE_PROBES], g_probe_y[NT_GE_PROBES];
static uint32_t g_probe_rgb[NT_GE_PROBES];   /* 0x00BBGGRR esperado com opacidade cheia */

/* Popup atual (start_us), para preparar a textura e os pixels de controle. */
static uint32_t g_popup_start;
static int g_popup_ready;

/* Último quadro desenhado. */
static int g_last_x = -10000, g_last_y = -10000;
static unsigned g_last_op;
static uint32_t g_last_fb;

static void writeback(const void *p, unsigned size)
{
    uint32_t a = (uint32_t)p & ~63u;
    uint32_t end = ((uint32_t)p + size + 63u) & ~63u;
    sceKernelDcacheWritebackRange((void *)a, end - a);
}

void nt_ge_new_popup(const nt_overlay_t *ov)
{
    /* A imagem acabou de ser composta pela CPU: o GE lê da RAM. */
    writeback(ov->image.px, NT_POPUP_BYTES);

    /* Um pixel opaco e claro por faixa de 16 colunas. */
    g_probe_n = 0;
    for (int band = 0; band < NT_GE_PROBES; band++) {
        int found = 0;
        for (int y = 2; y < NT_POPUP_H - 2 && !found; y++) {
            for (int x = band * 16; x < band * 16 + 16 && x < NT_POPUP_W; x++) {
                const uint8_t *p = ov->image.px + ((size_t)y * NT_POPUP_W + (size_t)x) * 4u;
                unsigned luma = (p[0] * 3u + p[1] * 6u + p[2]) / 10u;
                if (p[3] == 255 && luma >= 170) {
                    g_probe_x[g_probe_n] = (int16_t)x;
                    g_probe_y[g_probe_n] = (int16_t)y;
                    g_probe_rgb[g_probe_n] = p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
                    g_probe_n++;
                    found = 1;
                    break;
                }
            }
        }
    }
    g_ge_stats.probes = (uint32_t)g_probe_n;
    g_last_x = g_last_y = -10000;
    g_last_op = 0;
    g_last_fb = 0;
}

static int list_busy(void)
{
    if (g_qid < 0)
        return 0;
    int st = sceGeListSync(g_qid, 1);
    if (st == PSP_GE_LIST_QUEUED || st == PSP_GE_LIST_DRAWING_DONE || st == PSP_GE_LIST_STALL_REACHED)
        return 1;
    g_qid = -1;
    /* A lista do passo atual terminou sem travar. */
    if (g_ge_step == NT_GE_STEP_NOOP_SENT)
        g_ge_step = NT_GE_STEP_NOOP_DONE;
    else if (g_ge_step == NT_GE_STEP_DRAW_SENT)
        g_ge_step = NT_GE_STEP_DRAW_DONE;
    return 0;
}

static uint32_t g_noop[4] __attribute__((aligned(64)));

static int send_noop(void)
{
    if (list_busy())
        return 0;
    g_noop[0] = (0x0Fu << 24);   /* FINISH */
    g_noop[1] = (0x0Cu << 24);   /* END */
    sceKernelDcacheWritebackRange(g_noop, 64);
    PspGeListArgs args;
    args.size = sizeof args;
    args.context = &g_ctx;
    args.numStacks = 0;
    args.stacks = 0;
    int qid = sceGeListEnQueue(g_noop, 0, g_cbid, &args);
    g_ge_result = qid;
    if (qid < 0) {
        g_ge_step = NT_GE_STEP_FAILED;
        return qid;
    }
    g_qid = qid;
    g_ge_step = NT_GE_STEP_NOOP_SENT;
    return 0;
}

static unsigned absdiff(unsigned a, unsigned b) { return a > b ? a - b : b - a; }

/* Conta os pixels de controle que ainda mostram o popup (opacidade cheia). */
static int probes_intact(void *fb_uncached, int bw, int fmt, int x, int y)
{
    nt_canvas_t cv = { fb_uncached, NT_SCREEN_W, NT_SCREEN_H, bw, fmt };
    int intact = 0;
    for (int i = 0; i < g_probe_n; i++) {
        int px = x + g_probe_x[i], py = y + g_probe_y[i];
        if (px < 0 || py < 0 || px >= NT_SCREEN_W || py >= NT_SCREEN_H)
            continue;
        uint32_t c = nt_canvas_get(&cv, px, py), e = g_probe_rgb[i];
        if (absdiff(c & 0xFF, e & 0xFF) <= 10 && absdiff((c >> 8) & 0xFF, (e >> 8) & 0xFF) <= 10
            && absdiff((c >> 16) & 0xFF, (e >> 16) & 0xFF) <= 10)
            intact++;
    }
    return intact;
}

static inline uint32_t cmd(int c, uint32_t arg)
{
    return ((uint32_t)c << 24) | (arg & 0xFFFFFFu);
}

int nt_ge_try_draw(const nt_overlay_t *ov, const nt_overlay_frame_t *f)
{
    /*
     * Diagnóstico em passos (D-026). A thread principal grava cada passo no
     * log antes de liberar o seguinte; se travar, a última linha diz onde.
     *   1. lista vazia (só FINISH e END), com contexto e callback;
     *   2. lista com o desenho do popup.
     */
    if (g_cbid < 0)
        return 0;
    switch (g_ge_step) {
    case NT_GE_STEP_IDLE:
        g_ge_step = NT_GE_STEP_NOOP_ASK;
        return 0;
    case NT_GE_STEP_NOOP_GO:
        return send_noop();
    case NT_GE_STEP_DRAW_GO:
    case NT_GE_STEP_DRAW_DONE:
        break;
    default:
        list_busy();   /* atualiza o fim da lista do passo */
        return 0;
    }
    if (!g_popup_ready || ov->start_us != g_popup_start) {
        if (list_busy()) {   /* a lista anterior ainda lê a textura */
            g_ge_stats.busy++;
            return 0;
        }
        nt_ge_new_popup(ov);
        g_popup_start = ov->start_us;
        g_popup_ready = 1;
    }
    void *addr = 0;
    int bw = 0, fmt = 0;
    if (sceDisplayGetFrameBuf(&addr, &bw, &fmt, PSP_DISPLAY_SETBUF_IMMEDIATE) < 0 || addr == 0)
        return 0;
    uint32_t a = (uint32_t)addr & 0x1FFFFFFFu;
    if (a < 0x04000000u || a >= 0x04200000u || bw < NT_SCREEN_W || bw > 1024
        || fmt < NT_PF_565 || fmt > NT_PF_8888) {
        g_ge_stats.not_vram++;
        return 0;
    }
    if (list_busy()) {
        g_ge_stats.busy++;
        return 0;
    }

    /*
     * Com o popup parado e opaco, só desenha de novo se o jogo apagou quase
     * todos os pixels de controle; senão o popup ainda está lá e uma segunda
     * mistura escureceria o fundo. Na animação (posição ou opacidade mudando)
     * sempre desenha.
     */
    int same_frame = f->x == g_last_x && f->y == g_last_y && f->opacity == g_last_op && a == g_last_fb;
    if (same_frame && f->opacity == NT_OPACITY_MAX && g_probe_n > 0) {
        int intact = probes_intact((void *)(a | 0x40000000u), bw, fmt, f->x, f->y);
        if (intact * 8 > g_probe_n) {   /* mais de 1/8 ainda intacto: espera o jogo */
            g_ge_stats.unchanged++;
            return 0;
        }
    }

    /* Recorte à esquerda/topo: o GE recebe só coordenadas não negativas. */
    int x0 = f->x, y0 = f->y, u0 = 0, v0 = 0;
    if (x0 < 0) { u0 = -x0; x0 = 0; }
    if (y0 < 0) { v0 = -y0; y0 = 0; }
    int x1 = f->x + NT_POPUP_W, y1 = f->y + NT_POPUP_H;
    if (x1 > NT_SCREEN_W) x1 = NT_SCREEN_W;
    if (y1 > NT_SCREEN_H) y1 = NT_SCREEN_H;
    if (x0 >= x1 || y0 >= y1)
        return 0;
    int u1 = u0 + (x1 - x0), v1 = v0 + (y1 - y0);

    unsigned op8 = f->opacity >= NT_OPACITY_MAX ? 255u : (f->opacity * 255u) >> 8;
    uint32_t color = op8 | (op8 << 8) | (op8 << 16) | (op8 << 24);
    g_verts[0] = (ge_vertex_t){ (uint16_t)u0, (uint16_t)v0, color, (int16_t)x0, (int16_t)y0, 0, 0 };
    g_verts[1] = (ge_vertex_t){ (uint16_t)u1, (uint16_t)v1, color, (int16_t)x1, (int16_t)y1, 0, 0 };

    const uint32_t tex = (uint32_t)ov->image.px;
    const uint32_t vtx = (uint32_t)g_verts;
    const uint32_t end_xy = ((uint32_t)(NT_SCREEN_H - 1) << 10) | (NT_SCREEN_W - 1);
    int n = 0;
    uint32_t *l = g_list;
    l[n++] = cmd(CMD_FBP, a & 0x1FFFFFu);           /* deslocamento na VRAM */
    l[n++] = cmd(CMD_FBW, (uint32_t)bw);
    l[n++] = cmd(CMD_PSM, (uint32_t)fmt);
    l[n++] = cmd(CMD_CLEAR, 0);
    l[n++] = cmd(CMD_REGION1, 0);
    l[n++] = cmd(CMD_REGION2, end_xy);
    l[n++] = cmd(CMD_SCISSOR1, 0);
    l[n++] = cmd(CMD_SCISSOR2, end_xy);
    l[n++] = cmd(CMD_LTE, 0);
    l[n++] = cmd(CMD_CLIPE, 0);
    l[n++] = cmd(CMD_BCE, 0);
    l[n++] = cmd(CMD_FGE, 0);
    l[n++] = cmd(CMD_DTE, 0);
    l[n++] = cmd(CMD_ATE, 0);
    l[n++] = cmd(CMD_ZTE, 0);
    l[n++] = cmd(CMD_STE, 0);
    l[n++] = cmd(CMD_AAE, 0);
    l[n++] = cmd(CMD_CTE, 0);
    l[n++] = cmd(CMD_LOE, 0);
    l[n++] = cmd(CMD_ZMSK, 1);                      /* não escreve profundidade */
    l[n++] = cmd(CMD_PMSKC, 0);
    l[n++] = cmd(CMD_PMSKA, 0xFF);                  /* preserva alfa/stencil do jogo */
    l[n++] = cmd(CMD_SHADE, 0);
    l[n++] = cmd(CMD_TME, 1);
    l[n++] = cmd(CMD_TMAP, 0);
    l[n++] = cmd(CMD_TLEVEL, 0);
    l[n++] = cmd(CMD_TMODE, 0);                     /* sem mipmap, sem swizzle */
    l[n++] = cmd(CMD_TPSM, NT_PF_8888);
    l[n++] = cmd(CMD_TBP0, tex);
    l[n++] = cmd(CMD_TBW0, ((tex >> 8) & 0x0F0000u) | NT_POPUP_W);
    l[n++] = cmd(CMD_TSIZE0, (TEX_H_LOG2 << 8) | TEX_W_LOG2);
    l[n++] = cmd(CMD_TFLUSH, 0);
    l[n++] = cmd(CMD_TFUNC, 0 | (1 << 8));         /* modulate, RGBA */
    l[n++] = cmd(CMD_TFLT, 0);                      /* nearest */
    l[n++] = cmd(CMD_TWRAP, 1 | (1 << 8));          /* clamp */
    l[n++] = cmd(CMD_ABE, 1);
    l[n++] = cmd(CMD_BLEND, BLEND_FIX | (BLEND_ONE_MINUS_SRC_ALPHA << 4));
    l[n++] = cmd(CMD_FIXA, 0xFFFFFF);               /* fonte x 1: imagem pré-multiplicada */
    l[n++] = cmd(CMD_FIXB, 0);
    l[n++] = cmd(CMD_VTYPE, VT_TEXTURE_16BIT | VT_COLOR_8888 | VT_VERTEX_16BIT | VT_TRANSFORM_2D);
    l[n++] = cmd(CMD_BASE, (vtx >> 8) & 0xF0000u);
    l[n++] = cmd(CMD_VADDR, vtx);
    l[n++] = cmd(CMD_PRIM, (PRIM_SPRITES << 16) | 2);
    l[n++] = cmd(CMD_FINISH, 0);
    l[n++] = cmd(CMD_END, 0);

    writeback(g_verts, sizeof g_verts);
    writeback(g_list, (unsigned)n * 4u);

    PspGeListArgs args;
    args.size = sizeof args;
    args.context = &g_ctx;
    args.numStacks = 0;
    args.stacks = 0;
    int qid = sceGeListEnQueue(g_list, 0, g_cbid, &args);
    if (g_ge_step == NT_GE_STEP_DRAW_GO) {
        g_ge_result = qid;
        g_ge_step = (qid < 0) ? NT_GE_STEP_FAILED : NT_GE_STEP_DRAW_SENT;
    }
    if (qid < 0) {
        g_ge_stats.errors++;
        g_ge_stats.last_error = (uint32_t)qid;
        return qid;
    }
    g_qid = qid;
    g_ge_stats.enqueued++;
    g_last_x = f->x;
    g_last_y = f->y;
    g_last_op = f->opacity;
    g_last_fb = a;
    return 1;
}

void nt_ge_reset_stats(void)
{
    g_ge_stats.enqueued = 0;
    g_ge_stats.busy = 0;
    g_ge_stats.unchanged = 0;
    g_ge_stats.errors = 0;
    g_ge_stats.not_vram = 0;
}
