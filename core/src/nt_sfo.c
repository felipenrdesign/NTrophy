#include "nt/nt_sfo.h"

#include "nt/nt_le.h"

/* Acha a entrada de key; preenche formato, ponteiro e tamanho usado do valor. */
static int find(const uint8_t *sfo, size_t len, const char *key,
                uint16_t *fmt, const uint8_t **val, uint32_t *vlen)
{
    if (sfo == 0 || key == 0 || len < 20)
        return -1;
    if (sfo[0] != 0 || sfo[1] != 'P' || sfo[2] != 'S' || sfo[3] != 'F')
        return -1;
    uint32_t key_off = nt_get32(sfo + 8), data_off = nt_get32(sfo + 12), n = nt_get32(sfo + 16);
    if (n > 256 || 20u + (size_t)n * 16u > len || key_off > len || data_off > len)
        return -1;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *e = sfo + 20 + (size_t)i * 16;
        size_t name = (size_t)key_off + nt_get16(e);
        if (name >= len)
            continue;
        /* Compara o nome sem sair do arquivo. */
        size_t k = 0;
        while (name + k < len && key[k] != '\0' && sfo[name + k] == (uint8_t)key[k])
            k++;
        if (key[k] != '\0' || name + k >= len || sfo[name + k] != 0)
            continue;
        uint32_t used = nt_get32(e + 4);
        size_t at = (size_t)data_off + nt_get32(e + 12);
        if (at > len || used > len - at)
            return -1;
        *fmt = nt_get16(e + 2);
        *val = sfo + at;
        *vlen = used;
        return 0;
    }
    return -1;
}

int nt_sfo_get_str(const uint8_t *sfo, size_t len, const char *key, char *out, size_t out_size)
{
    uint16_t fmt;
    const uint8_t *v;
    uint32_t n;
    if (out == 0 || out_size == 0)
        return -1;
    out[0] = '\0';
    if (find(sfo, len, key, &fmt, &v, &n) != 0 || fmt != NT_SFO_FMT_UTF8)
        return -1;
    size_t k = 0;
    while (k < n && v[k] != 0 && k < out_size - 1)
        k++;
    /* Não corta no meio de um caractere UTF-8. */
    if (k < n && v[k] != 0)
        while (k > 0 && (v[k] & 0xC0) == 0x80)
            k--;
    for (size_t i = 0; i < k; i++)
        out[i] = (char)v[i];
    out[k] = '\0';
    return 0;
}

int nt_sfo_get_u32(const uint8_t *sfo, size_t len, const char *key, uint32_t *out)
{
    uint16_t fmt;
    const uint8_t *v;
    uint32_t n;
    if (find(sfo, len, key, &fmt, &v, &n) != 0 || fmt != NT_SFO_FMT_INT || n < 4)
        return -1;
    *out = nt_get32(v);
    return 0;
}
