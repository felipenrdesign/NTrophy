#include <string.h>

#include "nt/nt_overlay.h"
#include "nt_test.h"

static uint8_t image[NT_POPUP_BYTES];
static nt_overlay_t ov;

static nt_popup_content_t content(const char *title, unsigned pts)
{
    nt_popup_content_t c;
    memset(&c, 0, sizeof c);
    c.kind = NT_POPUP_TROPHY;
    c.points = (uint16_t)pts;
    c.tier = (uint8_t)nt_tier_from_points(pts);
    strcpy(c.title, title);
    return c;
}

#define MS(x) ((uint32_t)(x) * 1000u)

int main(void)
{
    /* Tiers (seção 7): 0-5 bronze, 10 prata, 25+ ouro. */
    NT_CHECK(nt_tier_from_points(0) == NT_TIER_BRONZE);
    NT_CHECK(nt_tier_from_points(5) == NT_TIER_BRONZE);
    NT_CHECK(nt_tier_from_points(9) == NT_TIER_BRONZE);
    NT_CHECK(nt_tier_from_points(10) == NT_TIER_SILVER);
    NT_CHECK(nt_tier_from_points(24) == NT_TIER_SILVER);
    NT_CHECK(nt_tier_from_points(25) == NT_TIER_GOLD);
    NT_CHECK(nt_tier_from_points(100) == NT_TIER_GOLD);
    NT_CHECK_EQ_U32(nt_tier_color(NT_TIER_GOLD), 0x37AFD4u);

    /* Posições de repouso. */
    int x, y;
    nt_overlay_rest_pos(NT_POS_TOP_LEFT, &x, &y);      NT_CHECK(x == 0 && y == 10);
    nt_overlay_rest_pos(NT_POS_TOP_RIGHT, &x, &y);     NT_CHECK(x == 480 - 256 && y == 10);
    nt_overlay_rest_pos(NT_POS_TOP_CENTER, &x, &y);    NT_CHECK(x == 112 && y == 10);
    nt_overlay_rest_pos(NT_POS_BOTTOM_CENTER, &x, &y); NT_CHECK(x == 112 && y == 272 - 10 - 44);
    NT_CHECK(nt_overlay_edge(NT_POS_TOP_LEFT) == NT_EDGE_LEFT);
    NT_CHECK(nt_overlay_edge(NT_POS_TOP_RIGHT) == NT_EDGE_RIGHT);
    NT_CHECK(nt_overlay_edge(NT_POS_TOP_CENTER) == NT_EDGE_NONE);

    /* Fila: até 5, o sexto é descartado. */
    nt_overlay_init(&ov, image);
    for (int i = 0; i < 5; i++) {
        nt_popup_content_t c = content("T", 10);
        NT_CHECK(nt_overlay_push(&ov, &c) == 0);
    }
    nt_popup_content_t extra = content("X", 10);
    NT_CHECK(nt_overlay_push(&ov, &extra) == -1);
    NT_CHECK(ov.dropped == 1);

    /* Linha do tempo, começando perto da volta do contador de 32 bits. */
    uint32_t t0 = 0xFFFFFFFFu - MS(100);
    NT_CHECK(!nt_overlay_frame(&ov, t0).visible);
    nt_overlay_service(&ov, t0);
    NT_CHECK(ov.active && ov.count == 4);

    nt_overlay_frame_t f = nt_overlay_frame(&ov, t0);
    NT_CHECK(!f.visible);                         /* opacidade 0 no instante inicial */
    f = nt_overlay_frame(&ov, t0 + MS(10));
    NT_CHECK(f.visible && f.x < 0 && f.x > -256 && f.y == 10 && f.opacity < 256);
    unsigned last = 0;
    int last_x = -1000;
    for (uint32_t t = 10; t < 250; t += 10) {     /* entrada pela esquerda */
        f = nt_overlay_frame(&ov, t0 + MS(t));
        NT_CHECK(f.visible && f.opacity >= last && f.x >= last_x && f.x <= 0 && f.y == 10);
        last = f.opacity;
        last_x = f.x;
    }
    f = nt_overlay_frame(&ov, t0 + MS(250));
    NT_CHECK(f.visible && f.opacity == 256 && f.x == 0 && f.y == 10);
    f = nt_overlay_frame(&ov, t0 + MS(4249));
    NT_CHECK(f.opacity == 256 && f.x == 0);
    f = nt_overlay_frame(&ov, t0 + MS(4400));     /* saída pela esquerda */
    NT_CHECK(f.visible && f.opacity < 256 && f.x < 0);
    f = nt_overlay_frame(&ov, t0 + MS(4550));
    NT_CHECK(!f.visible);

    /* O popup só termina no service; antes disso não começa outro. */
    nt_overlay_service(&ov, t0 + MS(4000));
    NT_CHECK(ov.active && ov.count == 4);
    nt_overlay_service(&ov, t0 + MS(4550));
    NT_CHECK(!ov.active && ov.count == 4);
    nt_overlay_service(&ov, t0 + MS(4550 + 399));   /* intervalo de 400 ms */
    NT_CHECK(!ov.active);
    nt_overlay_service(&ov, t0 + MS(4550 + 400));
    NT_CHECK(ov.active && ov.count == 3);

    /* Superior direito entra pela direita. */
    nt_overlay_init(&ov, image);
    ov.position = NT_POS_TOP_RIGHT;
    nt_popup_content_t cr = content("R", 5);
    nt_overlay_push(&ov, &cr);
    nt_overlay_service(&ov, 0);
    f = nt_overlay_frame(&ov, MS(50));
    NT_CHECK(f.visible && f.x > 224 && f.y == 10);

    /* Inferior central entra por baixo. */
    nt_overlay_init(&ov, image);
    ov.position = NT_POS_BOTTOM_CENTER;
    nt_popup_content_t c = content("B", 5);
    nt_overlay_push(&ov, &c);
    nt_overlay_service(&ov, 0);
    f = nt_overlay_frame(&ov, MS(50));
    NT_CHECK(f.visible && f.y > 218);

    /* Duração configurável. */
    nt_overlay_init(&ov, image);
    ov.timing.hold_us = MS(1000);
    nt_overlay_push(&ov, &c);
    nt_overlay_service(&ov, 0);
    NT_CHECK(nt_overlay_frame(&ov, MS(1300)).visible);
    NT_CHECK(!nt_overlay_frame(&ov, MS(1550)).visible);

    /* Desenho: formato inválido não desenha; válido desenha. */
    static uint32_t fb[512 * 272];
    nt_canvas_t cv = { fb, 480, 272, 512, 9 };
    NT_CHECK(nt_overlay_draw(&ov, &cv, MS(500)) == 0);
    cv.fmt = NT_PF_8888;
    NT_CHECK(nt_overlay_draw(&ov, &cv, MS(500)) == 256 * 44);

    /* Título sem terminador é truncado com segurança. */
    nt_overlay_init(&ov, image);
    memset(&c, 'A', sizeof c);
    c.kind = NT_POPUP_TROPHY;
    c.tier = 200;   /* tier inválido vira bronze */
    c.lang = NT_LANG_PT;
    nt_overlay_push(&ov, &c);
    nt_overlay_service(&ov, 0);
    NT_CHECK(ov.active);

    return NT_TEST_RESULT();
}
