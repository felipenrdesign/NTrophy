/*
 * nt_crc32.h - CRC32 (IEEE 802.3, polinômio refletido 0xEDB88320).
 *
 * Mesmo algoritmo de zlib e de binascii.crc32 do Python, para que o
 * tools/pc_sync valide os arquivos gerados no PSP. Usado em TROPHY.BIN e
 * journal.bin (ESPECIFICACAO.md, seção 8).
 */
#ifndef NT_CRC32_H
#define NT_CRC32_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CRC de um bloco inteiro. */
uint32_t nt_crc32(const void *data, size_t len);

/*
 * CRC incremental: comece com crc = 0 e passe o resultado anterior.
 * nt_crc32_update(nt_crc32_update(0, a, n), b, m) == nt_crc32(a||b).
 */
uint32_t nt_crc32_update(uint32_t crc, const void *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NT_CRC32_H */
