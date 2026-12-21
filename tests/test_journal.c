/* journal.bin: entradas, escrita truncada, corrupção no meio, versão futura, incorporação. */
#include <string.h>

#include "nt/nt_crc32.h"
#include "nt/nt_journal.h"
#include "nt/nt_le.h"
#include "nt/nt_store.h"
#include "nt_test.h"

static uint8_t j[16 * 1024];
static size_t jlen;

static void add_session(uint32_t id, uint32_t game, uint64_t rtc, uint64_t mono, uint32_t flags)
{
    nt_je_session_t s = { id, game, rtc, mono, flags };
    jlen += nt_journal_encode_session(&s, j + jlen, sizeof j - jlen);
}

static void add_trophy(uint32_t game, uint32_t ach, uint64_t rtc, uint32_t sess, uint64_t mono)
{
    nt_je_trophy_t t;
    memset(&t, 0, sizeof t);
    t.rec.game_id = game;
    t.rec.ach_id = ach;
    t.rec.unlock_rtc = rtc;
    t.rec.session_id = sess;
    t.rec.points = 10;
    t.rec.tier = 1;
    t.mono_us = mono;
    jlen += nt_journal_encode_trophy(&t, j + jlen, sizeof j - jlen);
}

typedef struct { int sessions, trophies; uint32_t last_ach; } count_t;
static void cs(void *u, const nt_je_session_t *s) { (void)s; ((count_t *)u)->sessions++; }
static void ct(void *u, const nt_je_trophy_t *t) { ((count_t *)u)->trophies++; ((count_t *)u)->last_ach = t->rec.ach_id; }

static count_t scan(const uint8_t *b, size_t len, nt_journal_stats_t *st)
{
    count_t c = { 0, 0, 0 };
    nt_journal_visitor_t v = { cs, ct, &c, 0 };
    *st = nt_journal_scan(b, len, &v);
    return c;
}

static nt_trophy_rec_t set_buf[64];

int main(void)
{
    const uint64_t T0 = 1700000000ull, M0 = 5000000ull;
    add_session(1, 111, T0, M0, 0);
    add_trophy(111, 1, T0 + 60, 1, M0 + 60000000ull);
    add_trophy(111, 2, T0 + 120, 1, M0 + 120000000ull);
    add_trophy(111, 3, T0 + 180, 1, M0 + 180000000ull);
    NT_CHECK(jlen == 38 + 3 * 42);

    nt_journal_stats_t st;
    count_t c = scan(j, jlen, &st);
    NT_CHECK(c.sessions == 1 && c.trophies == 3 && st.skipped_bytes == 0 && st.bad_entries == 0);

    /* Escrita truncada em qualquer ponto: só a última entrada se perde. */
    for (size_t cut = 0; cut <= jlen; cut++) {
        c = scan(j, cut, &st);
        int expect = cut >= 38 + 3 * 42 ? 3 : cut >= 38 + 2 * 42 ? 2 : cut >= 38 + 42 ? 1 : 0;
        NT_CHECK(c.trophies == expect);
    }

    /* Bit trocado no meio: só aquela entrada some, as outras continuam. */
    for (size_t byte = 0; byte < jlen; byte++) {
        j[byte] ^= 0x10;
        c = scan(j, jlen, &st);
        NT_CHECK(c.sessions + c.trophies == 3);
        j[byte] ^= 0x10;
    }

    /* Lixo no começo e entre entradas é pulado. */
    uint8_t junk[sizeof j + 64];
    memset(junk, 0x4E, 7);   /* metade do marcador, de propósito */
    memcpy(junk + 7, j, jlen);
    c = scan(junk, jlen + 7, &st);
    NT_CHECK(c.trophies == 3 && st.skipped_bytes == 7);

    /* Versão ou tipo desconhecidos com CRC válido: pulados inteiros. */
    size_t base = jlen;
    add_trophy(111, 9, T0, 1, M0);
    j[base + 2] = 2;   /* versão 2 */
    nt_put32(j + base + 6 + 32, nt_crc32(j + base, 6 + 32));   /* CRC da entrada alterada */
    c = scan(j, jlen, &st);
    NT_CHECK(c.trophies == 3 && st.unknown == 1 && st.skipped_bytes == 0);
    jlen = base;

    /* Incorporação: adiciona, ignora duplicados, ignora game_id 0 (teste). */
    add_trophy(111, 2, T0 + 999, 1, M0 + 999000000ull);   /* duplicado mais novo */
    add_trophy(0, 5, T0, 1, M0);                          /* popup de teste */
    nt_trophy_set_t set = { set_buf, 0, 64 };
    nt_merge_stats_t m = nt_merge_journal(&set, j, jlen);
    NT_CHECK(m.added == 3 && m.duplicates == 1 && m.test_ignored == 1 && m.updated == 0);
    NT_CHECK(set.count == 3 && set_buf[1].unlock_rtc == T0 + 120);

    /* Idempotente: de novo não muda nada. */
    nt_trophy_rec_t copy[3];
    memcpy(copy, set_buf, sizeof copy);
    m = nt_merge_journal(&set, j, jlen);
    NT_CHECK(m.added == 0 && m.duplicates == 4 && set.count == 3);
    NT_CHECK(memcmp(copy, set_buf, sizeof copy) == 0);

    /* Duplicado mais antigo vale, se o existente não foi sincronizado. */
    jlen = 0;
    add_session(2, 111, T0 - 1000, M0, 0);
    add_trophy(111, 3, T0 - 500, 2, M0 + 500000000ull);
    set_buf[0].flags |= NT_TF_SYNCED;
    add_trophy(111, 1, T0 - 400, 2, M0 + 600000000ull);
    m = nt_merge_journal(&set, j, jlen);
    NT_CHECK(m.updated == 1);
    NT_CHECK(set_buf[2].unlock_rtc == T0 - 500 && set_buf[2].session_id == 2);
    NT_CHECK(set_buf[0].unlock_rtc == T0 + 60);   /* sincronizado: não muda */

    /* Relógio ajustado no meio da sessão: suspeito. Cheats: assistido. */
    jlen = 0;
    set.count = 0;
    add_session(3, 222, T0, M0, 0);
    add_trophy(222, 1, T0 + 30, 3, M0 + 30000000ull);            /* ok */
    add_trophy(222, 2, T0 + 86400, 3, M0 + 60000000ull);         /* RTC pulou 1 dia */
    add_trophy(222, 3, T0 + 100, 99, M0);                        /* sessão desconhecida: sem marca */
    add_session(4, 222, T0, M0, NT_SF_CHEATS);
    add_trophy(222, 4, T0 + 10, 4, M0 + 10000000ull);
    m = nt_merge_journal(&set, j, jlen);
    NT_CHECK(m.added == 4 && m.clock_suspect == 1 && m.assisted == 1);
    NT_CHECK(!(set_buf[0].flags & NT_TF_CLOCK_SUSPECT));
    NT_CHECK(set_buf[1].flags & NT_TF_CLOCK_SUSPECT);
    NT_CHECK(!(set_buf[2].flags & NT_TF_CLOCK_SUSPECT));
    NT_CHECK(set_buf[3].flags & NT_TF_ASSISTED);

    /* O plugin não consegue marcar como sincronizado pelo journal. */
    jlen = 0;
    set.count = 0;
    {
        nt_je_trophy_t t;
        memset(&t, 0, sizeof t);
        t.rec.game_id = 333;
        t.rec.ach_id = 1;
        t.rec.flags = NT_TF_SYNCED | NT_TF_REJECTED;
        jlen += nt_journal_encode_trophy(&t, j, sizeof j);
    }
    nt_merge_journal(&set, j, jlen);
    NT_CHECK(set.count == 1 && set_buf[0].flags == 0);

    /* Conjunto cheio. */
    nt_trophy_set_t tiny = { set_buf, 0, 2 };
    jlen = 0;
    for (uint32_t a = 1; a <= 5; a++)
        add_trophy(444, a, T0, 0, M0);
    m = nt_merge_journal(&tiny, j, jlen);
    NT_CHECK(m.added == 2 && m.full == 3);

    /* Entrada de jogo identificado: lida pelo visitante, ignorada pela incorporação. */
    {
        jlen = 0;
        nt_je_game_t gm;
        memset(&gm, 0, sizeof gm);
        strcpy(gm.serial, "ULUS10160");
        memcpy(gm.hash, "0123456789abcdef0123456789abcdef", 33);
        gm.game_id = 3195;
        jlen += nt_journal_encode_game(&gm, j, sizeof j);
        add_trophy(555, 1, T0, 0, M0);
        nt_journal_stats_t gs;
        count_t gc = scan(j, jlen, &gs);
        NT_CHECK(gs.games == 1 && gs.unknown == 0 && gc.trophies == 1);
        nt_trophy_set_t s2 = { set_buf, 0, 64 };
        m = nt_merge_journal(&s2, j, jlen);
        NT_CHECK(m.added == 1);
    }

    /* Codificador recusa buffer pequeno. */
    nt_je_session_t s = { 1, 1, 1, 1, 0 };
    NT_CHECK(nt_journal_encode_session(&s, j, 10) == 0);

    return NT_TEST_RESULT();
}
