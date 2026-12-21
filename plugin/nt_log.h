/*
 * nt_log.h - Log do plugin em PSP/COMMON/NTROPHY/ntrophy.log.
 *
 * Só para a thread do plugin, nunca para o hook de vídeo (faz I/O).
 * Sem libc: as linhas são montadas com nt_line_*.
 */
#ifndef NT_PLUGIN_LOG_H
#define NT_PLUGIN_LOG_H

#include <stdint.h>

#define NT_LOG_MAX_BYTES (64 * 1024)

typedef struct {
    char buf[256];
    int len;
} nt_line_t;

void nt_line_start(nt_line_t *l);
void nt_line_str(nt_line_t *l, const char *s);
void nt_line_uint(nt_line_t *l, uint32_t v);
void nt_line_hex(nt_line_t *l, uint32_t v);

/* Escolhe o dispositivo (ms0: ou ef0:), cria as pastas e trunca o log se
 * passar de NT_LOG_MAX_BYTES. Retorna 0 se o log está gravável. */
int nt_log_open(int model);

/* Dispositivo escolhido ("ms0:" ou "ef0:"). */
const char *nt_log_dev(void);

/* Acrescenta a linha com \r\n. Abre e fecha o arquivo a cada chamada. */
void nt_log_write(nt_line_t *l);

#endif /* NT_PLUGIN_LOG_H */
