/*
 * nt_set.h - Arquivo de conjunto (.set) e índice (index.dat), em texto
 * (ESPECIFICACAO.md, seção 8; formato em docs/FORMATOS.md).
 *
 * .set, UTF-8, uma linha por item, campos separados por TAB:
 *   V  1
 *   G  <game_id>  <título do jogo>  <hash_ra>  <versão do conjunto>
 *   A  <ach_id>  <pontos>  <título>  <descrição>  <badge>  <mem_addr>
 * index.dat, mesmo estilo:
 *   V  1
 *   I  <serial>  <game_id>  <arquivo .set>
 * Linhas vazias e começando com '#' são ignoradas. Fim de linha LF ou CRLF.
 */
#ifndef NT_SET_H
#define NT_SET_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_SET_VERSION      1u
#define NT_SET_TITLE_MAX    96
#define NT_SET_BADGE_MAX    16
#define NT_SET_HASH_MAX     33
#define NT_SET_FILE_MAX     32
#define NT_SERIAL_MAX       16

typedef struct {
    uint32_t game_id;
    char title[NT_SET_TITLE_MAX];
    char hash[NT_SET_HASH_MAX];
    uint32_t set_version;
} nt_set_game_t;

typedef struct {
    uint32_t id;
    uint32_t points;
    char title[NT_SET_TITLE_MAX];
    char badge[NT_SET_BADGE_MAX];
    const char *desc;        /* aponta para dentro do buffer do .set (terminado em 0) */
    const char *memaddr;     /* idem */
} nt_set_ach_t;

typedef struct {
    uint32_t lines;
    uint32_t achievements;
    uint32_t bad_lines;      /* linhas mal formadas, ignoradas */
    uint32_t too_long;       /* linhas maiores que o buffer (só no modo em fluxo) */
    int has_game;
    int version_ok;          /* linha V com versão conhecida (ou ausente: assume 1) */
} nt_set_stats_t;

/*
 * Percorre o .set. O buffer é alterado: TABs e fins de linha viram 0, para
 * os memaddr serem strings C sem cópia. buf precisa de len + 1 bytes
 * (buf[len] recebe o terminador da última linha). on_ach é chamado para cada conquista
 * válida (id > 0, pontos <= 1000, memaddr não vazio).
 * Retorna 0, ou -1 se o arquivo declarar uma versão desconhecida.
 */
int nt_set_parse(char *buf, size_t len, nt_set_game_t *game,
                 void (*on_ach)(void *user, const nt_set_ach_t *a), void *user,
                 nt_set_stats_t *stats);

/*
 * Procura serial no index.dat (sem alterar o buffer). Comparação sem hífen
 * e sem diferenciar maiúsculas: "ULUS-10160" = "ULUS10160".
 * Retorna 0 e preenche game_id e set_file, ou -1 se não achar.
 */
int nt_index_lookup(const char *buf, size_t len, const char *serial,
                    uint32_t *game_id, char set_file[NT_SET_FILE_MAX]);

/*
 * hashes.dat (catálogo do pc_sync): "V\t1", depois "H\t<md5 hex>\t<game_id>".
 * Procura em blocos, sem carregar o arquivo inteiro: read lê até n bytes e
 * retorna quantos leu (0 no fim, < 0 em erro). Retorna 0 e preenche game_id,
 * ou -1 se não achar.
 */
typedef int (*nt_read_fn)(void *user, char *buf, int n);
int nt_hashlist_lookup(nt_read_fn read, void *user, const char *hash, uint32_t *game_id);

/*
 * Mesmo que nt_set_parse, lendo o .set aos poucos por read, sem o arquivo
 * inteiro na memória (docs/DECISOES.md, D-039). line é o buffer de trabalho,
 * de cap bytes: cada linha precisa caber em cap - 1. Linhas maiores são
 * descartadas e contadas em too_long. Os ponteiros de nt_set_ach_t só valem
 * durante o on_ach. Retorna 0, -1 com versão desconhecida, ou -2 em erro de
 * leitura ou argumento.
 */
int nt_set_parse_stream(nt_read_fn read, void *rd, char *line, size_t cap,
                        nt_set_game_t *game,
                        void (*on_ach)(void *user, const nt_set_ach_t *a), void *user,
                        nt_set_stats_t *stats);

/* Normaliza um serial: maiúsculas, sem '-', até NT_SERIAL_MAX - 1 caracteres. */
void nt_serial_normalize(const char *in, char out[NT_SERIAL_MAX]);

#ifdef __cplusplus
}
#endif

#endif /* NT_SET_H */
