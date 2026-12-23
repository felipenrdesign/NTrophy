/*
 * nt_profile.h - PROFILE.BIN (save do NTrophy), só do gerenciador e do pc_sync.
 * Formato em docs/FORMATOS.md. Tamanho fixo, versão e CRC.
 *
 *   "NTPF", versão u16, reservado u16, send u32, user[32], token[64], key[64], CRC32 u32
 *
 * Versão 1: token e key em texto (NUL no fim). Versão 2 (D-044): os dois
 * campos guardam um bloco cifrado de nt_secret.h (zeros = vazio).
 */
#ifndef NT_PROFILE_H
#define NT_PROFILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_PROFILE_SIZE    176u
#define NT_PROFILE_VERSION 2u

typedef struct {
    uint16_t version;      /* lido do arquivo; nt_profile_encode sempre grava 2 */
    int send;
    char user[32];
    uint8_t token[64];
    uint8_t key[64];
} nt_profile_t;

/* 0 se o arquivo é válido (tamanho, magia, versão 1 ou 2, CRC); -1 se não. */
int nt_profile_decode(const uint8_t *buf, size_t len, nt_profile_t *p);

/* Grava a versão 2. user é cortado em 31 bytes. */
void nt_profile_encode(const nt_profile_t *p, uint8_t out[NT_PROFILE_SIZE]);

#ifdef __cplusplus
}
#endif

#endif /* NT_PROFILE_H */
