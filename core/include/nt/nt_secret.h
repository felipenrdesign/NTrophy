/*
 * nt_secret.h - Segredos curtos (token do RA, Web API Key) cifrados com
 * AES-256-GCM para o PROFILE.BIN versão 2 (D-044).
 *
 * Chave: SHA-256("NTrophy PROFILE v2" || OpenPSID do console). O save copiado
 * para outro PSP não abre. Quem tiver o próprio console consegue abrir; a
 * proteção é contra cópia do cartão, não contra o dono do PSP.
 *
 * Bloco de 64 bytes: [0] = 1, nonce[12], tag[16], texto cifrado[35] (o texto
 * vai completado com zeros, sem revelar o tamanho). 64 zeros = vazio.
 */
#ifndef NT_SECRET_H
#define NT_SECRET_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_SECRET_BLOB 64
#define NT_SECRET_MAX  35   /* bytes do texto, sem o terminador */

void nt_secret_key(const uint8_t psid[16], uint8_t key[32]);

/* aad: rótulo do campo ("token", "key"). Texto vazio dá o bloco vazio. 0 ou -1 (grande demais). */
int nt_secret_seal(const uint8_t key[32], const uint8_t nonce[12], const char *aad,
                   const char *text, uint8_t blob[NT_SECRET_BLOB]);

/* 0 e out (com terminador), ou -1 se o bloco foi alterado ou a chave é outra. */
int nt_secret_open(const uint8_t key[32], const char *aad, const uint8_t blob[NT_SECRET_BLOB],
                   char out[NT_SECRET_MAX + 1]);

#ifdef __cplusplus
}
#endif

#endif /* NT_SECRET_H */
