/*
 * popup_preview - Gera os PNGs do popup para revisão sem hardware.
 *
 * Uso: popup_preview <dir_ref> <dir_docs>
 *   dir_ref:  um PNG 480x272 por cena (referências do test_popup_ref)
 *   dir_docs: folha.png (recortes ampliados 3x), posicoes.png (2x2 telas)
 *             e tela_2x.png (tela inteira ampliada)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "stb_image_write.h"

#define W NT_SCREEN_W
#define H NT_SCREEN_H

static uint32_t fb[NT_SCENE_STRIDE * H];
static uint8_t shots[64][W * H * 4];

static int write_png(const char *dir, const char *name, int w, int h, const uint8_t *px)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    if (!stbi_write_png(path, w, h, 4, px, w * 4)) {
        fprintf(stderr, "falha ao gravar %s\n", path);
        return -1;
    }
    printf("%s\n", path);
    return 0;
}

/* Copia src (sw x sh) ampliado z vezes para dst na posição (dx, dy). */
static void blit_zoom(uint8_t *dst, int dw, int dx, int dy,
                      const uint8_t *src, int sw, int sx, int sy, int cw, int ch, int z)
{
    for (int y = 0; y < ch * z; y++)
        for (int x = 0; x < cw * z; x++) {
            const uint8_t *s = src + ((size_t)(sy + y / z) * (size_t)sw + (size_t)(sx + x / z)) * 4;
            uint8_t *d = dst + ((size_t)(dy + y) * (size_t)dw + (size_t)(dx + x)) * 4;
            memcpy(d, s, 4);
        }
}

static void fill(uint8_t *dst, size_t n, uint8_t v)
{
    for (size_t i = 0; i < n; i++)
        dst[i] = (i % 4 == 3) ? 255 : v;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "uso: %s <dir_ref> <dir_docs>\n", argv[0]);
        return 2;
    }
    if (nt_scene_count > 64)
        return 1;

    for (int i = 0; i < nt_scene_count; i++) {
        nt_scene_render(&nt_scenes[i], fb, shots[i]);
        if (write_png(argv[1], nt_scenes[i].name, W, H, shots[i]) != 0)
            return 1;
    }

    /* Folha: recortes de cada cena (menos posições), 3x, empilhados. */
    const int pad = 8, z = 3;
    const int cw = NT_POPUP_W + 2 * pad, ch = NT_POPUP_H + 2 * pad;
    const int gap = 6;
    int tiles = 0;
    for (int i = 0; i < nt_scene_count; i++)
        if (strncmp(nt_scenes[i].name, "pos_", 4) != 0)
            tiles++;
    const int sw = cw * z, sh = tiles * (ch * z + gap);
    uint8_t *sheet = malloc((size_t)sw * (size_t)sh * 4);
    if (!sheet)
        return 1;
    fill(sheet, (size_t)sw * (size_t)sh * 4, 0x30);
    int row = 0;
    for (int i = 0; i < nt_scene_count; i++) {
        if (strncmp(nt_scenes[i].name, "pos_", 4) == 0)
            continue;
        int x, y;
        nt_scene_popup_rect(&nt_scenes[i], &x, &y);
        int sx = x - pad < 0 ? 0 : x - pad;
        int sy = y - pad < 0 ? 0 : y - pad;
        if (sx + cw > W) sx = W - cw;
        if (sy + ch > H) sy = H - ch;
        blit_zoom(sheet, sw, 0, row * (ch * z + gap), shots[i], W, sx, sy, cw, ch, z);
        printf("  folha, faixa %d: %s\n", row + 1, nt_scenes[i].name);
        row++;
    }
    if (write_png(argv[2], "folha", sw, sh, sheet) != 0)
        return 1;
    free(sheet);

    /* Posições: as 4 telas em 2x2, tamanho real. */
    uint8_t *grid = malloc((size_t)(2 * W + gap) * (size_t)(2 * H + gap) * 4);
    if (!grid)
        return 1;
    const int gw = 2 * W + gap, gh = 2 * H + gap;
    fill(grid, (size_t)gw * (size_t)gh * 4, 0x30);
    int k = 0;
    for (int i = 0; i < nt_scene_count; i++) {
        if (strncmp(nt_scenes[i].name, "pos_", 4) != 0)
            continue;
        blit_zoom(grid, gw, (k % 2) * (W + gap), (k / 2) * (H + gap), shots[i], W, 0, 0, W, H, 1);
        k++;
    }
    if (write_png(argv[2], "posicoes", gw, gh, grid) != 0)
        return 1;
    free(grid);

    /* Uma tela inteira ampliada 2x, para ver a proporção. */
    uint8_t *big = malloc((size_t)W * H * 4 * 4);
    if (!big)
        return 1;
    blit_zoom(big, 2 * W, 0, 0, shots[3], W, 0, 0, W, H, 2);   /* fmt_8888 */
    if (write_png(argv[2], "tela_2x", 2 * W, 2 * H, big) != 0)
        return 1;
    free(big);
    return 0;
}
