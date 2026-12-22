/*
 * nt_trophy.h - Registro de troféu e formato TROPHY.BIN (ESPECIFICACAO.md,
 * seção 8; bytes em docs/FORMATOS.md).
 *
 * TROPHY.BIN, little-endian:
 *   cabeçalho (16 bytes): "NTRP", versão u16, flags u16 (reservado, 0 na
 *                         versão 1), quantidade u32, CRC32 do corpo u32
 *   corpo: quantidade x registro de 28 bytes
 *   registro: game_id u32, ach_id u32, unlock_rtc u64, session_id u32,
 *             points u16, tier u8, flags u8, CRC32 dos 24 bytes anteriores u32
 */
#ifndef NT_TROPHY_H
#define NT_TROPHY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_TROPHY_MAGIC        "NTRP"
#define NT_TROPHY_VERSION      1u
#define NT_TROPHY_HEADER_SIZE  16u
#define NT_TROPHY_RECORD_SIZE  28u
#define NT_TROPHY_MAX_RECORDS  16384u   /* cerca de 450 KB; limite de segurança do parser */

/* ach_id 0 = troféu de Platina do jogo. */
#define NT_ACH_PLATINUM 0u

/*
 * Conquista de aviso que o servidor do RA põe no conjunto quando não
 * reconhece o emulador (rcheevos src/rc_client.c:25,
 * RC_CLIENT_ACHIEVEMENT_WARNING_ID). Ela dispara no primeiro quadro e nunca
 * vira troféu (docs/DECISOES.md, D-038).
 */
#define NT_RA_WARNING_ID 101000001u

/* Bits de flags do registro. */
enum {
    NT_TF_SYNCED        = 1u << 0,   /* enviado ao RA */
    NT_TF_ASSISTED      = 1u << 1,   /* desbloqueado com cheat ativo: nunca enviar */
    NT_TF_REJECTED      = 1u << 2,   /* recusado em definitivo pelo servidor */
    NT_TF_CLOCK_SUSPECT = 1u << 3    /* relógio do PSP mudou entre sessão e desbloqueio */
};
#define NT_TF_KNOWN 0x0Fu

typedef struct {
    uint32_t game_id;
    uint32_t ach_id;
    uint64_t unlock_rtc;    /* segundos do RTC do PSP */
    uint32_t session_id;
    uint16_t points;
    uint8_t  tier;          /* nt_tier_t: 0 bronze, 1 prata, 2 ouro, 3 platina */
    uint8_t  flags;         /* NT_TF_* */
} nt_trophy_rec_t;

typedef enum {
    NT_OK = 0,
    NT_E_SHORT = -1,        /* arquivo menor que o cabeçalho */
    NT_E_MAGIC = -2,
    NT_E_VERSION = -3,      /* versão desconhecida (nova demais ou inválida) */
    NT_E_SIZE = -4,         /* tamanho não bate com a quantidade de registros */
    NT_E_CRC_BODY = -5,
    NT_E_CRC_RECORD = -6,
    NT_E_FIELD = -7,        /* tier ou flags fora do intervalo */
    NT_E_DUPLICATE = -8,    /* mesma chave (game_id, ach_id) duas vezes */
    NT_E_CAPACITY = -9,     /* mais registros que o espaço do chamador ou o limite */
    NT_E_IO = -10,
    NT_E_ARG = -11
} nt_err_t;

/* Tamanho do arquivo para count registros. */
static inline size_t nt_trophy_file_size(uint32_t count)
{
    return NT_TROPHY_HEADER_SIZE + (size_t)count * NT_TROPHY_RECORD_SIZE;
}

/* Grava o arquivo em out. Retorna os bytes escritos, ou < 0 (nt_err_t). */
long nt_trophy_encode(const nt_trophy_rec_t *recs, uint32_t count, uint8_t *out, size_t out_size);

/*
 * Lê e valida o arquivo inteiro: magic, versão, tamanho exato, CRC do corpo,
 * CRC de cada registro, campos e chaves duplicadas. Só preenche out se tudo
 * estiver válido. out pode ser NULL com max 0 para só validar.
 */
nt_err_t nt_trophy_decode(const uint8_t *buf, size_t len,
                          nt_trophy_rec_t *out, uint32_t max, uint32_t *count);

/* Índice do registro com a chave, ou -1. */
long nt_trophy_find(const nt_trophy_rec_t *recs, uint32_t count, uint32_t game_id, uint32_t ach_id);

/* Texto curto do erro, para log. */
const char *nt_err_str(nt_err_t e);

#ifdef __cplusplus
}
#endif

#endif /* NT_TROPHY_H */
