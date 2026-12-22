#include "nt/nt_draw.h"

/*
 * Mistura num pixel 8888 (0xAABBGGRR) a cor rgb (0xRRGGBB) com alfa a.
 * Mesmo arredondamento de nt_mul255, dois canais por multiplicação.
 */
static inline uint32_t mix8888(uint32_t d, uint32_t rgb, uint32_t a)
{
    uint32_t src_rb = ((rgb >> 16) & 0xFFu) | ((rgb & 0xFFu) << 16);   /* R baixo, B alto */
    uint32_t src_g = (rgb >> 8) & 0xFFu;
    if (a >= 255)
        return src_rb | (src_g << 8) | (d & 0xFF000000u);
    uint32_t inv = 255u - a;
    uint32_t rb = (d & 0x00FF00FFu) * inv + src_rb * a + 0x00800080u;
    rb = ((rb + ((rb >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
    uint32_t g = ((d >> 8) & 0xFFu) * inv + src_g * a + 0x80u;
    g = ((g + (g >> 8)) >> 8) & 0xFFu;
    return rb | (g << 8) | (d & 0xFF000000u);
}

/* Mistura a cor (não pré-multiplicada) com alfa a sobre o pixel. */
static void blend_px(const nt_canvas_t *cv, int x, int y, uint32_t rgb, uint32_t a)
{
    if (a == 0 || x < 0 || y < 0 || x >= cv->width || y >= cv->height)
        return;
    if (cv->fmt == NT_PF_8888) {
        uint32_t *d = (uint32_t *)cv->base + (size_t)y * (size_t)cv->stride + (size_t)x;
        *d = mix8888(*d, rgb, a);
        return;
    }
    uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    if (a >= 255) {
        nt_canvas_put(cv, x, y, r | (g << 8) | (b << 16) | (nt_canvas_get(cv, x, y) & 0xFF000000u));
        return;
    }
    uint32_t d = nt_canvas_get(cv, x, y), inv = 255u - a;
    uint32_t dr = d & 0xFF, dg = (d >> 8) & 0xFF, db = (d >> 16) & 0xFF;
    r = nt_mul255(r, a) + nt_mul255(dr, inv);
    g = nt_mul255(g, a) + nt_mul255(dg, inv);
    b = nt_mul255(b, a) + nt_mul255(db, inv);
    nt_canvas_put(cv, x, y, r | (g << 8) | (b << 16) | (d & 0xFF000000u));
}

static void clip(const nt_canvas_t *cv, int *x0, int *y0, int *x1, int *y1)
{
    if (*x0 < 0) *x0 = 0;
    if (*y0 < 0) *y0 = 0;
    if (*x1 > cv->width) *x1 = cv->width;
    if (*y1 > cv->height) *y1 = cv->height;
}

void nt_draw_rect(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t argb)
{
    int x0 = x, y0 = y, x1 = x + w, y1 = y + h;
    clip(cv, &x0, &y0, &x1, &y1);
    uint32_t a = argb >> 24;
    if (a == 0 || x0 >= x1 || y0 >= y1)
        return;
    if (cv->fmt == NT_PF_8888) {
        /* Cor e alfa constantes: a parte da fonte é calculada uma vez. */
        uint32_t rgb = argb & 0xFFFFFFu;
        uint32_t src_rb = ((rgb >> 16) & 0xFFu) | ((rgb & 0xFFu) << 16);
        uint32_t src_g = (rgb >> 8) & 0xFFu;
        if (a >= 255) {
            uint32_t v = src_rb | (src_g << 8);
            for (int py = y0; py < y1; py++) {
                uint32_t *d = (uint32_t *)cv->base + (size_t)py * (size_t)cv->stride;
                for (int px = x0; px < x1; px++)
                    d[px] = v | (d[px] & 0xFF000000u);
            }
            return;
        }
        uint32_t inv = 255u - a;
        uint32_t add_rb = src_rb * a + 0x00800080u, add_g = src_g * a + 0x80u;
        for (int py = y0; py < y1; py++) {
            uint32_t *d = (uint32_t *)cv->base + (size_t)py * (size_t)cv->stride;
            for (int px = x0; px < x1; px++) {
                uint32_t dp = d[px];
                uint32_t rb = (dp & 0x00FF00FFu) * inv + add_rb;
                rb = ((rb + ((rb >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
                uint32_t g = ((dp >> 8) & 0xFFu) * inv + add_g;
                g = ((g + (g >> 8)) >> 8) & 0xFFu;
                d[px] = rb | (g << 8) | (dp & 0xFF000000u);
            }
        }
        return;
    }
    for (int py = y0; py < y1; py++)
        for (int px = x0; px < x1; px++)
            blend_px(cv, px, py, argb & 0xFFFFFFu, a);
}

void nt_draw_vgradient(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t top, uint32_t bottom)
{
    if (h <= 0)
        return;
    for (int i = 0; i < h; i++) {
        uint32_t t = (uint32_t)(i * 255 / (h > 1 ? h - 1 : 1));
        uint32_t c = 0;
        for (int sh = 0; sh < 32; sh += 8) {
            uint32_t a = (top >> sh) & 0xFF, b = (bottom >> sh) & 0xFF;
            c |= (nt_mul255(a, 255u - t) + nt_mul255(b, t)) << sh;
        }
        nt_draw_rect(cv, x, y + i, w, 1, c);
    }
}

void nt_draw_frame(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t argb)
{
    nt_draw_rect(cv, x, y, w, 1, argb);
    nt_draw_rect(cv, x, y + h - 1, w, 1, argb);
    nt_draw_rect(cv, x, y + 1, 1, h - 2, argb);
    nt_draw_rect(cv, x + w - 1, y + 1, 1, h - 2, argb);
}

int nt_text_width(const nt_font_t *f, const char *utf8)
{
    return (nt_font_measure_q4(f, utf8) + 3) / 4;
}

int nt_draw_text(const nt_canvas_t *cv, const nt_font_t *f, int x, int baseline, const char *utf8, uint32_t argb)
{
    int pen_q4 = x * 4;
    uint32_t a = argb >> 24, rgb = argb & 0xFFFFFFu, cp;
    const char *s = utf8;
    while ((cp = nt_utf8_next(&s)) != 0) {
        const nt_glyph_t *g = nt_font_glyph(f, cp);
        int gx = (pen_q4 + 2) / 4 + g->xoff, gy = baseline + g->yoff;
        for (int yy = 0; yy < g->h; yy++)
            for (int xx = 0; xx < g->w; xx++) {
                unsigned v = nt_glyph_alpha4(f, g, xx, yy);
                if (v != 0)
                    blend_px(cv, gx + xx, gy + yy, rgb, nt_mul255(v * 17u, a));
            }
        pen_q4 += g->advance_q4;
    }
    return (pen_q4 - x * 4 + 3) / 4;
}

int nt_draw_text_fit(const nt_canvas_t *cv, const nt_font_t *f, int x, int baseline, int max_w,
                     const char *utf8, uint32_t argb)
{
    char buf[160];
    nt_font_fit(f, utf8, max_w, buf, sizeof buf);
    return nt_draw_text(cv, f, x, baseline, buf, argb);
}

int nt_draw_text_right(const nt_canvas_t *cv, const nt_font_t *f, int x_right, int baseline,
                       const char *utf8, uint32_t argb)
{
    int w = nt_text_width(f, utf8);
    return nt_draw_text(cv, f, x_right - w, baseline, utf8, argb);
}

/* Mesma forma do troféu do popup (core/src/nt_popup.c), em grade 12 x 12. */
static int trophy_inside(int u, int v)
{
#define U(x) ((int)((x) * 64))
    if (v >= U(1.5) && v <= U(4.5) && u >= U(3.0) && u <= U(9.0))
        return 1;
    if (v > U(4.5)) {
        int dx = u - U(6.0), dy = v - U(4.5);
        const int rx = U(3.0), ry = U(2.7);
        if ((int64_t)dx * dx * ry * ry + (int64_t)dy * dy * rx * rx <= (int64_t)rx * rx * ry * ry)
            return 1;
    }
    {
        int dy = v - U(3.4), dxl = u - U(3.0), dxr = u - U(9.0);
        int ro2 = U(1.9) * U(1.9), ri2 = U(1.05) * U(1.05);
        int dl = dxl * dxl + dy * dy, dr = dxr * dxr + dy * dy;
        if (u <= U(3.0) && dl <= ro2 && dl >= ri2) return 1;
        if (u >= U(9.0) && dr <= ro2 && dr >= ri2) return 1;
    }
    if (u >= U(5.3) && u <= U(6.7) && v >= U(6.8) && v <= U(9.2))
        return 1;
    if (u >= U(3.7) && u <= U(8.3) && v >= U(9.2) && v <= U(10.8))
        return 1;
    return 0;
#undef U
}

/* Máscaras de cobertura já calculadas, por tamanho (até 32 px, 4 tamanhos). */
#define TROPHY_MAX 32
#define TROPHY_CACHE 4
static struct { int size; uint8_t m[TROPHY_MAX * TROPHY_MAX]; } g_trophy[TROPHY_CACHE];
static int g_trophy_next;

static const uint8_t *trophy_mask(int size)
{
    for (int i = 0; i < TROPHY_CACHE; i++)
        if (g_trophy[i].size == size)
            return g_trophy[i].m;
    int slot = g_trophy_next;
    g_trophy_next = (g_trophy_next + 1) % TROPHY_CACHE;
    const int N = 4;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++) {
            int inside = 0;
            for (int sy = 0; sy < N; sy++)
                for (int sx = 0; sx < N; sx++) {
                    int u = ((px * N + sx) * 2 + 1) * 12 * 64 / (size * N * 2);
                    int v = ((py * N + sy) * 2 + 1) * 12 * 64 / (size * N * 2);
                    inside += trophy_inside(u, v);
                }
            g_trophy[slot].m[py * size + px] = (uint8_t)((inside * 255 + 8) / 16);
        }
    g_trophy[slot].size = size;
    return g_trophy[slot].m;
}

void nt_draw_trophy(const nt_canvas_t *cv, int x, int y, int size, uint32_t argb)
{
    if (size <= 0 || size > TROPHY_MAX)
        return;
    const uint8_t *m = trophy_mask(size);
    uint32_t a = argb >> 24, rgb = argb & 0xFFFFFFu;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++) {
            uint32_t c = m[py * size + px];
            if (c != 0)
                blend_px(cv, x + px, y + py, rgb, a >= 255 ? c : nt_mul255(c, a));
        }
}

void nt_draw_image(const nt_canvas_t *cv, int x, int y, const uint8_t *rgba, int w, int h)
{
    for (int py = 0; py < h; py++)
        for (int px = 0; px < w; px++) {
            const uint8_t *p = rgba + ((size_t)py * (size_t)w + (size_t)px) * 4u;
            blend_px(cv, x + px, y + py, ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2], p[3]);
        }
}
