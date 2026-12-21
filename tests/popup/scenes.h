/* scenes.h - Cenas de referência do popup, compartilhadas pelo teste e pela prévia. */
#ifndef NT_SCENES_H
#define NT_SCENES_H

#include <stdint.h>

#include "nt/nt_overlay.h"

typedef struct {
    const char *name;     /* nome do PNG, sem extensão */
    int fmt;              /* nt_pixfmt_t */
    int position;         /* nt_position_t */
    nt_popup_content_t content;
    int with_icon;        /* usa o ícone sintético */
    uint32_t t_ms;        /* tempo desde o início do popup */
} nt_scene_t;

extern const nt_scene_t nt_scenes[];
extern const int nt_scene_count;

/* Framebuffer de teste: 480x272 com stride 512, como nos jogos. */
#define NT_SCENE_STRIDE 512

/*
 * Renderiza a cena em fb (NT_SCENE_STRIDE * 272 pixels de 4 bytes, usado como
 * 16 ou 32 bits conforme o formato) e converte o resultado para rgba
 * (480 * 272 * 4, alfa 255). Retorna pixels alterados pelo popup.
 */
int nt_scene_render(const nt_scene_t *s, uint32_t *fb, uint8_t *rgba);

/* Retângulo de repouso do popup na tela, para recortes. */
void nt_scene_popup_rect(const nt_scene_t *s, int *x, int *y);

#endif /* NT_SCENES_H */
