/* mgr.h - Partes do gerenciador (EBOOT) que dependem do PSP. */
#ifndef NT_MGR_H
#define NT_MGR_H

#include <stddef.h>
#include <stdint.h>

#include "nt/nt_library.h"
#include "nt/nt_platform.h"
#include "nt/nt_ui.h"

/* mgr_io.c */
void mgr_platform(nt_platform_t *p);
void mgr_path(char *out, size_t cap, const char *dev, const char *rest);
char *mgr_read_file(const char *path, size_t limit, size_t *len);
int mgr_write_file(const char *path, const void *data, size_t len);
void mgr_mkdirs(const char *dev);
/*
 * Varre <dev>/PSP/SAVEDATA. Retorna quantos jogos foram reconhecidos, ou -1.
 * Grava cada pasta lida em PSP/COMMON/NTROPHY/manager.log (diagnóstico).
 */
int mgr_scan_saves(nt_library_t *lib, const char *dev);

/* mgr_config.c: config.ini (lido pelo plugin) e perfil (só do gerenciador). */
typedef struct {
    int position;          /* nt_position_t */
    int lang;              /* nt_lang_t */
    int send_enabled;      /* envio ao RA; padrão 0 (ESPECIFICACAO.md, seção 12) */
    char ra_user[32];
    char ra_token[64];     /* do login (M6); nunca vai para o log nem para o config.ini */
    char api_key[64];      /* Web API Key (amigos) */
} mgr_config_t;

void mgr_config_load(mgr_config_t *c, const char *dev);
int mgr_config_save(const mgr_config_t *c, const char *dev);

/* Plugin no ARK: 1 se a linha está no PLUGINS.TXT, 0 se não, -1 sem arquivo. */
int mgr_plugin_status(const char *dev);
/* Acrescenta a linha (com backup PLUGINS.BAK). 0 ok, -1 erro, 1 já estava. */
int mgr_plugin_install(const char *dev);

/* mgr_ui.c: teclado na tela (UTF-8 em out). Retorna 0 se o usuário confirmou. */
int mgr_osk(const char *title, const char *initial, char *out, size_t out_size, int password);

#endif /* NT_MGR_H */
