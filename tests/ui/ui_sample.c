#include "ui_sample.h"

#include <stdlib.h>
#include <string.h>

/* Conjuntos falsos (textos próprios; não são dados do RA). */
static const char *const k_sets[] = {
    "V\t1\n"
    "G\t9001\tCorrida Noturna (exemplo)\t-\t1\n"
    "A\t101\t5\tPrimeira Vitória\tVença qualquer corrida de rua.\t00101\t0xH000100=1\n"
    "A\t102\t5\tMotor Novo\tCompre a primeira peça de motor na oficina.\t00102\t0xH000101=1\n"
    "A\t103\t10\tMão no Volante\tTermine 10 corridas sem bater em nenhum carro.\t00103\t0xH000102=1\n"
    "A\t104\t10\tRei da Avenida\tVença o campeonato do centro da cidade.\t00104\t0xH000103=1\n"
    "A\t105\t25\tLenda das Ruas\tVença todos os campeonatos da cidade sem perder uma corrida.\t00105\t0xH000104=1\n"
    "A\t106\t50\tNinguém Alcança\tConclua a campanha inteira no modo difícil.\t00106\t0xH000105=1\n",
    "V\t1\n"
    "G\t9002\tCidade do Vício (exemplo)\t-\t1\n"
    "A\t201\t5\tBem-vindo\tComplete a primeira missão.\t00201\t0xH000200=1\n"
    "A\t202\t10\tColecionador\tAche 50 pacotes escondidos.\t00202\t0xH000201=1\n"
    "A\t203\t25\tDono da Cidade\tCompre todas as propriedades.\t00203\t0xH000202=1\n",
};
static const uint32_t k_set_ids[] = { 9001, 9002 };

static char *load_set(void *user, uint32_t game_id, size_t *len)
{
    (void)user;
    for (unsigned i = 0; i < 2; i++) {
        if (k_set_ids[i] != game_id)
            continue;
        size_t n = strlen(k_sets[i]);
        char *b = malloc(n + 1);
        memcpy(b, k_sets[i], n + 1);
        *len = n;
        return b;
    }
    return NULL;
}

static void free_mem(void *user, void *p)
{
    (void)user;
    free(p);
}

/* Ícone sintético: degradê com losango, como na prévia do popup. */
static int load_icon(void *user, const char *badge, uint8_t *rgba)
{
    (void)user;
    unsigned seed = (unsigned)atoi(badge);
    for (int y = 0; y < 36; y++)
        for (int x = 0; x < 36; x++) {
            uint8_t *p = rgba + (y * 36 + x) * 4;
            int d = abs(x - 18) + abs(y - 18);
            p[0] = (uint8_t)(40 + x * 4 + seed * 13);
            p[1] = (uint8_t)(70 + y * 3 + seed * 7);
            p[2] = (uint8_t)(160 - x * 2);
            p[3] = 255;
            if (d < 10) { p[0] = 250; p[1] = 230; p[2] = 160; }
        }
    return 0;
}

void ui_sample_setup(nt_ui_t *ui, nt_library_t *lib, nt_trophy_rec_t *recs, uint32_t *nrecs)
{
    nt_lib_init(lib);
    /* Saves encontrados em PSP/SAVEDATA (nomes de pasta e título do PARAM.SFO). */
    nt_lib_add_save(lib, "ULUS10001DATA00", "Corrida Noturna");
    nt_lib_add_save(lib, "ULUS10002SAVE01", "Cidade do Vício");
    nt_lib_add_save(lib, "ULES00003GAME", "Aventura sem Conjunto");
    nt_lib_add_save(lib, "NTRO00001DATA", "NTrophy");      /* ignorado */
    nt_lib_add_save(lib, "SYSTEMDATA", "x");                /* ignorado */
    const char *index = "V\t1\nI\tULUS10001\t9001\t9001.set\nI\tULUS10002\t9002\t9002.set\n"
                        "I\tULUS10004\t9004\t9004.set\n";
    nt_lib_apply_index(lib, index, strlen(index));
    for (unsigned i = 0; i < 2; i++) {
        size_t len;
        char *b = load_set(NULL, k_set_ids[i], &len);
        nt_lib_apply_set(lib, k_set_ids[i], b, len);
        free(b);
    }

    const uint64_t T0 = 1797800000ull;   /* dezembro de 2026 */
    nt_trophy_rec_t r[] = {
        { 9001, 101, T0 - 86400 * 5, 1, 5, 0, NT_TF_SYNCED },
        { 9001, 102, T0 - 86400 * 4, 1, 5, 0, NT_TF_SYNCED },
        { 9001, 103, T0 - 86400 * 2, 2, 10, 1, 0 },
        { 9001, 104, T0 - 3600, 3, 10, 1, 0 },
        { 9002, 201, T0 - 86400 * 9, 4, 5, 0, NT_TF_SYNCED },
        { 9002, 202, T0 - 86400 * 8, 4, 10, 1, NT_TF_ASSISTED },
        { 9002, 203, T0 - 86400 * 7, 5, 25, 2, NT_TF_SYNCED },
        { 9002, 0, T0 - 86400 * 7 + 1, 5, 0, 3, NT_TF_SYNCED },
    };
    *nrecs = (uint32_t)(sizeof r / sizeof r[0]);
    memcpy(recs, r, sizeof r);
    nt_lib_apply_trophies(lib, recs, *nrecs);
    nt_lib_sort(lib);

    nt_ui_init(ui, lib, recs, *nrecs);
    ui->load_set = load_set;
    ui->free_mem = free_mem;
    ui->load_icon = load_icon;
    strcpy(ui->ra_user, "felipe");
    ui->now_rtc = T0;
}
