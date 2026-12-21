/*
 * nt_overlay.h - Fila de popups, animação por tempo e desenho no framebuffer.
 *
 * Contrato de threads (ESPECIFICACAO.md, seção 6):
 *  - nt_overlay_push e nt_overlay_service rodam na thread do plugin, nunca no
 *    hook. service pode ler o ícone (callback) e compor o popup.
 *  - nt_overlay_draw roda no hook de vídeo: só lê o estado e mistura a
 *    imagem pronta. Sem I/O, sem alocação, sem bloqueio.
 *  - service só escreve na imagem quando nenhum popup está ativo, e liga
 *    "active" por último. Num núcleo único (PSP) isso basta; o plugin ainda
 *    precisa garantir que o compilador não reordene (volatile + barreira).
 *
 * Todo tempo é em microssegundos num contador de 32 bits que dá a volta
 * (sceKernelGetSystemTimeLow); só diferenças são usadas.
 */
#ifndef NT_OVERLAY_H
#define NT_OVERLAY_H

#include <stdint.h>

#include "nt/nt_pixel.h"
#include "nt/nt_popup.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_OVERLAY_QUEUE_MAX 5
#define NT_SCREEN_W          480
#define NT_SCREEN_H          272
#define NT_POPUP_MARGIN      10

typedef enum {
    NT_POS_TOP_LEFT      = 0,   /* padrão: encostado na borda esquerda, entra pela esquerda */
    NT_POS_TOP_RIGHT     = 1,   /* encostado na borda direita, entra pela direita */
    NT_POS_TOP_CENTER    = 2,
    NT_POS_BOTTOM_CENTER = 3
} nt_position_t;

typedef struct {
    uint32_t enter_us;   /* 250 ms */
    uint32_t hold_us;    /* 4 s, configurável (RF-10) */
    uint32_t exit_us;    /* 300 ms */
    uint32_t gap_us;     /* 400 ms entre popups */
    int      slide_px;   /* 12 px, só nas posições centrais */
} nt_timing_t;

/* Lê o ícone <badge> em rgba (NT_ICON_BYTES). Retorna 0 se carregou. */
typedef int (*nt_icon_loader_t)(void *user, const char *badge, uint8_t *rgba);

typedef struct {
    /* Configuração. */
    nt_timing_t timing;
    int position;                 /* nt_position_t */
    nt_icon_loader_t load_icon;   /* pode ser NULL */
    void *loader_user;

    /* Fila (só a thread do plugin mexe). */
    nt_popup_content_t queue[NT_OVERLAY_QUEUE_MAX];
    uint8_t head;
    uint8_t count;
    uint32_t dropped;             /* popups descartados com a fila cheia */
    uint8_t gap_pending;
    uint32_t end_us;

    /* Estado lido pelo hook. */
    volatile uint32_t active;
    volatile uint32_t start_us;
    nt_image_t image;             /* NT_POPUP_W x NT_POPUP_H */
    uint8_t icon[NT_ICON_BYTES];
} nt_overlay_t;

/* Posição e estado de um frame. */
typedef struct {
    int visible;
    int x, y;
    unsigned opacity;   /* 0 a NT_OPACITY_MAX */
} nt_overlay_frame_t;

/* Tempos padrão da seção 7. */
nt_timing_t nt_timing_default(void);

/* image_buf: NT_POPUP_BYTES bytes, de preferência estático. */
void nt_overlay_init(nt_overlay_t *ov, uint8_t *image_buf);

/* Enfileira um popup. Retorna 0, ou -1 se a fila estiver cheia (descartado). */
int nt_overlay_push(nt_overlay_t *ov, const nt_popup_content_t *c);

/* Avança a fila: encerra o popup que acabou e começa o próximo. */
void nt_overlay_service(nt_overlay_t *ov, uint32_t now_us);

/* Calcula o frame atual sem alterar nada. */
nt_overlay_frame_t nt_overlay_frame(const nt_overlay_t *ov, uint32_t now_us);

/* Desenha no framebuffer. Retorna pixels alterados, 0 se nada a desenhar. */
int nt_overlay_draw(const nt_overlay_t *ov, const nt_canvas_t *cv, uint32_t now_us);

/* Posição de repouso do popup na tela. */
void nt_overlay_rest_pos(int position, int *x, int *y);

/* Borda da tela em que a posição encosta (nt_popup_edge_t). */
int nt_overlay_edge(int position);

#ifdef __cplusplus
}
#endif

#endif /* NT_OVERLAY_H */
