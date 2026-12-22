#include "nt/nt_store.h"

/* ------------------------------------------------------------ incorporação */

#define NT_MERGE_SESSIONS 32

typedef struct {
    nt_trophy_set_t *set;
    nt_merge_stats_t *st;
    nt_je_session_t sessions[NT_MERGE_SESSIONS];
    uint32_t nsessions;     /* total visto; o anel guarda os últimos 32 */
} merge_ctx_t;

static void on_session(void *user, const nt_je_session_t *s)
{
    merge_ctx_t *m = (merge_ctx_t *)user;
    m->sessions[m->nsessions % NT_MERGE_SESSIONS] = *s;
    m->nsessions++;
}

static const nt_je_session_t *find_session(const merge_ctx_t *m, uint32_t id)
{
    uint32_t n = m->nsessions < NT_MERGE_SESSIONS ? m->nsessions : NT_MERGE_SESSIONS;
    /* Do mais recente para o mais antigo. */
    for (uint32_t k = 0; k < n; k++) {
        const nt_je_session_t *s = &m->sessions[(m->nsessions - 1 - k) % NT_MERGE_SESSIONS];
        if (s->session_id == id)
            return s;
    }
    return 0;
}

static int64_t diff_s(uint64_t a, uint64_t b)
{
    return a >= b ? (int64_t)(a - b) : -(int64_t)(b - a);
}

static void on_trophy(void *user, const nt_je_trophy_t *t)
{
    merge_ctx_t *m = (merge_ctx_t *)user;
    nt_trophy_set_t *set = m->set;
    nt_trophy_rec_t r = t->rec;
    r.flags &= (uint8_t)(NT_TF_ASSISTED | NT_TF_CLOCK_SUSPECT);   /* o plugin não decide sync */

    if (r.game_id == 0 || r.ach_id == NT_RA_WARNING_ID) {
        m->st->test_ignored++;
        return;
    }

    const nt_je_session_t *s = find_session(m, r.session_id);
    if (s != 0) {
        if (s->flags & NT_SF_CHEATS)
            r.flags |= NT_TF_ASSISTED;
        int64_t by_rtc = diff_s(r.unlock_rtc, s->rtc);
        int64_t by_mono = diff_s(t->mono_us, s->mono_us) / 1000000;
        int64_t gap = by_rtc - by_mono;
        if (gap > NT_CLOCK_TOLERANCE_S || gap < -NT_CLOCK_TOLERANCE_S)
            r.flags |= NT_TF_CLOCK_SUSPECT;
    }
    if (r.flags & NT_TF_ASSISTED)
        m->st->assisted++;
    if (r.flags & NT_TF_CLOCK_SUSPECT)
        m->st->clock_suspect++;

    long i = nt_trophy_find(set->recs, set->count, r.game_id, r.ach_id);
    if (i >= 0) {
        nt_trophy_rec_t *e = &set->recs[i];
        m->st->duplicates++;
        if (r.unlock_rtc < e->unlock_rtc && !(e->flags & NT_TF_SYNCED)) {
            e->unlock_rtc = r.unlock_rtc;
            e->session_id = r.session_id;
            e->flags = (uint8_t)((e->flags & NT_TF_REJECTED) | r.flags);
            m->st->updated++;
        }
        return;
    }
    if (set->count >= set->cap) {
        m->st->full++;
        return;
    }
    set->recs[set->count++] = r;
    m->st->added++;
}

nt_merge_stats_t nt_merge_journal(nt_trophy_set_t *set, const uint8_t *journal, size_t len)
{
    nt_merge_stats_t st;
    uint8_t *p = (uint8_t *)&st;
    for (size_t k = 0; k < sizeof st; k++)
        p[k] = 0;
    if (set == 0 || journal == 0)
        return st;
    merge_ctx_t m;
    m.set = set;
    m.st = &st;
    m.nsessions = 0;
    nt_journal_visitor_t v = { on_session, on_trophy, &m, 0 };
    st.journal = nt_journal_scan(journal, len, &v);
    return st;
}

/* --------------------------------------------------- conquistas obtidas */

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"

typedef struct {
    uint32_t game_id;
    uint32_t *out;
    uint32_t cap;
    uint32_t n;
    int *platinum;
} earned_ctx_t;

static void earned_add(earned_ctx_t *c, uint32_t game_id, uint32_t ach_id)
{
    if (game_id != c->game_id || game_id == 0)
        return;
    if (ach_id == NT_ACH_PLATINUM) {
        *c->platinum = 1;
        return;
    }
    for (uint32_t i = 0; i < c->n; i++)
        if (c->out[i] == ach_id)
            return;
    if (c->n < c->cap)
        c->out[c->n++] = ach_id;
}

static void earned_on_trophy(void *user, const nt_je_trophy_t *t)
{
    earned_add((earned_ctx_t *)user, t->rec.game_id, t->rec.ach_id);
}

uint32_t nt_collect_earned(const uint8_t *trophy, size_t trophy_len,
                           const uint8_t *journal, size_t journal_len,
                           uint32_t game_id, uint32_t *out, uint32_t n_in, uint32_t cap,
                           int *platinum)
{
    int plat_local = 0;
    earned_ctx_t c = { game_id, out, cap, n_in > cap ? cap : n_in, platinum ? platinum : &plat_local };
    if (trophy != 0 && trophy_len >= NT_TROPHY_HEADER_SIZE && trophy[0] == 'N' && trophy[1] == 'T'
        && trophy[2] == 'R' && trophy[3] == 'P' && nt_get16(trophy + 4) == NT_TROPHY_VERSION) {
        for (size_t off = NT_TROPHY_HEADER_SIZE; off + NT_TROPHY_RECORD_SIZE <= trophy_len;
             off += NT_TROPHY_RECORD_SIZE) {
            const uint8_t *r = trophy + off;
            if (nt_crc32(r, 24) == nt_get32(r + 24))
                earned_add(&c, nt_get32(r), nt_get32(r + 4));
        }
    }
    if (journal != 0) {
        nt_journal_visitor_t v = { 0, earned_on_trophy, &c, 0 };
        nt_journal_scan(journal, journal_len, &v);
    }
    return c.n;
}

/* ------------------------------------------------------------- arquivos */

static size_t str_len(const char *s)
{
    size_t n = 0;
    while (s[n] != '\0')
        n++;
    return n;
}

static int join(char *out, const char *dir, const char *name)
{
    size_t a = str_len(dir), b = str_len(name);
    if (a + 1 + b + 1 > NT_PATH_MAX)
        return -1;
    for (size_t i = 0; i < a; i++)
        out[i] = dir[i];
    out[a] = '/';
    for (size_t i = 0; i <= b; i++)
        out[a + 1 + i] = name[i];
    return 0;
}

/* Lê o arquivo inteiro em st->buf. Retorna o tamanho, ou < 0. */
static long read_file(nt_store_t *st, const char *path)
{
    const nt_platform_t *p = st->plat;
    nt_file_t f = p->file_open(p->user, path, NT_FILE_READ);
    if (f < 0)
        return NT_E_IO;
    size_t n = 0;
    for (;;) {
        if (n == st->buf_size) {
            /* Confere se ainda há dados: arquivo maior que o buffer. */
            uint8_t probe;
            int32_t r = p->file_read(p->user, f, &probe, 1);
            p->file_close(p->user, f);
            return r > 0 ? NT_E_CAPACITY : (long)n;
        }
        int32_t r = p->file_read(p->user, f, st->buf + n, (uint32_t)(st->buf_size - n));
        if (r < 0) {
            p->file_close(p->user, f);
            return NT_E_IO;
        }
        if (r == 0)
            break;
        n += (size_t)r;
    }
    p->file_close(p->user, f);
    return (long)n;
}

static nt_err_t write_file(nt_store_t *st, const char *path, const uint8_t *data, size_t len)
{
    const nt_platform_t *p = st->plat;
    nt_file_t f = p->file_open(p->user, path, NT_FILE_WRITE | NT_FILE_CREATE | NT_FILE_TRUNC);
    if (f < 0)
        return NT_E_IO;
    size_t done = 0;
    while (done < len) {
        int32_t w = p->file_write(p->user, f, data + done, (uint32_t)(len - done));
        if (w <= 0) {
            p->file_close(p->user, f);
            return NT_E_IO;
        }
        done += (size_t)w;
    }
    return p->file_close(p->user, f) < 0 ? NT_E_IO : NT_OK;
}

static int file_remove(nt_store_t *st, const char *path)
{
    return st->plat->file_remove ? st->plat->file_remove(st->plat->user, path) : -1;
}

static int file_rename(nt_store_t *st, const char *from, const char *to)
{
    return st->plat->file_rename ? st->plat->file_rename(st->plat->user, from, to) : -1;
}

static void log_msg(nt_store_t *st, nt_log_level_t lv, const char *msg)
{
    if (st->plat->log)
        st->plat->log(st->plat->user, lv, msg);
}

/* Lê e valida um TROPHY.*; só altera o conjunto se for válido. */
static nt_err_t load_trophy_file(nt_store_t *st, const char *name)
{
    char path[NT_PATH_MAX];
    if (join(path, st->save_dir, name) < 0)
        return NT_E_ARG;
    long n = read_file(st, path);
    if (n < 0)
        return (nt_err_t)n;
    uint32_t count = 0;
    nt_err_t e = nt_trophy_decode(st->buf, (size_t)n, st->set.recs, st->set.cap, &count);
    if (e == NT_OK)
        st->set.count = count;
    return e;
}

/* Incorpora um journal do diretório comum, se existir. */
static nt_merge_stats_t merge_file(nt_store_t *st, const char *name, int *found)
{
    nt_merge_stats_t empty;
    uint8_t *p = (uint8_t *)&empty;
    for (size_t k = 0; k < sizeof empty; k++)
        p[k] = 0;
    *found = 0;
    char path[NT_PATH_MAX];
    if (join(path, st->common_dir, name) < 0)
        return empty;
    long n = read_file(st, path);
    if (n < 0)
        return empty;
    *found = 1;
    return nt_merge_journal(&st->set, st->buf, (size_t)n);
}

/* ------------------------------------------------------------------ API */

nt_err_t nt_store_init(nt_store_t *st, const nt_platform_t *plat,
                       const char *save_dir, const char *common_dir,
                       uint8_t *buf, size_t buf_size,
                       nt_trophy_rec_t *recs, uint32_t cap)
{
    if (st == 0 || !nt_platform_valid(plat) || save_dir == 0 || common_dir == 0
        || buf == 0 || recs == 0 || cap == 0)
        return NT_E_ARG;
    size_t a = str_len(save_dir), b = str_len(common_dir);
    /* Cabe o diretório mais o maior nome ("journal.old" e "TROPHY.BIN" têm até 11). */
    if (a + 13 > NT_PATH_MAX || b + 13 > NT_PATH_MAX)
        return NT_E_ARG;
    st->plat = plat;
    for (size_t i = 0; i <= a; i++) st->save_dir[i] = save_dir[i];
    for (size_t i = 0; i <= b; i++) st->common_dir[i] = common_dir[i];
    st->buf = buf;
    st->buf_size = buf_size;
    st->set.recs = recs;
    st->set.count = 0;
    st->set.cap = cap > NT_TROPHY_MAX_RECORDS ? NT_TROPHY_MAX_RECORDS : cap;
    return NT_OK;
}

nt_err_t nt_store_load(nt_store_t *st, nt_store_report_t *rep)
{
    nt_store_report_t local;
    if (rep == 0)
        rep = &local;
    uint8_t *p = (uint8_t *)rep;
    for (size_t k = 0; k < sizeof *rep; k++)
        p[k] = 0;
    if (st == 0)
        return NT_E_ARG;
    st->set.count = 0;

    nt_err_t e = load_trophy_file(st, "TROPHY.BIN");
    rep->main_error = e;
    if (e == NT_OK) {
        rep->source = NT_SRC_MAIN;
        return NT_OK;
    }
    int main_missing = (e == NT_E_IO);

    if (load_trophy_file(st, "TROPHY.TMP") == NT_OK) {
        rep->source = NT_SRC_TMP;
        log_msg(st, NT_LOG_WARN, "TROPHY.BIN invalido; usando TROPHY.TMP");
        return NT_OK;
    }

    int found = 0;
    st->set.count = 0;
    if (load_trophy_file(st, "TROPHY.BAK") == NT_OK) {
        rep->source = NT_SRC_BAK;
        log_msg(st, NT_LOG_WARN, "TROPHY.BIN invalido; usando TROPHY.BAK e journal.old");
    } else {
        st->set.count = 0;
        rep->recovery = merge_file(st, "journal.old", &found);
        /* Nada em lugar nenhum e BIN ausente: primeira execução. */
        rep->source = (main_missing && !found) ? NT_SRC_EMPTY : NT_SRC_REBUILT;
        if (rep->source == NT_SRC_REBUILT)
            log_msg(st, NT_LOG_ERROR, "TROPHY.BIN, TMP e BAK invalidos; reconstruindo do journal.old");
        return NT_OK;
    }
    rep->recovery = merge_file(st, "journal.old", &found);
    return NT_OK;
}

nt_err_t nt_store_save(nt_store_t *st)
{
    if (st == 0)
        return NT_E_ARG;
    char tmp[NT_PATH_MAX], bin[NT_PATH_MAX], bak[NT_PATH_MAX];
    if (join(tmp, st->save_dir, "TROPHY.TMP") < 0 || join(bin, st->save_dir, "TROPHY.BIN") < 0
        || join(bak, st->save_dir, "TROPHY.BAK") < 0)
        return NT_E_ARG;

    long size = nt_trophy_encode(st->set.recs, st->set.count, st->buf, st->buf_size);
    if (size < 0)
        return (nt_err_t)size;
    nt_err_t e = write_file(st, tmp, st->buf, (size_t)size);
    if (e != NT_OK)
        return e;

    /* Relê e valida o que foi gravado antes de mexer no BIN. */
    long n = read_file(st, tmp);
    if (n != size)
        return NT_E_IO;
    uint32_t count = 0;
    e = nt_trophy_decode(st->buf, (size_t)n, 0, 0, &count);
    if (e != NT_OK || count != st->set.count)
        return e != NT_OK ? e : NT_E_IO;

    /* BIN -> BAK (só se o BIN atual existir), TMP -> BIN. */
    nt_file_t f = st->plat->file_open(st->plat->user, bin, NT_FILE_READ);
    if (f >= 0) {
        st->plat->file_close(st->plat->user, f);
        file_remove(st, bak);
        if (file_rename(st, bin, bak) < 0)
            return NT_E_IO;
    }
    if (file_rename(st, tmp, bin) < 0)
        return NT_E_IO;
    return NT_OK;
}

nt_err_t nt_store_incorporate(nt_store_t *st, nt_store_report_t *rep)
{
    nt_store_report_t local;
    if (rep == 0)
        rep = &local;
    nt_err_t e = nt_store_load(st, rep);
    if (e != NT_OK)
        return e;

    int found = 0;
    rep->merge = merge_file(st, "journal.bin", &found);
    int recovered = rep->source == NT_SRC_TMP || rep->source == NT_SRC_BAK || rep->source == NT_SRC_REBUILT;
    int changed = rep->merge.added || rep->merge.updated;
    if (changed || recovered) {
        e = nt_store_save(st);
        if (e != NT_OK)
            return e;   /* o journal fica onde está: nada se perde */
        rep->saved = 1;
    }
    if (found) {
        char jb[NT_PATH_MAX], jo[NT_PATH_MAX];
        if (join(jb, st->common_dir, "journal.bin") < 0 || join(jo, st->common_dir, "journal.old") < 0)
            return NT_E_ARG;
        file_remove(st, jo);
        if (file_rename(st, jb, jo) < 0)
            return NT_E_IO;   /* o journal será incorporado de novo: idempotente */
        rep->journal_rotated = 1;
    }
    return NT_OK;
}
