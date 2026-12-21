#include "nt/nt_popup.h"

#include <stddef.h>

#include "nt/nt_font.h"

/* ---------------------------------------------------------------- layout */
/* Medidas em docs/POPUP.md. Cantos retos. */
#define ICON_X          4
#define ICON_Y          4
#define TEXT_X          48
#define LINE1_BASELINE  18
#define LINE2_BASELINE  35
#define TIER_SIZE       12
#define TIER_X          TEXT_X
#define TIER_Y          (LINE2_BASELINE - 10)
#define NAME_X          (TIER_X + TIER_SIZE + 4)
#define MARK_SIZE       22
#define MARK_X          (NT_POPUP_W - 8 - MARK_SIZE)
#define MARK_Y          ((NT_POPUP_H - MARK_SIZE) / 2)
#define LINE1_MAX_W     (MARK_X - 6 - TEXT_X)
#define LINE2_MAX_W     (MARK_X - 6 - NAME_X)

#define RGB(r, g, b)    ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16))
#define BG_COLOR        RGB(0x15, 0x17, 0x1C)
#define BG_ALPHA        224u   /* 88% */
#define BORDER_ALPHA    26u    /* branco a 10% */
#define LINE1_COLOR     RGB(0xF2, 0xF2, 0xF2)
#define LINE2_COLOR     RGB(0xD5, 0xD8, 0xDE)
#define MARK_ALPHA      90u    /* marca própria, discreta */

nt_tier_t nt_tier_from_points(unsigned points)
{
    if (points >= 25) return NT_TIER_GOLD;
    if (points >= 10) return NT_TIER_SILVER;
    return NT_TIER_BRONZE;
}

uint32_t nt_tier_color(nt_tier_t tier)
{
    switch (tier) {
    case NT_TIER_SILVER:   return RGB(0xC0, 0xC5, 0xCE);
    case NT_TIER_GOLD:     return RGB(0xD4, 0xAF, 0x37);
    case NT_TIER_PLATINUM: return RGB(0x8F, 0xD3, 0xE8);
    case NT_TIER_BRONZE:
    default:               return RGB(0xB8, 0x73, 0x33);
    }
}

/* ------------------------------------------------------- composição base */

/* Pinta (cor sólida, alfa a) sobre o pixel, em espaço pré-multiplicado. */
static void over_px(nt_image_t *img, int x, int y, uint32_t rgb, uint32_t a)
{
    if (a == 0 || x < 0 || y < 0 || x >= img->w || y >= img->h)
        return;
    uint8_t *d = img->px + ((size_t)y * (size_t)img->w + (size_t)x) * 4u;
    uint32_t inv = 255u - a;
    d[0] = (uint8_t)(nt_mul255(rgb & 0xFF, a) + nt_mul255(d[0], inv));
    d[1] = (uint8_t)(nt_mul255((rgb >> 8) & 0xFF, a) + nt_mul255(d[1], inv));
    d[2] = (uint8_t)(nt_mul255((rgb >> 16) & 0xFF, a) + nt_mul255(d[2], inv));
    d[3] = (uint8_t)(a + nt_mul255(d[3], inv));
}

/*
 * Troféu desenhado por código (arte própria). Forma definida numa grade de
 * 12 x 12 unidades; (u, v) é o ponto amostrado, em 1/64 de unidade.
 */
static int trophy_inside(int u, int v)
{
    #define U(x) ((int)((x) * 64))
    /* Taça: faixa superior reta e metade inferior elíptica. */
    if (v >= U(1.5) && v <= U(4.5) && u >= U(3.0) && u <= U(9.0))
        return 1;
    if (v > U(4.5)) {
        int dx = u - U(6.0), dy = v - U(4.5);
        const int rx = U(3.0), ry = U(2.7);
        if ((int64_t)dx * dx * ry * ry + (int64_t)dy * dy * rx * rx <= (int64_t)rx * rx * ry * ry)
            return 1;
    }
    /* Alças: anéis nas laterais. */
    {
        int dy = v - U(3.4);
        int dxl = u - U(3.0), dxr = u - U(9.0);
        int ro2 = U(1.9) * U(1.9), ri2 = U(1.05) * U(1.05);
        int dl = dxl * dxl + dy * dy, dr = dxr * dxr + dy * dy;
        if (u <= U(3.0) && dl <= ro2 && dl >= ri2) return 1;
        if (u >= U(9.0) && dr <= ro2 && dr >= ri2) return 1;
    }
    /* Haste e base. */
    if (u >= U(5.3) && u <= U(6.7) && v >= U(6.8) && v <= U(9.2))
        return 1;
    if (u >= U(3.7) && u <= U(8.3) && v >= U(9.2) && v <= U(10.8))
        return 1;
    return 0;
    #undef U
}

static void draw_trophy(nt_image_t *img, int x, int y, int size, uint32_t rgb)
{
    const int N = 4;   /* 4x4 amostras por pixel */
    for (int py = 0; py < size; py++) {
        for (int px = 0; px < size; px++) {
            int inside = 0;
            for (int sy = 0; sy < N; sy++) {
                for (int sx = 0; sx < N; sx++) {
                    int u = ((px * N + sx) * 2 + 1) * 12 * 64 / (size * N * 2);
                    int v = ((py * N + sy) * 2 + 1) * 12 * 64 / (size * N * 2);
                    inside += trophy_inside(u, v);
                }
            }
            over_px(img, x + px, y + py, rgb, (uint32_t)(inside * 255 + 8) / 16u);
        }
    }
}

static void draw_text(nt_image_t *img, const nt_font_t *f, int x, int baseline,
                      const char *utf8, uint32_t rgb, uint32_t alpha)
{
    int pen_q4 = x * 4;
    uint32_t cp;
    while ((cp = nt_utf8_next(&utf8)) != 0) {
        const nt_glyph_t *g = nt_font_glyph(f, cp);
        int gx = (pen_q4 + 2) / 4 + g->xoff;
        int gy = baseline + g->yoff;
        for (int yy = 0; yy < g->h; yy++)
            for (int xx = 0; xx < g->w; xx++)
                over_px(img, gx + xx, gy + yy, rgb,
                        nt_mul255(nt_glyph_alpha4(f, g, xx, yy) * 17u, alpha));
        pen_q4 += g->advance_q4;
    }
}

/*
 * Ícone padrão, igual para todos os tiers: degradê claro (branco no alto,
 * cinza-azulado embaixo, como a tela de início do PSP) e o troféu na cor do
 * fundo do popup.
 */
static void draw_default_icon(nt_image_t *img)
{
    for (int y = 0; y < NT_ICON_SIZE; y++) {
        /* #FFFFFF no topo até #C4CAD3 na base, com leve brilho no centro */
        int t = y * 256 / (NT_ICON_SIZE - 1);
        for (int x = 0; x < NT_ICON_SIZE; x++) {
            int dx = x * 2 - (NT_ICON_SIZE - 1);
            int glow = 12 - (dx * dx) / 110;   /* até +12 no centro */
            if (glow < 0) glow = 0;
            int r = 255 - ((255 - 0xC4) * t >> 8) + glow;
            int g = 255 - ((255 - 0xCA) * t >> 8) + glow;
            int b = 255 - ((255 - 0xD3) * t >> 8) + glow;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            over_px(img, ICON_X + x, ICON_Y + y, RGB(r, g, b), 255);
        }
    }
    draw_trophy(img, ICON_X + 6, ICON_Y + 6, NT_ICON_SIZE - 12, BG_COLOR);
}

/* Marca do NTrophy à direita: quadrado vazado com as iniciais (arte própria). */
static void draw_mark(nt_image_t *img)
{
    for (int i = 0; i < MARK_SIZE; i++) {
        over_px(img, MARK_X + i, MARK_Y, RGB(0xFF, 0xFF, 0xFF), MARK_ALPHA);
        over_px(img, MARK_X + i, MARK_Y + MARK_SIZE - 1, RGB(0xFF, 0xFF, 0xFF), MARK_ALPHA);
        if (i > 0 && i < MARK_SIZE - 1) {
            over_px(img, MARK_X, MARK_Y + i, RGB(0xFF, 0xFF, 0xFF), MARK_ALPHA);
            over_px(img, MARK_X + MARK_SIZE - 1, MARK_Y + i, RGB(0xFF, 0xFF, 0xFF), MARK_ALPHA);
        }
    }
    const char *txt = "NT";
    int w = (nt_font_measure_q4(&nt_font_title, txt) + 3) / 4;
    draw_text(img, &nt_font_title, MARK_X + (MARK_SIZE - w) / 2, MARK_Y + 15, txt,
              RGB(0xFF, 0xFF, 0xFF), 150u);
}

void nt_popup_compose(nt_image_t *dst, const nt_popup_content_t *c, const uint8_t *icon, int edge)
{
    if (dst == NULL || dst->px == NULL || dst->w != NT_POPUP_W || dst->h != NT_POPUP_H || c == NULL)
        return;

    nt_tier_t tier = (nt_tier_t)(c->tier <= NT_TIER_PLATINUM ? c->tier : NT_TIER_BRONZE);
    if (c->kind == NT_POPUP_PLATINUM)
        tier = NT_TIER_PLATINUM;

    /* Fundo retangular translúcido. */
    for (size_t i = 0; i < (size_t)NT_POPUP_BYTES; i += 4) {
        dst->px[i + 0] = (uint8_t)nt_mul255(0x15, BG_ALPHA);
        dst->px[i + 1] = (uint8_t)nt_mul255(0x17, BG_ALPHA);
        dst->px[i + 2] = (uint8_t)nt_mul255(0x1C, BG_ALPHA);
        dst->px[i + 3] = (uint8_t)BG_ALPHA;
    }

    /* Contorno de 1 px, exceto no lado encostado na borda da tela. */
    const uint32_t white = RGB(0xFF, 0xFF, 0xFF);
    for (int x = 0; x < NT_POPUP_W; x++) {
        over_px(dst, x, 0, white, BORDER_ALPHA);
        over_px(dst, x, NT_POPUP_H - 1, white, BORDER_ALPHA);
    }
    for (int y = 1; y < NT_POPUP_H - 1; y++) {
        if (edge != NT_EDGE_LEFT)
            over_px(dst, 0, y, white, BORDER_ALPHA);
        if (edge != NT_EDGE_RIGHT)
            over_px(dst, NT_POPUP_W - 1, y, white, BORDER_ALPHA);
    }

    /* Ícone da conquista, ou o padrão. */
    if (icon != NULL) {
        for (int y = 0; y < NT_ICON_SIZE; y++)
            for (int x = 0; x < NT_ICON_SIZE; x++) {
                const uint8_t *s = icon + ((size_t)y * NT_ICON_SIZE + (size_t)x) * 4u;
                over_px(dst, ICON_X + x, ICON_Y + y, RGB(s[0], s[1], s[2]), s[3]);
            }
    } else {
        draw_default_icon(dst);
    }

    /* Linha 1: "Troféu Conquistado!". Linha 2: troféu do tier e o nome. */
    char line1[NT_TITLE_MAX + 4];
    char line2[NT_TITLE_MAX + 4];
    nt_font_fit(&nt_font_title,
                c->lang == NT_LANG_EN ? "Trophy Earned!" : "Trof\xC3\xA9u Conquistado!",
                LINE1_MAX_W, line1, sizeof line1);
    nt_font_fit(&nt_font_body, c->title, LINE2_MAX_W, line2, sizeof line2);

    draw_text(dst, &nt_font_title, TEXT_X, LINE1_BASELINE, line1, LINE1_COLOR, 255u);
    draw_trophy(dst, TIER_X, TIER_Y, TIER_SIZE, nt_tier_color(tier));
    draw_text(dst, &nt_font_body, NAME_X, LINE2_BASELINE, line2, LINE2_COLOR, 255u);

    draw_mark(dst);
}
