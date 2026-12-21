/* TROPHY.BIN: ida e volta, CRC adulterado, truncado, campos, duplicados, versão. */
#include <string.h>

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"
#include "nt/nt_trophy.h"
#include "nt_test.h"

static uint8_t buf[64 * 1024];
static nt_trophy_rec_t recs[1000], back[1000];

static nt_trophy_rec_t rec(uint32_t g, uint32_t a)
{
    nt_trophy_rec_t r = { g, a, 1700000000ull + a, 77, (uint16_t)(a % 100), (uint8_t)(a % 4),
                          (uint8_t)(a % 16) };
    return r;
}

/* Recalcula o CRC do corpo depois de mexer num registro (simula um arquivo "bem formado" mas inválido). */
static void fix_body_crc(uint8_t *b, size_t len)
{
    nt_put32(b + 12, nt_crc32(b + 16, len - 16));
}

int main(void)
{
    for (uint32_t i = 0; i < 1000; i++)
        recs[i] = rec(1000 + i / 50, i + 1);

    /* Ida e volta, inclusive vazio. */
    long n = nt_trophy_encode(recs, 0, buf, sizeof buf);
    NT_CHECK(n == 16);
    uint32_t count = 99;
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_OK && count == 0);

    n = nt_trophy_encode(recs, 1000, buf, sizeof buf);
    NT_CHECK(n == (long)nt_trophy_file_size(1000));
    NT_CHECK(memcmp(buf, "NTRP", 4) == 0 && nt_get16(buf + 4) == NT_TROPHY_VERSION);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_OK && count == 1000);
    NT_CHECK(memcmp(recs, back, sizeof recs) == 0);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, NULL, 0, &count) == NT_OK && count == 1000);

    /* Layout do registro (docs/FORMATOS.md). */
    const uint8_t *r0 = buf + 16;
    NT_CHECK(nt_get32(r0) == recs[0].game_id && nt_get32(r0 + 4) == recs[0].ach_id);
    NT_CHECK(nt_get64(r0 + 8) == recs[0].unlock_rtc && nt_get32(r0 + 16) == 77);
    NT_CHECK(nt_get32(r0 + 24) == nt_crc32(r0, 24));

    /* Sem espaço. */
    NT_CHECK(nt_trophy_encode(recs, 1000, buf, 100) == NT_E_CAPACITY);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 10, &count) == NT_E_CAPACITY);

    /* Qualquer bit trocado é detectado. */
    n = nt_trophy_encode(recs, 20, buf, sizeof buf);
    int undetected = 0;
    for (long byte = 0; byte < n; byte++) {
        for (int bit = 0; bit < 8; bit++) {
            buf[byte] ^= (uint8_t)(1u << bit);
            if (nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_OK)
                undetected++;
            buf[byte] ^= (uint8_t)(1u << bit);
        }
    }
    NT_CHECK(undetected == 0);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_OK);

    /* Truncado em qualquer ponto, ou com bytes a mais. */
    for (long cut = 0; cut < n; cut++)
        NT_CHECK(nt_trophy_decode(buf, (size_t)cut, back, 1000, &count) != NT_OK);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n + 1, back, 1000, &count) == NT_E_SIZE);

    /* CRC de registro errado com CRC do corpo recalculado. */
    buf[16 + 28 * 3 + 5] ^= 0x40;
    fix_body_crc(buf, (size_t)n);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_CRC_RECORD);
    n = nt_trophy_encode(recs, 20, buf, sizeof buf);

    /* Campo inválido com CRCs corretos. */
    nt_trophy_rec_t bad = recs[0];
    bad.tier = 4;
    nt_trophy_rec_t two[2] = { bad, recs[1] };
    n = nt_trophy_encode(two, 2, buf, sizeof buf);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_FIELD);
    bad = recs[0];
    bad.flags = 0x10;
    two[0] = bad;
    n = nt_trophy_encode(two, 2, buf, sizeof buf);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_FIELD);

    /* Chave duplicada. */
    two[0] = recs[5];
    two[1] = recs[5];
    two[1].unlock_rtc++;
    n = nt_trophy_encode(two, 2, buf, sizeof buf);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_DUPLICATE);

    /* Versão desconhecida e magic errado. */
    n = nt_trophy_encode(recs, 3, buf, sizeof buf);
    nt_put16(buf + 4, 2);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_VERSION);
    nt_put16(buf + 4, 0);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_VERSION);
    nt_put16(buf + 4, 1);
    buf[0] = 'X';
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_MAGIC);

    /* Quantidade absurda no cabeçalho não causa leitura fora do buffer. */
    n = nt_trophy_encode(recs, 3, buf, sizeof buf);
    nt_put32(buf + 8, 0xFFFFFFFFu);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_CAPACITY);
    nt_put32(buf + 8, 4);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) == NT_E_SIZE);

    /* Falha não altera a saída. */
    memset(back, 0xAB, sizeof back[0]);
    NT_CHECK(nt_trophy_decode(buf, (size_t)n, back, 1000, &count) != NT_OK && count == 0);
    NT_CHECK(back[0].game_id == 0xABABABABu);

    NT_CHECK(nt_trophy_find(recs, 1000, recs[500].game_id, recs[500].ach_id) == 500);
    NT_CHECK(nt_trophy_find(recs, 1000, 1, 1) == -1);
    NT_CHECK(strcmp(nt_err_str(NT_E_CRC_BODY), "CRC do corpo invalido") == 0);

    return NT_TEST_RESULT();
}
