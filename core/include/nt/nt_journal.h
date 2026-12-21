/*
 * nt_journal.h - journal.bin, escrito pelo plugin (ESPECIFICACAO.md, seção 8;
 * bytes em docs/FORMATOS.md).
 *
 * O arquivo é uma sequência de entradas, só acrescentadas:
 *   marcador u16 = 0x4A4E ("NJ"), versão u8, tipo u8, tamanho do payload u16,
 *   payload, CRC32 de tudo o que vem antes na entrada (u32).
 * Uma escrita interrompida invalida só a última entrada. O leitor ignora
 * entradas inválidas e procura o próximo marcador byte a byte.
 */
#ifndef NT_JOURNAL_H
#define NT_JOURNAL_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_trophy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NT_JOURNAL_MARKER   0x4A4Eu
#define NT_JOURNAL_VERSION  1u
#define NT_JOURNAL_HEAD     6u    /* marcador, versão, tipo, tamanho */
#define NT_JOURNAL_CRC      4u

enum {
    NT_JE_SESSION = 1,
    NT_JE_TROPHY  = 2,
    NT_JE_GAME    = 3    /* jogo identificado pelo hash: o gerenciador põe no index.dat */
};

#define NT_JE_SESSION_PAYLOAD 28u
#define NT_JE_TROPHY_PAYLOAD  32u
#define NT_JE_GAME_PAYLOAD    52u   /* serial[16], hash[32] (hex sem terminador), game_id u32 */
#define NT_JE_MAX_SIZE        (NT_JOURNAL_HEAD + NT_JE_GAME_PAYLOAD + NT_JOURNAL_CRC)

/* Bits de flags da sessão. */
enum {
    NT_SF_CHEATS = 1u << 0   /* módulo de cheats carregado: desbloqueios são assistidos */
};

/* Início de uma sessão de jogo. */
typedef struct {
    uint32_t session_id;
    uint32_t game_id;
    uint64_t rtc;        /* segundos do RTC no início */
    uint64_t mono_us;    /* tempo monotônico desde o boot, em µs */
    uint32_t flags;      /* NT_SF_* */
} nt_je_session_t;

/* Desbloqueio. */
typedef struct {
    nt_trophy_rec_t rec;
    uint64_t mono_us;    /* tempo monotônico no desbloqueio */
} nt_je_trophy_t;

/* Jogo identificado pelo plugin via hash do RA. */
typedef struct {
    char serial[16];     /* terminado em 0 */
    char hash[33];       /* 32 dígitos hex minúsculos + 0 */
    uint32_t game_id;
} nt_je_game_t;

size_t nt_journal_encode_game(const nt_je_game_t *g, uint8_t *out, size_t out_size);

/* Codifica uma entrada em out. Retornam os bytes escritos, ou 0 se não couber. */
size_t nt_journal_encode_session(const nt_je_session_t *s, uint8_t *out, size_t out_size);
size_t nt_journal_encode_trophy(const nt_je_trophy_t *t, uint8_t *out, size_t out_size);

/* Visitante chamado para cada entrada válida, na ordem do arquivo. */
typedef struct {
    void (*on_session)(void *user, const nt_je_session_t *s);
    void (*on_trophy)(void *user, const nt_je_trophy_t *t);
    void *user;
    void (*on_game)(void *user, const nt_je_game_t *g);   /* opcional; último para inicializadores antigos */
} nt_journal_visitor_t;

typedef struct {
    uint32_t sessions;
    uint32_t trophies;
    uint32_t games;
    uint32_t skipped_bytes;   /* bytes ignorados por estarem corrompidos ou truncados */
    uint32_t bad_entries;     /* marcadores encontrados com entrada inválida */
    uint32_t unknown;         /* entradas válidas de versão ou tipo desconhecidos */
} nt_journal_stats_t;

/* Percorre o journal inteiro. Nunca falha: dados ruins só contam nas estatísticas. */
nt_journal_stats_t nt_journal_scan(const uint8_t *buf, size_t len, const nt_journal_visitor_t *v);

#ifdef __cplusplus
}
#endif

#endif /* NT_JOURNAL_H */
