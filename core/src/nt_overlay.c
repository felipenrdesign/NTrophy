#include "nt/nt_overlay.h"

#include <stddef.h>

nt_timing_t nt_timing_default(void)
{
    nt_timing_t t;
    t.enter_us = 250u * 1000u;
    t.hold_us  = 4000u * 1000u;
    t.exit_us  = 300u * 1000u;
    t.gap_us   = 400u * 1000u;
    t.slide_px = 12;
    return t;
}

void nt_overlay_init(nt_overlay_t *ov, uint8_t *image_buf)
{
    uint8_t *p = (uint8_t *)ov;
    for (size_t i = 0; i < sizeof *ov; i++)
        p[i] = 0;
    ov->timing = nt_timing_default();
    ov->position = NT_POS_TOP_LEFT;
    ov->image.px = image_buf;
    ov->image.w = NT_POPUP_W;
    ov->image.h = NT_POPUP_H;
}

int nt_overlay_push(nt_overlay_t *ov, const nt_popup_content_t *c)
{
    if (ov->count >= NT_OVERLAY_QUEUE_MAX) {
        ov->dropped++;
        return -1;
    }
    unsigned slot = (ov->head + ov->count) % NT_OVERLAY_QUEUE_MAX;
    ov->queue[slot] = *c;
    ov->queue[slot].title[NT_TITLE_MAX - 1] = '\0';
    ov->queue[slot].badge[NT_BADGE_MAX - 1] = '\0';
    ov->count++;
    return 0;
}

static uint32_t total_us(const nt_timing_t *t)
{
    return t->enter_us + t->hold_us + t->exit_us;
}

void nt_overlay_service(nt_overlay_t *ov, uint32_t now_us)
{
    if (ov->active) {
        if (now_us - ov->start_us < total_us(&ov->timing))
            return;
        ov->active = 0;
        ov->gap_pending = 1;
        ov->end_us = now_us;
    }
    if (ov->gap_pending) {
        if (now_us - ov->end_us < ov->timing.gap_us)
            return;
        ov->gap_pending = 0;
    }
    if (ov->count == 0 || ov->image.px == NULL)
        return;

    const nt_popup_content_t *c = &ov->queue[ov->head];
    const uint8_t *icon = NULL;
    if (ov->load_icon != NULL && c->badge[0] != '\0'
        && ov->load_icon(ov->loader_user, c->badge, ov->icon) == 0)
        icon = ov->icon;
    nt_popup_compose(&ov->image, c, icon, nt_overlay_edge(ov->position));

    ov->head = (uint8_t)((ov->head + 1) % NT_OVERLAY_QUEUE_MAX);
    ov->count--;
    ov->start_us = now_us;
    /* Barreira de compilador: a imagem precisa estar escrita antes de
     * "active" virar 1. O PSP tem um só núcleo, então isso basta. */
    __asm__ __volatile__("" ::: "memory");
    ov->active = 1;
}

int nt_overlay_edge(int position)
{
    switch (position) {
    case NT_POS_TOP_RIGHT: return NT_EDGE_RIGHT;
    case NT_POS_TOP_CENTER:
    case NT_POS_BOTTOM_CENTER: return NT_EDGE_NONE;
    case NT_POS_TOP_LEFT:
    default: return NT_EDGE_LEFT;
    }
}

void nt_overlay_rest_pos(int position, int *x, int *y)
{
    switch (position) {
    case NT_POS_TOP_RIGHT:
        *x = NT_SCREEN_W - NT_POPUP_W;
        *y = NT_POPUP_MARGIN;
        break;
    case NT_POS_TOP_CENTER:
        *x = (NT_SCREEN_W - NT_POPUP_W) / 2;
        *y = NT_POPUP_MARGIN;
        break;
    case NT_POS_BOTTOM_CENTER:
        *x = (NT_SCREEN_W - NT_POPUP_W) / 2;
        *y = NT_SCREEN_H - NT_POPUP_MARGIN - NT_POPUP_H;
        break;
    case NT_POS_TOP_LEFT:
    default:
        *x = 0;
        *y = NT_POPUP_MARGIN;
        break;
    }
}

/* Curvas em ponto fixo 0..256. */
static unsigned ease_out_cubic(unsigned p)
{
    unsigned q = 256u - p;
    return 256u - ((q * q * q) >> 16);
}

static unsigned ease_in_quad(unsigned p)
{
    return (p * p) >> 8;
}

static unsigned progress(uint32_t t, uint32_t dur)
{
    if (dur == 0 || t >= dur)
        return 256u;
    return (unsigned)(((uint64_t)t << 8) / dur);
}

nt_overlay_frame_t nt_overlay_frame(const nt_overlay_t *ov, uint32_t now_us)
{
    nt_overlay_frame_t f = { 0, 0, 0, 0 };
    if (!ov->active)
        return f;

    const nt_timing_t *t = &ov->timing;
    uint32_t el = now_us - ov->start_us;
    unsigned opacity, slide;   /* slide: 0 = repouso, 256 = deslocado */

    if (el < t->enter_us) {
        unsigned e = ease_out_cubic(progress(el, t->enter_us));
        opacity = e;
        slide = 256u - e;
    } else if (el < t->enter_us + t->hold_us) {
        opacity = 256u;
        slide = 0;
    } else if (el < total_us(t)) {
        unsigned e = ease_in_quad(progress(el - t->enter_us - t->hold_us, t->exit_us));
        opacity = 256u - e;
        slide = e;
    } else {
        return f;
    }
    if (opacity == 0)
        return f;

    int x, y;
    nt_overlay_rest_pos(ov->position, &x, &y);
    /* Nas laterais, entra de fora da tela; no centro, desliza slide_px. */
    switch (nt_overlay_edge(ov->position)) {
    case NT_EDGE_LEFT:
        x -= (int)(((unsigned)NT_POPUP_W * slide + 128u) >> 8);
        break;
    case NT_EDGE_RIGHT:
        x += (int)(((unsigned)NT_POPUP_W * slide + 128u) >> 8);
        break;
    default: {
        int off = (int)(((unsigned)t->slide_px * slide + 128u) >> 8);
        y += (ov->position == NT_POS_BOTTOM_CENTER) ? off : -off;
        break;
    }
    }

    f.visible = 1;
    f.x = x;
    f.y = y;
    f.opacity = opacity;
    return f;
}

int nt_overlay_draw(const nt_overlay_t *ov, const nt_canvas_t *cv, uint32_t now_us)
{
    nt_overlay_frame_t f = nt_overlay_frame(ov, now_us);
    if (!f.visible)
        return 0;
    int n = nt_canvas_blend(cv, f.x, f.y, &ov->image, f.opacity);
    return n < 0 ? 0 : n;
}
