/*
 * Ferramenta de teste do core/src/nt_ra.c (tests/test_ra.py):
 *   nt_ra_cli set <resposta.json> [hash]   .set na saída; "B <badge>" e "I <ícone>" no erro
 *   nt_ra_cli hashes <resposta.json>       hashes.dat na saída
 *   nt_ra_cli login <resposta.json>        "<usuário>\t<token>"
 *   nt_ra_cli icon <w> <h> <rgba>          ícone 36x36 RGBA na saída
 *   nt_ra_cli form login <u> <senha> | patch <u> <token> <id> | hashlib
 * Em erro: código de saída 1 e "ERR <código> <mensagem>" no erro.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nt/nt_ra.h"

static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    *len = fread(b, 1, (size_t)n, f);
    b[*len] = '\0';
    fclose(f);
    return b;
}

static int err(int code, const char *msg)
{
    fprintf(stderr, "ERR %d %s\n", code, msg);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    size_t len = 0;
    if (strcmp(argv[1], "set") == 0 && argc >= 3) {
        char *b = slurp(argv[2], &len);
        nt_ra_set_t s;
        int r = nt_ra_set_from_patch(b, len, 200, argc > 3 ? argv[3] : NULL, &s);
        free(b);
        if (r != 0) return err(r, s.err);
        fwrite(s.text, 1, s.len, stdout);
        for (uint32_t i = 0; i < s.nbadges; i++) fprintf(stderr, "B %s\n", s.badges[i]);
        fprintf(stderr, "I %s\nN %u %u\n", s.image, s.game_id, s.count);
        nt_ra_set_free(&s);
        return 0;
    }
    if (strcmp(argv[1], "hashes") == 0 && argc >= 3) {
        char *b = slurp(argv[2], &len), *t, e[NT_RA_ERR_MAX];
        size_t tl;
        uint32_t n;
        int r = nt_ra_hashes_from_library(b, len, 200, &t, &tl, &n, e);
        free(b);
        if (r != 0) return err(r, e);
        fwrite(t, 1, tl, stdout);
        free(t);
        return 0;
    }
    if (strcmp(argv[1], "login") == 0 && argc >= 3) {
        char *b = slurp(argv[2], &len);
        nt_ra_login_t l;
        int r = nt_ra_login_parse(b, len, argc > 3 ? atoi(argv[3]) : 200, &l);
        free(b);
        if (r != 0) return err(r, l.err);
        printf("%s\t%s", l.user, l.token);
        return 0;
    }
    if (strcmp(argv[1], "icon") == 0 && argc >= 5) {
        int w = atoi(argv[2]), h = atoi(argv[3]);
        char *b = slurp(argv[4], &len);
        if ((size_t)w * (size_t)h * 4 != len) return err(-1, "tamanho");
        uint8_t out[NT_RA_ICON * NT_RA_ICON * 4];
        nt_ra_icon_resize((const uint8_t *)b, w, h, out);
        fwrite(out, 1, sizeof out, stdout);
        free(b);
        return 0;
    }
    if (strcmp(argv[1], "form") == 0 && argc >= 3) {
        char f[512];
        int r = -1;
        if (strcmp(argv[2], "login") == 0 && argc >= 5) r = nt_ra_login_form(f, sizeof f, argv[3], argv[4]);
        else if (strcmp(argv[2], "patch") == 0 && argc >= 6) r = nt_ra_patch_form(f, sizeof f, argv[3], argv[4], (uint32_t)atol(argv[5]));
        else if (strcmp(argv[2], "hashlib") == 0) r = nt_ra_hashlib_form(f, sizeof f);
        if (r < 0) return err(r, "form");
        fputs(f, stdout);
        return 0;
    }
    return 2;
}
