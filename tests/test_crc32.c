#include <stdint.h>
#include <string.h>

#include "nt/nt_crc32.h"
#include "nt_test.h"

/* Referência bit a bit, independente da tabela usada em core/. */
static uint32_t crc32_bitwise(const uint8_t *p, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

int main(void)
{
    /* Vetores conhecidos (mesmos valores de zlib.crc32 / binascii.crc32). */
    NT_CHECK_EQ_U32(nt_crc32("", 0), 0x00000000u);
    NT_CHECK_EQ_U32(nt_crc32("123456789", 9), 0xCBF43926u);
    NT_CHECK_EQ_U32(nt_crc32("The quick brown fox jumps over the lazy dog", 43), 0x414FA339u);

    /* Dados pseudoaleatórios contra a referência, em vários tamanhos. */
    uint8_t buf[4096];
    uint32_t x = 0x12345678u;
    for (size_t i = 0; i < sizeof buf; i++) {
        x = x * 1664525u + 1013904223u;
        buf[i] = (uint8_t)(x >> 24);
    }
    for (size_t len = 0; len <= sizeof buf; len = len * 2 + 1)
        NT_CHECK_EQ_U32(nt_crc32(buf, len), crc32_bitwise(buf, len));

    /* Incremental igual ao bloco inteiro, em qualquer ponto de corte. */
    const uint32_t full = nt_crc32(buf, 1000);
    for (size_t cut = 0; cut <= 1000; cut += 37) {
        uint32_t c = nt_crc32_update(0u, buf, cut);
        c = nt_crc32_update(c, buf + cut, 1000 - cut);
        NT_CHECK_EQ_U32(c, full);
    }

    /* Um bit trocado muda o CRC (base dos testes de corrupção do M2). */
    uint8_t copy[64];
    memcpy(copy, buf, sizeof copy);
    const uint32_t orig = nt_crc32(copy, sizeof copy);
    for (size_t i = 0; i < sizeof copy * 8; i++) {
        copy[i / 8] ^= (uint8_t)(1u << (i % 8));
        NT_CHECK(nt_crc32(copy, sizeof copy) != orig);
        copy[i / 8] ^= (uint8_t)(1u << (i % 8));
    }

    return NT_TEST_RESULT();
}
