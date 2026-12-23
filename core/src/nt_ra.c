#include "nt/nt_ra.h"

#include <stdlib.h>
#include <string.h>

#include "nt/nt_trophy.h"
#include "rc_api_info.h"
#include "rc_api_request.h"
#include "rc_api_runtime.h"
#include "rc_api_user.h"
#include "rc_error.h"

/* ------------------------------------------------------------- pedidos */

static int take_form(rc_api_request_t *rq, int r, char *form, size_t cap)
{
    int n = -1;
    if (r == RC_OK && rq->post_data != NULL) {
        size_t len = strlen(rq->post_data);
        if (len < cap) {
            memcpy(form, rq->post_data, len + 1);
            n = (int)len;
        }
    }
    rc_api_destroy_request(rq);
    return n < 0 ? NT_RA_E_ARG : n;
}

int nt_ra_login_form(char *form, size_t cap, const char *user, const char *password)
{
    rc_api_login_request_t p;
    memset(&p, 0, sizeof p);
    p.username = user;
    p.password = password;
    rc_api_request_t rq;
    return take_form(&rq, rc_api_init_login_request(&rq, &p), form, cap);
}

int nt_ra_patch_form(char *form, size_t cap, const char *user, const char *token, uint32_t game_id)
{
    rc_api_fetch_game_data_request_t p;
    memset(&p, 0, sizeof p);
    p.username = user;
    p.api_token = token;
    p.game_id = game_id;
    rc_api_request_t rq;
    return take_form(&rq, rc_api_init_fetch_game_data_request(&rq, &p), form, cap);
}

int nt_ra_hashlib_form(char *form, size_t cap)
{
    rc_api_fetch_hash_library_request_t p;
    memset(&p, 0, sizeof p);
    p.console_id = NT_RA_CONSOLE_PSP;
    rc_api_request_t rq;
    return take_form(&rq, rc_api_init_fetch_hash_library_request(&rq, &p), form, cap);
}

/* ------------------------------------------------------------ respostas */

static rc_api_server_response_t server(const char *body, size_t len, int status)
{
    rc_api_server_response_t s;
    memset(&s, 0, sizeof s);
    s.body = body;
    s.body_length = len;
    s.http_status_code = status;
    return s;
}

static void copy(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    for (; src != NULL && src[n] != '\0' && n + 1 < cap; n++)
        dst[n] = src[n];
    dst[n] = '\0';
}

/* Mensagem do RA, ou um texto genérico. Retorna o código adequado. */
static int fail(const rc_api_response_t *r, int code, char err[NT_RA_ERR_MAX])
{
    if (r->error_message != NULL && r->error_message[0] != '\0') {
        copy(err, NT_RA_ERR_MAX, r->error_message);
        return NT_RA_E_SERVER;
    }
    copy(err, NT_RA_ERR_MAX, code == RC_NO_RESPONSE ? "sem resposta do RA" : "resposta ilegível do RA");
    return NT_RA_E_PARSE;
}

int nt_ra_login_parse(const char *body, size_t len, int status, nt_ra_login_t *out)
{
    memset(out, 0, sizeof *out);
    rc_api_server_response_t s = server(body, len, status);
    rc_api_login_response_t r;
    int code = rc_api_process_login_server_response(&r, &s);
    int ret = 0;
    if (code != RC_OK || !r.response.succeeded || r.api_token == NULL || r.api_token[0] == '\0') {
        ret = fail(&r.response, code, out->err);
    } else if (strlen(r.api_token) >= sizeof out->token || strlen(r.username) >= sizeof out->user) {
        copy(out->err, NT_RA_ERR_MAX, "token ou usuário grande demais");
        ret = NT_RA_E_PARSE;
    } else {
        copy(out->user, sizeof out->user, r.username);
        copy(out->token, sizeof out->token, r.api_token);
    }
    rc_api_destroy_login_response(&r);
    return ret;
}

/* ----------------------------------------------------------- texto TSV */

typedef struct {
    char *p;
    size_t n, cap;
    int oom;
} sb_t;

static void sb_put(sb_t *b, const char *s, size_t n)
{
    if (b->oom)
        return;
    if (b->n + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->n + n + 1)
            cap *= 2;
        char *q = realloc(b->p, cap);
        if (q == NULL) {
            b->oom = 1;
            return;
        }
        b->p = q;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = '\0';
}

static void sb_str(sb_t *b, const char *s)
{
    sb_put(b, s, strlen(s));
}

static void sb_u(sb_t *b, uint32_t v)
{
    char t[12];
    int k = 0;
    char r[12];
    do { t[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    for (int i = 0; i < k; i++)
        r[i] = t[k - 1 - i];
    sb_put(b, r, (size_t)k);
}

/*
 * clean() de ra_json_to_set.py: cada sequência de TAB/CR/LF vira um espaço,
 * os outros bytes de controle saem e os espaços das pontas também.
 */
static void sb_clean(sb_t *b, const char *s)
{
    if (s == NULL)
        return;
    size_t start = b->n;
    int in_ws = 0;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '\t' || c == '\r' || c == '\n') {
            if (!in_ws)
                sb_put(b, " ", 1);
            in_ws = 1;
            continue;
        }
        in_ws = 0;
        if (c < 0x20)
            continue;
        sb_put(b, s, 1);
    }
    if (b->oom)
        return;
    size_t a = start;
    while (a < b->n && b->p[a] == ' ')
        a++;
    size_t e = b->n;
    while (e > a && b->p[e - 1] == ' ')
        e--;
    memmove(b->p + start, b->p + a, e - a);
    b->n = start + (e - a);
    b->p[b->n] = '\0';
}

/* Texto limpo numa string própria (para comparar e medir). */
static char *cleaned(const char *s)
{
    sb_t b = { 0, 0, 0, 0 };
    sb_put(&b, "", 0);
    sb_clean(&b, s);
    if (b.oom) {
        free(b.p);
        return NULL;
    }
    return b.p;
}

/* safe_badge(): [A-Za-z0-9_-]{1,15}, senão "00000". */
static void safe_badge(const char *raw, char out[16])
{
    char *c = cleaned(raw);
    size_t n = c ? strlen(c) : 0;
    int ok = n >= 1 && n <= 15;
    for (size_t i = 0; ok && i < n; i++) {
        char ch = c[i];
        ok = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch == '-';
    }
    copy(out, 16, ok ? c : "00000");
    free(c);
}

static int by_id(const void *a, const void *b)
{
    uint32_t x = (*(const rc_api_achievement_definition_t *const *)a)->id;
    uint32_t y = (*(const rc_api_achievement_definition_t *const *)b)->id;
    return x < y ? -1 : x > y;
}

static int by_str16(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

int nt_ra_set_from_patch(const char *body, size_t len, int status, const char *hash, nt_ra_set_t *out)
{
    memset(out, 0, sizeof *out);
    rc_api_server_response_t s = server(body, len, status);
    rc_api_fetch_game_data_response_t r;
    int code = rc_api_process_fetch_game_data_server_response(&r, &s);
    if (code != RC_OK || !r.response.succeeded) {
        int e = fail(&r.response, code, out->err);
        rc_api_destroy_fetch_game_data_response(&r);
        return e;
    }
    int ret = 0;
    const rc_api_achievement_definition_t **rows = NULL;
    uint32_t n = 0;
    sb_t b = { 0, 0, 0, 0 };
    if (r.id == 0) {
        copy(out->err, NT_RA_ERR_MAX, "JSON sem ID do jogo");
        ret = NT_RA_E_PARSE;
        goto done;
    }
    if (r.console_id != 0 && r.console_id != NT_RA_CONSOLE_PSP) {
        copy(out->err, NT_RA_ERR_MAX, "jogo de outro console, não do PSP (41)");
        ret = NT_RA_E_CONSOLE;
        goto done;
    }
    rows = malloc((r.num_achievements ? r.num_achievements : 1) * sizeof *rows);
    if (rows == NULL) {
        ret = NT_RA_E_MEM;
        goto done;
    }
    for (uint32_t i = 0; i < r.num_achievements; i++) {
        const rc_api_achievement_definition_t *a = &r.achievements[i];
        if (a->category != RC_ACHIEVEMENT_CATEGORY_CORE || a->id == NT_RA_WARNING_ID)
            continue;
        char *m = cleaned(a->definition);
        int empty = m == NULL || m[0] == '\0';
        free(m);
        if (!empty)
            rows[n++] = a;
    }
    if (n == 0) {
        copy(out->err, NT_RA_ERR_MAX, "nenhuma conquista oficial com MemAddr no JSON");
        ret = NT_RA_E_EMPTY;
        goto done;
    }
    qsort(rows, n, sizeof *rows, by_id);   /* o patch não traz DisplayOrder: o pc_sync também fica por ID */

    out->badges = malloc(n * sizeof *out->badges);
    if (out->badges == NULL) {
        ret = NT_RA_E_MEM;
        goto done;
    }
    sb_str(&b, "V\t1\nG\t");
    sb_u(&b, r.id);
    sb_str(&b, "\t");
    size_t t0 = b.n;
    sb_clean(&b, r.title);
    if (b.n == t0) {
        sb_str(&b, "Jogo ");
        sb_u(&b, r.id);
    }
    sb_str(&b, "\t");
    sb_str(&b, hash != NULL && hash[0] ? hash : "-");
    sb_str(&b, "\t1\n");
    for (uint32_t i = 0; i < n; i++) {
        const rc_api_achievement_definition_t *a = rows[i];
        char badge[16];
        safe_badge(a->badge_name, badge);
        sb_str(&b, "A\t");
        sb_u(&b, a->id);
        sb_str(&b, "\t");
        sb_u(&b, a->points);
        sb_str(&b, "\t");
        sb_clean(&b, a->title);
        sb_str(&b, "\t");
        sb_clean(&b, a->description);
        sb_str(&b, "\t");
        sb_str(&b, badge);
        sb_str(&b, "\t");
        sb_clean(&b, a->definition);
        sb_str(&b, "\n");
        memcpy(out->badges[i], badge, 16);
    }
    if (b.oom) {
        ret = NT_RA_E_MEM;
        goto done;
    }
    /* Badges distintos, em ordem (como sorted(set(...)) do pc_sync). */
    qsort(out->badges, n, sizeof *out->badges, by_str16);
    uint32_t k = 0;
    for (uint32_t i = 0; i < n; i++)
        if (k == 0 || strcmp(out->badges[k - 1], out->badges[i]) != 0)
            memmove(out->badges[k++], out->badges[i], 16);
    out->nbadges = k;
    /* Ícone do jogo: só dígitos, como o pc_sync aceita (/Images/<número>.png). */
    if (r.image_name != NULL) {
        size_t il = strlen(r.image_name);
        int ok = il >= 1 && il <= 10;
        for (size_t i = 0; ok && i < il; i++)
            ok = r.image_name[i] >= '0' && r.image_name[i] <= '9';
        if (ok)
            copy(out->image, sizeof out->image, r.image_name);
    }
    out->game_id = r.id;
    out->count = n;
    out->text = b.p;
    out->len = b.n;
    b.p = NULL;

done:
    free(b.p);
    free(rows);
    rc_api_destroy_fetch_game_data_response(&r);
    if (ret != 0) {
        free(out->badges);
        out->badges = NULL;
        out->nbadges = 0;
    }
    return ret;
}

void nt_ra_set_free(nt_ra_set_t *s)
{
    free(s->text);
    free(s->badges);
    s->text = NULL;
    s->badges = NULL;
}

/* ---------------------------------------------------------- hashes.dat */

typedef struct {
    char hash[33];
    uint32_t game_id;
    uint32_t order;
} hrow_t;

static int by_hash_then_order(const void *a, const void *b)
{
    const hrow_t *x = a, *y = b;
    int c = strcmp(x->hash, y->hash);
    if (c != 0)
        return c;
    return x->order < y->order ? -1 : x->order > y->order;
}

int nt_ra_hashes_from_library(const char *body, size_t len, int status, char **text, size_t *text_len,
                              uint32_t *count, char err[NT_RA_ERR_MAX])
{
    *text = NULL;
    *text_len = 0;
    *count = 0;
    err[0] = '\0';
    rc_api_server_response_t s = server(body, len, status);
    rc_api_fetch_hash_library_response_t r;
    int code = rc_api_process_fetch_hash_library_server_response(&r, &s);
    if (code != RC_OK || !r.response.succeeded) {
        int e = fail(&r.response, code, err);
        rc_api_destroy_fetch_hash_library_response(&r);
        return e;
    }
    hrow_t *rows = malloc((r.num_entries ? r.num_entries : 1) * sizeof *rows);
    if (rows == NULL) {
        rc_api_destroy_fetch_hash_library_response(&r);
        return NT_RA_E_MEM;
    }
    uint32_t n = 0;
    for (uint32_t i = 0; i < r.num_entries; i++) {
        const char *h = r.entries[i].hash;
        if (h == NULL || strlen(h) != 32 || r.entries[i].game_id == 0)
            continue;
        hrow_t *w = &rows[n];
        int ok = 1;
        for (int k = 0; k < 32; k++) {
            char c = h[k];
            if (c >= 'A' && c <= 'F')
                c = (char)(c + 32);
            ok = ok && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
            w->hash[k] = c;
        }
        w->hash[32] = '\0';
        if (!ok)
            continue;
        w->game_id = r.entries[i].game_id;
        w->order = i;
        n++;
    }
    rc_api_destroy_fetch_hash_library_response(&r);
    qsort(rows, n, sizeof *rows, by_hash_then_order);
    sb_t b = { 0, 0, 0, 0 };
    sb_str(&b, "V\t1\n");
    uint32_t kept = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (i + 1 < n && strcmp(rows[i].hash, rows[i + 1].hash) == 0)
            continue;   /* hash repetido: vale o último, como no dict do Python */
        sb_str(&b, "H\t");
        sb_str(&b, rows[i].hash);
        sb_str(&b, "\t");
        sb_u(&b, rows[i].game_id);
        sb_str(&b, "\n");
        kept++;
    }
    free(rows);
    if (b.oom) {
        free(b.p);
        return NT_RA_E_MEM;
    }
    *text = b.p;
    *text_len = b.n;
    *count = kept;
    return 0;
}

/* ----------------------------------------------------------------- ícone */

void nt_ra_icon_resize(const uint8_t *rgba, int w, int h, uint8_t out[NT_RA_ICON * NT_RA_ICON * 4])
{
    const int size = NT_RA_ICON;
    for (int oy = 0; oy < size; oy++) {
        double y0 = (double)oy * h / size, y1 = (double)(oy + 1) * h / size;
        for (int ox = 0; ox < size; ox++) {
            double x0 = (double)ox * w / size, x1 = (double)(ox + 1) * w / size;
            double acc[4] = { 0.0, 0.0, 0.0, 0.0 }, area = 0.0;
            int sy_end = (int)(y1 + 0.999999);
            if (sy_end > h) sy_end = h;
            int sx_end = (int)(x1 + 0.999999);
            if (sx_end > w) sx_end = w;
            for (int sy = (int)y0; sy < sy_end; sy++) {
                double wy = (y1 < sy + 1 ? y1 : sy + 1) - (y0 > sy ? y0 : sy);
                if (wy <= 0)
                    continue;
                for (int sx = (int)x0; sx < sx_end; sx++) {
                    double wx = (x1 < sx + 1 ? x1 : sx + 1) - (x0 > sx ? x0 : sx);
                    if (wx <= 0)
                        continue;
                    double k = wx * wy;
                    const uint8_t *px = rgba + ((size_t)sy * (size_t)w + (size_t)sx) * 4;
                    double al = px[3] / 255.0;
                    acc[0] += px[0] * al * k;
                    acc[1] += px[1] * al * k;
                    acc[2] += px[2] * al * k;
                    acc[3] += al * k;
                    area += k;
                }
            }
            uint8_t *o = out + ((size_t)oy * size + (size_t)ox) * 4;
            for (int c = 0; c < 3; c++) {
                int v = 0;
                if (acc[3] > 0) {
                    v = (int)(acc[c] / acc[3] + 0.5);
                    if (v > 255) v = 255;
                }
                o[c] = (uint8_t)v;
            }
            int a = 0;
            if (area > 0) {
                a = (int)(acc[3] / area * 255 + 0.5);
                if (a > 255) a = 255;
            }
            o[3] = (uint8_t)a;
        }
    }
}
