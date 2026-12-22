/*
 * nt_sfo.h - Leitor de PARAM.SFO (save data e jogos do PSP).
 *
 * Layout (little-endian), o mesmo que o ARK-4 lê em
 * core/systemctrl/src/sctrl.c (sctrlGetSfoPARAM):
 *   cabeçalho 20 bytes: magic "\0PSF", versão u32, deslocamento da tabela de
 *     nomes u32, deslocamento dos dados u32, quantidade u32
 *   entradas de 16 bytes: deslocamento do nome u16, formato u16 (0x0204
 *     texto UTF-8, 0x0404 inteiro u32, 0x0004 binário), tamanho usado u32,
 *     tamanho reservado u32, deslocamento do valor u32
 */
#ifndef NT_SFO_H
#define NT_SFO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Tamanho máximo aceito. O PARAM.SFO de um save tem cerca de 4,8 KB, porque
 * SAVEDATA_FILE_LIST reserva 99 entradas de 32 bytes (PPSSPP
 * Core/Dialog/SavedataParam.cpp:52-53).
 */
#define NT_SFO_MAX_SIZE  (16 * 1024)

#define NT_SFO_FMT_UTF8  0x0204u
#define NT_SFO_FMT_INT   0x0404u
#define NT_SFO_FMT_BIN   0x0004u

/*
 * Copia o valor de texto de key em out (UTF-8, terminado em zero, cortado
 * em fronteira de caractere). Retorna 0, ou -1 se o arquivo for inválido,
 * a chave não existir ou não for texto.
 */
int nt_sfo_get_str(const uint8_t *sfo, size_t len, const char *key, char *out, size_t out_size);

/* Valor inteiro de key. Retorna 0 ou -1. */
int nt_sfo_get_u32(const uint8_t *sfo, size_t len, const char *key, uint32_t *out);

#ifdef __cplusplus
}
#endif

#endif /* NT_SFO_H */
