#include "scenes.h"

#include <string.h>

#define C(kind, tier, lang, pts, title) \
    { (kind), (tier), (lang), (pts), title, "" }

#define TROPHY(tier, pts, title)    C(NT_POPUP_TROPHY, tier, NT_LANG_PT, pts, title)
#define LONG_TITLE "Conclua a Campanha Completa sem Perder Nenhuma Corrida de Rua"

const nt_scene_t nt_scenes[] = {
    /* Os 4 formatos de pixel, mesmo popup. */
    { "fmt_565",  NT_PF_565,  NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 1000 },
    { "fmt_5551", NT_PF_5551, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 1000 },
    { "fmt_4444", NT_PF_4444, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 1000 },
    { "fmt_8888", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 1000 },

    /* As 4 posições. */
    { "pos_sup_esq",    NT_PF_8888, NT_POS_TOP_LEFT,      TROPHY(NT_TIER_GOLD, 25, "Lenda de Los Angeles"), 1, 1000 },
    { "pos_sup_dir",    NT_PF_8888, NT_POS_TOP_RIGHT,     TROPHY(NT_TIER_GOLD, 25, "Lenda de Los Angeles"), 1, 1000 },
    { "pos_sup_centro", NT_PF_8888, NT_POS_TOP_CENTER,    TROPHY(NT_TIER_GOLD, 25, "Lenda de Los Angeles"), 1, 1000 },
    { "pos_inf_centro", NT_PF_8888, NT_POS_BOTTOM_CENTER, TROPHY(NT_TIER_GOLD, 25, "Lenda de Los Angeles"), 1, 1000 },

    /* Tiers, com o ícone padrão (sem badge). */
    { "tier_bronze",  NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_BRONZE, 5, "Primeira Vitória"), 0, 1000 },
    { "tier_prata",   NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Mão no Volante"), 0, 1000 },
    { "tier_ouro",    NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_GOLD, 50, "Ninguém Alcança"), 0, 1000 },
    { "platina",      NT_PF_8888, NT_POS_TOP_LEFT,
      C(NT_POPUP_PLATINUM, NT_TIER_PLATINUM, NT_LANG_PT, 0, "Midnight Club: L.A. Remix"), 0, 1000 },

    /* Texto: nome longo, inglês, acentos em 565. */
    { "titulo_longo", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_BRONZE, 5, LONG_TITLE), 1, 1000 },
    { "ingles",       NT_PF_8888, NT_POS_TOP_LEFT,
      C(NT_POPUP_TROPHY, NT_TIER_GOLD, NT_LANG_EN, 25, "Street King"), 1, 1000 },
    { "acentos_565",  NT_PF_565,  NT_POS_TOP_LEFT, TROPHY(NT_TIER_BRONZE, 1, "Ação, Atenção, Coração"), 0, 1000 },

    /* Animação: entrada pela esquerda (250 ms) e saída (300 ms, a partir de 4250 ms). */
    { "anim_0020", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 20 },
    { "anim_0060", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 60 },
    { "anim_0125", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 125 },
    { "anim_4400", NT_PF_8888, NT_POS_TOP_LEFT, TROPHY(NT_TIER_SILVER, 10, "Rei da Avenida"), 1, 4400 },
};

const int nt_scene_count = (int)(sizeof nt_scenes / sizeof nt_scenes[0]);

/* Fundo que lembra um jogo: céu em degradê, prédios e uma faixa branca sob o popup. */
static uint32_t background(int x, int y)
{
    int r, g, b;
    if (y < 150) {
        /* céu: azul-escuro no topo, laranja perto do horizonte */
        r = 20 + y * 200 / 150;
        g = 30 + y * 90 / 150;
        b = 90 - y * 40 / 150;
    } else {
        /* chão */
        r = 40; g = 42; b = 48;
        if (((x / 24) + (y / 12)) % 2 == 0) { r += 10; g += 10; b += 10; }
    }
    /* prédios */
    int bh = 60 + ((x / 40) * 37) % 70;
    if (y >= 150 - bh && y < 150 && (x % 40) < 34) {
        r = 25; g = 25; b = 35;
        if ((x % 8) < 3 && (y % 10) < 4 && ((x * 7 + y * 3) % 5) != 0) { r = 230; g = 200; b = 120; }
    }
    /* faixa branca e faixa vermelha cruzando a área dos popups superiores */
    if (y >= 30 && y < 36) { r = 255; g = 255; b = 255; }
    if (y >= 46 && y < 50) { r = 220; g = 30; b = 30; }
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u;
}

/* Ícone sintético 36x36 (o RA não é redistribuído): degradê com um losango. */
static void synthetic_icon(uint8_t *rgba)
{
    for (int y = 0; y < NT_ICON_SIZE; y++) {
        for (int x = 0; x < NT_ICON_SIZE; x++) {
            uint8_t *p = rgba + (y * NT_ICON_SIZE + x) * 4;
            int dx = x - 18 < 0 ? 18 - x : x - 18;
            int dy = y - 18 < 0 ? 18 - y : y - 18;
            int d = dx + dy;
            p[0] = (uint8_t)(40 + x * 4);
            p[1] = (uint8_t)(70 + y * 3);
            p[2] = (uint8_t)(160 - x * 2);
            p[3] = 255;
            if (d < 11) { p[0] = 250; p[1] = 230; p[2] = 160; }
            else if (d < 13) { p[0] = 30; p[1] = 30; p[2] = 40; }
        }
    }
}

static int icon_loader(void *user, const char *badge, uint8_t *rgba)
{
    (void)user;
    (void)badge;
    synthetic_icon(rgba);
    return 0;
}

static uint8_t g_image[NT_POPUP_BYTES];
static nt_overlay_t g_ov;

void nt_scene_popup_rect(const nt_scene_t *s, int *x, int *y)
{
    nt_overlay_rest_pos(s->position, x, y);
}

int nt_scene_render(const nt_scene_t *s, uint32_t *fb, uint8_t *rgba)
{
    nt_canvas_t cv = { fb, NT_SCREEN_W, NT_SCREEN_H, NT_SCENE_STRIDE, s->fmt };
    memset(fb, 0, (size_t)NT_SCENE_STRIDE * NT_SCREEN_H * 4);
    for (int y = 0; y < NT_SCREEN_H; y++)
        for (int x = 0; x < NT_SCREEN_W; x++)
            nt_canvas_put(&cv, x, y, background(x, y));

    nt_overlay_init(&g_ov, g_image);
    g_ov.position = s->position;
    g_ov.load_icon = icon_loader;
    nt_popup_content_t c = s->content;
    if (s->with_icon)
        strcpy(c.badge, "00000");
    nt_overlay_push(&g_ov, &c);

    const uint32_t t0 = 0xFFFFF000u;   /* perto da volta do contador, de propósito */
    nt_overlay_service(&g_ov, t0);
    int n = nt_overlay_draw(&g_ov, &cv, t0 + s->t_ms * 1000u);

    for (int y = 0; y < NT_SCREEN_H; y++) {
        for (int x = 0; x < NT_SCREEN_W; x++) {
            uint32_t c32 = nt_canvas_get(&cv, x, y);
            uint8_t *p = rgba + ((size_t)y * NT_SCREEN_W + (size_t)x) * 4;
            p[0] = (uint8_t)c32;
            p[1] = (uint8_t)(c32 >> 8);
            p[2] = (uint8_t)(c32 >> 16);
            p[3] = 255;
        }
    }
    return n;
}
