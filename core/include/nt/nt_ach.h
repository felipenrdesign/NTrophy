/*
 * nt_ach.h - Avaliação das conquistas com o rc_runtime do rcheevos
 * (ESPECIFICACAO.md, seção 6).
 *
 * Portável: a plataforma fornece a leitura de memória (peek) e recebe os
 * desbloqueios (on_unlock). O plugin liga isso à RAM do PSP; os testes de
 * host, a uma RAM falsa.
 *
 * Contrato de memória: o rcheevos aloca com malloc ao ativar conquistas
 * (nt_ach_load). nt_ach_frame não aloca.
 */
#ifndef NT_ACH_H
#define NT_ACH_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_popup.h"
#include "nt/nt_set.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mapa de endereços do RA para o PSP (rcheevos src/rcheevos/consoleinfo.c:826-831). */
#define NT_PSP_RAM_BASE   0x08000000u
#define NT_PSP_RAM_32MB   0x02000000u   /* PSP-1000 */
#define NT_PSP_RAM_64MB   0x04000000u   /* demais modelos */

/*
 * Endereço do RA para deslocamento a partir de NT_PSP_RAM_BASE. As três
 * regiões do rcheevos (kernel, sistema e estendida) são contíguas, então o
 * deslocamento é o próprio endereço. Retorna 0 se [addr, addr + n) cabe na
 * RAM do modelo, -1 se não.
 */
int nt_ra_addr_ok(uint32_t addr, uint32_t n, uint32_t ram_size);

typedef struct {
    uint32_t id;
    uint16_t points;
    uint8_t tier;
    uint8_t earned;
    char title[NT_SET_TITLE_MAX];
    char badge[NT_SET_BADGE_MAX];
} nt_ach_info_t;

typedef struct nt_ach_engine nt_ach_engine_t;

/* Lê num_bytes (1 a 4) no endereço do RA, little-endian. */
typedef uint32_t (*nt_peek_t)(void *user, uint32_t address, uint32_t num_bytes);
/* Desbloqueio: a conquista a, ou a Platina (platinum = 1, a = NULL). */
typedef void (*nt_unlock_t)(void *user, const nt_ach_engine_t *e, const nt_ach_info_t *a, int platinum);
/* Mensagem para o log (sem quebra de linha). */
typedef void (*nt_ach_log_t)(void *user, const char *msg);

typedef struct {
    uint32_t loaded;         /* conquistas no .set */
    uint32_t already;        /* já conquistadas antes (não ativadas) */
    uint32_t active;         /* ativadas no rc_runtime */
    uint32_t rejected;       /* memaddr que o rcheevos recusou */
    uint32_t disabled;       /* desativadas em jogo (endereço inválido) */
    uint32_t user_off;       /* desligadas pelo usuário no config.ini (ach_off) */
    uint32_t too_long;       /* linhas do .set maiores que o buffer (em fluxo) */
    uint32_t unlocked;       /* desbloqueadas nesta sessão */
    uint32_t frames;
} nt_ach_stats_t;

struct nt_ach_engine {
    void *runtime;           /* rc_runtime_t, opaco para não expor o rcheevos */
    nt_set_game_t game;
    nt_ach_info_t *achs;
    uint32_t count;
    uint32_t cap;
    int platinum_done;
    nt_peek_t peek;
    nt_unlock_t on_unlock;
    nt_ach_log_t log;
    void *user;
    const uint32_t *off;     /* ach_off do config.ini; não são ativadas */
    uint32_t n_off;
    nt_ach_stats_t stats;
};

/*
 * Prepara o motor. runtime_mem: área para o rc_runtime_t, de
 * nt_ach_runtime_size() bytes. achs: tabela do chamador.
 */
size_t nt_ach_runtime_size(void);
void nt_ach_init(nt_ach_engine_t *e, void *runtime_mem, nt_ach_info_t *achs, uint32_t cap,
                 nt_peek_t peek, nt_unlock_t on_unlock, nt_ach_log_t log, void *user);

/*
 * Lê o .set (buf com len + 1 bytes, é alterado) e ativa as conquistas que
 * não estão em earned. Se todas já estão conquistadas e a Platina também
 * (platinum_earned), nada é ativado. Retorna 0, ou -1 se o .set for inválido.
 */
int nt_ach_load(nt_ach_engine_t *e, char *set_buf, size_t len,
                const uint32_t *earned, uint32_t n_earned, int platinum_earned);

/*
 * Igual a nt_ach_load, lendo o .set em fluxo (nt_set_parse_stream) com o
 * buffer de linha line, de cap bytes. Retorna 0, ou -1 se o .set for inválido.
 */
int nt_ach_load_stream(nt_ach_engine_t *e, nt_read_fn read, void *rd, char *line, size_t cap,
                       const uint32_t *earned, uint32_t n_earned, int platinum_earned);

/*
 * Conquistas que o usuário desligou (config.ini, ach_off). Chamar antes de
 * carregar. Não são ativadas e não contam para a Platina. A lista precisa
 * durar até o fim do carregamento.
 */
void nt_ach_set_off(nt_ach_engine_t *e, const uint32_t *ids, uint32_t n);

/* Avalia um quadro. */
void nt_ach_frame(nt_ach_engine_t *e);

/* Libera o que o rcheevos alocou. */
void nt_ach_shutdown(nt_ach_engine_t *e);

/* Conquistas conquistadas (antes ou agora) e total. */
void nt_ach_progress(const nt_ach_engine_t *e, uint32_t *earned, uint32_t *total);

#ifdef __cplusplus
}
#endif

#endif /* NT_ACH_H */
