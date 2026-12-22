#include "nt/nt_ach.h"

#include "rc_runtime.h"
#include "nt/nt_trophy.h"

int nt_ra_addr_ok(uint32_t addr, uint32_t n, uint32_t ram_size)
{
    if (n == 0 || n > 4 || addr >= ram_size || ram_size - addr < n)
        return -1;
    return 0;
}

size_t nt_ach_runtime_size(void)
{
    return sizeof(rc_runtime_t);
}

void nt_ach_init(nt_ach_engine_t *e, void *runtime_mem, nt_ach_info_t *achs, uint32_t cap,
                 nt_peek_t peek, nt_unlock_t on_unlock, nt_ach_log_t log, void *user)
{
    uint8_t *p = (uint8_t *)e;
    for (size_t k = 0; k < sizeof *e; k++)
        p[k] = 0;
    e->runtime = runtime_mem;
    e->achs = achs;
    e->cap = cap;
    e->peek = peek;
    e->on_unlock = on_unlock;
    e->log = log;
    e->user = user;
    rc_runtime_init((rc_runtime_t *)runtime_mem);
}

static void say(nt_ach_engine_t *e, const char *msg)
{
    if (e->log != 0)
        e->log(e->user, msg);
}

typedef struct {
    nt_ach_engine_t *e;
    const uint32_t *earned;
    uint32_t n_earned;
} load_ctx_t;

static void on_set_ach(void *user, const nt_set_ach_t *a)
{
    load_ctx_t *c = (load_ctx_t *)user;
    nt_ach_engine_t *e = c->e;
    if (a->id == NT_RA_WARNING_ID) {
        say(e, "rc: conquista de aviso do RA ignorada");
        return;
    }
    e->stats.loaded++;
    if (e->count >= e->cap) {
        say(e, "rc: tabela de conquistas cheia");
        return;
    }
    nt_ach_info_t *info = &e->achs[e->count];
    info->id = a->id;
    info->points = (uint16_t)a->points;
    info->tier = (uint8_t)nt_tier_from_points(a->points);
    info->earned = 0;
    for (size_t k = 0; k < sizeof info->title; k++) info->title[k] = a->title[k];
    for (size_t k = 0; k < sizeof info->badge; k++) info->badge[k] = a->badge[k];
    for (uint32_t k = 0; k < c->n_earned; k++)
        if (c->earned[k] == a->id)
            info->earned = 1;
    e->count++;

    if (!info->earned)
        for (uint32_t k = 0; k < e->n_off; k++)
            if (e->off[k] == a->id) {
                e->stats.user_off++;
                info->earned = 2;   /* desligada: não conta para a Platina */
                return;
            }

    if (info->earned) {
        e->stats.already++;
        return;
    }
    int r = rc_runtime_activate_achievement((rc_runtime_t *)e->runtime, a->id, a->memaddr, 0, 0);
    if (r == RC_OK) {
        e->stats.active++;
    } else {
        e->stats.rejected++;
        info->earned = 2;   /* não avaliável: não conta para a Platina */
    }
}

int nt_ach_load(nt_ach_engine_t *e, char *set_buf, size_t len,
                const uint32_t *earned, uint32_t n_earned, int platinum_earned)
{
    load_ctx_t c = { e, earned, n_earned };
    nt_set_stats_t st;
    e->count = 0;
    if (nt_set_parse(set_buf, len, &e->game, on_set_ach, &c, &st) != 0 || !st.has_game) {
        say(e, "rc: .set invalido ou sem linha G");
        return -1;
    }
    e->platinum_done = platinum_earned;
    return 0;
}

int nt_ach_load_stream(nt_ach_engine_t *e, nt_read_fn read, void *rd, char *line, size_t cap,
                       const uint32_t *earned, uint32_t n_earned, int platinum_earned)
{
    load_ctx_t c = { e, earned, n_earned };
    nt_set_stats_t st;
    e->count = 0;
    if (nt_set_parse_stream(read, rd, line, cap, &e->game, on_set_ach, &c, &st) != 0 || !st.has_game) {
        say(e, "rc: .set invalido, ilegivel ou sem linha G");
        return -1;
    }
    e->stats.too_long = st.too_long;
    if (st.too_long > 0)
        say(e, "rc: conquista com condicao longa demais ignorada");
    e->platinum_done = platinum_earned;
    return 0;
}

void nt_ach_set_off(nt_ach_engine_t *e, const uint32_t *ids, uint32_t n)
{
    e->off = ids;
    e->n_off = ids != 0 ? n : 0;
}

/* O rc_runtime chama o tratador sem ponteiro de usuário: um motor por vez. */
static nt_ach_engine_t *g_frame_engine;

static uint32_t RC_CCONV peek_cb(uint32_t address, uint32_t num_bytes, void *ud)
{
    nt_ach_engine_t *e = (nt_ach_engine_t *)ud;
    return e->peek(e->user, address, num_bytes);
}

static nt_ach_info_t *find(nt_ach_engine_t *e, uint32_t id)
{
    for (uint32_t i = 0; i < e->count; i++)
        if (e->achs[i].id == id)
            return &e->achs[i];
    return 0;
}

static void RC_CCONV event_cb(const rc_runtime_event_t *ev)
{
    nt_ach_engine_t *e = g_frame_engine;
    if (e == 0)
        return;
    if (ev->type == RC_RUNTIME_EVENT_ACHIEVEMENT_TRIGGERED) {
        nt_ach_info_t *a = find(e, ev->id);
        rc_runtime_deactivate_achievement((rc_runtime_t *)e->runtime, ev->id);
        if (a == 0 || a->earned)
            return;
        a->earned = 1;
        e->stats.unlocked++;
        if (e->on_unlock != 0)
            e->on_unlock(e->user, e, a, 0);

        uint32_t got, total;
        nt_ach_progress(e, &got, &total);
        if (!e->platinum_done && total > 0 && got == total) {
            e->platinum_done = 1;
            if (e->on_unlock != 0)
                e->on_unlock(e->user, e, 0, 1);
        }
    } else if (ev->type == RC_RUNTIME_EVENT_ACHIEVEMENT_DISABLED) {
        e->stats.disabled++;
        say(e, "rc: conquista desativada (endereco invalido)");
    }
}

void nt_ach_frame(nt_ach_engine_t *e)
{
    if (e == 0 || e->runtime == 0)
        return;
    g_frame_engine = e;
    rc_runtime_do_frame((rc_runtime_t *)e->runtime, event_cb, peek_cb, e, 0);
    g_frame_engine = 0;
    e->stats.frames++;
}

void nt_ach_shutdown(nt_ach_engine_t *e)
{
    if (e != 0 && e->runtime != 0) {
        rc_runtime_destroy((rc_runtime_t *)e->runtime);
        e->runtime = 0;
    }
}

void nt_ach_progress(const nt_ach_engine_t *e, uint32_t *earned, uint32_t *total)
{
    uint32_t got = 0, all = 0;
    for (uint32_t i = 0; i < e->count; i++) {
        if (e->achs[i].earned == 2)
            continue;   /* memaddr recusado: fora da conta */
        all++;
        if (e->achs[i].earned == 1)
            got++;
    }
    *earned = got;
    *total = all;
}
