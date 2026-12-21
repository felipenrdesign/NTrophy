#include "nt/nt_font.h"

uint32_t nt_utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = p[0];
    if (c == 0)
        return 0;
    if (c < 0x80) {
        *s += 1;
        return c;
    }

    int n;
    uint32_t min;
    if ((c & 0xE0) == 0xC0)      { n = 1; c &= 0x1F; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { n = 2; c &= 0x0F; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { n = 3; c &= 0x07; min = 0x10000; }
    else { *s += 1; return 0xFFFD; }

    for (int i = 1; i <= n; i++) {
        if ((p[i] & 0xC0) != 0x80) {   /* inclui o terminador */
            *s += i;
            return 0xFFFD;
        }
        c = (c << 6) | (p[i] & 0x3F);
    }
    *s += n + 1;
    if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
        return 0xFFFD;
    return c;
}

const nt_glyph_t *nt_font_glyph(const nt_font_t *f, uint32_t cp)
{
    unsigned idx = NT_FONT_NO_GLYPH;
    if (cp >= NT_FONT_MAP_FIRST && cp <= NT_FONT_MAP_LAST)
        idx = f->map[cp - NT_FONT_MAP_FIRST];
    else if (cp == 0x2026)
        idx = f->ellipsis;
    if (idx == NT_FONT_NO_GLYPH || idx >= f->glyph_count)
        idx = f->map['?' - NT_FONT_MAP_FIRST];
    return &f->glyphs[idx];
}

int nt_font_measure_q4(const nt_font_t *f, const char *utf8)
{
    int w = 0;
    uint32_t cp;
    while ((cp = nt_utf8_next(&utf8)) != 0)
        w += nt_font_glyph(f, cp)->advance_q4;
    return w;
}

static int q4_to_px(int q4) { return (q4 + 3) / 4; }

int nt_font_fit(const nt_font_t *f, const char *utf8, int max_px, char *out, size_t out_size)
{
    if (out == NULL || out_size == 0)
        return 0;
    out[0] = '\0';
    if (utf8 == NULL)
        return 0;

    const int max_q4 = max_px * 4;
    const int ell_q4 = f->glyphs[f->ellipsis].advance_q4;

    /* Cabe inteiro? */
    int total = nt_font_measure_q4(f, utf8);
    size_t len = 0;
    while (utf8[len] != '\0')
        len++;
    if (total <= max_q4 && len < out_size) {
        for (size_t i = 0; i <= len; i++)
            out[i] = utf8[i];
        return q4_to_px(total);
    }

    /* Não cabe: o maior prefixo que, somado às reticências, caiba. */
    const char *p = utf8;
    size_t cut = 0;
    int w = 0, cut_w = 0;
    for (;;) {
        uint32_t cp = nt_utf8_next(&p);
        if (cp == 0)
            break;
        int adv = nt_font_glyph(f, cp)->advance_q4;
        size_t end = (size_t)(p - utf8);
        if (w + adv + ell_q4 > max_q4 || end + 3 + 1 > out_size)
            break;
        w += adv;
        cut = end;
        cut_w = w;
    }
    /* Não deixa espaço antes das reticências. */
    while (cut > 0 && utf8[cut - 1] == ' ') {
        cut--;
        cut_w -= nt_font_glyph(f, ' ')->advance_q4;
    }
    for (size_t i = 0; i < cut; i++)
        out[i] = utf8[i];
    if (cut + 3 + 1 <= out_size) {
        out[cut++] = (char)0xE2;   /* U+2026 em UTF-8 */
        out[cut++] = (char)0x80;
        out[cut++] = (char)0xA6;
        cut_w += ell_q4;
    }
    out[cut] = '\0';
    return q4_to_px(cut_w);
}
