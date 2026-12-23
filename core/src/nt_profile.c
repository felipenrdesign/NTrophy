#include "nt/nt_profile.h"

#include <string.h>

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"

int nt_profile_decode(const uint8_t *b, size_t len, nt_profile_t *p)
{
    memset(p, 0, sizeof *p);
    if (b == 0 || len != NT_PROFILE_SIZE || memcmp(b, "NTPF", 4) != 0)
        return -1;
    uint16_t v = nt_get16(b + 4);
    if ((v != 1 && v != 2) || nt_crc32(b, NT_PROFILE_SIZE - 4) != nt_get32(b + NT_PROFILE_SIZE - 4))
        return -1;
    p->version = v;
    p->send = nt_get32(b + 8) != 0;
    memcpy(p->user, b + 12, 32);
    p->user[31] = '\0';
    memcpy(p->token, b + 44, 64);
    memcpy(p->key, b + 108, 64);
    return 0;
}

void nt_profile_encode(const nt_profile_t *p, uint8_t out[NT_PROFILE_SIZE])
{
    memset(out, 0, NT_PROFILE_SIZE);
    memcpy(out, "NTPF", 4);
    nt_put16(out + 4, NT_PROFILE_VERSION);
    nt_put32(out + 8, p->send ? 1u : 0u);
    size_t n = 0;
    while (n < 31 && p->user[n] != '\0')
        n++;
    memcpy(out + 12, p->user, n);
    memcpy(out + 44, p->token, 64);
    memcpy(out + 108, p->key, 64);
    nt_put32(out + NT_PROFILE_SIZE - 4, nt_crc32(out, NT_PROFILE_SIZE - 4));
}
