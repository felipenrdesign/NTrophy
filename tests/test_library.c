/* PARAM.SFO, biblioteca do gerenciador e navegação da interface. */
#include <string.h>

#include "nt/nt_le.h"
#include "nt/nt_library.h"
#include "nt/nt_sfo.h"
#include "nt/nt_ui.h"
#include "nt_test.h"
#include "ui/ui_sample.h"

/* Monta um PARAM.SFO com TITLE, SAVEDATA_DIRECTORY e um inteiro. */
static size_t make_sfo(uint8_t *b, const char *title)
{
    const char *keys[3] = { "PARENTAL_LEVEL", "SAVEDATA_DIRECTORY", "TITLE" };
    memset(b, 0, 512);
    b[0] = 0; b[1] = 'P'; b[2] = 'S'; b[3] = 'F';
    nt_put32(b + 4, 0x0101);
    uint32_t key_off = 20 + 3 * 16, kp = 0;
    uint8_t *kt = b + key_off;
    uint16_t name_at[3];
    for (int i = 0; i < 3; i++) {
        name_at[i] = (uint16_t)kp;
        size_t n = strlen(keys[i]) + 1;
        memcpy(kt + kp, keys[i], n);
        kp += (uint32_t)n;
    }
    uint32_t data_off = (key_off + kp + 3) & ~3u, dp = 0;
    nt_put32(b + 8, key_off);
    nt_put32(b + 12, data_off);
    nt_put32(b + 16, 3);
    /* PARENTAL_LEVEL: inteiro 5 */
    uint8_t *e = b + 20;
    nt_put16(e, name_at[0]); nt_put16(e + 2, 0x0404); nt_put32(e + 4, 4); nt_put32(e + 8, 4); nt_put32(e + 12, dp);
    nt_put32(b + data_off + dp, 5); dp += 4;
    /* SAVEDATA_DIRECTORY */
    e += 16;
    nt_put16(e, name_at[1]); nt_put16(e + 2, 0x0204); nt_put32(e + 4, 14); nt_put32(e + 8, 64); nt_put32(e + 12, dp);
    memcpy(b + data_off + dp, "ULUS10160DATA", 14); dp += 64;
    /* TITLE */
    e += 16;
    size_t tl = strlen(title) + 1;
    nt_put16(e, name_at[2]); nt_put16(e + 2, 0x0204); nt_put32(e + 4, (uint32_t)tl); nt_put32(e + 8, 128); nt_put32(e + 12, dp);
    memcpy(b + data_off + dp, title, tl); dp += 128;
    return data_off + dp;
}

int main(void)
{
    /* PARAM.SFO */
    uint8_t sfo[512];
    size_t n = make_sfo(sfo, "Grand Theft Auto: Vice City Stories");
    char s[128];
    uint32_t v;
    NT_CHECK(nt_sfo_get_str(sfo, n, "TITLE", s, sizeof s) == 0 && strcmp(s, "Grand Theft Auto: Vice City Stories") == 0);
    NT_CHECK(nt_sfo_get_str(sfo, n, "SAVEDATA_DIRECTORY", s, sizeof s) == 0 && strcmp(s, "ULUS10160DATA") == 0);
    NT_CHECK(nt_sfo_get_u32(sfo, n, "PARENTAL_LEVEL", &v) == 0 && v == 5);
    NT_CHECK(nt_sfo_get_str(sfo, n, "PARENTAL_LEVEL", s, sizeof s) == -1);   /* não é texto */
    NT_CHECK(nt_sfo_get_str(sfo, n, "NAO_EXISTE", s, sizeof s) == -1);
    NT_CHECK(nt_sfo_get_str(sfo, n, "TITL", s, sizeof s) == -1);              /* prefixo não vale */
    NT_CHECK(nt_sfo_get_str(sfo, n, "TITLE", s, 10) == 0 && strlen(s) == 9);
    /* Truncado e corrompido em qualquer ponto não lê fora. */
    for (size_t cut = 0; cut < n; cut++)
        nt_sfo_get_str(sfo, cut, "TITLE", s, sizeof s);
    for (size_t k = 0; k < n; k++) {
        uint8_t c[512];
        memcpy(c, sfo, n);
        c[k] ^= 0xFF;
        nt_sfo_get_str(c, n, "TITLE", s, sizeof s);
        nt_sfo_get_u32(c, n, "PARENTAL_LEVEL", &v);
    }
    /* Save de verdade passa de 4 KB (D-032): o limite precisa comportar. */
    NT_CHECK(NT_SFO_MAX_SIZE >= 4912);
    sfo[1] = 'X';
    NT_CHECK(nt_sfo_get_str(sfo, n, "TITLE", s, sizeof s) == -1);

    /* Biblioteca de exemplo. */
    static nt_library_t lib;
    static nt_trophy_rec_t recs[64];
    static nt_ui_t ui;
    uint32_t nrecs;
    ui_sample_setup(&ui, &lib, recs, &nrecs);
    NT_CHECK(lib.saves_seen == 5);
    NT_CHECK(lib.count == 4);   /* 3 saves válidos + 1 só no index.dat */
    /* Ordem: com conjunto e mais recente primeiro. */
    NT_CHECK(lib.games[0].game_id == 9001 && lib.games[1].game_id == 9002);
    const nt_lib_game_t *g = &lib.games[0];
    NT_CHECK(strcmp(g->serial, "ULUS10001") == 0 && strcmp(g->title, "Corrida Noturna") == 0);
    NT_CHECK(g->total == 6 && g->earned == 4 && g->points_total == 105 && g->points_earned == 30);
    NT_CHECK(g->pending == 2 && g->by_tier[0] == 2 && g->by_tier[1] == 2 && !g->platinum);
    const nt_lib_game_t *g2 = &lib.games[1];
    NT_CHECK(g2->platinum && g2->earned == 3 && g2->pending == 0);   /* assistido não conta como pendente */
    /* Sem conjunto: o save sem index.dat e o index.dat sem save. */
    NT_CHECK(!(lib.games[2].flags & NT_GF_SET) && !(lib.games[3].flags & NT_GF_SET));
    nt_lib_totals_t t = nt_lib_totals(&lib);
    NT_CHECK(t.games_with_set == 2 && t.trophies == 8 && t.by_tier[3] == 1 && t.pending == 2);

    /* Recentes: do mais novo para o mais velho. */
    uint32_t idx[8];
    uint32_t k = nt_lib_recent(recs, nrecs, idx, 3);
    NT_CHECK(k == 3 && recs[idx[0]].ach_id == 104 && recs[idx[1]].ach_id == 103 && recs[idx[2]].ach_id == 102);
    NT_CHECK(nt_lib_recent(recs, nrecs, idx, 8) == 8);

    /* Navegação. */
    NT_CHECK(ui.screen == NT_SCR_HOME);
    nt_ui_key(&ui, NT_KEY_CONFIRM);
    NT_CHECK(ui.screen == NT_SCR_GAME && ui.ndetail == 6);
    NT_CHECK(ui.detail[0].earned && !ui.detail[5].earned);
    NT_CHECK(strcmp(ui.detail[4].desc, "Vença todos os campeonatos da cidade sem perder uma corrida.") == 0);
    nt_ui_key(&ui, NT_KEY_R);
    NT_CHECK(ui.filter == NT_FILTER_EARNED && ui.ndetail == 4);
    nt_ui_key(&ui, NT_KEY_R);
    NT_CHECK(ui.filter == NT_FILTER_LOCKED && ui.ndetail == 2);
    nt_ui_key(&ui, NT_KEY_L);
    NT_CHECK(ui.filter == NT_FILTER_EARNED);
    for (int i = 0; i < 20; i++) nt_ui_key(&ui, NT_KEY_DOWN);   /* não passa do fim */
    nt_ui_key(&ui, NT_KEY_CONFIRM);
    NT_CHECK(ui.screen == NT_SCR_TROPHY);
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_BACK);
    NT_CHECK(ui.screen == NT_SCR_HOME);
    /* Menu: sair, varrer e sincronizar viram ações para o EBOOT. */
    nt_ui_key(&ui, NT_KEY_MENU);
    NT_CHECK(ui.screen == NT_SCR_MENU);
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_CONFIRM);
    NT_CHECK(ui.screen == NT_SCR_SYNC);
    nt_ui_key(&ui, NT_KEY_DOWN);
    NT_CHECK(nt_ui_key(&ui, NT_KEY_CONFIRM) == NT_ACT_TOGGLE_SEND);
    nt_ui_key(&ui, NT_KEY_DOWN);
    NT_CHECK(nt_ui_key(&ui, NT_KEY_CONFIRM) == NT_ACT_SYNC_NOW);
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_MENU);
    for (int i = 0; i < 10; i++) nt_ui_key(&ui, NT_KEY_DOWN);
    NT_CHECK(nt_ui_key(&ui, NT_KEY_CONFIRM) == NT_ACT_EXIT);

    /* Desenhar todas as telas não sai do framebuffer (ASan confere). */
    static uint32_t fb[512 * 272];
    nt_canvas_t cv = { fb, 480, 272, 512, NT_PF_8888 };
    for (int sc = 0; sc < NT_SCR_COUNT; sc++) {
        ui.screen = (nt_ui_screen_t)sc;
        ui.prev = NT_SCR_HOME;
        nt_ui_draw(&ui, &cv);
    }
    cv.fmt = NT_PF_565;
    ui.screen = NT_SCR_HOME;
    nt_ui_draw(&ui, &cv);

    /* Biblioteca vazia também desenha. */
    nt_lib_init(&lib);
    nt_ui_init(&ui, &lib, recs, 0);
    cv.fmt = NT_PF_8888;
    nt_ui_draw(&ui, &cv);
    NT_CHECK(nt_ui_key(&ui, NT_KEY_CONFIRM) == NT_ACT_NONE && ui.screen == NT_SCR_HOME);

    char date[20];
    nt_ui_format_date(1797800000ull, date);
    NT_CHECK(strcmp(date, "20/12/2026 20:53") == 0);
    nt_ui_format_date(0, date);
    NT_CHECK(strcmp(date, "01/01/1970 00:00") == 0);
    return NT_TEST_RESULT();
}
