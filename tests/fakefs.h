/*
 * fakefs.h - Sistema de arquivos em memória para os testes de host, com
 * injeção de queda de energia.
 *
 * Imita o FAT do Memory Stick no que importa para o NTrophy: renomear para
 * um nome que já existe falha, renomear e apagar são atômicos, e uma escrita
 * interrompida deixa o arquivo com só parte dos bytes.
 */
#ifndef NT_FAKEFS_H
#define NT_FAKEFS_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_platform.h"

#define FAKEFS_FILES     16
#define FAKEFS_NAME      128
#define FAKEFS_FILE_MAX  (512 * 1024)
#define FAKEFS_HANDLES   8

typedef struct {
    int used;
    char name[FAKEFS_NAME];
    uint8_t *data;
    size_t size;
} fakefs_file_t;

typedef struct {
    int used;
    int file;        /* índice em files */
    size_t pos;
    uint32_t mode;
} fakefs_handle_t;

typedef struct {
    fakefs_file_t files[FAKEFS_FILES];
    fakefs_handle_t handles[FAKEFS_HANDLES];
    /* Queda de energia: na operação de número crash_at (a partir de 1), a
     * operação para no meio (escrita grava metade) e todas as seguintes
     * falham. 0 = nunca. */
    long crash_at;
    long ops;
    int crashed;
    /* Disco cheio: escritas falham depois de tantos bytes. -1 = sem limite. */
    long space_left;
    int read_only;
} fakefs_t;

void fakefs_init(fakefs_t *fs);
void fakefs_free(fakefs_t *fs);

/* "Religa" o PSP: fecha os handles e desliga a falha, mantendo os arquivos. */
void fakefs_reboot(fakefs_t *fs);

/* Cópia profunda (para repetir o mesmo cenário com falhas diferentes). */
void fakefs_copy(fakefs_t *dst, const fakefs_t *src);

/* Acesso direto para montar cenários e conferir resultados. */
int  fakefs_put(fakefs_t *fs, const char *name, const void *data, size_t size);
const uint8_t *fakefs_get(const fakefs_t *fs, const char *name, size_t *size);
int  fakefs_exists(const fakefs_t *fs, const char *name);
void fakefs_del(fakefs_t *fs, const char *name);

/* nt_platform_t que usa este fs. */
void fakefs_platform(fakefs_t *fs, nt_platform_t *p);

#endif /* NT_FAKEFS_H */
