/*
 * nt_merge_cli - Referência em C para o pc_sync: lê TROPHY.BIN (ou "-" para
 * vazio) e um journal, incorpora com nt_merge_journal e escreve o TROPHY.BIN
 * resultante. tests/test_pc_sync.py compara com o resultado do Python.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nt/nt_store.h"

static uint8_t buf[1 << 20];
static nt_trophy_rec_t recs[4096];

static long slurp(const char *p, uint8_t *out, size_t cap)
{
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    size_t n = fread(out, 1, cap, f);
    fclose(f);
    return (long)n;
}

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    nt_trophy_set_t set = { recs, 0, 4096 };
    if (strcmp(argv[1], "-") != 0) {
        long n = slurp(argv[1], buf, sizeof buf);
        if (n < 0 || nt_trophy_decode(buf, (size_t)n, recs, 4096, &set.count) != NT_OK) return 3;
    }
    long jn = slurp(argv[2], buf, sizeof buf);
    if (jn < 0) return 4;
    nt_merge_journal(&set, buf, (size_t)jn);
    long out = nt_trophy_encode(recs, set.count, buf, sizeof buf);
    FILE *f = fopen(argv[3], "wb");
    if (!f || out < 0) return 5;
    fwrite(buf, 1, (size_t)out, f);
    fclose(f);
    return 0;
}
