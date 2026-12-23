/*
 * nt_ui.h - Interface do gerenciador (ESPECIFICACAO.md, seção 10; M4).
 *
 * Estilo do gerenciador de troféus do PS3, com arte própria: lista de jogos
 * com progresso e, em cada jogo, a lista de troféus. Portável: recebe os
 * botões já traduzidos (nt_ui_key_t) e desenha num nt_canvas_t. O EBOOT
 * lê os controles e mostra o canvas; o host gera PNGs das telas.
 *
 * Os dados vêm de nt_library_t e dos callbacks (para ler o .set de um jogo
 * e os ícones só quando a tela precisa). Sem E/S aqui.
 */
#ifndef NT_UI_H
#define NT_UI_H

#include <stdint.h>

#include "nt/nt_library.h"
#include "nt/nt_pixel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NT_KEY_NONE = 0,
    NT_KEY_UP, NT_KEY_DOWN, NT_KEY_LEFT, NT_KEY_RIGHT,
    NT_KEY_CONFIRM,   /* ✕ no Ocidente, ○ no Japão (sceUtilityGetSystemParamInt) */
    NT_KEY_BACK,      /* o outro dos dois */
    NT_KEY_MENU,      /* △ */
    NT_KEY_L, NT_KEY_R
} nt_ui_key_t;

typedef enum {
    NT_SCR_HOME = 0,     /* lista de jogos */
    NT_SCR_GAME,         /* troféus de um jogo */
    NT_SCR_TROPHY,       /* detalhe de um troféu */
    NT_SCR_RECENT,       /* linha do tempo */
    NT_SCR_MENU,         /* menu do △ */
    NT_SCR_SYNC,         /* sincronização com o RA */
    NT_SCR_FRIENDS,      /* comparar com amigos */
    NT_SCR_SETTINGS,     /* configurações */
    NT_SCR_ABOUT,
    NT_SCR_COUNT
} nt_ui_screen_t;

/* Ações que o EBOOT executa (E/S, rede, teclado na tela). */
typedef enum {
    NT_ACT_NONE = 0,
    NT_ACT_SCAN,            /* varrer saves de novo e recarregar */
    NT_ACT_SYNC_NOW,        /* sincronizar (M5/M6) */
    NT_ACT_LOGIN,           /* pedir usuário e senha do RA (teclado na tela) */
    NT_ACT_API_KEY,         /* pedir a Web API Key (amigos) */
    NT_ACT_TOGGLE_SEND,     /* liga ou desliga o envio ao RA */
    NT_ACT_INSTALL_PLUGIN,  /* adiciona a linha no PLUGINS.TXT, com backup */
    NT_ACT_SET_POSITION,    /* troca a posição do popup */
    NT_ACT_SET_LANGUAGE,
    NT_ACT_NET_TEST,        /* testar a conexão com o RA pelo Wi-Fi (M6.1) */
    NT_ACT_EXIT
} nt_ui_action_t;

#define NT_UI_DETAIL_MAX 256
#define NT_UI_RECENT_MAX 32

/* Lê o .set do jogo game_id num buffer (len + 1 bytes). 0 se não houver. */
typedef char *(*nt_ui_load_set_t)(void *user, uint32_t game_id, size_t *len);
/* Libera o que load_set devolveu. */
typedef void (*nt_ui_free_t)(void *user, void *p);
/* Ícone 36x36 RGBA de <badge>. Retorna 0 se carregou. */
typedef int (*nt_ui_load_icon_t)(void *user, const char *badge, uint8_t *rgba);

typedef struct {
    /* Dados */
    nt_library_t *lib;
    const nt_trophy_rec_t *recs;
    uint32_t nrecs;

    /* Estado vindo do EBOOT (configurações e conta) */
    char ra_user[32];         /* vazio = sem login */
    int send_enabled;         /* envio ao RA (padrão desligado, seção 12) */
    int has_api_key;
    int plugin_installed;
    int position;             /* nt_position_t do popup */
    int lang;                 /* nt_lang_t */
    const char *status;       /* mensagem da última ação (pode ser NULL) */
#define NT_UI_REPORT_LINES 4
    const char *report[NT_UI_REPORT_LINES];   /* resultado do teste de conexão (NULL = nada) */
    uint64_t now_rtc;         /* para "há 3 dias" */

    /* Callbacks */
    nt_ui_load_set_t load_set;
    nt_ui_free_t free_mem;
    nt_ui_load_icon_t load_icon;
    void *user;

    /* Navegação */
    nt_ui_screen_t screen;
    nt_ui_screen_t prev;      /* para voltar do menu */
    int sel[NT_SCR_COUNT];
    int scroll[NT_SCR_COUNT];
    int filter;               /* NT_FILTER_* na tela do jogo */
    int game;                 /* índice em lib->games do jogo aberto */

    /* Detalhe do jogo aberto */
    nt_lib_ach_t detail[NT_UI_DETAIL_MAX];
    uint32_t ndetail;
    uint32_t recent[NT_UI_RECENT_MAX];
    uint32_t nrecent;
    char recent_title[NT_UI_RECENT_MAX][NT_SET_TITLE_MAX];   /* preenchido ao abrir a tela */

    /* Cache dos ícones das linhas visíveis */
#define NT_UI_ICONS 6
    char icon_badge[NT_UI_ICONS][16];
    int icon_ok[NT_UI_ICONS];
    uint32_t icon_age[NT_UI_ICONS];
    uint32_t icon_clock;
    uint8_t icon[NT_UI_ICONS][36 * 36 * 4];
} nt_ui_t;

void nt_ui_init(nt_ui_t *ui, nt_library_t *lib, const nt_trophy_rec_t *recs, uint32_t nrecs);

/* Os dados mudaram (depois de varrer ou sincronizar). */
void nt_ui_reload(nt_ui_t *ui, const nt_trophy_rec_t *recs, uint32_t nrecs);

/* Trata uma tecla. Retorna a ação que o EBOOT deve executar. */
nt_ui_action_t nt_ui_key(nt_ui_t *ui, nt_ui_key_t key);

/* Desenha a tela atual (480 x 272). */
void nt_ui_draw(nt_ui_t *ui, const nt_canvas_t *cv);

/* Texto curto da versão, mostrado no canto da barra de botões (NULL = nada). */
void nt_ui_set_build_id(const char *id);

/* Texto do RTC como "21/12/2026 14:30" (UTC do RTC do PSP). */
void nt_ui_format_date(uint64_t rtc, char out[20]);

#ifdef __cplusplus
}
#endif

#endif /* NT_UI_H */
