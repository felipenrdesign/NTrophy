/*
 * nt_popup.h - Composição do popup de troféu (ESPECIFICACAO.md, seção 7).
 *
 * O popup é composto uma vez por troféu numa imagem RGBA pré-multiplicada de
 * NT_POPUP_W x NT_POPUP_H, fora do hook de vídeo. A cada frame o hook só
 * mistura essa imagem no framebuffer (nt_canvas_blend).
 */
#ifndef NT_POPUP_H_INCLUDED
#define NT_POPUP_H_INCLUDED

#include <stdint.h>

#include "nt/nt_pixel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_POPUP_W      236
#define NT_POPUP_H      44
#define NT_POPUP_BYTES  (NT_POPUP_W * NT_POPUP_H * 4)
#define NT_ICON_SIZE    36
#define NT_ICON_BYTES   (NT_ICON_SIZE * NT_ICON_SIZE * 4)

#define NT_TITLE_MAX    96   /* bytes UTF-8, com o terminador */
#define NT_BADGE_MAX    16

typedef enum {
    NT_TIER_BRONZE   = 0,
    NT_TIER_SILVER   = 1,
    NT_TIER_GOLD     = 2,
    NT_TIER_PLATINUM = 3
} nt_tier_t;

typedef enum {
    NT_LANG_PT = 0,
    NT_LANG_EN = 1
} nt_lang_t;

typedef enum {
    NT_POPUP_TROPHY   = 0,   /* título da conquista, "Troféu desbloqueado · N pts" */
    NT_POPUP_PLATINUM = 1    /* "Platina conquistada", nome do jogo */
} nt_popup_kind_t;

typedef struct {
    uint8_t  kind;                 /* nt_popup_kind_t */
    uint8_t  tier;                 /* nt_tier_t */
    uint8_t  lang;                 /* nt_lang_t */
    uint16_t points;
    char     title[NT_TITLE_MAX];  /* conquista (troféu) ou jogo (platina), UTF-8 */
    char     badge[NT_BADGE_MAX];  /* nome do ícone em icons/<badge>.raw; vazio = sem ícone */
} nt_popup_content_t;

/* Pontos do RA para tier: até 9 bronze, 10 a 24 prata, 25 ou mais ouro. */
nt_tier_t nt_tier_from_points(unsigned points);

/* Cor do tier em 0x00BBGGRR. */
uint32_t nt_tier_color(nt_tier_t tier);

/*
 * Compõe o popup em dst (deve ter NT_POPUP_W x NT_POPUP_H).
 * icon: RGBA8888 não pré-multiplicado, NT_ICON_SIZE x NT_ICON_SIZE, ou NULL
 * para o ícone padrão (troféu do tier sobre fundo neutro).
 */
void nt_popup_compose(nt_image_t *dst, const nt_popup_content_t *c, const uint8_t *icon);

#ifdef __cplusplus
}
#endif

#endif /* NT_POPUP_H_INCLUDED */
