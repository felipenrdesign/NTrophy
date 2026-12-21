#include <string.h>

#include "nt/nt_font.h"
#include "nt_test.h"

static int utf8_valid(const char *s)
{
    uint32_t cp;
    while ((cp = nt_utf8_next(&s)) != 0)
        if (cp == 0xFFFD) return 0;
    return 1;
}

int main(void)
{
    /* UTF-8. */
    const char *s = "a\xC3\xA9\xE2\x80\xA6\xF0\x9F\x8F\x86";   /* a é … 🏆 */
    NT_CHECK_EQ_U32(nt_utf8_next(&s), 'a');
    NT_CHECK_EQ_U32(nt_utf8_next(&s), 0xE9);
    NT_CHECK_EQ_U32(nt_utf8_next(&s), 0x2026);
    NT_CHECK_EQ_U32(nt_utf8_next(&s), 0x1F3C6);
    NT_CHECK_EQ_U32(nt_utf8_next(&s), 0);

    const char *bad[] = { "\xC3", "\xC0\xAF", "\xED\xA0\x80", "\xFF", "\xE2\x80" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        const char *p = bad[i];
        NT_CHECK_EQ_U32(nt_utf8_next(&p), 0xFFFD);
    }
    /* Sequência truncada não passa do terminador. */
    s = "\xE2\x80";
    nt_utf8_next(&s);
    NT_CHECK(*s == '\0' || (unsigned char)*s == 0x80);

    /* Cobertura: ASCII imprimível, Latin-1 e reticências. */
    const nt_font_t *fonts[2] = { &nt_font_title, &nt_font_body };
    for (int f = 0; f < 2; f++) {
        const nt_font_t *ft = fonts[f];
        const nt_glyph_t *q = nt_font_glyph(ft, '?');
        for (uint32_t c = 0x21; c <= 0x7E; c++)
            NT_CHECK(c == '?' || nt_font_glyph(ft, c) != q);
        for (uint32_t c = 0xC0; c <= 0xFF; c++)
            NT_CHECK(nt_font_glyph(ft, c) != q);
        NT_CHECK(nt_font_glyph(ft, 0x2026) != q);
        NT_CHECK(nt_font_glyph(ft, 0x4E2D) == q);    /* fora da cobertura */
        NT_CHECK(ft->ascent > 0 && ft->descent > 0);
        NT_CHECK(nt_font_glyph(ft, 'A')->w > 0);
    }
    NT_CHECK(nt_font_measure_q4(&nt_font_title, "Ab") > nt_font_measure_q4(&nt_font_title, "A"));
    NT_CHECK(nt_font_measure_q4(&nt_font_title, "") == 0);

    /* Ajuste com reticências. */
    char out[128];
    int w = nt_font_fit(&nt_font_title, "Curto", 160, out, sizeof out);
    NT_CHECK(strcmp(out, "Curto") == 0);
    NT_CHECK(w > 0 && w <= 160);

    const char *longo = "Conclua a Campanha Completa sem Perder Nenhuma Corrida";
    w = nt_font_fit(&nt_font_title, longo, 100, out, sizeof out);
    NT_CHECK(w <= 100);
    size_t n = strlen(out);
    NT_CHECK(n > 3 && strcmp(out + n - 3, "\xE2\x80\xA6") == 0);
    NT_CHECK(out[n - 4] != ' ');
    NT_CHECK(strncmp(out, longo, n - 3) == 0);
    NT_CHECK(utf8_valid(out));

    /* Corta só em fronteira de caractere, mesmo com acentos. */
    for (int max = 1; max < 120; max += 3) {
        nt_font_fit(&nt_font_title, "\xC3\x89\xC3\xA9\xC3\xA7\xC3\xA3\xC3\xB5 a\xC3\xA7\xC3\xA3o \xC3\xA9 \xC3\xB3tima", max, out, sizeof out);
        NT_CHECK(utf8_valid(out));
        NT_CHECK(nt_font_measure_q4(&nt_font_title, out) <= max * 4 || strlen(out) <= 3);
    }

    /* Buffer de saída pequeno. */
    w = nt_font_fit(&nt_font_title, longo, 1000, out, 8);
    NT_CHECK(strlen(out) < 8);
    NT_CHECK(utf8_valid(out));
    nt_font_fit(&nt_font_title, NULL, 100, out, sizeof out);
    NT_CHECK(out[0] == '\0');

    return NT_TEST_RESULT();
}
