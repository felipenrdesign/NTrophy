/*
 * nt_platform.h - Interface entre o núcleo portável (core/) e a plataforma.
 *
 * Regra de ouro (ESPECIFICACAO.md, seção 5): nada em core/ inclui header do
 * pspsdk. Tempo, arquivos, memória e log entram por esta struct de callbacks.
 * O plugin, o gerenciador e os testes de host fornecem cada um a sua.
 *
 * Esta é a versão inicial (M0). Novos campos entram no final da struct e
 * incrementam NT_PLATFORM_ABI.
 */
#ifndef NT_PLATFORM_H
#define NT_PLATFORM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_PLATFORM_ABI 1

/* Modos de abertura de arquivo (independentes de plataforma). */
enum {
    NT_FILE_READ   = 1u << 0,
    NT_FILE_WRITE  = 1u << 1,
    NT_FILE_CREATE = 1u << 2,
    NT_FILE_APPEND = 1u << 3,
    NT_FILE_TRUNC  = 1u << 4
};

/* Níveis de log. */
typedef enum {
    NT_LOG_ERROR = 0,
    NT_LOG_WARN  = 1,
    NT_LOG_INFO  = 2,
    NT_LOG_DEBUG = 3
} nt_log_level_t;

/* Handle de arquivo opaco; negativo indica erro. */
typedef int32_t nt_file_t;

typedef struct nt_platform {
    uint32_t abi;   /* deve ser NT_PLATFORM_ABI */
    void *user;     /* contexto da plataforma, repassado a cada callback */

    /* Tempo monotônico em microssegundos (no PSP: sceKernelGetSystemTimeLow). */
    uint32_t (*time_us)(void *user);
    /* Relógio de parede em segundos (no PSP: RTC). 0 se indisponível. */
    uint64_t (*rtc_seconds)(void *user);

    /* Arquivos. Retornos negativos indicam erro. */
    nt_file_t (*file_open)(void *user, const char *path, uint32_t mode);
    int32_t   (*file_read)(void *user, nt_file_t f, void *buf, uint32_t len);
    int32_t   (*file_write)(void *user, nt_file_t f, const void *buf, uint32_t len);
    int32_t   (*file_close)(void *user, nt_file_t f);
    int32_t   (*file_rename)(void *user, const char *from, const char *to);
    int32_t   (*file_remove)(void *user, const char *path);

    /* Memória. Proibido no caminho de cada frame (ESPECIFICACAO.md, seção 5). */
    void *(*mem_alloc)(void *user, size_t size);
    void  (*mem_free)(void *user, void *ptr);

    /* Log opcional; pode ser NULL. Nunca recebe tokens ou senhas. */
    void (*log)(void *user, nt_log_level_t level, const char *msg);
} nt_platform_t;

/* Retorna 1 se a struct tem a ABI esperada e os callbacks obrigatórios. */
int nt_platform_valid(const nt_platform_t *p);

#ifdef __cplusplus
}
#endif

#endif /* NT_PLATFORM_H */
