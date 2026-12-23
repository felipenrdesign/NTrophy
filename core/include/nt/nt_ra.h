/*
 * nt_ra.h - API do RetroAchievements para o gerenciador (M6.2, D-044).
 *
 * Os pedidos e a leitura das respostas são do rcheevos (rc_api_*,
 * third_party/rcheevos/include/rc_api_*.h). Aqui fica a conversão para os
 * arquivos do NTrophy, com o mesmo resultado do pc_sync
 * (tools/ra_json_to_set.py e tools/pc_sync/sync.py), conferido byte a byte
 * em tests/test_ra.py. Só para o gerenciador e os testes: o plugin não usa.
 */
#ifndef NT_RA_H
#define NT_RA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NT_RA_E_ARG     (-0x30001)
#define NT_RA_E_MEM     (-0x30002)
#define NT_RA_E_PARSE   (-0x30003)   /* resposta ilegível */
#define NT_RA_E_SERVER  (-0x30004)   /* o RA recusou: ver err */
#define NT_RA_E_EMPTY   (-0x30005)   /* nenhuma conquista oficial com MemAddr */
#define NT_RA_E_CONSOLE (-0x30006)   /* jogo de outro console */

#define NT_RA_ERR_MAX 128
#define NT_RA_CONSOLE_PSP 41u
#define NT_RA_IMAGE_HOST "media.retroachievements.org"

/* Formulários (POST para /dorequest.php). Retornam o tamanho, ou < 0. */
int nt_ra_login_form(char *form, size_t cap, const char *user, const char *password);
int nt_ra_patch_form(char *form, size_t cap, const char *user, const char *token, uint32_t game_id);
int nt_ra_hashlib_form(char *form, size_t cap);

typedef struct {
    char user[32];           /* nome com as maiúsculas certas */
    char token[64];
    char err[NT_RA_ERR_MAX];
} nt_ra_login_t;

int nt_ra_login_parse(const char *body, size_t len, int status, nt_ra_login_t *out);

typedef struct {
    uint32_t game_id;
    char *text;              /* conteúdo do sets/<game_id>.set (malloc) */
    size_t len;
    uint32_t count;          /* conquistas no .set */
    char image[16];          /* ícone do jogo: /Images/<image>.png ("" se não houver) */
    char (*badges)[16];      /* badges distintos, em ordem (malloc) */
    uint32_t nbadges;
    char err[NT_RA_ERR_MAX];
} nt_ra_set_t;

/* Resposta de r=patch para .set. hash vai na linha G ("" ou NULL = "-"). */
int nt_ra_set_from_patch(const char *body, size_t len, int status, const char *hash, nt_ra_set_t *out);
void nt_ra_set_free(nt_ra_set_t *s);

/* Resposta de r=hashlibrary para o texto do hashes.dat (malloc em *text). */
int nt_ra_hashes_from_library(const char *body, size_t len, int status, char **text, size_t *text_len,
                              uint32_t *count, char err[NT_RA_ERR_MAX]);

/*
 * Ícone 36x36 RGBA a partir de RGBA w x h: média de área com alfa
 * pré-multiplicado, igual a tools/pc_sync/pngsmall.py (resize).
 */
#define NT_RA_ICON 36
void nt_ra_icon_resize(const uint8_t *rgba, int w, int h, uint8_t out[NT_RA_ICON * NT_RA_ICON * 4]);

#ifdef __cplusplus
}
#endif

#endif /* NT_RA_H */
