/* PROFILE.BIN versão 2 e segredos cifrados (D-044). */
#include <string.h>

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"
#include "nt/nt_profile.h"
#include "nt/nt_secret.h"
#include "nt_test.h"

int main(void)
{
    uint8_t psid[16], other[16], key[32], key2[32], nonce[12];
    for (int i = 0; i < 16; i++) { psid[i] = (uint8_t)(i * 7 + 1); other[i] = psid[i]; }
    other[15] ^= 1;
    for (int i = 0; i < 12; i++) nonce[i] = (uint8_t)(0xA0 + i);
    nt_secret_key(psid, key);
    nt_secret_key(other, key2);
    NT_CHECK(memcmp(key, key2, 32) != 0);

    /* Ida e volta, o texto não aparece no bloco, e o bloco vazio. */
    uint8_t blob[NT_SECRET_BLOB];
    char out[NT_SECRET_MAX + 1];
    NT_CHECK(nt_secret_seal(key, nonce, "token", "AbCdEf0123456789", blob) == 0 && blob[0] == 1);
    NT_CHECK(memmem(blob, sizeof blob, "AbCdEf", 6) == NULL);
    NT_CHECK(nt_secret_open(key, "token", blob, out) == 0 && strcmp(out, "AbCdEf0123456789") == 0);
    /* Chave de outro console, rótulo trocado e cada byte alterado: recusado. */
    NT_CHECK(nt_secret_open(key2, "token", blob, out) == -1 && out[0] == '\0');
    NT_CHECK(nt_secret_open(key, "key", blob, out) == -1);
    for (int i = 0; i < NT_SECRET_BLOB; i++) {
        uint8_t t[NT_SECRET_BLOB];
        memcpy(t, blob, sizeof t);
        t[i] ^= 0x40;
        NT_CHECK(nt_secret_open(key, "token", t, out) == -1);
    }
    NT_CHECK(nt_secret_seal(key, nonce, "token", "", blob) == 0);
    NT_CHECK(nt_secret_open(key, "token", blob, out) == 0 && out[0] == '\0');
    char big[40];
    memset(big, 'x', 36);
    big[36] = '\0';
    NT_CHECK(nt_secret_seal(key, nonce, "token", big, blob) == -1);
    big[35] = '\0';
    NT_CHECK(nt_secret_seal(key, nonce, "key", big, blob) == 0 && nt_secret_open(key, "key", blob, out) == 0 && strlen(out) == 35);

    /* Perfil: ida e volta, CRC, versões e tamanho. */
    nt_profile_t p, q;
    memset(&p, 0, sizeof p);
    p.send = 1;
    strcpy(p.user, "BobHasor");
    nt_secret_seal(key, nonce, "token", "tok", p.token);
    uint8_t b[NT_PROFILE_SIZE];
    nt_profile_encode(&p, b);
    NT_CHECK(nt_get16(b + 4) == 2);
    NT_CHECK(nt_profile_decode(b, sizeof b, &q) == 0 && q.version == 2 && q.send && strcmp(q.user, "BobHasor") == 0);
    NT_CHECK(memcmp(q.token, p.token, 64) == 0 && nt_secret_open(key, "token", q.token, out) == 0 && strcmp(out, "tok") == 0);
    for (size_t i = 0; i < sizeof b; i++) {
        uint8_t t[NT_PROFILE_SIZE];
        memcpy(t, b, sizeof t);
        t[i] ^= 1;
        NT_CHECK(nt_profile_decode(t, sizeof t, &q) == -1);
    }
    NT_CHECK(nt_profile_decode(b, sizeof b - 1, &q) == -1);
    /* Versão 1 (texto) ainda é lida; versão 3 não. */
    uint8_t v1[NT_PROFILE_SIZE];
    memset(v1, 0, sizeof v1);
    memcpy(v1, "NTPF", 4);
    nt_put16(v1 + 4, 1);
    memcpy(v1 + 12, "felipe", 6);
    memcpy(v1 + 44, "plaintok", 8);
    nt_put32(v1 + NT_PROFILE_SIZE - 4, nt_crc32(v1, NT_PROFILE_SIZE - 4));
    NT_CHECK(nt_profile_decode(v1, sizeof v1, &q) == 0 && q.version == 1 && memcmp(q.token, "plaintok", 9) == 0);
    nt_put16(v1 + 4, 3);
    nt_put32(v1 + NT_PROFILE_SIZE - 4, nt_crc32(v1, NT_PROFILE_SIZE - 4));
    NT_CHECK(nt_profile_decode(v1, sizeof v1, &q) == -1);
    return NT_TEST_RESULT();
}
