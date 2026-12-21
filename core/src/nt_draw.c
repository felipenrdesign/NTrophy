#include "nt/nt_draw.h"

/* Mistura a cor (não pré-multiplicada) com alfa a sobre o pixel. */
static void blend_px(const nt_canvas_t *cv, int x, int y, uint32_t rgb, uint32_t a)
{
    if (a == 0 || x < 0 || y < 0 || x >= cv->width || y >= cv->height)
        return;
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

void nt_draw_trophy(const nt_canvas_t *cv, int x, int y, int size, uint32_t argb)
{
    const int N = 4;
    uint32_t a = argb >> 24, rgb = argb & 0xFFFFFFu;
    for (int py = 0; py < size; py++)
        for (int px = 0; px < size; px++) {
            int inside = 0;
            for (int sy = 0; sy < N; sy++)
                for (int sx = 0; sx < N; sx++) {
                    int u = ((px * N + sx) * 2 + 1) * 12 * 64 / (size * N * 2);
                    int v = ((py * N + sy) * 2 + 1) * 12 * 64 / (size * N * 2);
                    inside += trophy_inside(u, v);
                }
            blend_px(cv, x + px, y + py, rgb, nt_mul255((uint32_t)(inside * 255 + 8) / 16u, a));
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
