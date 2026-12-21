/*
 * nt_pixel.h - Framebuffer do jogo (canvas) e imagem RGBA pré-multiplicada.
 *
 * Formatos com os mesmos valores de PSP_DISPLAY_PIXEL_FORMAT_* do pspsdk
 * (src/display/pspdisplay.h:24-30). Layout dos bits conforme as conversões
 * de src/debug/scr_printf.c:41-74 do pspsdk (vermelho nos bits baixos):
 *
 *   565:  R 0-4,  G 5-10, B 11-15
 *   5551: R 0-4,  G 5-9,  B 10-14, A 15
 *   4444: R 0-3,  G 4-7,  B 8-11,  A 12-15
 *   8888: R 0-7,  G 8-15, B 16-23, A 24-31  (0xAABBGGRR)
 *
 * O alfa de destino nunca é alterado: o display o ignora, mas o jogo pode
 * usá-lo para outra coisa.
 */
#ifndef NT_PIXEL_H
#define NT_PIXEL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NT_PF_565  = 0,
    NT_PF_5551 = 1,
    NT_PF_4444 = 2,
    NT_PF_8888 = 3
} nt_pixfmt_t;

/* Framebuffer de destino. stride em pixels (bufferwidth, pode ser > width). */
typedef struct {
    void *base;
    int width;
    int height;
    int stride;
    int fmt;        /* nt_pixfmt_t; outro valor = não desenhar */
} nt_canvas_t;

/* Imagem RGBA8888 com alfa pré-multiplicado, 4 bytes por pixel, sem padding. */
typedef struct {
    uint8_t *px;
    int w;
    int h;
} nt_image_t;

/* Opacidade global de 0 (invisível) a 256 (opaco). */
#define NT_OPACITY_MAX 256u

/*
 * Mistura img sobre o canvas na posição (x, y), com recorte nas bordas.
 * Sem alocação, sem I/O: pode ser chamada dentro do hook de vídeo.
 * Retorna o número de pixels alterados, ou -1 se o canvas for inválido.
 */
int nt_canvas_blend(const nt_canvas_t *cv, int x, int y,
                    const nt_image_t *img, unsigned opacity);

/*
 * Área de marcas para a mistura idempotente: um uint16 por pixel de um
 * retângulo fixo da tela (box), com um resumo do valor que o NTrophy escreveu
 * ali. 0 = sem marca. Zere marks no começo de cada popup.
 */
typedef struct {
    uint16_t *marks;    /* box_w * box_h entradas */
    int box_x, box_y;
    int box_w, box_h;
} nt_marks_t;

/*
 * Mistura idempotente: como nt_canvas_blend, mas um pixel cujo valor atual
 * ainda é o que esta função escreveu antes é pulado. Só os pixels que o jogo
 * redesenhou são misturados de novo. Dá para chamar várias vezes por quadro,
 * em jogos de buffer único, sem escurecer a translucidez.
 *
 * Pixels fora do box são misturados sem marca. Um pixel do jogo que por
 * acaso tenha o mesmo resumo da marca fica sem popup naquele quadro, o que
 * não é visível. Retorna os pixels alterados, ou -1 se o canvas for inválido.
 */
int nt_canvas_blend_marked(const nt_canvas_t *cv, int x, int y,
                           const nt_image_t *img, unsigned opacity,
                           nt_marks_t *mk);

/* Leitura e escrita de um pixel em 0xAABBGGRR (para cenas e prévias no host). */
uint32_t nt_canvas_get(const nt_canvas_t *cv, int x, int y);
void     nt_canvas_put(const nt_canvas_t *cv, int x, int y, uint32_t abgr);

/* Bytes por pixel do formato (2 ou 4), 0 se inválido. */
int nt_pixfmt_bpp(int fmt);

/* (x * y) / 255 com arredondamento exato para 0 <= x, y <= 255. */
static inline uint32_t nt_mul255(uint32_t x, uint32_t y)
{
    uint32_t t = x * y + 128u;
    return (t + (t >> 8)) >> 8;
}

#ifdef __cplusplus
}
#endif

#endif /* NT_PIXEL_H */
