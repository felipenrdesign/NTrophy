/*
 * Fuzzing determinístico dos parsers (roda sempre no ctest, com ASan e
 * UBSan): mutações aleatórias de arquivos válidos de TROPHY.BIN e
 * journal.bin. Os alvos do libFuzzer em tests/fuzz/ cobrem o mesmo código
 * com busca guiada por cobertura (-DNTROPHY_FUZZ=ON com clang).
 */
#include <string.h>

#include "nt/nt_journal.h"
#include "nt/nt_store.h"
#include "nt/nt_trophy.h"
#include "nt_test.h"

static uint32_t rng = 0xC0FFEEu;
static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static uint8_t seed_t[4096], seed_j[4096], buf[8192];
static nt_trophy_rec_t recs[256], out[256];

static size_t mutate(const uint8_t *src, size_t len, uint8_t *dst, size_t cap)
{
    size_t n = len;
    memcpy(dst, src, len);
    int ops = 1 + (int)(rnd() % 6);
    for (int k = 0; k < ops; k++) {
        switch (rnd() % 6) {
        case 0: if (n) dst[rnd() % n] ^= (uint8_t)(1u << (rnd() % 8)); break;
        case 1: if (n) dst[rnd() % n] = (uint8_t)rnd(); break;
        case 2: if (n) n = rnd() % n; break;                       /* trunca */
        case 3: if (n + 8 < cap) { for (int i = 0; i < 8; i++) dst[n++] = (uint8_t)rnd(); } break;
        case 4: if (n > 4) { size_t a = rnd() % (n - 4); memset(dst + a, 0xFF, 4); } break;
        case 5: if (n > 16 && n * 2 < cap) { memcpy(dst + n, dst, n); n *= 2; } break;  /* duplica */
        }
    }
    return n;
}

int main(void)
{
    for (uint32_t i = 0; i < 100; i++) {
        nt_trophy_rec_t r = { 10 + i / 10, i + 1, 1700000000ull + i, 3, 10, (uint8_t)(i % 4), 0 };
        recs[i] = r;
    }
    long tn = nt_trophy_encode(recs, 100, seed_t, sizeof seed_t);
    NT_CHECK(tn > 0);

    size_t jn = 0;
    nt_je_session_t s = { 3, 10, 1700000000ull, 1, 0 };
    jn += nt_journal_encode_session(&s, seed_j + jn, sizeof seed_j - jn);
    for (uint32_t i = 0; i < 40; i++) {
        nt_je_trophy_t t;
        memset(&t, 0, sizeof t);
        t.rec = recs[i];
        jn += nt_journal_encode_trophy(&t, seed_j + jn, sizeof seed_j - jn);
    }

    int accepted = 0;
    for (int it = 0; it < 20000; it++) {
        size_t n = mutate(seed_t, (size_t)tn, buf, sizeof buf);
        uint32_t count = 0;
        nt_err_t e = nt_trophy_decode(buf, n, out, 256, &count);
        if (e == NT_OK) {
            accepted++;
            /* Aceito precisa reencodar para os mesmos bytes. */
            uint8_t again[8192];
            long m = nt_trophy_encode(out, count, again, sizeof again);
            NT_CHECK(m == (long)n && memcmp(again, buf, n) == 0);
        } else {
            NT_CHECK(count == 0);
        }

        n = mutate(seed_j, jn, buf, sizeof buf);
        nt_trophy_set_t set = { out, 0, 256 };
        nt_merge_stats_t ms = nt_merge_journal(&set, buf, n);
        NT_CHECK(set.count <= 256);
        NT_CHECK(ms.journal.skipped_bytes <= n);
        /* Incorporar de novo não adiciona nada. */
        uint32_t before = set.count;
        ms = nt_merge_journal(&set, buf, n);
        NT_CHECK(ms.added == 0 && set.count == before);
        /* Tudo o que entrou precisa gravar e ler de volta. */
        uint8_t enc[16 + 28 * 256];
        long m = nt_trophy_encode(out, set.count, enc, sizeof enc);
        NT_CHECK(m > 0 && nt_trophy_decode(enc, (size_t)m, NULL, 0, &before) == NT_OK);
    }
    /* Quase nenhuma mutação deve passar pelo CRC (só as que não mudam nada). */
    NT_CHECK(accepted < 400);

    return NT_TEST_RESULT();
}
