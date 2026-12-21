/*
 * nt_font.h - Fontes bitmap antialiased (alfa de 4 bits) para o popup.
 *
 * Os dados ficam em core/src/nt_font_data.c, gerado por tools/gen_font a
 * partir das TTF em assets/fonts/ (Inter, SIL OFL). Cobertura: U+0020-U+007E,
 * U+00A0-U+00FF (Latin-1, acentos do português) e U+2026 (reticências).
 */
#ifndef NT_FONT_H
#define NT_FONT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t offset;     /* início do bitmap em nt_font_t.bitmap */
    uint8_t  w, h;       /* tamanho do bitmap; linhas com (w + 1) / 2 bytes */
    int8_t   xoff, yoff; /* deslocamento do bitmap em relação à origem na linha de base */
    uint8_t  advance_q4; /* avanço horizontal em quartos de pixel */
} nt_glyph_t;

#define NT_FONT_MAP_FIRST 0x20u
#define NT_FONT_MAP_LAST  0xFFu
#define NT_FONT_MAP_SIZE  (NT_FONT_MAP_LAST - NT_FONT_MAP_FIRST + 1u)
#define NT_FONT_NO_GLYPH  0xFFu

typedef struct {
    const nt_glyph_t *glyphs;
    const uint8_t *map;      /* NT_FONT_MAP_SIZE entradas: índice ou NT_FONT_NO_GLYPH */
    const uint8_t *bitmap;   /* 4 bits por pixel, pixel par no nibble baixo */
    uint16_t glyph_count;
    uint8_t ellipsis;        /* índice do glifo de U+2026 */
    int8_t ascent;           /* pixels acima da linha de base */
    int8_t descent;          /* pixels abaixo (positivo) */
} nt_font_t;

extern const nt_font_t nt_font_title;   /* linha 1 do popup: 12 px */
extern const nt_font_t nt_font_body;    /* linha 2 do popup: 12 px */
extern const nt_font_t nt_font_small;   /* gerenciador: descrições e datas, 10 px */
extern const nt_font_t nt_font_large;   /* gerenciador: títulos de tela, 16 px */

/* Próximo code point de uma string UTF-8; 0 no fim. Inválido vira U+FFFD. */
uint32_t nt_utf8_next(const char **s);

/* Glifo do code point; desconhecidos viram '?'. Nunca retorna NULL. */
const nt_glyph_t *nt_font_glyph(const nt_font_t *f, uint32_t cp);

/* Alfa (0-15) do pixel (x, y) de um glifo. */
static inline unsigned nt_glyph_alpha4(const nt_font_t *f, const nt_glyph_t *g, int x, int y)
{
    const uint8_t *row = f->bitmap + g->offset + (size_t)y * (size_t)((g->w + 1) / 2);
    uint8_t b = row[x >> 1];
    return (x & 1) ? (unsigned)(b >> 4) : (unsigned)(b & 0x0F);
}

/* Largura do texto em quartos de pixel. */
int nt_font_measure_q4(const nt_font_t *f, const char *utf8);

/*
 * Copia utf8 para out (UTF-8, terminado em zero), cortando e acrescentando
 * "…" se a largura passar de max_px. Corta só em fronteira de caractere.
 * Retorna a largura final em pixels.
 */
int nt_font_fit(const nt_font_t *f, const char *utf8, int max_px, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* NT_FONT_H */
