#include "nt/nt_trophy.h"

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"

static void put_record(uint8_t *p, const nt_trophy_rec_t *r)
{
    nt_put32(p + 0, r->game_id);
    nt_put32(p + 4, r->ach_id);
    nt_put64(p + 8, r->unlock_rtc);
    nt_put32(p + 16, r->session_id);
    nt_put16(p + 20, r->points);
    p[22] = r->tier;
    p[23] = r->flags;
    nt_put32(p + 24, nt_crc32(p, 24));
}

static void get_record(const uint8_t *p, nt_trophy_rec_t *r)
{
    r->game_id = nt_get32(p + 0);
    r->ach_id = nt_get32(p + 4);
    r->unlock_rtc = nt_get64(p + 8);
    r->session_id = nt_get32(p + 16);
    r->points = nt_get16(p + 20);
    r->tier = p[22];
    r->flags = p[23];
}

long nt_trophy_encode(const nt_trophy_rec_t *recs, uint32_t count, uint8_t *out, size_t out_size)
{
    if ((recs == NULL && count > 0) || out == NULL)
        return NT_E_ARG;
    if (count > NT_TROPHY_MAX_RECORDS)
        return NT_E_CAPACITY;
    size_t size = nt_trophy_file_size(count);
    if (out_size < size)
        return NT_E_CAPACITY;

    uint8_t *body = out + NT_TROPHY_HEADER_SIZE;
    for (uint32_t i = 0; i < count; i++)
        put_record(body + (size_t)i * NT_TROPHY_RECORD_SIZE, &recs[i]);

    out[0] = 'N'; out[1] = 'T'; out[2] = 'R'; out[3] = 'P';
    nt_put16(out + 4, NT_TROPHY_VERSION);
    nt_put16(out + 6, 0);
    nt_put32(out + 8, count);
    nt_put32(out + 12, nt_crc32(body, size - NT_TROPHY_HEADER_SIZE));
    return (long)size;
}

nt_err_t nt_trophy_decode(const uint8_t *buf, size_t len,
                          nt_trophy_rec_t *out, uint32_t max, uint32_t *count)
{
    if (count != NULL)
        *count = 0;
    if (buf == NULL)
        return NT_E_ARG;
    if (len < NT_TROPHY_HEADER_SIZE)
        return NT_E_SHORT;
    if (buf[0] != 'N' || buf[1] != 'T' || buf[2] != 'R' || buf[3] != 'P')
        return NT_E_MAGIC;
    /* Migrações entram aqui quando houver uma versão 2 (docs/FORMATOS.md). */
    if (nt_get16(buf + 4) != NT_TROPHY_VERSION)
        return NT_E_VERSION;
    /* As flags do cabeçalho ficam fora do CRC; na versão 1 são reservadas e 0. */
    if (nt_get16(buf + 6) != 0)
        return NT_E_FIELD;

    uint32_t n = nt_get32(buf + 8);
    if (n > NT_TROPHY_MAX_RECORDS)
        return NT_E_CAPACITY;
    if (len != nt_trophy_file_size(n))
        return NT_E_SIZE;
    const uint8_t *body = buf + NT_TROPHY_HEADER_SIZE;
    if (nt_crc32(body, len - NT_TROPHY_HEADER_SIZE) != nt_get32(buf + 12))
        return NT_E_CRC_BODY;
    if (out != NULL && n > max)
        return NT_E_CAPACITY;

    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *p = body + (size_t)i * NT_TROPHY_RECORD_SIZE;
        if (nt_crc32(p, 24) != nt_get32(p + 24))
            return NT_E_CRC_RECORD;
        if (p[22] > 3 || (p[23] & ~NT_TF_KNOWN) != 0)
            return NT_E_FIELD;
    }
    /* Chaves duplicadas: O(n²), aceitável para os poucos milhares de troféus. */
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *a = body + (size_t)i * NT_TROPHY_RECORD_SIZE;
        for (uint32_t j = i + 1; j < n; j++) {
            const uint8_t *b = body + (size_t)j * NT_TROPHY_RECORD_SIZE;
            if (nt_get32(a) == nt_get32(b) && nt_get32(a + 4) == nt_get32(b + 4))
                return NT_E_DUPLICATE;
        }
    }

    if (out != NULL)
        for (uint32_t i = 0; i < n; i++)
            get_record(body + (size_t)i * NT_TROPHY_RECORD_SIZE, &out[i]);
    if (count != NULL)
        *count = n;
    return NT_OK;
}

long nt_trophy_find(const nt_trophy_rec_t *recs, uint32_t count, uint32_t game_id, uint32_t ach_id)
{
    for (uint32_t i = 0; i < count; i++)
        if (recs[i].game_id == game_id && recs[i].ach_id == ach_id)
            return (long)i;
    return -1;
}

const char *nt_err_str(nt_err_t e)
{
    switch (e) {
    case NT_OK:           return "ok";
    case NT_E_SHORT:      return "arquivo curto";
    case NT_E_MAGIC:      return "magic invalido";
    case NT_E_VERSION:    return "versao desconhecida";
    case NT_E_SIZE:       return "tamanho invalido";
    case NT_E_CRC_BODY:   return "CRC do corpo invalido";
    case NT_E_CRC_RECORD: return "CRC de registro invalido";
    case NT_E_FIELD:      return "campo invalido";
    case NT_E_DUPLICATE:  return "registro duplicado";
    case NT_E_CAPACITY:   return "sem espaco";
    case NT_E_IO:         return "erro de E/S";
    case NT_E_ARG:        return "argumento invalido";
    default:              return "erro desconhecido";
    }
}
