/*
 * Configuração do mbedTLS 3.6.8 (third_party/mbedtls) para o cliente HTTPS do
 * gerenciador (docs/DECISOES.md, D-043). Só cliente TLS 1.2, com verificação
 * do certificado, ECDHE e AEAD. Substitui o mbedtls_config.h padrão
 * (MBEDTLS_CONFIG_FILE). Nomes das opções conferidos em
 * third_party/mbedtls/include/mbedtls/mbedtls_config.h.
 */
#ifndef NT_MBEDTLS_CONFIG_H
#define NT_MBEDTLS_CONFIG_H

/* Plataforma: memória contada pelo NTrophy, hora e data fornecidas por ele. */
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_TIME_ALT
#define MBEDTLS_PLATFORM_GMTIME_R_ALT
#define MBEDTLS_PLATFORM_MS_TIME_ALT     /* a newlib do PSP não tem clock_gettime */
#define MBEDTLS_NO_PLATFORM_ENTROPY      /* a entropia vem de nt_net_io_t */
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C

/* Cifras e hashes. */
#define MBEDTLS_AES_C
#define MBEDTLS_GCM_C
#define MBEDTLS_CHACHA20_C
#define MBEDTLS_POLY1305_C
#define MBEDTLS_CHACHAPOLY_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_MD_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C

/* Chave pública: ECDHE e ECDSA (P-256, P-384, X25519) e RSA para as cadeias RSA. */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS1_V21
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT

/* Certificados. */
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C

/* TLS 1.2, só cliente. */
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_MAX_FRAGMENT_LENGTH
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_SSL_IN_CONTENT_LEN  16384   /* o servidor pode mandar registros de 16 KB */
#define MBEDTLS_SSL_OUT_CONTENT_LEN 4096    /* o gerenciador só manda pedidos pequenos */

/* Mensagens de erro legíveis no log e na tela. */
#define MBEDTLS_ERROR_C

#endif /* NT_MBEDTLS_CONFIG_H */
