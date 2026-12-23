/*
 * nt_http.h - HTTP/1.1 mínimo para a API do RA (M6, D-043), e SNTP.
 *
 * Portável e sem alocação: o pedido e a resposta usam buffers do chamador.
 * Só POST de formulário, "Connection: close" e corpo inteiro na memória.
 * Aceita Content-Length ou chunked; recusa redirecionamento, como o pc_sync.
 */
#ifndef NT_HTTP_H
#define NT_HTTP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* Escreve tudo; retorna 0 ou < 0. */
    int (*write)(void *user, const void *buf, size_t n);
    /* Lê até n bytes; retorna quantos, 0 no fim, < 0 em erro. */
    int (*read)(void *user, void *buf, size_t n);
    void *user;
} nt_stream_t;

#define NT_HTTP_E_ARG       (-0x20001)
#define NT_HTTP_E_WRITE     (-0x20002)
#define NT_HTTP_E_READ      (-0x20003)
#define NT_HTTP_E_TOO_BIG   (-0x20004)   /* resposta maior que o buffer */
#define NT_HTTP_E_BAD       (-0x20005)   /* resposta mal formada */
#define NT_HTTP_E_REDIRECT  (-0x20006)   /* 3xx: nada é seguido */

typedef struct {
    int status;               /* 200, 401... */
    const char *body;         /* dentro do buffer, terminado em 0 */
    size_t body_len;
    int closed;               /* o servidor vai fechar: não reaproveitar a conexão */
} nt_http_resp_t;

/*
 * Monta o POST em req (cap bytes). Retorna o tamanho, ou < 0 se não couber
 * ou se host, path ou ua tiverem caracteres de controle.
 */
int nt_http_build_post(char *req, size_t cap, const char *host, const char *path,
                       const char *ua, const char *form, size_t form_len);

/*
 * POST (form != NULL) ou GET (form == NULL), com "Connection: keep-alive" se
 * keep_alive, para baixar vários arquivos na mesma conexão TLS (D-044).
 */
int nt_http_build(char *req, size_t cap, const char *host, const char *path, const char *ua,
                  const char *form, size_t form_len, int keep_alive);

/*
 * Resposta completa em buf[0..len)? Retorna o tamanho total (> 0) quando os
 * cabeçalhos e o corpo inteiro chegaram, 0 se faltam bytes (ou se só o fim
 * da conexão delimita o corpo), ou NT_HTTP_E_BAD.
 */
long nt_http_complete(const char *buf, size_t len);

/*
 * Envia req e lê a resposta inteira em buf (cap bytes). Retorna 0 e preenche
 * resp (status, corpo decodificado e terminado em 0), ou um erro NT_HTTP_E_*.
 * O status 4xx e 5xx não é erro aqui: o corpo do RA explica. Para de ler
 * quando a resposta está completa, sem esperar o servidor fechar.
 */
int nt_http_exchange(const nt_stream_t *s, const char *req, size_t req_len,
                     char *buf, size_t cap, nt_http_resp_t *resp);

/* Analisa uma resposta já lida em buf[0..len) (len < cap: precisa de 1 byte para o 0). */
int nt_http_parse(char *buf, size_t len, nt_http_resp_t *resp);

/* Formulário: acrescenta "chave=valor" (com & antes, se não for o primeiro), escapando o valor. */
int nt_form_add(char *form, size_t cap, size_t *len, const char *key, const char *value);

/* ------------------------------------------------------------- SNTP */

#define NT_SNTP_PACKET 48

/* Pedido SNTP v4, modo cliente. */
void nt_sntp_request(uint8_t pkt[NT_SNTP_PACKET]);

/* Hora do servidor em segundos desde 1970 (UTC), ou -1 se a resposta for inválida. */
int64_t nt_sntp_parse(const uint8_t *pkt, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NT_HTTP_H */
