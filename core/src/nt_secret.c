#include "nt/nt_secret.h"

#include <string.h>

#include "mbedtls/gcm.h"
#include "mbedtls/sha256.h"

static const char k_label[] = "NTrophy PROFILE v2";

void nt_secret_key(const uint8_t psid[16], uint8_t key[32])
{
    mbedtls_sha256_context c;
    mbedtls_sha256_init(&c);
    mbedtls_sha256_starts(&c, 0);
    mbedtls_sha256_update(&c, (const unsigned char *)k_label, sizeof k_label - 1);
    mbedtls_sha256_update(&c, psid, 16);
    mbedtls_sha256_finish(&c, key);
    mbedtls_sha256_free(&c);
}

static int is_empty(const uint8_t *b)
{
    for (int i = 0; i < NT_SECRET_BLOB; i++)
        if (b[i] != 0)
            return 0;
    return 1;
}

int nt_secret_seal(const uint8_t key[32], const uint8_t nonce[12], const char *aad,
                   const char *text, uint8_t blob[NT_SECRET_BLOB])
{
    memset(blob, 0, NT_SECRET_BLOB);
    size_t n = strlen(text);
    if (n == 0)
        return 0;
    if (n > NT_SECRET_MAX)
        return -1;
    uint8_t plain[NT_SECRET_MAX];
    memset(plain, 0, sizeof plain);
    memcpy(plain, text, n);
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int r = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (r == 0)
        r = mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, NT_SECRET_MAX, nonce, 12,
                                      (const unsigned char *)aad, strlen(aad), plain, blob + 29, 16, blob + 13);
    mbedtls_gcm_free(&g);
    memset(plain, 0, sizeof plain);
    if (r != 0) {
        memset(blob, 0, NT_SECRET_BLOB);
        return -1;
    }
    blob[0] = 1;
    memcpy(blob + 1, nonce, 12);
    return 0;
}

int nt_secret_open(const uint8_t key[32], const char *aad, const uint8_t blob[NT_SECRET_BLOB],
                   char out[NT_SECRET_MAX + 1])
{
    memset(out, 0, NT_SECRET_MAX + 1);
    if (is_empty(blob))
        return 0;
    if (blob[0] != 1)
        return -1;
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int r = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256);
    if (r == 0)
        r = mbedtls_gcm_auth_decrypt(&g, NT_SECRET_MAX, blob + 1, 12, (const unsigned char *)aad, strlen(aad),
                                     blob + 13, 16, blob + 29, (unsigned char *)out);
    mbedtls_gcm_free(&g);
    if (r != 0) {
        memset(out, 0, NT_SECRET_MAX + 1);
        return -1;
    }
    out[NT_SECRET_MAX] = '\0';
    return 0;
}
