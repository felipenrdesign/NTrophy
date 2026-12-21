/* ui_bench - Tempo de desenho de cada tela no host (referência para o PSP). */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "ui_sample.h"

static uint32_t fb[512 * 272];
static nt_trophy_rec_t recs[64];
static nt_library_t lib;
static nt_ui_t ui;

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

int main(void)
{
    uint32_t n;
    ui_sample_setup(&ui, &lib, recs, &n);
    nt_canvas_t cv = { fb, 480, 272, 512, NT_PF_8888 };
    static const char *const names[NT_SCR_COUNT] = { "inicio", "jogo", "trofeu", "recentes", "menu",
                                                     "sincronizar", "amigos", "configuracoes", "sobre" };
    nt_ui_key(&ui, NT_KEY_CONFIRM);   /* abre um jogo, para o detalhe ter dados */
    double total = 0;
    for (int s = 0; s < NT_SCR_COUNT; s++) {
        ui.screen = (nt_ui_screen_t)s;
        ui.prev = NT_SCR_HOME;
        nt_ui_draw(&ui, &cv);
        double t0 = now_us();
        for (int i = 0; i < 50; i++)
            nt_ui_draw(&ui, &cv);
        double us = (now_us() - t0) / 50;
        total += us;
        printf("%-14s %8.0f us\n", names[s], us);
    }
    printf("%-14s %8.0f us\n", "media", total / NT_SCR_COUNT);
    return 0;
}
