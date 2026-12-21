#include "nt/nt_pixel.h"

#include <stddef.h>

int nt_pixfmt_bpp(int fmt)
{
    switch (fmt) {
    case NT_PF_565:
    case NT_PF_5551:
    case NT_PF_4444: return 2;
    case NT_PF_8888: return 4;
    default:         return 0;
    }
}

/* Expansão de n bits para 8 bits replicando os bits altos. */
static inline uint32_t exp5(uint32_t v) { return (v << 3) | (v >> 2); }
static inline uint32_t exp6(uint32_t v) { return (v << 2) | (v >> 4); }
static inline uint32_t exp4(uint32_t v) { return (v << 4) | v; }

/* Redução de 8 bits para n bits, arredondada. Inversa exata de expN. */
static inline uint32_t red5(uint32_t v) { return nt_mul255(v, 31); }
static inline uint32_t red6(uint32_t v) { return nt_mul255(v, 63); }
static inline uint32_t red4(uint32_t v) { return nt_mul255(v, 15); }

static uint32_t unpack(int fmt, uint32_t p)
{
    uint32_t r, g, b, a;
    switch (fmt) {
    case NT_PF_565:
        r = exp5(p & 0x1F); g = exp6((p >> 5) & 0x3F); b = exp5((p >> 11) & 0x1F);
        a = 255;
        break;
    case NT_PF_5551:
        r = exp5(p & 0x1F); g = exp5((p >> 5) & 0x1F); b = exp5((p >> 10) & 0x1F);
        a = (p & 0x8000u) ? 255 : 0;
        break;
    case NT_PF_4444:
        r = exp4(p & 0xF); g = exp4((p >> 4) & 0xF); b = exp4((p >> 8) & 0xF);
        a = exp4((p >> 12) & 0xF);
        break;
    default:
        return p;
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}

static uint32_t pack(int fmt, uint32_t c)
{
    uint32_t r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF, a = c >> 24;
    switch (fmt) {
    case NT_PF_565:  return red5(r) | (red6(g) << 5) | (red5(b) << 11);
    case NT_PF_5551: return red5(r) | (red5(g) << 5) | (red5(b) << 10) | (a >= 128 ? 0x8000u : 0);
    case NT_PF_4444: return red4(r) | (red4(g) << 4) | (red4(b) << 8) | (red4(a) << 12);
    default:         return c;
    }
}

uint32_t nt_canvas_get(const nt_canvas_t *cv, int x, int y)
{
    size_t i = (size_t)y * (size_t)cv->stride + (size_t)x;
    if (cv->fmt == NT_PF_8888)
        return ((const uint32_t *)cv->base)[i];
    return unpack(cv->fmt, ((const uint16_t *)cv->base)[i]);
}

void nt_canvas_put(const nt_canvas_t *cv, int x, int y, uint32_t abgr)
{
    size_t i = (size_t)y * (size_t)cv->stride + (size_t)x;
    if (cv->fmt == NT_PF_8888)
        ((uint32_t *)cv->base)[i] = abgr;
    else
        ((uint16_t *)cv->base)[i] = (uint16_t)pack(cv->fmt, abgr);
}

/* Fonte pré-multiplicada (já com a opacidade aplicada) sobre o destino. */
static inline uint32_t over(uint32_t d, uint32_t sr, uint32_t sg, uint32_t sb, uint32_t sa)
{
    uint32_t inv = 255u - sa;
    uint32_t r = sr + nt_mul255(d & 0xFF, inv);
    uint32_t g = sg + nt_mul255((d >> 8) & 0xFF, inv);
    uint32_t b = sb + nt_mul255((d >> 16) & 0xFF, inv);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return r | (g << 8) | (b << 16) | (d & 0xFF000000u);
}

/* Resumo de 16 bits de um pixel, nunca 0 (0 = sem marca). */
static inline uint16_t mark_of(uint32_t v)
{
    return (uint16_t)(((v >> 16) ^ v) | 1u);
}

int nt_canvas_blend_marked(const nt_canvas_t *cv, int x, int y,
                           const nt_image_t *img, unsigned opacity,
                           nt_marks_t *mk)
{
    if (cv == NULL || cv->base == NULL || img == NULL || img->px == NULL || mk == NULL
        || mk->marks == NULL)
        return -1;
    if (nt_pixfmt_bpp(cv->fmt) == 0 || cv->width <= 0 || cv->height <= 0
        || cv->stride < cv->width)
        return -1;
    if (opacity == 0)
        return 0;
    if (opacity > NT_OPACITY_MAX)
        opacity = NT_OPACITY_MAX;

    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + img->w; if (x1 > cv->width)  x1 = cv->width;
    int y1 = y + img->h; if (y1 > cv->height) y1 = cv->height;
    if (x0 >= x1 || y0 >= y1)
        return 0;

    const int fmt = cv->fmt;
    int changed = 0;

    /* Caminho rápido de 8888, com o mesmo arredondamento de nt_canvas_blend. */
    if (fmt == NT_PF_8888 && ((uintptr_t)img->px & 3u) == 0) {
        for (int py = y0; py < y1; py++) {
            const uint32_t *s = (const uint32_t *)img->px
                                + (size_t)(py - y) * (size_t)img->w + (size_t)(x0 - x);
            uint32_t *d = (uint32_t *)cv->base + (size_t)py * (size_t)cv->stride + (size_t)x0;
            int my = py - mk->box_y;
            int row_in_box = my >= 0 && my < mk->box_h;
            uint16_t *mrow = row_in_box ? &mk->marks[(size_t)my * (size_t)mk->box_w] : NULL;
            for (int px = x0; px < x1; px++, s++, d++) {
                uint32_t sp = *s;
                if ((sp >> 24) == 0)
                    continue;
                int mx = px - mk->box_x;
                uint16_t *m = (mrow != NULL && mx >= 0 && mx < mk->box_w) ? &mrow[mx] : NULL;
                uint32_t dp = *d;
                if (m != NULL && *m == mark_of(dp))
                    continue;
                if (opacity != NT_OPACITY_MAX) {
                    uint32_t rb = (((sp & 0x00FF00FFu) * opacity) >> 8) & 0x00FF00FFu;
                    uint32_t ag = ((((sp >> 8) & 0x00FF00FFu) * opacity) >> 8) & 0x00FF00FFu;
                    sp = rb | (ag << 8);
                }
                uint32_t sa = sp >> 24;
                if (sa == 0)
                    continue;
                uint32_t out;
                if (sa == 255) {
                    out = (sp & 0x00FFFFFFu) | (dp & 0xFF000000u);
                } else {
                    uint32_t inv = 255u - sa;
                    uint32_t rb = (dp & 0x00FF00FFu) * inv + 0x00800080u;
                    rb = ((rb + ((rb >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
                    uint32_t g = ((dp >> 8) & 0xFFu) * inv + 0x80u;
                    g = ((g + (g >> 8)) >> 8) & 0xFFu;
                    out = (rb + (sp & 0x00FF00FFu)) | ((g + ((sp >> 8) & 0xFFu)) << 8)
                          | (dp & 0xFF000000u);
                }
                *d = out;
                if (m != NULL)
                    *m = mark_of(out);
                changed++;
            }
        }
        return changed;
    }

    for (int py = y0; py < y1; py++) {
        const uint8_t *s = img->px + ((size_t)(py - y) * (size_t)img->w + (size_t)(x0 - x)) * 4u;
        size_t row = (size_t)py * (size_t)cv->stride;
        int my = py - mk->box_y;
        int row_in_box = my >= 0 && my < mk->box_h;
        for (int px = x0; px < x1; px++, s += 4) {
            uint32_t sa = s[3];
            if (sa == 0)
                continue;
            int mx = px - mk->box_x;
            uint16_t *m = (row_in_box && mx >= 0 && mx < mk->box_w)
                              ? &mk->marks[(size_t)my * (size_t)mk->box_w + (size_t)mx] : NULL;

            uint32_t cur = (fmt == NT_PF_8888) ? ((uint32_t *)cv->base)[row + (size_t)px]
                                               : ((uint16_t *)cv->base)[row + (size_t)px];
            if (m != NULL && *m == mark_of(cur))
                continue;   /* ainda é o pixel que o NTrophy escreveu */

            uint32_t sr = s[0], sg = s[1], sb = s[2];
            if (opacity != NT_OPACITY_MAX) {
                sr = (sr * opacity) >> 8;
                sg = (sg * opacity) >> 8;
                sb = (sb * opacity) >> 8;
                sa = (sa * opacity) >> 8;
                if (sa == 0)
                    continue;
            }
            uint32_t out;
            if (fmt == NT_PF_8888) {
                out = over(cur, sr, sg, sb, sa);
                ((uint32_t *)cv->base)[row + (size_t)px] = out;
            } else {
                out = pack(fmt, over(unpack(fmt, cur), sr, sg, sb, sa));
                ((uint16_t *)cv->base)[row + (size_t)px] = (uint16_t)out;
            }
            if (m != NULL)
                *m = mark_of(out);
            changed++;
        }
    }
    return changed;
}

int nt_canvas_blend(const nt_canvas_t *cv, int x, int y,
                    const nt_image_t *img, unsigned opacity)
{
    if (cv == NULL || cv->base == NULL || img == NULL || img->px == NULL)
        return -1;
    if (nt_pixfmt_bpp(cv->fmt) == 0 || cv->width <= 0 || cv->height <= 0
        || cv->stride < cv->width)
        return -1;
    if (opacity == 0)
        return 0;
    if (opacity > NT_OPACITY_MAX)
        opacity = NT_OPACITY_MAX;

    /* Recorte. */
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + img->w; if (x1 > cv->width)  x1 = cv->width;
    int y1 = y + img->h; if (y1 > cv->height) y1 = cv->height;
    if (x0 >= x1 || y0 >= y1)
        return 0;

    const int fmt = cv->fmt;
    int changed = 0;

    /*
     * Caminho rápido para 8888 com a imagem alinhada a 4 bytes: a imagem
     * RGBA na memória já é 0xAABBGGRR, o mesmo layout do framebuffer, e a
     * mistura trata dois canais por multiplicação. Mesmo arredondamento do
     * caminho geral (nt_mul255), então o resultado é idêntico. Como a imagem
     * é pré-multiplicada (canal <= alfa), a soma nunca passa de 255.
     */
    if (fmt == NT_PF_8888 && ((uintptr_t)img->px & 3u) == 0) {
        for (int py = y0; py < y1; py++) {
            const uint32_t *s = (const uint32_t *)img->px
                                + (size_t)(py - y) * (size_t)img->w + (size_t)(x0 - x);
            uint32_t *d = (uint32_t *)cv->base + (size_t)py * (size_t)cv->stride + (size_t)x0;
            for (int px = x0; px < x1; px++, s++, d++) {
                uint32_t sp = *s;
                if (opacity != NT_OPACITY_MAX) {
                    uint32_t rb = (((sp & 0x00FF00FFu) * opacity) >> 8) & 0x00FF00FFu;
                    uint32_t ag = ((((sp >> 8) & 0x00FF00FFu) * opacity) >> 8) & 0x00FF00FFu;
                    sp = rb | (ag << 8);
                }
                uint32_t sa = sp >> 24;
                if (sa == 0)
                    continue;
                uint32_t dp = *d;
                if (sa == 255) {
                    *d = (sp & 0x00FFFFFFu) | (dp & 0xFF000000u);
                } else {
                    uint32_t inv = 255u - sa;
                    uint32_t rb = (dp & 0x00FF00FFu) * inv + 0x00800080u;
                    rb = ((rb + ((rb >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
                    uint32_t g = ((dp >> 8) & 0xFFu) * inv + 0x80u;
                    g = ((g + (g >> 8)) >> 8) & 0xFFu;
                    *d = (rb + (sp & 0x00FF00FFu)) | ((g + ((sp >> 8) & 0xFFu)) << 8)
                         | (dp & 0xFF000000u);
                }
                changed++;
            }
        }
        return changed;
    }

    for (int py = y0; py < y1; py++) {
        const uint8_t *s = img->px + ((size_t)(py - y) * (size_t)img->w + (size_t)(x0 - x)) * 4u;
        size_t row = (size_t)py * (size_t)cv->stride;
        for (int px = x0; px < x1; px++, s += 4) {
            uint32_t sa = s[3];
            if (sa == 0)
                continue;
            uint32_t sr = s[0], sg = s[1], sb = s[2];
            if (opacity != NT_OPACITY_MAX) {
                sr = (sr * opacity) >> 8;
                sg = (sg * opacity) >> 8;
                sb = (sb * opacity) >> 8;
                sa = (sa * opacity) >> 8;
                if (sa == 0)
                    continue;
            }
            if (fmt == NT_PF_8888) {
                uint32_t *d = (uint32_t *)cv->base + row + (size_t)px;
                *d = over(*d, sr, sg, sb, sa);
            } else {
                uint16_t *d = (uint16_t *)cv->base + row + (size_t)px;
                *d = (uint16_t)pack(fmt, over(unpack(fmt, *d), sr, sg, sb, sa));
            }
            changed++;
        }
    }
    return changed;
}
