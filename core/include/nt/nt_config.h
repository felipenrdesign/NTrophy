/*
 * nt_config.h - config.ini (PSP/COMMON/NTROPHY), lido pelo plugin e escrito
 * pelo gerenciador (ESPECIFICACAO.md, RF-10; formato em docs/FORMATOS.md).
 *
 * Uma chave por linha, "chave=valor". Linhas vazias, com '#' e chaves
 * desconhecidas são ignoradas. Fim de linha LF ou CRLF.
 *   position=0..3        canto do popup (nt_position_t)
 *   lang=pt | en         idioma do popup
 *   duration=2..10       segundos que o popup fica parado na tela
 *   off=<serial>         jogo desligado (o plugin fica dormente); repetível
 *   ach_off=<id>         conquista desligada (falso positivo); repetível
 */
#ifndef NT_CONFIG_H
#define NT_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_CONFIG_ACH_OFF_MAX  64
#define NT_CONFIG_DURATION_MIN 2u
#define NT_CONFIG_DURATION_MAX 10u
#define NT_CONFIG_DURATION_DEF 4u

typedef struct {
    int position;                 /* nt_position_t; padrão 0 */
    int lang;                     /* nt_lang_t; padrão português */
    uint32_t duration_s;          /* padrão 4 */
    int game_off;                 /* 1 se o serial pedido está em off= */
    uint32_t ach_off[NT_CONFIG_ACH_OFF_MAX];
    uint32_t n_ach_off;           /* além do máximo, as demais são ignoradas */
} nt_config_t;

/* Valores padrão. */
void nt_config_defaults(nt_config_t *c);

/*
 * Lê o config.ini (buf com len bytes, não é alterado) por cima de c.
 * serial: jogo atual, para off= (pode ser NULL). Valores inválidos mantêm o
 * que já estava em c.
 */
void nt_config_parse(const char *buf, size_t len, const char *serial, nt_config_t *c);

#ifdef __cplusplus
}
#endif

#endif /* NT_CONFIG_H */
