/* hook.h - Hook de sceDisplaySetFrameBuf que desenha o overlay. */
#ifndef NT_PLUGIN_HOOK_H
#define NT_PLUGIN_HOOK_H

#include <stdint.h>

#include "nt/nt_overlay.h"

/* Estatísticas do desenho, escritas pelo hook e lidas pela thread. */
typedef struct {
    volatile uint32_t calls;      /* todas as chamadas do jogo, com ou sem popup */
    volatile uint32_t frames;     /* quadros com popup desenhado */
    volatile uint32_t sum_us;
    volatile uint32_t max_us;
    volatile uint32_t ge_wait_sum_us;   /* espera pelo GE antes de desenhar */
    volatile uint32_t repairs;          /* redesenhos no meio do quadro (modo vblank) */
    volatile uint32_t ge_end_back;      /* modo 4: fim do GE num buffer de troca */
    volatile uint32_t ge_end_screen;    /* modo 4: fim do GE, desenho no buffer em tela */
    volatile uint32_t hud_passes;       /* modo HUD: passadas de desenho */
    volatile uint32_t hud_pixels;       /* modo HUD: pixels redesenhados (o jogo tinha apagado) */
    volatile uint32_t hc_start_sum;     /* modo HUD: linha de varredura no início da 1ª passada */
    volatile uint32_t hc_end_sum;       /* ... e no fim */
    volatile uint32_t hc_end_max;
    volatile uint32_t hc_samples;
    volatile uint32_t skipped;    /* quadros com framebuffer recusado */
    volatile uint32_t last_addr;
    volatile uint32_t last_stride;
    volatile uint32_t last_fmt;
    volatile uint32_t last_sync;
} nt_draw_stats_t;

extern nt_draw_stats_t g_draw_stats;

/* Modos de desenho em teste (docs/DECISOES.md, D-017). */
enum {
    NT_DRAW_FRAME    = 0,   /* no hook de troca de buffer, sem esperar o GE */
    NT_DRAW_FRAME_GE = 1,   /* no hook, esperando o GE terminar */
    NT_DRAW_VBLANK   = 2,   /* numa thread, no início do vblank, no buffer em tela */
    NT_DRAW_GE_END   = 3,   /* quando o jogo espera o GE terminar o quadro */
    NT_DRAW_AUTO     = 4,   /* vblank se o jogo troca de buffer; GE ou HUD se não */
    NT_DRAW_HUD      = 5,   /* buffer único: vblank e fim do quadro, com marcas */
    NT_DRAW_GPU      = 6,   /* buffer único: o GE desenha, logo depois do quadro do jogo */
    NT_DRAW_MODES    = 7
};
extern volatile int g_draw_mode;
/* Modo automático: 1 = jogo com troca de buffer (desenho no vblank). */
extern volatile int g_auto_swap;
/* Modo automático: 1 = jogo espera o GE com frequência (desenho pelo GE). */
extern volatile int g_auto_sync;

/* 1 quando o jogo está fechando (hook de sceKernelExitGame). */
extern volatile int g_stopping;
/* 1 se o hook de saída foi instalado. */
extern int g_exit_hook_ok;
/* 1 se os hooks de sceGeDrawSync e sceGeListSync foram instalados. */
extern int g_ge_hook_ok;

/* Thread do modo vblank (criada pelo plugin com prioridade alta). */
int nt_vblank_thread(unsigned int args, void *argp);

/*
 * Instala o hook. ov deve continuar válido enquanto o plugin existir.
 * Retorna 0, -1 se a função não foi achada.
 */
int nt_hook_install(const nt_overlay_t *ov);

/* Zera as estatísticas de desenho, menos calls e last_* (thread do plugin). */
void nt_hook_reset_stats(void);

#endif /* NT_PLUGIN_HOOK_H */
