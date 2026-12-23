/*
 * nt_tls.h - Cliente TLS 1.2 do gerenciador sobre o mbedTLS (M6.1, D-043).
 *
 * Portável: a rede, a entropia e o relógio entram por nt_net_io_t. Verifica
 * sempre a cadeia e o nome do servidor; não existe modo sem verificação.
 * Uma conexão por vez (o relógio do mbedTLS é global).
 */
#ifndef NT_TLS_H
#define NT_TLS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Autoridades raiz embutidas (core/src/nt_ca_data.c, gerado por tools/gen_ca.py). */
extern const char nt_ca_roots_pem[];
extern const unsigned long nt_ca_roots_len;    /* com o terminador */
extern const unsigned nt_ca_roots_count;

typedef struct {
    /* Até n bytes. Retorna quantos foram, 0 se a conexão fechou, < 0 em erro. */
    int (*send)(void *user, const uint8_t *buf, size_t n);
    int (*recv)(void *user, uint8_t *buf, size_t n);
    /* Preenche n bytes de entropia forte. Retorna 0, ou < 0 se não houver fonte. */
    int (*entropy)(void *user, uint8_t *buf, size_t n);
    /* Segundos desde 1970, UTC. */
    int64_t (*now)(void *user);
    void *user;
} nt_net_io_t;

/* Erros próprios (os do mbedTLS também são negativos, de -0x0001 a -0x7FFF). */
#define NT_TLS_E_ARG      (-0x10001)
#define NT_TLS_E_MEM      (-0x10002)
#define NT_TLS_E_CA       (-0x10003)   /* bundle de raízes ilegível */
#define NT_TLS_E_ENTROPY  (-0x10004)
#define NT_TLS_E_VERIFY   (-0x10005)   /* certificado recusado: ver verify_flags */
#define NT_TLS_E_CLOCK    (-0x10006)   /* relógio fora de 2025 a 2099 */

typedef struct {
    uint32_t verify_flags;     /* MBEDTLS_X509_BADCERT_* quando NT_TLS_E_VERIFY */
    char ciphersuite[64];
    char root[96];             /* raiz que validou a cadeia (subject) */
    uint32_t ca_count;         /* raízes carregadas */
} nt_tls_info_t;

typedef struct nt_tls nt_tls_t;

/*
 * Conecta (o transporte já está aberto), faz o handshake e verifica o
 * certificado contra ca_pem (texto PEM com terminador, ca_len inclui o 0)
 * e o nome host. Retorna 0 e *out, ou um erro (*out fica NULL).
 */
int nt_tls_open(nt_tls_t **out, const nt_net_io_t *io, const char *host,
                const char *ca_pem, size_t ca_len, nt_tls_info_t *info);

/* Escreve tudo. Retorna 0 ou erro. */
int nt_tls_write(nt_tls_t *t, const void *buf, size_t n);

/* Lê até n bytes. Retorna quantos (> 0), 0 no fim (close_notify ou conexão fechada), ou erro. */
int nt_tls_read(nt_tls_t *t, void *buf, size_t n);

void nt_tls_close(nt_tls_t *t);

/* Texto do erro (português para os próprios, mensagem do mbedTLS para os outros). */
void nt_tls_strerror(int err, char *buf, size_t n);

/* Memória do mbedTLS: em uso e pico desde nt_tls_mem_reset, em bytes. */
void nt_tls_mem_stats(uint32_t *now, uint32_t *peak);
void nt_tls_mem_reset(void);
/* Limite opcional (0 = sem limite), para simular o orçamento do PSP nos testes. */
void nt_tls_mem_limit(uint32_t bytes);

/* 1 se t (segundos desde 1970, UTC) está entre 2025 e 2099. */
int nt_clock_plausible(int64_t t);

#ifdef __cplusplus
}
#endif

#endif /* NT_TLS_H */
