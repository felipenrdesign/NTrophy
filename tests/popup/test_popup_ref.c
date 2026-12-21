/*
 * Compara cada cena com o PNG de referência em tests/ref/popup/.
 * Uso: test_popup_ref <dir_ref>
 * Para atualizar as referências depois de aprovar uma mudança visual:
 *   popup_preview --update
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scenes.h"
#include "stb_image.h"

static uint32_t fb[NT_SCENE_STRIDE * NT_SCREEN_H];
static uint8_t rgba[NT_SCREEN_W * NT_SCREEN_H * 4];

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "uso: %s <dir_ref>\n", argv[0]);
        return 2;
    }
    int failures = 0;
    for (int i = 0; i < nt_scene_count; i++) {
        const nt_scene_t *s = &nt_scenes[i];
        int n = nt_scene_render(s, fb, rgba);
        if (n <= 0) {
            fprintf(stderr, "%s: popup não desenhou nenhum pixel\n", s->name);
            failures++;
            continue;
        }

        char path[512];
        snprintf(path, sizeof path, "%s/%s.png", argv[1], s->name);
        int w, h, ch;
        unsigned char *ref = stbi_load(path, &w, &h, &ch, 4);
        if (ref == NULL) {
            fprintf(stderr, "%s: referência ausente (%s)\n", s->name, path);
            failures++;
            continue;
        }
        if (w != NT_SCREEN_W || h != NT_SCREEN_H) {
            fprintf(stderr, "%s: tamanho %dx%d\n", s->name, w, h);
            failures++;
        } else {
            int diff = 0, first = -1;
            for (int p = 0; p < w * h * 4; p++)
                if (ref[p] != rgba[p]) { diff++; if (first < 0) first = p / 4; }
            if (diff) {
                fprintf(stderr, "%s: %d bytes diferentes (primeiro pixel %d,%d)\n",
                        s->name, diff, first % w, first / w);
                failures++;
            }
        }
        stbi_image_free(ref);
    }
    printf("%d cenas, %d falhas\n", nt_scene_count, failures);
    return failures ? 1 : 0;
}
