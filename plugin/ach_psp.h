/* ach_psp.h - Detecção de conquistas no PSP (M3): jogo, conjunto, RAM e journal. */
#ifndef NT_PLUGIN_ACH_PSP_H
#define NT_PLUGIN_ACH_PSP_H

#include <stdint.h>

#include "nt/nt_overlay.h"

/*
 * Identifica o jogo, carrega index.dat, o .set e as conquistas já obtidas,
 * e ativa o rc_runtime. Grava cada passo no log. Retorna 1 se há conquistas
 * para avaliar, 0 se o plugin fica dormente neste jogo.
 */
int nt_ach_start(int model, nt_overlay_t *ov, const char *dev);

/* Avalia um quadro (thread principal, logo depois do vblank). */
void nt_ach_tick(void);

/* Idioma do popup no config.ini (nt_lang_t); português até ler o arquivo. */
int nt_ach_lang(void);

/* Grava no log, a cada 60 s, o custo médio e máximo da avaliação. */
void nt_ach_log_periodic(void);

/* Popup de teste (L + R + baixo): entrada com game_id 0 no journal. */
void nt_ach_test_entry(uint8_t tier, uint16_t points);

/* Diretório base (ms0: ou ef0:) escolhido pelo log. */
const char *nt_dev(void);

#endif /* NT_PLUGIN_ACH_PSP_H */
