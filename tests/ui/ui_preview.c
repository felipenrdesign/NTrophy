/*
 * ui_preview - Gera PNGs das telas do gerenciador, a partir da biblioteca de
 * exemplo, para revisar o visual sem o PSP.
 * Uso: ui_preview <pasta de saída>
 */
#include <stdio.h>
#include <string.h>

#include "stb_image_write.h"
#include "ui_sample.h"

#define W 480
#define H 272

static uint32_t fb[512 * H];
static uint8_t rgba[W * H * 4];
static nt_trophy_rec_t recs[64];
static nt_library_t lib;
static nt_ui_t ui;

static void shot(const char *dir, const char *name)
{
    nt_canvas_t cv = { fb, W, H, 512, NT_PF_8888 };
    memset(fb, 0, sizeof fb);
    nt_ui_draw(&ui, &cv);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t c = fb[y * 512 + x];
            uint8_t *p = rgba + (y * W + x) * 4;
            p[0] = (uint8_t)c; p[1] = (uint8_t)(c >> 8); p[2] = (uint8_t)(c >> 16); p[3] = 255;
        }
    char path[512];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    stbi_write_png(path, W, H, 4, rgba, W * 4);
    printf("%s\n", path);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uso: %s <pasta>\n", argv[0]);
        return 2;
    }
    const char *d = argv[1];
    uint32_t n;
    ui_sample_setup(&ui, &lib, recs, &n);

    shot(d, "1_inicio");
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* abre o primeiro jogo */
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_DOWN);
    shot(d, "2_jogo");
    nt_ui_key(&ui, NT_KEY_R);                     /* filtro: obtidos */
    shot(d, "3_jogo_obtidos");
    nt_ui_key(&ui, NT_KEY_L);                     /* volta para todos */
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* detalhe de um não obtido */
    shot(d, "4_trofeu");
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_MENU);
    shot(d, "5_menu");
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* recentes */
    shot(d, "6_recentes");
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_MENU);
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* sincronização */
    shot(d, "7_sincronizar");
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_MENU);
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* amigos */
    shot(d, "8_amigos");
    nt_ui_key(&ui, NT_KEY_BACK);
    nt_ui_key(&ui, NT_KEY_MENU);
    for (int i = 0; i < 4; i++) nt_ui_key(&ui, NT_KEY_DOWN);
    nt_ui_key(&ui, NT_KEY_CONFIRM);               /* configurações */
    shot(d, "9_configuracoes");
    return 0;
}
