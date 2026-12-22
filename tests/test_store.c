/*
 * Incorporação com gravação segura: queda de energia em cada operação de
 * arquivo, BIN corrompido, BAK corrompido, disco cheio e somente leitura.
 */
#include <stdio.h>
#include <string.h>

#include "fakefs.h"
#include "nt/nt_journal.h"
#include "nt/nt_store.h"
#include "nt_test.h"

#define SAVE "ms0:/PSP/SAVEDATA/NTRO00001DATA"
#define COMMON "ms0:/PSP/COMMON/NTROPHY"
#define P(dir, name) dir "/" name

static uint8_t work[256 * 1024];
static nt_trophy_rec_t recs[4096];
static uint8_t jbuf[8192];

static size_t journal(uint32_t game, uint32_t first, uint32_t n)
{
    size_t len = 0;
    nt_je_session_t s = { 7, game, 1700000000ull, 1000000ull, 0 };
    len += nt_journal_encode_session(&s, jbuf + len, sizeof jbuf - len);
    for (uint32_t i = 0; i < n; i++) {
        nt_je_trophy_t t;
        memset(&t, 0, sizeof t);
        t.rec.game_id = game;
        t.rec.ach_id = first + i;
        t.rec.unlock_rtc = 1700000000ull + i;
        t.rec.session_id = 7;
        t.rec.points = 5;
        t.mono_us = 1000000ull + (uint64_t)i * 1000000ull;
        len += nt_journal_encode_trophy(&t, jbuf + len, sizeof jbuf - len);
    }
    return len;
}

static int incorporate(fakefs_t *fs, nt_store_report_t *rep)
{
    nt_platform_t p;
    fakefs_platform(fs, &p);
    nt_store_t st;
    NT_CHECK(nt_store_init(&st, &p, SAVE, COMMON, work, sizeof work, recs, 4096) == NT_OK);
    return nt_store_incorporate(&st, rep);
}

/* Troféus no conjunto carregado (sem gravar nada). */
static uint32_t loaded(fakefs_t *fs, nt_store_source_t *src)
{
    nt_platform_t p;
    fakefs_platform(fs, &p);
    nt_store_t st;
    nt_store_init(&st, &p, SAVE, COMMON, work, sizeof work, recs, 4096);
    nt_store_report_t rep;
    nt_store_load(&st, &rep);
    if (src)
        *src = rep.source;
    return st.set.count;
}

static int has(uint32_t count, uint32_t game, uint32_t ach)
{
    return nt_trophy_find(recs, count, game, ach) >= 0;
}

int main(void)
{
    fakefs_t fs;
    nt_store_report_t rep;

    /* Primeira execução, sem nada. */
    fakefs_init(&fs);
    NT_CHECK(incorporate(&fs, &rep) == NT_OK);
    NT_CHECK(rep.source == NT_SRC_EMPTY && !rep.saved && !rep.journal_rotated);
    NT_CHECK(!fakefs_exists(&fs, P(SAVE, "TROPHY.BIN")));

    /* Primeiro journal: cria o BIN e roda o journal. */
    fakefs_put(&fs, P(COMMON, "journal.bin"), jbuf, journal(100, 1, 5));
    NT_CHECK(incorporate(&fs, &rep) == NT_OK);
    NT_CHECK(rep.saved && rep.journal_rotated && rep.merge.added == 5);
    NT_CHECK(fakefs_exists(&fs, P(SAVE, "TROPHY.BIN")) && !fakefs_exists(&fs, P(SAVE, "TROPHY.BAK")));
    NT_CHECK(!fakefs_exists(&fs, P(COMMON, "journal.bin")) && fakefs_exists(&fs, P(COMMON, "journal.old")));

    /* Segundo journal: BIN antigo vira BAK. */
    fakefs_put(&fs, P(COMMON, "journal.bin"), jbuf, journal(200, 1, 3));
    NT_CHECK(incorporate(&fs, &rep) == NT_OK && rep.merge.added == 3);
    nt_store_source_t src;
    NT_CHECK(loaded(&fs, &src) == 8 && src == NT_SRC_MAIN);
    NT_CHECK(fakefs_exists(&fs, P(SAVE, "TROPHY.BAK")) && !fakefs_exists(&fs, P(SAVE, "TROPHY.TMP")));

    /* Sem journal novo: não grava nada. */
    NT_CHECK(incorporate(&fs, &rep) == NT_OK && !rep.saved && !rep.journal_rotated);

    /* BIN corrompido: BAK (5) + journal.old (3) recuperam os 8. */
    {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        size_t sz;
        uint8_t *bin = (uint8_t *)fakefs_get(&c, P(SAVE, "TROPHY.BIN"), &sz);
        bin[40] ^= 1;
        uint32_t n = loaded(&c, &src);
        NT_CHECK(src == NT_SRC_BAK && n == 8);
        NT_CHECK(incorporate(&c, &rep) == NT_OK && rep.saved);
        NT_CHECK(loaded(&c, &src) == 8 && src == NT_SRC_MAIN);
        fakefs_free(&c);
    }
    /* BIN truncado e BAK corrompido: só o journal.old (3) sobra, e o log avisa. */
    {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        size_t sz;
        const uint8_t *bin = fakefs_get(&c, P(SAVE, "TROPHY.BIN"), &sz);
        fakefs_put(&c, P(SAVE, "TROPHY.BIN"), bin, sz - 3);
        uint8_t *bak = (uint8_t *)fakefs_get(&c, P(SAVE, "TROPHY.BAK"), &sz);
        bak[0] = 'X';
        uint32_t n = loaded(&c, &src);
        NT_CHECK(src == NT_SRC_REBUILT && n == 3);
        fakefs_free(&c);
    }

    /*
     * Queda de energia em cada operação de arquivo da incorporação. Depois de
     * religar e incorporar de novo, nenhum dos 8 + 4 troféus pode faltar.
     */
    fakefs_put(&fs, P(COMMON, "journal.bin"), jbuf, journal(300, 1, 4));
    long total_ops;
    {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        NT_CHECK(incorporate(&c, &rep) == NT_OK);
        total_ops = c.ops;
        fakefs_free(&c);
    }
    NT_CHECK(total_ops > 10);
    int lost = 0, scenarios = 0;
    for (long k = 1; k <= total_ops; k++) {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        c.crash_at = k;
        incorporate(&c, &rep);          /* cai em algum ponto */
        fakefs_reboot(&c);
        uint32_t n = loaded(&c, &src);  /* religado, antes de incorporar */
        int before_ok = has(n, 100, 1) && has(n, 100, 5) && has(n, 200, 3);
        NT_CHECK(incorporate(&c, &rep) == NT_OK);
        n = loaded(&c, &src);
        int ok = before_ok && n == 12 && has(n, 300, 4) && src == NT_SRC_MAIN;
        if (!ok) {
            fprintf(stderr, "queda na operacao %ld: %u trofeus, fonte %d\n", k, n, (int)src);
            lost++;
        }
        scenarios++;
        fakefs_free(&c);
    }
    NT_CHECK(lost == 0);
    printf("queda de energia: %d cenarios, %d com perda\n", scenarios, lost);

    /* Queda também durante a segunda incorporação, depois de uma recuperação. */
    for (long k = 1; k <= total_ops; k += 3) {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        c.crash_at = k;
        incorporate(&c, &rep);
        fakefs_reboot(&c);
        c.crash_at = k + 1;
        incorporate(&c, &rep);
        fakefs_reboot(&c);
        NT_CHECK(incorporate(&c, &rep) == NT_OK);
        NT_CHECK(loaded(&c, &src) == 12);
        fakefs_free(&c);
    }

    /* Disco cheio: a gravação falha, o BIN antigo e o journal ficam intactos. */
    {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        c.space_left = 100;
        NT_CHECK(incorporate(&c, &rep) != NT_OK);
        NT_CHECK(fakefs_exists(&c, P(COMMON, "journal.bin")));
        c.space_left = -1;
        NT_CHECK(loaded(&c, &src) == 8 && src == NT_SRC_MAIN);
        NT_CHECK(incorporate(&c, &rep) == NT_OK && loaded(&c, &src) == 12);
        fakefs_free(&c);
    }
    /* Somente leitura: falha sem perder nada. */
    {
        fakefs_t c;
        fakefs_copy(&c, &fs);
        c.read_only = 1;
        NT_CHECK(incorporate(&c, &rep) != NT_OK);
        c.read_only = 0;
        NT_CHECK(incorporate(&c, &rep) == NT_OK && loaded(&c, &src) == 12);
        fakefs_free(&c);
    }

    /* Argumentos inválidos. */
    nt_platform_t p;
    fakefs_platform(&fs, &p);
    nt_store_t st;
    NT_CHECK(nt_store_init(&st, &p, SAVE, COMMON, work, sizeof work, NULL, 10) == NT_E_ARG);
    char longdir[200];
    memset(longdir, 'a', sizeof longdir - 1);
    longdir[sizeof longdir - 1] = '\0';
    NT_CHECK(nt_store_init(&st, &p, longdir, COMMON, work, sizeof work, recs, 10) == NT_E_ARG);
    p.abi = 0;
    NT_CHECK(nt_store_init(&st, &p, SAVE, COMMON, work, sizeof work, recs, 10) == NT_E_ARG);

    fakefs_free(&fs);

    /* Aviso de emulador do RA gravado por um plugin antigo: nunca vira troféu. */
    fakefs_init(&fs);
    fakefs_put(&fs, P(COMMON, "journal.bin"), jbuf, journal(14204, NT_RA_WARNING_ID, 1));
    NT_CHECK(incorporate(&fs, &rep) == NT_OK);
    NT_CHECK(rep.merge.added == 0 && rep.merge.test_ignored == 1);
    NT_CHECK(loaded(&fs, NULL) == 0);
    fakefs_free(&fs);
    return NT_TEST_RESULT();
}
