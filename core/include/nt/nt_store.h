/*
 * nt_store.h - Incorporação do journal ao TROPHY.BIN, com gravação segura e
 * recuperação (ESPECIFICACAO.md, seção 8, "Regras de integridade").
 *
 * Arquivos:
 *   <save_dir>/TROPHY.BIN   fonte oficial
 *   <save_dir>/TROPHY.TMP   gravação em andamento
 *   <save_dir>/TROPHY.BAK   versão anterior
 *   <common_dir>/journal.bin  desbloqueios novos (plugin)
 *   <common_dir>/journal.old  journal da última incorporação
 *
 * Gravação: TMP, releitura e validação do CRC, BIN -> BAK, TMP -> BIN.
 * Leitura: BIN; se inválido, TMP; se inválido, BAK + journal.old; se também
 * inválido, só journal.old. Em todo caso o journal.bin é incorporado depois.
 * Toda E/S passa por nt_platform_t; sem alocação (buffers do chamador).
 */
#ifndef NT_STORE_H
#define NT_STORE_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_journal.h"
#include "nt/nt_platform.h"
#include "nt/nt_trophy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_PATH_MAX 128

typedef struct {
    nt_trophy_rec_t *recs;
    uint32_t count;
    uint32_t cap;
} nt_trophy_set_t;

typedef struct {
    uint32_t added;          /* troféus novos */
    uint32_t duplicates;     /* já existiam */
    uint32_t updated;        /* duplicado mais antigo que o existente: horário corrigido */
    uint32_t test_ignored;   /* game_id 0 (teste do plugin) e aviso do RA */
    uint32_t full;           /* descartados por falta de espaço */
    uint32_t clock_suspect;  /* marcados com relógio suspeito */
    uint32_t assisted;       /* marcados como assistidos por cheat */
    nt_journal_stats_t journal;
} nt_merge_stats_t;

/*
 * Incorpora o journal ao conjunto. Idempotente: a chave é (game_id, ach_id)
 * e incorporar o mesmo journal de novo não muda nada.
 *
 * Regras:
 *  - duplicado: fica o registro existente; se o do journal é mais antigo e o
 *    existente ainda não foi sincronizado, o horário e a sessão do journal
 *    valem (vale o mais antigo);
 *  - sessão com cheats: o troféu vira assistido;
 *  - RTC e tempo monotônico da sessão divergem mais de 120 s até o
 *    desbloqueio: relógio suspeito.
 */
nt_merge_stats_t nt_merge_journal(nt_trophy_set_t *set, const uint8_t *journal, size_t len);

/* Diferença máxima entre RTC e tempo monotônico dentro de uma sessão. */
#define NT_CLOCK_TOLERANCE_S 120

/*
 * Conquistas já obtidas de um jogo, para o plugin não ativar de novo: lê o
 * TROPHY.BIN (só registros com CRC válido, sem exigir o arquivo inteiro
 * válido) e o journal. Acumula: out já tem n_in ids e *platinum só é ligado,
 * nunca desligado, para dar para ler o TROPHY.BIN em blocos (cada bloco com
 * o cabeçalho de 16 bytes na frente). Retorna o novo total de ids.
 * Duplicados aparecem uma vez.
 */
uint32_t nt_collect_earned(const uint8_t *trophy, size_t trophy_len,
                           const uint8_t *journal, size_t journal_len,
                           uint32_t game_id, uint32_t *out, uint32_t n_in, uint32_t cap,
                           int *platinum);

typedef enum {
    NT_SRC_EMPTY = 0,     /* nenhum arquivo: primeira execução */
    NT_SRC_MAIN,          /* TROPHY.BIN */
    NT_SRC_TMP,           /* TROPHY.TMP (gravação interrompida depois de validada) */
    NT_SRC_BAK,           /* TROPHY.BAK + journal.old */
    NT_SRC_REBUILT        /* só journal.old: BIN, TMP e BAK inválidos */
} nt_store_source_t;

typedef struct {
    const nt_platform_t *plat;
    char save_dir[NT_PATH_MAX];
    char common_dir[NT_PATH_MAX];
    uint8_t *buf;            /* área de trabalho: maior arquivo lido ou gravado */
    size_t buf_size;
    nt_trophy_set_t set;
} nt_store_t;

typedef struct {
    nt_store_source_t source;
    nt_err_t main_error;     /* motivo da falha do TROPHY.BIN, se houve */
    int saved;               /* 1 se o TROPHY.BIN foi gravado */
    int journal_rotated;     /* 1 se journal.bin virou journal.old */
    nt_merge_stats_t merge;  /* do journal.bin */
    nt_merge_stats_t recovery; /* do journal.old, na recuperação */
} nt_store_report_t;

/* Prepara o store. Retorna NT_E_ARG se algo faltar ou um caminho for longo demais. */
nt_err_t nt_store_init(nt_store_t *st, const nt_platform_t *plat,
                       const char *save_dir, const char *common_dir,
                       uint8_t *buf, size_t buf_size,
                       nt_trophy_rec_t *recs, uint32_t cap);

/* Carrega o conjunto com a recuperação descrita acima. Não grava nada. */
nt_err_t nt_store_load(nt_store_t *st, nt_store_report_t *rep);

/* Grava o conjunto atual com TMP, validação, BAK e renomeação. */
nt_err_t nt_store_save(nt_store_t *st);

/*
 * Fluxo completo do gerenciador ao abrir: carrega, incorpora o journal.bin,
 * grava se algo mudou ou se houve recuperação e move o journal.bin para
 * journal.old.
 */
nt_err_t nt_store_incorporate(nt_store_t *st, nt_store_report_t *rep);

#ifdef __cplusplus
}
#endif

#endif /* NT_STORE_H */
