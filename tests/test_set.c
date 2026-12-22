/* .set, index.dat e conquistas já obtidas. */
#include <stdio.h>
#include <string.h>

#include "nt/nt_journal.h"
#include "nt/nt_set.h"
#include "nt/nt_store.h"
#include "nt_test.h"

typedef struct { int n; uint32_t ids[16]; char last_title[96]; char memaddr[64]; } col_t;

static void on_ach(void *u, const nt_set_ach_t *a)
{
    col_t *c = u;
    if (c->n < 16)
        c->ids[c->n] = a->id;
    c->n++;
    strcpy(c->last_title, a->title);
    strncpy(c->memaddr, a->memaddr, sizeof c->memaddr - 1);
}

static void on_badge(void *u, const nt_set_ach_t *a)
{
    struct { int n; char badge[3][16]; } *c = u;
    if (c->n < 3)
        strcpy(c->badge[c->n], a->badge);
    c->n++;
}

static char buf[4096];

static size_t load(const char *text)
{
    size_t n = strlen(text);
    memcpy(buf, text, n + 1);
    return n;
}

typedef struct { const char *s; size_t pos, step; } rd_t;
static int rd(void *u, char *b, int n)
{
    rd_t *r = u;
    size_t left = strlen(r->s) - r->pos, k = (size_t)n < left ? (size_t)n : left;
    if (k > r->step) k = r->step;
    memcpy(b, r->s + r->pos, k);
    r->pos += k;
    return (int)k;
}

int main(void)
{
    /* Arquivo válido, com CRLF, comentário, linha vazia e sem \n no fim. */
    size_t n = load("V\t1\r\n"
                    "# comentario\n"
                    "\n"
                    "G\t3195\tGrand Theft Auto: Vice City Stories\t0123456789abcdef0123456789abcdef\t7\r\n"
                    "A\t1001\t5\tPrimeira Vit\xC3\xB3ria\tGanhe uma corrida\t12345\t0xH000100=5\r\n"
                    "A\t1002\t25\tLenda\tTermine tudo\t12346\t0xH000200=1.3.");
    nt_set_game_t g;
    nt_set_stats_t st;
    col_t c;
    memset(&c, 0, sizeof c);
    NT_CHECK(nt_set_parse(buf, n, &g, on_ach, &c, &st) == 0);
    NT_CHECK(st.has_game && g.game_id == 3195 && g.set_version == 7);
    NT_CHECK(strcmp(g.title, "Grand Theft Auto: Vice City Stories") == 0);
    NT_CHECK(c.n == 2 && c.ids[0] == 1001 && c.ids[1] == 1002 && st.bad_lines == 0);
    NT_CHECK(strcmp(c.memaddr, "0xH000200=1.3.") == 0);
    NT_CHECK(strcmp(c.last_title, "Lenda") == 0);

    /* Linhas ruins: campos a mais ou a menos, número inválido, id 0, memaddr vazio. */
    n = load("G\t1\tJogo\th\t1\n"
             "A\t1\t5\tT\tD\tB\n"
             "A\t2\t5\tT\tD\tB\tM\tX\n"
             "A\tx\t5\tT\tD\tB\tM\n"
             "A\t0\t5\tT\tD\tB\tM\n"
             "A\t3\t5\tT\tD\tB\t\n"
             "A\t4\t99999999999\tT\tD\tB\tM\n"
             "A\t5\t5000\tT\tD\tB\tM\n"
             "Z\tqualquer coisa\n"
             "A\t6\t10\tOk\tD\tB\tM\n");
    memset(&c, 0, sizeof c);
    NT_CHECK(nt_set_parse(buf, n, &g, on_ach, &c, &st) == 0);
    NT_CHECK(c.n == 1 && c.ids[0] == 6 && st.bad_lines == 8);

    /* Badge que sairia da pasta icons/ vira vazio. */
    n = load("G\t1\tJ\th\t1\n"
             "A\t1\t5\tT\tD\t../../SEPLUGINS/x\tM\n"
             "A\t2\t5\tT\tD\tok_12-3\tM\n"
             "A\t3\t5\tT\tD\t1234567890123456\tM\n");
    {
        typedef struct { int n; char badge[3][16]; } bc_t;
        static bc_t bc;
        memset(&bc, 0, sizeof bc);
        NT_CHECK(nt_set_parse(buf, n, &g, on_badge, &bc, &st) == 0);
        NT_CHECK(bc.n == 3);
        NT_CHECK(bc.badge[0][0] == '\0');
        NT_CHECK(strcmp(bc.badge[1], "ok_12-3") == 0);
        NT_CHECK(bc.badge[2][0] == '\0');   /* longo demais */
    }

    /* Versão desconhecida. */
    n = load("V\t2\nG\t1\tJ\th\t1\n");
    NT_CHECK(nt_set_parse(buf, n, &g, on_ach, &c, &st) == -1 && !st.version_ok);

    /* Título longo cortado sem quebrar UTF-8. */
    {
        char line[400] = "G\t1\t";
        for (int i = 0; i < 60; i++) strcat(line, "\xC3\xA9");   /* 120 bytes de "é" */
        strcat(line, "\th\t1\n");
        n = load(line);
        NT_CHECK(nt_set_parse(buf, n, &g, NULL, NULL, &st) == 0);
        size_t tl = strlen(g.title);
        NT_CHECK(tl <= NT_SET_TITLE_MAX - 1 && tl % 2 == 0);
    }

    /* hashes.dat, lido em blocos de vários tamanhos. */
    {
        static char big[200000];
        strcpy(big, "V\t1\n");
        for (int i = 0; i < 3000; i++) {
            char line[64];
            snprintf(line, sizeof line, "H\t%08x000000000000000000000000\t%d\r\n", i, 100 + i);
            strcat(big, line);
        }
        strcat(big, "H\tFFFFFFFF000000000000000000000000\t77");   /* última sem \n */
        const size_t steps[] = { 1, 7, 100, 4096 };
        for (int k = 0; k < 4; k++) {
            uint32_t gid = 0;
            rd_t r = { big, 0, steps[k] };
            NT_CHECK(nt_hashlist_lookup(rd, &r, "00000bb8000000000000000000000000", &gid) == -1);
            r.pos = 0;
            NT_CHECK(nt_hashlist_lookup(rd, &r, "00000ABC000000000000000000000000", &gid) == 0 && gid == 100 + 0xabc);
            r.pos = 0;
            NT_CHECK(nt_hashlist_lookup(rd, &r, "ffffffff000000000000000000000000", &gid) == 0 && gid == 77);
        }
        uint32_t gid = 0;
        rd_t r = { "H\t0000\t5\nH\t00000000000000000000000000000000\tx\n", 0, 50 };
        NT_CHECK(nt_hashlist_lookup(rd, &r, "00000000000000000000000000000000", &gid) == -1);
    }

    /* index.dat */
    const char *idx = "V\t1\n"
                      "I\tULUS-10160\t3195\t3195.set\n"
                      "I\tULES00557\t3195\t3195.set\r\n"
                      "I\tULUS10388\t4567\t../../flash0/x.set\n"
                      "I\tULUS10389\t4568\tsub/x.set\n"
                      "I\tNPUH10001\t0\tx.set\n"
                      "I\tSHORT\n";
    uint32_t id = 0;
    char file[NT_SET_FILE_MAX];
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "ULUS10160", &id, file) == 0);
    NT_CHECK(id == 3195 && strcmp(file, "3195.set") == 0);
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "ules-00557", &id, file) == 0 && id == 3195);
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "ULUS10388", &id, file) == -1);   /* sai da pasta */
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "ULUS10389", &id, file) == -1);
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "NPUH10001", &id, file) == -1);   /* id 0 */
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "SHORT", &id, file) == -1);
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "", &id, file) == -1);
    NT_CHECK(nt_index_lookup(idx, strlen(idx), "ULUS99999", &id, file) == -1);
    char s[NT_SERIAL_MAX];
    nt_serial_normalize("ulus-10160", s);
    NT_CHECK(strcmp(s, "ULUS10160") == 0);

    /* Conquistas já obtidas: TROPHY.BIN + journal, sem repetir, com Platina. */
    nt_trophy_rec_t recs[4] = {
        { 3195, 1001, 1, 1, 5, 0, 0 }, { 3195, 0, 2, 1, 0, 3, 0 },
        { 9999, 1002, 3, 1, 5, 0, 0 }, { 3195, 1003, 4, 1, 5, 0, 0 } };
    uint8_t tb[256];
    long tl = nt_trophy_encode(recs, 4, tb, sizeof tb);
    uint8_t jb[256];
    size_t jl = 0;
    nt_je_trophy_t t;
    memset(&t, 0, sizeof t);
    t.rec.game_id = 3195; t.rec.ach_id = 1003;
    jl += nt_journal_encode_trophy(&t, jb + jl, sizeof jb - jl);
    t.rec.ach_id = 1004;
    jl += nt_journal_encode_trophy(&t, jb + jl, sizeof jb - jl);
    uint32_t got[8];
    int plat = 0;
    uint32_t k = nt_collect_earned(tb, (size_t)tl, jb, jl, 3195, got, 0, 8, &plat);
    NT_CHECK(k == 3 && plat == 1);
    NT_CHECK(got[0] == 1001 && got[1] == 1003 && got[2] == 1004);
    /* Registro corrompido no BIN é ignorado, os outros valem. */
    tb[16 + 4] ^= 1;
    plat = 0;
    k = nt_collect_earned(tb, (size_t)tl, NULL, 0, 3195, got, 0, 8, &plat);
    NT_CHECK(k == 1 && plat == 1);
    plat = 0;
    NT_CHECK(nt_collect_earned(NULL, 0, NULL, 0, 3195, got, 0, 8, &plat) == 0 && plat == 0);
    /* Em blocos: acumula sem repetir (got[0] = 1003 do bloco anterior). */
    got[0] = 1003;
    k = nt_collect_earned(NULL, 0, jb, jl, 3195, got, 1, 8, &plat);
    NT_CHECK(k == 2 && got[0] == 1003 && got[1] == 1004);

    /* Em fluxo: mesmo resultado do buffer inteiro, com qualquer tamanho de bloco. */
    {
        static const char text[] = "V\t1\r\n# c\n\nG\t3195\tJogo\th\t7\r\n"
                                   "A\t1001\t5\tPrimeira\tD\t12345\t0xH000100=5\r\n"
                                   "A\t1002\t25\tLenda\tD\t12346\t0xH000200=1.3.";
        char line[64];
        for (size_t step = 1; step <= sizeof text; step++) {
            rd_t r = { text, 0, step };
            col_t cs;
            memset(&cs, 0, sizeof cs);
            nt_set_game_t gs;
            nt_set_stats_t ss;
            NT_CHECK(nt_set_parse_stream(rd, &r, line, sizeof line, &gs, on_ach, &cs, &ss) == 0);
            NT_CHECK(ss.has_game && gs.game_id == 3195 && gs.set_version == 7);
            NT_CHECK(cs.n == 2 && cs.ids[0] == 1001 && cs.ids[1] == 1002);
            NT_CHECK(strcmp(cs.memaddr, "0xH000200=1.3.") == 0 && ss.too_long == 0 && ss.bad_lines == 0);
        }
        /* Linha maior que o buffer: descartada e contada; as outras valem. */
        static const char big[] = "G\t1\tJ\th\t1\n"
                                  "A\t5\t5\tT\tD\tB\t0xH000001=1_0xH000002=1_0xH000003=1_0xH000004=1_0xH000005=1\n"
                                  "A\t6\t5\tT\tD\tB\t0xH000001=1\n";
        rd_t r = { big, 0, 7 };
        col_t cs;
        memset(&cs, 0, sizeof cs);
        nt_set_stats_t ss;
        NT_CHECK(nt_set_parse_stream(rd, &r, line, 48, NULL, on_ach, &cs, &ss) == 0);
        NT_CHECK(ss.too_long == 1 && cs.n == 1 && cs.ids[0] == 6 && ss.has_game);
        /* Versão desconhecida e erro de leitura. */
        rd_t rv = { "V\t9\nG\t1\tJ\th\t1\n", 0, 100 };
        NT_CHECK(nt_set_parse_stream(rd, &rv, line, sizeof line, NULL, NULL, NULL, &ss) == -1);
        NT_CHECK(nt_set_parse_stream(NULL, NULL, line, sizeof line, NULL, NULL, NULL, &ss) == -2);
    }

    return NT_TEST_RESULT();
}
