#include "nt/nt_set.h"

/* Converte decimal sem sinal; -1 se vazio, com lixo ou maior que 2^32 - 1. */
static int parse_u32(const char *s, uint32_t *out)
{
    if (s == 0 || *s == '\0')
        return -1;
    uint64_t v = 0;
    for (; *s != '\0'; s++) {
        if (*s < '0' || *s > '9')
            return -1;
        v = v * 10u + (uint64_t)(*s - '0');
        if (v > 0xFFFFFFFFull)
            return -1;
    }
    *out = (uint32_t)v;
    return 0;
}

/* Copia até cap - 1 bytes sem cortar um caractere UTF-8 no meio. */
static void copy_utf8(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    while (src[n] != '\0' && n < cap - 1)
        n++;
    if (src[n] != '\0')
        while (n > 0 && ((unsigned char)src[n] & 0xC0) == 0x80)
            n--;
    for (size_t i = 0; i < n; i++)
        dst[i] = src[i];
    dst[n] = '\0';
}

/*
 * O badge vira nome de arquivo (icons/<badge>.raw) no plugin e no
 * gerenciador: só letras, dígitos, '_' e '-', até 15 caracteres. Qualquer
 * outra coisa (como "../x") vira vazio, e a interface usa o ícone padrão.
 */
static void copy_badge(char *dst, size_t cap, const char *src)
{
    size_t k = 0;
    for (; src[k] != '\0'; k++) {
        char c = src[k];
        int ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-';
        if (!ok || k >= cap - 1) {
            dst[0] = '\0';
            return;
        }
        dst[k] = c;
    }
    dst[k] = '\0';
}

#define MAX_FIELDS 8

/* Separa a linha [p, end) em campos, trocando TAB por 0. Retorna a quantidade. */
static int split(char *p, char *end, char *f[MAX_FIELDS])
{
    int n = 0;
    f[n++] = p;
    for (; p < end; p++) {
        if (*p == '\t') {
            *p = '\0';
            if (n == MAX_FIELDS)
                return MAX_FIELDS + 1;   /* campos demais */
            f[n++] = p + 1;
        }
    }
    *end = '\0';
    return n;
}

static void stats_reset(nt_set_game_t *game, nt_set_stats_t *stats)
{
    stats->lines = stats->achievements = stats->bad_lines = stats->too_long = 0;
    stats->has_game = 0;
    stats->version_ok = 1;
    if (game != 0) {
        game->game_id = 0;
        game->title[0] = game->hash[0] = '\0';
        game->set_version = 0;
    }
}

/*
 * Uma linha [p, stop), sem o fim de linha. O byte em stop vira 0.
 * Retorna -1 se a linha V declarar versão desconhecida.
 */
static int parse_line(char *p, char *stop, nt_set_game_t *game,
                      void (*on_ach)(void *user, const nt_set_ach_t *a), void *user,
                      nt_set_stats_t *stats)
{
    if (stop > p && stop[-1] == '\r')
        stop--;
    if (stop == p || *p == '#') {
        *stop = '\0';
        return 0;
    }
    stats->lines++;

    char *f[MAX_FIELDS];
    int n = split(p, stop, f);
    const char *kind = f[0];
    if (kind[0] == 'V' && kind[1] == '\0' && n == 2) {
        uint32_t v;
        if (parse_u32(f[1], &v) != 0 || v != NT_SET_VERSION) {
            stats->version_ok = 0;
            return -1;
        }
    } else if (kind[0] == 'G' && kind[1] == '\0' && n == 5) {
        uint32_t id, ver;
        if (parse_u32(f[1], &id) != 0 || id == 0 || parse_u32(f[4], &ver) != 0) {
            stats->bad_lines++;
            return 0;
        }
        if (game != 0) {
            game->game_id = id;
            copy_utf8(game->title, sizeof game->title, f[2]);
            copy_utf8(game->hash, sizeof game->hash, f[3]);
            game->set_version = ver;
        }
        stats->has_game = 1;
    } else if (kind[0] == 'A' && kind[1] == '\0' && n == 7) {
        nt_set_ach_t a;
        if (parse_u32(f[1], &a.id) != 0 || a.id == 0 || parse_u32(f[2], &a.points) != 0
            || a.points > 1000 || f[6][0] == '\0') {
            stats->bad_lines++;
            return 0;
        }
        copy_utf8(a.title, sizeof a.title, f[3]);
        copy_badge(a.badge, sizeof a.badge, f[5]);
        a.desc = f[4];
        a.memaddr = f[6];
        stats->achievements++;
        if (on_ach != 0)
            on_ach(user, &a);
    } else {
        stats->bad_lines++;
    }
    return 0;
}

int nt_set_parse(char *buf, size_t len, nt_set_game_t *game,
                 void (*on_ach)(void *user, const nt_set_ach_t *a), void *user,
                 nt_set_stats_t *stats)
{
    nt_set_stats_t local;
    if (stats == 0)
        stats = &local;
    stats_reset(game, stats);
    if (buf == 0)
        return 0;

    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && buf[i] != '\n' && buf[i] != '\0')
            i++;
        size_t stop = i;
        if (i < len)
            i++;   /* pula o '\n' */
        if (parse_line(buf + start, buf + stop, game, on_ach, user, stats) != 0)
            return -1;
    }
    return 0;
}

int nt_set_parse_stream(nt_read_fn read, void *rd, char *line, size_t cap,
                        nt_set_game_t *game,
                        void (*on_ach)(void *user, const nt_set_ach_t *a), void *user,
                        nt_set_stats_t *stats)
{
    nt_set_stats_t local;
    if (stats == 0)
        stats = &local;
    stats_reset(game, stats);
    if (read == 0 || line == 0 || cap < 2)
        return -2;

    size_t fill = 0;          /* bytes válidos em line */
    int skipping = 0;         /* descartando o resto de uma linha longa demais */
    int eof = 0;
    while (!eof || fill > 0) {
        if (!eof && fill < cap - 1) {
            int max = (int)((cap - 1 - fill) > 0x7FFFFFFFu ? 0x7FFFFFFF : (cap - 1 - fill));
            int n = read(rd, line + fill, max);
            if (n < 0)
                return -2;
            if (n == 0)
                eof = 1;
            else if ((size_t)n > (size_t)max)
                return -2;
            else
                fill += (size_t)n;
        }
        /* Processa as linhas completas. */
        size_t start = 0, i = 0;
        for (; i < fill; i++) {
            if (line[i] != '\n' && line[i] != '\0')
                continue;
            if (skipping)
                skipping = 0;
            else if (parse_line(line + start, line + i, game, on_ach, user, stats) != 0)
                return -1;
            start = i + 1;
        }
        if (start > 0) {
            for (size_t k = start; k < fill; k++)
                line[k - start] = line[k];
            fill -= start;
            continue;
        }
        if (eof) {
            /* Última linha, sem '\n'. */
            if (!skipping && fill > 0 && parse_line(line, line + fill, game, on_ach, user, stats) != 0)
                return -1;
            fill = 0;
        } else if (fill == cap - 1) {
            /* Linha maior que o buffer: descarta até o próximo '\n'. */
            if (!skipping)
                stats->too_long++;
            skipping = 1;
            fill = 0;
        }
    }
    return 0;
}

static char upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

void nt_serial_normalize(const char *in, char out[NT_SERIAL_MAX])
{
    size_t n = 0;
    for (; in != 0 && *in != '\0' && n < NT_SERIAL_MAX - 1; in++)
        if (*in != '-' && *in != ' ')
            out[n++] = upper(*in);
    out[n] = '\0';
}

int nt_index_lookup(const char *buf, size_t len, const char *serial,
                    uint32_t *game_id, char set_file[NT_SET_FILE_MAX])
{
    char want[NT_SERIAL_MAX];
    nt_serial_normalize(serial, want);
    if (buf == 0 || want[0] == '\0')
        return -1;

    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && buf[i] != '\n' && buf[i] != '\0')
            i++;
        size_t stop = i;
        if (i < len)
            i++;
        if (stop > start && buf[stop - 1] == '\r')
            stop--;
        /* "I\t<serial>\t<game_id>\t<arquivo>" */
        if (stop - start < 2 || buf[start] != 'I' || buf[start + 1] != '\t')
            continue;

        char fields[3][NT_SET_FILE_MAX + 1];
        int nf = 0;
        size_t fl = 0;
        int too_long = 0;
        for (size_t k = start + 2; k <= stop && nf < 3; k++) {
            if (k == stop || buf[k] == '\t') {
                fields[nf][fl] = '\0';
                nf++;
                fl = 0;
            } else if (fl < NT_SET_FILE_MAX) {
                fields[nf][fl++] = buf[k];
            } else {
                too_long = 1;
            }
        }
        if (nf != 3 || too_long)
            continue;

        char have[NT_SERIAL_MAX];
        nt_serial_normalize(fields[0], have);
        int same = 1;
        for (size_t k = 0; same; k++) {
            if (have[k] != want[k]) same = 0;
            if (have[k] == '\0') break;
        }
        uint32_t id;
        if (!same || parse_u32(fields[1], &id) != 0 || id == 0 || fields[2][0] == '\0')
            continue;
        /* O nome do arquivo não pode sair da pasta sets/. */
        int safe = 1;
        for (const char *c = fields[2]; *c != '\0'; c++)
            if (*c == '/' || *c == '\\' || *c == ':' || (c[0] == '.' && c[1] == '.'))
                safe = 0;
        if (!safe)
            continue;
        *game_id = id;
        copy_utf8(set_file, NT_SET_FILE_MAX, fields[2]);
        return 0;
    }
    return -1;
}

/* Linha "H\t<32 hex>\t<id>" com o hash pedido (comparação sem diferenciar maiúsculas). */
static int hash_line(const char *line, size_t n, const char *hash, uint32_t *game_id)
{
    if (n < 2 + 32 + 2 || line[0] != 'H' || line[1] != '\t' || line[34] != '\t')
        return -1;
    for (int k = 0; k < 32; k++) {
        char a = line[2 + k], b = hash[k];
        if (a >= 'A' && a <= 'F') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'F') b = (char)(b - 'A' + 'a');
        if (a != b || b == '\0')
            return -1;
    }
    uint32_t id = 0;
    size_t k = 35;
    for (; k < n && line[k] >= '0' && line[k] <= '9'; k++) {
        if (id > 400000000u)
            return -1;
        id = id * 10u + (uint32_t)(line[k] - '0');
    }
    if (k == 35 || id == 0 || (k < n && line[k] != '\r'))
        return -1;
    *game_id = id;
    return 0;
}

int nt_hashlist_lookup(nt_read_fn read, void *user, const char *hash, uint32_t *game_id)
{
    char buf[1024];
    size_t have = 0;
    for (;;) {
        int got = read(user, buf + have, (int)(sizeof buf - have));
        if (got < 0)
            return -1;
        have += (size_t)got;
        size_t start = 0;
        for (size_t i = 0; i < have; i++) {
            if (buf[i] != '\n')
                continue;
            if (hash_line(buf + start, i - start, hash, game_id) == 0)
                return 0;
            start = i + 1;
        }
        if (got == 0)   /* fim: última linha sem \n */
            return hash_line(buf + start, have - start, hash, game_id);
        /* Guarda a linha incompleta; uma linha maior que o buffer é descartada. */
        if (start == 0 && have == sizeof buf)
            start = have;
        for (size_t i = start; i < have; i++)
            buf[i - start] = buf[i];
        have -= start;
    }
}
