/*
 * Simulador de host do M3: RAM falsa do PSP, o rc_runtime real do rcheevos
 * e eventos sintéticos quadro a quadro.
 */
#include <stdlib.h>
#include <string.h>

#include "nt/nt_ach.h"
#include "nt_test.h"

#define RAM_SIZE NT_PSP_RAM_64MB
static uint8_t *ram;
static uint32_t ram_limit = RAM_SIZE;
static uint32_t peeks_out_of_range;

static uint32_t peek(void *user, uint32_t addr, uint32_t n)
{
    (void)user;
    if (nt_ra_addr_ok(addr, n, ram_limit) != 0) {
        peeks_out_of_range++;
        return 0;
    }
    uint32_t v = 0;
    for (uint32_t i = 0; i < n; i++)
        v |= (uint32_t)ram[addr + i] << (8 * i);
    return v;
}

typedef struct { int n; uint32_t ids[16]; int platinum; } unlocks_t;

static void on_unlock(void *user, const nt_ach_engine_t *e, const nt_ach_info_t *a, int platinum)
{
    (void)e;
    unlocks_t *u = user;
    if (platinum) { u->platinum++; return; }
    u->ids[u->n++] = a->id;
}

static void frames(nt_ach_engine_t *e, int n)
{
    for (int i = 0; i < n; i++)
        nt_ach_frame(e);
}

static char set_text[4096];
static size_t setlen;
static nt_ach_info_t achs[32];

static void load_set(const char *text)
{
    setlen = strlen(text);
    memcpy(set_text, text, setlen + 1);
}

int main(void)
{
    ram = calloc(1, RAM_SIZE);
    NT_CHECK(ram != NULL);

    /* Mapa de endereços: regiões do rcheevos contíguas a partir de 0x08000000. */
    NT_CHECK(nt_ra_addr_ok(0, 4, NT_PSP_RAM_64MB) == 0);
    NT_CHECK(nt_ra_addr_ok(0x03FFFFFC, 4, NT_PSP_RAM_64MB) == 0);
    NT_CHECK(nt_ra_addr_ok(0x03FFFFFD, 4, NT_PSP_RAM_64MB) == -1);
    NT_CHECK(nt_ra_addr_ok(0x02000000, 1, NT_PSP_RAM_32MB) == -1);   /* PSP-1000 */
    NT_CHECK(nt_ra_addr_ok(0x01FFFFFF, 1, NT_PSP_RAM_32MB) == 0);
    NT_CHECK(nt_ra_addr_ok(0xFFFFFFFF, 2, NT_PSP_RAM_64MB) == -1);

    load_set("V\t1\n"
             "G\t3195\tJogo de Teste\thash\t1\n"
             /* igualdade simples na RAM de sistema */
             "A\t1\t5\tByte igual\tD\tB1\t0xH800100=5\n"
             /* contagem de acertos: 3 quadros seguidos */
             "A\t2\t10\tTres quadros\tD\tB2\t0xH800200=1.3.\n"
             /* comparação com o valor do quadro anterior (delta), 32 bits */
             "A\t3\t25\tSubiu\tD\tB3\t0xX801000>d0xX801000_d0xX801000!=0\n"
             /* já conquistada antes: não é ativada */
             "A\t4\t5\tVelha\tD\tB4\t0xH800300=1\n"
             /* memaddr inválido: o rcheevos recusa */
             "A\t5\t5\tQuebrada\tD\tB5\tisso nao e memaddr\n"
             /* endereço na RAM estendida (só nos modelos de 64 MB) */
             "A\t6\t10\tEstendida\tD\tB6\t0xH2000010=7\n");

    unlocks_t u;
    memset(&u, 0, sizeof u);
    nt_ach_engine_t e;
    void *rt = calloc(1, nt_ach_runtime_size());
    nt_ach_init(&e, rt, achs, 32, peek, on_unlock, NULL, &u);

    /* Já verdadeira antes de carregar: o rcheevos espera ficar falsa (WAITING). */
    ram[0x800100] = 5;
    const uint32_t earned[] = { 4 };
    NT_CHECK(nt_ach_load(&e, set_text, setlen, earned, 1, 0) == 0);
    NT_CHECK(e.game.game_id == 3195 && e.count == 6);
    NT_CHECK(e.stats.already == 1 && e.stats.rejected == 1 && e.stats.active == 4);

    frames(&e, 5);
    NT_CHECK(u.n == 0);              /* não dispara de cara */
    ram[0x800100] = 0;
    frames(&e, 2);
    ram[0x800100] = 5;
    frames(&e, 1);
    NT_CHECK(u.n == 1 && u.ids[0] == 1);
    frames(&e, 10);
    NT_CHECK(u.n == 1);              /* não dispara de novo */

    /* Acertos: 2 quadros não bastam; 3 sim. */
    ram[0x800200] = 1;
    frames(&e, 2);
    NT_CHECK(u.n == 1);
    frames(&e, 1);
    NT_CHECK(u.n == 2 && u.ids[1] == 2);

    /* Delta: o valor de 32 bits precisa subir de um quadro para o outro. */
    ram[0x801000] = 10;
    frames(&e, 3);
    NT_CHECK(u.n == 2);
    ram[0x801000] = 11;
    frames(&e, 1);
    NT_CHECK(u.n == 3 && u.ids[2] == 3);

    /* RAM estendida: com 32 MB (PSP-1000) a leitura vira 0 e nada dispara. */
    ram[0x2000010] = 7;
    ram_limit = NT_PSP_RAM_32MB;
    uint32_t before = peeks_out_of_range;
    frames(&e, 3);
    NT_CHECK(u.n == 3 && peeks_out_of_range > before);
    NT_CHECK(u.platinum == 0);

    /* Com 64 MB dispara, e com isso o conjunto fica completo: Platina. */
    ram_limit = NT_PSP_RAM_64MB;
    ram[0x2000010] = 0;
    frames(&e, 2);
    ram[0x2000010] = 7;
    frames(&e, 2);
    NT_CHECK(u.n == 4 && u.ids[3] == 6);
    NT_CHECK(u.platinum == 1);       /* a quebrada (5) não conta; a 4 já era */
    uint32_t got, total;
    nt_ach_progress(&e, &got, &total);
    NT_CHECK(got == 5 && total == 5);
    frames(&e, 5);
    NT_CHECK(u.platinum == 1 && e.stats.unlocked == 4);

    nt_ach_shutdown(&e);
    free(rt);

    /* Tudo já conquistado e Platina também: nada para avaliar. */
    load_set("G\t1\tJ\th\t1\nA\t1\t5\tT\tD\tB\t0xH000001=1\n");
    memset(&u, 0, sizeof u);
    rt = calloc(1, nt_ach_runtime_size());
    nt_ach_init(&e, rt, achs, 32, peek, on_unlock, NULL, &u);
    const uint32_t all[] = { 1 };
    NT_CHECK(nt_ach_load(&e, set_text, setlen, all, 1, 1) == 0 && e.stats.active == 0);
    ram[1] = 1;
    frames(&e, 3);
    NT_CHECK(u.n == 0 && u.platinum == 0);
    nt_ach_shutdown(&e);
    free(rt);

    /* Aviso de emulador do RA (101000001, dispara sempre) é ignorado no .set. */
    load_set("G\t1\tJ\th\t1\nA\t101000001\t0\tWarning: Unknown Emulator\tD\t00000\t1=1\n"
             "A\t1\t5\tT\tD\tB\t0xH000001=9\n");
    memset(&u, 0, sizeof u);
    rt = calloc(1, nt_ach_runtime_size());
    nt_ach_init(&e, rt, achs, 32, peek, on_unlock, NULL, &u);
    NT_CHECK(nt_ach_load(&e, set_text, setlen, NULL, 0, 0) == 0);
    NT_CHECK(e.count == 1 && e.stats.loaded == 1 && e.stats.active == 1);
    frames(&e, 3);
    NT_CHECK(u.n == 0 && u.platinum == 0);
    nt_ach_shutdown(&e);
    free(rt);

    /* .set sem linha G é recusado. */
    load_set("A\t1\t5\tT\tD\tB\t0xH000001=1\n");
    rt = calloc(1, nt_ach_runtime_size());
    nt_ach_init(&e, rt, achs, 32, peek, on_unlock, NULL, &u);
    NT_CHECK(nt_ach_load(&e, set_text, setlen, NULL, 0, 0) == -1);
    nt_ach_shutdown(&e);
    free(rt);

    free(ram);
    return NT_TEST_RESULT();
}
