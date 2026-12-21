#include "nt/nt_popup.h"

#include <stddef.h>

#include "nt/nt_font.h"

/* ---------------------------------------------------------------- layout */
/* Valores da seção 7 da especificação; ver docs/POPUP.md. */
#define RADIUS          6
#define ICON_X          4
#define ICON_Y          4
#define ICON_RADIUS     4
#define TEXT_X          48
#define TIER_SIZE       12
#define TIER_X          (NT_POPUP_W - 10 - TIER_SIZE)
#define TIER_Y          8
#define LINE1_BASELINE  19
#define LINE2_BASELINE  32
#define LINE1_MAX_W     (TIER_X - 6 - TEXT_X)
#define LINE2_MAX_W     (NT_POPUP_W - 10 - TEXT_X)

#define RGB(r, g, b)    ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16))
#define BG_COLOR        RGB(0x15, 0x17, 0x1C)
#define BG_ALPHA        224u   /* 88% */
#define BORDER_ALPHA    26u    /* branco a 10% */
#define TITLE_COLOR     RGB(0xF2, 0xF2, 0xF2)
#define BODY_COLOR      RGB(0xA9, 0xAD, 0xB5)
#define ICON_BG_COLOR   RGB(0x26, 0x2A, 0x33)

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
 * Cobertura (0-255) do pixel (px, py) por um retângulo arredondado
 * [x0, x1) x [y0, y1) de raio r, com 4x4 amostras. Coordenadas em pixels.
 */
static uint32_t rrect_cov(int px, int py, int x0, int y0, int x1, int y1, int r)
{
    /* Unidades de 1/8 de pixel; amostras em 1, 3, 5, 7. */
    const int X0 = x0 * 8, Y0 = y0 * 8, X1 = x1 * 8, Y1 = y1 * 8, R = r * 8;
    int inside = 0;
    for (int sy = 1; sy < 8; sy += 2) {
        int v = py * 8 + sy;
        if (v < Y0 || v >= Y1)
            continue;
        for (int sx = 1; sx < 8; sx += 2) {
            int u = px * 8 + sx;
            if (u < X0 || u >= X1)
                continue;
            int cx = u < X0 + R ? X0 + R : (u >= X1 - R ? X1 - R : u);
            int cy = v < Y0 + R ? Y0 + R : (v >= Y1 - R ? Y1 - R : v);
            int dx = u - cx, dy = v - cy;
            if (dx * dx + dy * dy <= R * R)
                inside++;
        }
    }
    return (uint32_t)(inside * 255 + 8) / 16u;
}

/*
 * Troféu desenhado por código (arte própria). Forma definida numa grade de
 * 12 x 12 unidades; s é o ponto amostrado nessa grade, em 1/64 de unidade.
 */
static int trophy_inside(int u, int v)
{
    /* Constantes em 1/64 de unidade (1 unidade = 1/12 do tamanho). */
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
                    /* centro da amostra, convertido para 1/64 de unidade da grade 12x12 */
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
                      const char *utf8, uint32_t rgb)
{
    int pen_q4 = x * 4;
    uint32_t cp;
    while ((cp = nt_utf8_next(&utf8)) != 0) {
        const nt_glyph_t *g = nt_font_glyph(f, cp);
        int gx = (pen_q4 + 2) / 4 + g->xoff;
        int gy = baseline + g->yoff;
        for (int yy = 0; yy < g->h; yy++)
            for (int xx = 0; xx < g->w; xx++)
                over_px(img, gx + xx, gy + yy, rgb, nt_glyph_alpha4(f, g, xx, yy) * 17u);
        pen_q4 += g->advance_q4;
    }
}

/* ------------------------------------------------------------- textos */

static char *put_str(char *p, char *end, const char *s)
{
    while (*s != '\0' && p < end)
        *p++ = *s++;
    return p;
}

static char *put_uint(char *p, char *end, unsigned v)
{
    char tmp[12];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v != 0 && n < 11);
    while (n > 0 && p < end)
        *p++ = tmp[--n];
    return p;
}

/* "Troféu desbloqueado · 10 pts" / "Trophy unlocked · 10 pts" */
static void subtitle(char *out, size_t size, const nt_popup_content_t *c)
{
    char *p = out, *end = out + size - 1;
    p = put_str(p, end, c->lang == NT_LANG_EN ? "Trophy unlocked \xC2\xB7 "
                                              : "Trof\xC3\xA9u desbloqueado \xC2\xB7 ");
    p = put_uint(p, end, c->points);
    p = put_str(p, end, c->points == 1 ? " pt" : " pts");
    *p = '\0';
}

/* -------------------------------------------------------------- compose */

void nt_popup_compose(nt_image_t *dst, const nt_popup_content_t *c, const uint8_t *icon)
{
    if (dst == NULL || dst->px == NULL || dst->w != NT_POPUP_W || dst->h != NT_POPUP_H || c == NULL)
        return;

    for (size_t i = 0; i < (size_t)NT_POPUP_BYTES; i++)
        dst->px[i] = 0;

    nt_tier_t tier = (nt_tier_t)(c->tier <= NT_TIER_PLATINUM ? c->tier : NT_TIER_BRONZE);
    if (c->kind == NT_POPUP_PLATINUM)
        tier = NT_TIER_PLATINUM;
    const uint32_t tier_rgb = nt_tier_color(tier);

    /* Fundo e borda. */
    for (int y = 0; y < NT_POPUP_H; y++) {
        for (int x = 0; x < NT_POPUP_W; x++) {
            uint32_t outer = rrect_cov(x, y, 0, 0, NT_POPUP_W, NT_POPUP_H, RADIUS);
            if (outer == 0)
                continue;
            uint32_t inner = rrect_cov(x, y, 1, 1, NT_POPUP_W - 1, NT_POPUP_H - 1, RADIUS - 1);
            over_px(dst, x, y, BG_COLOR, nt_mul255(BG_ALPHA, outer));
            if (outer > inner)
                over_px(dst, x, y, RGB(0xFF, 0xFF, 0xFF), nt_mul255(BORDER_ALPHA, outer - inner));
        }
    }

    /* Ícone com cantos arredondados, ou o padrão. */
    for (int y = 0; y < NT_ICON_SIZE; y++) {
        for (int x = 0; x < NT_ICON_SIZE; x++) {
            uint32_t m = rrect_cov(x, y, 0, 0, NT_ICON_SIZE, NT_ICON_SIZE, ICON_RADIUS);
            if (m == 0)
                continue;
            if (icon != NULL) {
                const uint8_t *s = icon + ((size_t)y * NT_ICON_SIZE + (size_t)x) * 4u;
                over_px(dst, ICON_X + x, ICON_Y + y, RGB(s[0], s[1], s[2]), nt_mul255(s[3], m));
            } else {
                over_px(dst, ICON_X + x, ICON_Y + y, ICON_BG_COLOR, m);
            }
        }
    }
    if (icon == NULL)
        draw_trophy(dst, ICON_X + 7, ICON_Y + 7, NT_ICON_SIZE - 14, tier_rgb);

    /* Textos. */
    char line1[NT_TITLE_MAX + 4];
    char line2[NT_TITLE_MAX + 4];
    char sub[64];
    if (c->kind == NT_POPUP_PLATINUM) {
        nt_font_fit(&nt_font_title, c->lang == NT_LANG_EN ? "Platinum earned" : "Platina conquistada",
                    LINE1_MAX_W, line1, sizeof line1);
        nt_font_fit(&nt_font_body, c->title, LINE2_MAX_W, line2, sizeof line2);
    } else {
        nt_font_fit(&nt_font_title, c->title, LINE1_MAX_W, line1, sizeof line1);
        subtitle(sub, sizeof sub, c);
        nt_font_fit(&nt_font_body, sub, LINE2_MAX_W, line2, sizeof line2);
    }
    draw_text(dst, &nt_font_title, TEXT_X, LINE1_BASELINE, line1, TITLE_COLOR);
    draw_text(dst, &nt_font_body, TEXT_X, LINE2_BASELINE, line2, BODY_COLOR);

    /* Troféu do tier à direita. */
    draw_trophy(dst, TIER_X, TIER_Y, TIER_SIZE, tier_rgb);
}
