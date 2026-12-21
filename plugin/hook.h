/* hook.h - Desenho do popup no jogo e hooks de vídeo e de saída. */
#ifndef NT_PLUGIN_HOOK_H
#define NT_PLUGIN_HOOK_H

#include <stdint.h>

#include "nt/nt_overlay.h"

/* Estatísticas do desenho, escritas pela thread de desenho e lidas pela principal. */
typedef struct {
    volatile uint32_t calls;        /* trocas de buffer do jogo (sceDisplaySetFrameBuf) */
    volatile uint32_t frames;       /* desenhos com pixels alterados */
    volatile uint32_t sum_us;
    volatile uint32_t max_us;
    volatile uint32_t skipped;      /* framebuffer recusado */
    volatile uint32_t repairs;      /* troca de buffer: redesenhos no meio do quadro */
    volatile uint32_t passes;       /* buffer único: passadas de desenho */
    volatile uint32_t pixels;       /* buffer único: pixels redesenhados */
    volatile uint32_t hc_start_sum; /* buffer único: linha de varredura no início da 1ª passada */
    volatile uint32_t hc_end_sum;   /* ... e no fim */
    volatile uint32_t hc_end_max;
    volatile uint32_t hc_samples;
    volatile uint32_t last_addr;
    volatile uint32_t last_stride;
    volatile uint32_t last_fmt;
    volatile uint32_t last_sync;
} nt_draw_stats_t;

extern nt_draw_stats_t g_draw_stats;

/* 1 quando o jogo está fechando (hook de sceKernelExitGame). */
extern volatile int g_stopping;
/* 1 = o jogo troca de buffer a cada quadro; 0 = buffer único. */
extern volatile int g_swap_mode;
/* 1 se o hook de saída foi instalado. */
extern int g_exit_hook_ok;

/* Instala os hooks. ov deve continuar válido. Retorna 0, ou -1 sem o hook de vídeo. */
int nt_hook_install(const nt_overlay_t *ov);

/* Thread de desenho (criada pelo plugin com prioridade alta). */
int nt_vblank_thread(unsigned int args, void *argp);

/* Zera as estatísticas de desenho, menos calls e last_*. */
void nt_hook_reset_stats(void);

#endif /* NT_PLUGIN_HOOK_H */
