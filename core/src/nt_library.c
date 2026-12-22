#include "nt/nt_library.h"

#include "nt/nt_popup.h"

static void zero(void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--)
        *b++ = 0;
}

static void copy_str(char *dst, size_t cap, const char *src)
{
    size_t k = 0;
    while (src != 0 && src[k] != '\0' && k < cap - 1)
        k++;
    if (src != 0 && src[k] != '\0')
        while (k > 0 && ((unsigned char)src[k] & 0xC0) == 0x80)
            k--;
    for (size_t i = 0; i < k; i++)
        dst[i] = src[i];
    dst[k] = '\0';
}

static int str_eq(const char *a, const char *b)
{
    while (*a != '\0' && *a == *b) { a++; b++; }
    return *a == *b;
}

void nt_lib_init(nt_library_t *lib)
{
    zero(lib, sizeof *lib);
}

static int is_upper(char c) { return c >= 'A' && c <= 'Z'; }
static int is_digit(char c) { return c >= '0' && c <= '9'; }

static int find_serial(const nt_library_t *lib, const char *serial)
{
    for (uint32_t i = 0; i < lib->count; i++)
        if (str_eq(lib->games[i].serial, serial))
            return (int)i;
    return -1;
}

static int add_game(nt_library_t *lib, const char *serial)
{
    int i = find_serial(lib, serial);
    if (i >= 0)
        return i;
    if (lib->count >= NT_LIB_MAX_GAMES)
        return -1;
    nt_lib_game_t *g = &lib->games[lib->count];
    zero(g, sizeof *g);
    copy_str(g->serial, sizeof g->serial, serial);
    return (int)lib->count++;
}

int nt_lib_add_save(nt_library_t *lib, const char *dir_name, const char *title)
{
    if (dir_name == 0)
        return -1;
    lib->saves_seen++;
    /* Serial: 4 letras + 5 dígitos no começo do nome da pasta. */
    for (int k = 0; k < 4; k++)
        if (!is_upper(dir_name[k]))
            return -1;
    for (int k = 4; k < 9; k++)
        if (!is_digit(dir_name[k]))
            return -1;
    char serial[NT_SERIAL_MAX];
    for (int k = 0; k < 9; k++)
        serial[k] = dir_name[k];
    serial[9] = '\0';
    if (str_eq(serial, "NTRO00001"))
        return -1;   /* o save do próprio NTrophy */
    int i = add_game(lib, serial);
    if (i < 0)
        return -1;
    nt_lib_game_t *g = &lib->games[i];
    g->flags |= NT_GF_SAVE;
    if (g->title[0] == '\0' && title != 0 && title[0] != '\0')
        copy_str(g->title, sizeof g->title, title);
    return i;
}

void nt_lib_apply_index(nt_library_t *lib, const char *index, size_t len)
{
    if (index == 0)
        return;
    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && index[i] != '\n')
            i++;
        size_t stop = i;
        if (i < len)
            i++;
        if (stop > start && index[stop - 1] == '\r')
            stop--;
        if (stop - start < 3 || index[start] != 'I' || index[start + 1] != '\t')
            continue;
        /* Serial é o primeiro campo; o resto é validado por nt_index_lookup. */
        char serial[NT_SERIAL_MAX * 2];
        size_t k = 0;
        for (size_t p = start + 2; p < stop && index[p] != '\t' && k < sizeof serial - 1; p++)
            serial[k++] = index[p];
        serial[k] = '\0';
        uint32_t game_id = 0;
        char file[NT_SET_FILE_MAX];
        if (nt_index_lookup(index + start, stop - start, serial, &game_id, file) != 0)
            continue;
        char norm[NT_SERIAL_MAX];
        nt_serial_normalize(serial, norm);
        int gi = add_game(lib, norm);
        if (gi < 0)
            continue;
        lib->games[gi].game_id = game_id;
        lib->games[gi].flags |= NT_GF_INDEX;
    }
}

typedef struct {
    uint32_t total, points;
} set_sum_t;

static void sum_ach(void *user, const nt_set_ach_t *a)
{
    set_sum_t *s = (set_sum_t *)user;
    s->total++;
    s->points += a->points;
}

void nt_lib_apply_set(nt_library_t *lib, uint32_t game_id, char *set_buf, size_t len)
{
    set_sum_t sum = { 0, 0 };
    nt_set_game_t game;
    nt_set_stats_t st;
    if (nt_set_parse(set_buf, len, &game, sum_ach, &sum, &st) != 0 || !st.has_game)
        return;
    for (uint32_t i = 0; i < lib->count; i++) {
        nt_lib_game_t *g = &lib->games[i];
        if (g->game_id != game_id)
            continue;
        g->flags |= NT_GF_SET;
        g->total = sum.total;
        g->points_total = sum.points;
        if (g->title[0] == '\0')
            copy_str(g->title, sizeof g->title, game.title);
    }
}

void nt_lib_apply_trophies(nt_library_t *lib, const nt_trophy_rec_t *recs, uint32_t count)
{
    for (uint32_t i = 0; i < lib->count; i++) {
        nt_lib_game_t *g = &lib->games[i];
        g->earned = g->points_earned = g->pending = 0;
        g->by_tier[0] = g->by_tier[1] = g->by_tier[2] = g->by_tier[3] = 0;
        g->last_unlock = 0;
        g->platinum = 0;
        if (g->game_id == 0)
            continue;
        for (uint32_t k = 0; k < count; k++) {
            const nt_trophy_rec_t *r = &recs[k];
            if (r->game_id != g->game_id)
                continue;
            if (r->ach_id == NT_ACH_PLATINUM) {
                g->platinum = 1;
                if (g->by_tier[3] < 255) g->by_tier[3]++;
            } else {
                g->earned++;
                g->points_earned += r->points;
                if (r->tier < 3 && g->by_tier[r->tier] < 255)
                    g->by_tier[r->tier]++;
            }
            /* A Platina é só do NTrophy: não existe no RA e nunca é enviada. */
            if (r->ach_id != NT_ACH_PLATINUM && !(r->flags & (NT_TF_SYNCED | NT_TF_ASSISTED | NT_TF_REJECTED)))
                g->pending++;
            if (r->unlock_rtc > g->last_unlock)
                g->last_unlock = r->unlock_rtc;
        }
    }
}

/* -1 se a vem antes de b. */
static int compare(const nt_lib_game_t *a, const nt_lib_game_t *b)
{
    int sa = (a->flags & NT_GF_SET) != 0, sb = (b->flags & NT_GF_SET) != 0;
    if (sa != sb)
        return sa ? -1 : 1;
    if (a->last_unlock != b->last_unlock)
        return a->last_unlock > b->last_unlock ? -1 : 1;
    const char *x = a->title[0] ? a->title : a->serial;
    const char *y = b->title[0] ? b->title : b->serial;
    for (;; x++, y++) {
        unsigned cx = (unsigned char)*x, cy = (unsigned char)*y;
        if (cx >= 'a' && cx <= 'z') cx -= 32;
        if (cy >= 'a' && cy <= 'z') cy -= 32;
        if (cx != cy)
            return cx < cy ? -1 : 1;
        if (cx == 0)
            return 0;
    }
}

void nt_lib_sort(nt_library_t *lib)
{
    /* Inserção: estável e suficiente para 128 jogos. */
    for (uint32_t i = 1; i < lib->count; i++) {
        nt_lib_game_t tmp = lib->games[i];
        uint32_t j = i;
        while (j > 0 && compare(&tmp, &lib->games[j - 1]) < 0) {
            lib->games[j] = lib->games[j - 1];
            j--;
        }
        lib->games[j] = tmp;
    }
}

int nt_lib_find_game(const nt_library_t *lib, uint32_t game_id)
{
    for (uint32_t i = 0; i < lib->count; i++)
        if (lib->games[i].game_id == game_id && game_id != 0)
            return (int)i;
    return -1;
}

nt_lib_totals_t nt_lib_totals(const nt_library_t *lib)
{
    nt_lib_totals_t t;
    zero(&t, sizeof t);
    for (uint32_t i = 0; i < lib->count; i++) {
        const nt_lib_game_t *g = &lib->games[i];
        if (g->flags & NT_GF_SET)
            t.games_with_set++;
        t.trophies += g->earned + (g->platinum ? 1u : 0u);
        for (int k = 0; k < 4; k++)
            t.by_tier[k] += g->by_tier[k];
        t.points += g->points_earned;
        t.pending += g->pending;
    }
    return t;
}

typedef struct {
    const nt_trophy_rec_t *recs;
    uint32_t count;
    int filter;
    nt_lib_ach_t *out;
    uint32_t cap;
    uint32_t n;
    uint32_t game_id;
} detail_ctx_t;

static void detail_ach(void *user, const nt_set_ach_t *a)
{
    detail_ctx_t *c = (detail_ctx_t *)user;
    const nt_trophy_rec_t *r = 0;
    for (uint32_t k = 0; k < c->count; k++)
        if (c->recs[k].game_id == c->game_id && c->recs[k].ach_id == a->id) {
            r = &c->recs[k];
            break;
        }
    if ((c->filter == NT_FILTER_EARNED && r == 0) || (c->filter == NT_FILTER_LOCKED && r != 0))
        return;
    if (c->n >= c->cap)
        return;
    nt_lib_ach_t *o = &c->out[c->n++];
    zero(o, sizeof *o);
    o->id = a->id;
    o->points = (uint16_t)a->points;
    o->tier = (uint8_t)nt_tier_from_points(a->points);
    copy_str(o->title, sizeof o->title, a->title);
    copy_str(o->desc, sizeof o->desc, a->desc);
    copy_str(o->badge, sizeof o->badge, a->badge);
    if (r != 0) {
        o->earned = 1;
        o->unlock_rtc = r->unlock_rtc;
        o->flags = r->flags;
    }
}

uint32_t nt_lib_game_detail(char *set_buf, size_t len, const nt_trophy_rec_t *recs, uint32_t count,
                            int filter, nt_lib_ach_t *out, uint32_t cap)
{
    detail_ctx_t c = { recs, count, filter, out, cap, 0, 0 };
    /* Acha o game_id na linha G sem consumir o buffer. */
    for (size_t i = 0; i + 2 < len; i++) {
        if ((i == 0 || set_buf[i - 1] == '\n') && set_buf[i] == 'G' && set_buf[i + 1] == '\t') {
            uint32_t id = 0;
            for (size_t p = i + 2; p < len && set_buf[p] >= '0' && set_buf[p] <= '9'; p++)
                id = id * 10u + (uint32_t)(set_buf[p] - '0');
            c.game_id = id;
            break;
        }
    }
    nt_set_game_t game;
    if (nt_set_parse(set_buf, len, &game, detail_ach, &c, 0) != 0)
        return 0;
    return c.n;
}

uint32_t nt_lib_recent(const nt_trophy_rec_t *recs, uint32_t count, uint32_t *out_idx, uint32_t n)
{
    uint32_t got = 0;
    for (uint32_t k = 0; k < count; k++) {
        /* Inserção ordenada por unlock_rtc decrescente, mantendo só os n maiores. */
        uint32_t pos = got;
        while (pos > 0 && recs[out_idx[pos - 1]].unlock_rtc < recs[k].unlock_rtc)
            pos--;
        if (pos >= n)
            continue;
        uint32_t end = got < n ? got : n - 1;
        for (uint32_t j = end; j > pos; j--)
            out_idx[j] = out_idx[j - 1];
        out_idx[pos] = k;
        if (got < n)
            got++;
    }
    return got;
}
