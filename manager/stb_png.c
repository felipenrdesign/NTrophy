/*
 * PNG dos ícones do RA (badges de 64x64) com o stb_image (third_party/stb,
 * domínio público ou MIT). Limites contra imagem maliciosa: até 1 MB de
 * arquivo e 1024x1024 pixels, como o pc_sync (tools/pc_sync/raapi.py, MAX_IMAGE).
 */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 1024
#include "stb_image.h"

unsigned char *mgr_png_decode(const unsigned char *data, int len, int *w, int *h);
void mgr_png_free(void *p);

unsigned char *mgr_png_decode(const unsigned char *data, int len, int *w, int *h)
{
    int n;
    if (data == 0 || len <= 0 || len > 1024 * 1024)
        return 0;
    if (!stbi_info_from_memory(data, len, w, h, &n) || *w <= 0 || *h <= 0 || *w > 1024 || *h > 1024)
        return 0;
    return stbi_load_from_memory(data, len, w, h, &n, 4);
}

void mgr_png_free(void *p)
{
    stbi_image_free(p);
}
