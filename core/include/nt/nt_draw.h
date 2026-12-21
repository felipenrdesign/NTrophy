/*
 * nt_draw.h - Primitivas de desenho num nt_canvas_t, para a interface do
 * gerenciador. Cores em 0xAARRGGBB não pré-multiplicado (A = 255 opaco).
 */
#ifndef NT_DRAW_H
#define NT_DRAW_H

#include <stdint.h>

#include "nt/nt_font.h"
#include "nt/nt_pixel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_ARGB(a, r, g, b) (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

/* Retângulo cheio, com mistura pelo alfa da cor. */
void nt_draw_rect(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t argb);

/* Degradê vertical de top até bottom. */
void nt_draw_vgradient(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t top, uint32_t bottom);

/* Contorno de 1 px. */
void nt_draw_frame(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t argb);

/* Texto UTF-8 com a linha de base em y. Retorna a largura em pixels. */
int nt_draw_text(const nt_canvas_t *cv, const nt_font_t *f, int x, int baseline, const char *utf8, uint32_t argb);

/* Texto cortado com "…" para caber em max_w. */
int nt_draw_text_fit(const nt_canvas_t *cv, const nt_font_t *f, int x, int baseline, int max_w,
                     const char *utf8, uint32_t argb);

/* Texto alinhado à direita, terminando em x_right. */
int nt_draw_text_right(const nt_canvas_t *cv, const nt_font_t *f, int x_right, int baseline,
                       const char *utf8, uint32_t argb);

/* Troféu vetorial (o mesmo do popup) de size x size. */
void nt_draw_trophy(const nt_canvas_t *cv, int x, int y, int size, uint32_t argb);

/* Imagem RGBA8888 não pré-multiplicada, w x h, sem escala. */
void nt_draw_image(const nt_canvas_t *cv, int x, int y, const uint8_t *rgba, int w, int h);

/* Largura do texto em pixels. */
int nt_text_width(const nt_font_t *f, const char *utf8);

#ifdef __cplusplus
}
#endif

#endif /* NT_DRAW_H */
