/*
 * ge_draw.h - Desenho do popup pelo GE (docs/DECISOES.md, D-024).
 *
 * O popup é um sprite texturizado com mistura pré-multiplicada. A lista do
 * GE leva um contexto próprio: o driver salva o estado do GE no início e
 * restaura no fim, então o jogo não vê nenhuma mudança de estado.
 */
#ifndef NT_PLUGIN_GE_DRAW_H
#define NT_PLUGIN_GE_DRAW_H

#include <stdint.h>

#include "nt/nt_overlay.h"

typedef struct {
    volatile uint32_t enqueued;     /* listas enviadas */
    volatile uint32_t busy;         /* tentativas com a lista anterior ainda no GE */
    volatile uint32_t unchanged;    /* tentativas puladas: o jogo não redesenhou o popup */
    volatile uint32_t errors;       /* sceGeListEnQueue falhou */
    volatile uint32_t last_error;
    volatile uint32_t not_vram;     /* buffer em tela fora da VRAM: GE não desenha ali */
    volatile uint32_t probes;       /* pixels de controle do popup atual */
} nt_ge_stats_t;

extern nt_ge_stats_t g_ge_stats;

/* Diagnóstico em passos (D-026). ASK: pede log; GO: liberado; SENT; DONE. */
enum {
    NT_GE_STEP_IDLE = 0,
    NT_GE_STEP_NOOP_ASK, NT_GE_STEP_NOOP_GO, NT_GE_STEP_NOOP_SENT, NT_GE_STEP_NOOP_DONE,
    NT_GE_STEP_DRAW_ASK, NT_GE_STEP_DRAW_GO, NT_GE_STEP_DRAW_SENT, NT_GE_STEP_DRAW_DONE,
    NT_GE_STEP_FAILED
};
extern volatile int g_ge_step;
extern volatile int g_ge_result;   /* retorno do último sceGeListEnQueue do passo */

/* Registra os callbacks do GE. Chamar uma vez, da thread do plugin. */
int nt_ge_init(void);

/* Chamar quando um popup novo começa (imagem recém-composta). */
void nt_ge_new_popup(const nt_overlay_t *ov);

/*
 * Tenta desenhar o quadro f no buffer em tela pelo GE. Só envia a lista se
 * a anterior terminou e o jogo redesenhou a área do popup desde o último
 * desenho. Retorna 1 se enviou, 0 se pulou, < 0 em erro.
 */
int nt_ge_try_draw(const nt_overlay_t *ov, const nt_overlay_frame_t *f);

void nt_ge_reset_stats(void);

#endif /* NT_PLUGIN_GE_DRAW_H */
