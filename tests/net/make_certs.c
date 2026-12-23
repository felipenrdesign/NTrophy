/*
 * Gera os certificados de teste do TLS (tests/net/*.pem), uma vez, com o
 * próprio mbedTLS. Não roda no CI: os .pem ficam no repositório.
 *
 *   make_certs <ca.key> <leaf.key> <outra.key>
 *
 * ca.pem     CA RSA 2048 "NTrophy Teste CA"
 * leaf.pem   ECDSA P-256, CN e SAN "localhost", assinado pela CA
 * outra.pem  CA RSA autoassinada que não confia em nada (teste de CA errada)
 * Validade: CAs de 2025 a 2099; servidor de 01/06/2025 a 2090, para testar
 * certificado vencido e ainda não válido com um relógio plausível.
 */
#include <stdio.h>
#include <string.h>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/pk.h"
#include "mbedtls/x509_crt.h"

static mbedtls_ctr_drbg_context drbg;

static int load(mbedtls_pk_context *k, const char *path)
{
    mbedtls_pk_init(k);
    return mbedtls_pk_parse_keyfile(k, path, NULL, mbedtls_ctr_drbg_random, &drbg);
}

static int write(const char *out, mbedtls_pk_context *subj, mbedtls_pk_context *iss,
                 const char *subj_name, const char *iss_name, int ca, const char *serial, int san,
                 const char *from, const char *to)
{
    mbedtls_x509write_cert c;
    mbedtls_x509write_crt_init(&c);
    mbedtls_x509write_crt_set_version(&c, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&c, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&c, subj);
    mbedtls_x509write_crt_set_issuer_key(&c, iss);
    mbedtls_x509write_crt_set_subject_name(&c, subj_name);
    mbedtls_x509write_crt_set_issuer_name(&c, iss_name);
    mbedtls_x509write_crt_set_serial_raw(&c, (unsigned char *)serial, strlen(serial));
    mbedtls_x509write_crt_set_validity(&c, from, to);
    mbedtls_x509write_crt_set_basic_constraints(&c, ca, ca ? 1 : -1);
    if (ca)
        mbedtls_x509write_crt_set_key_usage(&c, MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN);
    if (san) {
        mbedtls_x509_san_list s;
        memset(&s, 0, sizeof s);
        s.node.type = MBEDTLS_X509_SAN_DNS_NAME;
        s.node.san.unstructured_name.p = (unsigned char *)"localhost";
        s.node.san.unstructured_name.len = 9;
        mbedtls_x509write_crt_set_subject_alternative_name(&c, &s);
    }
    unsigned char buf[4096];
    int r = mbedtls_x509write_crt_pem(&c, buf, sizeof buf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_x509write_crt_free(&c);
    if (r != 0)
        return r;
    FILE *f = fopen(out, "w");
    if (!f)
        return -1;
    fputs((char *)buf, f);
    fclose(f);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 4)
        return 2;
    mbedtls_entropy_context ent;
    mbedtls_entropy_init(&ent);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &ent, NULL, 0);
    mbedtls_pk_context ca, leaf, other;
    if (load(&ca, argv[1]) || load(&leaf, argv[2]) || load(&other, argv[3]))
        return 3;
    const char *can = "CN=NTrophy Teste CA,O=NTrophy", *on = "CN=Outra CA,O=Nada";
    int r = write("ca.pem", &ca, &ca, can, can, 1, "\x01", 0, "20250101000000", "20991231235959")
          | write("leaf.pem", &leaf, &ca, "CN=localhost,O=NTrophy", can, 0, "\x02", 1, "20250601000000", "20901231235959")
          | write("outra.pem", &other, &other, on, on, 1, "\x03", 0, "20250101000000", "20991231235959");
    printf("%s\n", r ? "erro" : "ok");
    return r != 0;
}
