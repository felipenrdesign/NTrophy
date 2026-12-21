/*
 * gen_font - Gera core/src/nt_font_data.c a partir de TTFs com stb_truetype.
 *
 * Uso: gen_font <saida.c> <nome>:<arquivo.ttf>:<tamanho_em_px>[:<gama>] [...]
 *
 * O tamanho é o do em (como font-size em CSS). Para nitidez na tela do PSP,
 * sem hinting: a escala é ajustada para a altura-x cair num pixel inteiro, e
 * o alfa passa por uma curva de gama (< 1 engrossa as bordas, útil para texto
 * claro em fundo escuro). Cada glifo é rasterizado com a origem alinhada ao
 * pixel e guardado com alfa de 4 bits. A saída é
 * determinística: o teste font_data_up_to_date regenera e compara.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#define MAX_GLYPHS 256

typedef struct {
    unsigned cp;
    int w, h, xoff, yoff, adv_q4;
    unsigned char *a4;   /* (w+1)/2 bytes por linha */
} glyph_t;

static unsigned char *read_file(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return NULL; }
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = malloc((size_t)*size);
    if (!buf || fread(buf, 1, (size_t)*size, f) != (size_t)*size) {
        fclose(f);
        free(buf);
        return NULL;
    }
    fclose(f);
    return buf;
}

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static int emit_font(FILE *out, const char *name, const char *ttf_path, double em_px, double gamma)
{
    long size;
    unsigned char *ttf = read_file(ttf_path, &size);
    if (!ttf)
        return -1;
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) {
        fprintf(stderr, "%s: TTF inválida\n", ttf_path);
        return -1;
    }
    float scale = stbtt_ScaleForMappingEmToPixels(&info, (float)em_px);

    /* Altura-x num pixel inteiro: topo das minúsculas alinhado à grade. */
    {
        int x0, y0, x1, y1;
        if (stbtt_GetCodepointBox(&info, 'x', &x0, &y0, &x1, &y1) && y1 > 0) {
            double xh = y1 * (double)scale;
            double snapped = floor(xh + 0.5);
            if (snapped >= 1.0)
                scale = (float)(snapped / y1);
        }
    }

    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);

    unsigned cps[MAX_GLYPHS];
    int n = 0;
    for (unsigned c = 0x20; c <= 0x7E; c++) cps[n++] = c;
    for (unsigned c = 0xA0; c <= 0xFF; c++) cps[n++] = c;
    cps[n++] = 0x2026;

    glyph_t g[MAX_GLYPHS];
    memset(g, 0, sizeof g);
    int count = 0;
    for (int i = 0; i < n; i++) {
        int gi = stbtt_FindGlyphIndex(&info, (int)cps[i]);
        if (gi == 0 && cps[i] != 0x20 && cps[i] != 0xA0)
            continue;   /* glifo ausente na fonte */
        glyph_t *o = &g[count++];
        o->cp = cps[i];
        int adv, lsb;
        stbtt_GetGlyphHMetrics(&info, gi, &adv, &lsb);
        o->adv_q4 = (int)lround(adv * scale * 4.0);
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBox(&info, gi, scale, scale, &x0, &y0, &x1, &y1);
        o->w = x1 - x0;
        o->h = y1 - y0;
        o->xoff = x0;
        o->yoff = y0;
        if (o->w <= 0 || o->h <= 0) {
            o->w = o->h = 0;
            continue;
        }
        unsigned char *a8 = calloc((size_t)(o->w * o->h), 1);
        stbtt_MakeGlyphBitmap(&info, a8, o->w, o->h, o->w, scale, scale, gi);
        int rb = (o->w + 1) / 2;
        o->a4 = calloc((size_t)(rb * o->h), 1);
        for (int y = 0; y < o->h; y++)
            for (int x = 0; x < o->w; x++) {
                double a = a8[y * o->w + x] / 255.0;
                if (gamma != 1.0)
                    a = pow(a, gamma);
                unsigned v = (unsigned)lround(a * 15.0);
                o->a4[y * rb + x / 2] |= (unsigned char)(x & 1 ? v << 4 : v);
            }
        free(a8);
    }

    /* Bitmap. */
    fprintf(out, "/* %s: %s, %.1f px (em), gama %.2f */\n", name, base_name(ttf_path), em_px, gamma);
    fprintf(out, "static const uint8_t %s_bitmap[] = {\n", name);
    long offset = 0;
    long offsets[MAX_GLYPHS];
    for (int i = 0; i < count; i++) {
        offsets[i] = offset;
        int bytes = ((g[i].w + 1) / 2) * g[i].h;
        if (bytes == 0)
            continue;
        fprintf(out, "    /* U+%04X */", g[i].cp);
        for (int b = 0; b < bytes; b++)
            fprintf(out, "%s0x%02X,", (b % 16 == 0) ? "\n    " : " ", g[i].a4[b]);
        fprintf(out, "\n");
        offset += bytes;
    }
    if (offset == 0)
        fprintf(out, "    0\n");
    fprintf(out, "};\n\n");
    if (offset > 0xFFFF) {
        fprintf(stderr, "%s: bitmap de %ld bytes excede u16\n", name, offset);
        return -1;
    }

    /* Glifos. */
    fprintf(out, "static const nt_glyph_t %s_glyphs[] = {\n", name);
    int ellipsis = -1;
    for (int i = 0; i < count; i++) {
        if (g[i].adv_q4 > 255 || g[i].w > 255 || g[i].h > 255) {
            fprintf(stderr, "%s: glifo U+%04X grande demais\n", name, g[i].cp);
            return -1;
        }
        fprintf(out, "    { %5ld, %2d, %2d, %3d, %3d, %3d }, /* U+%04X */\n",
                offsets[i], g[i].w, g[i].h, g[i].xoff, g[i].yoff, g[i].adv_q4, g[i].cp);
        if (g[i].cp == 0x2026)
            ellipsis = i;
        free(g[i].a4);
    }
    fprintf(out, "};\n\n");
    if (ellipsis < 0) {
        fprintf(stderr, "%s: fonte sem U+2026\n", name);
        return -1;
    }

    /* Mapa 0x20..0xFF. */
    fprintf(out, "static const uint8_t %s_map[NT_FONT_MAP_SIZE] = {", name);
    for (unsigned c = 0x20; c <= 0xFF; c++) {
        int idx = 0xFF;
        for (int i = 0; i < count; i++)
            if (g[i].cp == c) { idx = i; break; }
        fprintf(out, "%s0x%02X,", ((c - 0x20) % 16 == 0) ? "\n    " : " ", idx);
    }
    fprintf(out, "\n};\n\n");

    fprintf(out,
        "const nt_font_t %s = {\n"
        "    %s_glyphs, %s_map, %s_bitmap,\n"
        "    %d, %d, %d, %d\n"
        "};\n\n",
        name, name, name, name, count, ellipsis,
        (int)lround(asc * scale), (int)lround(-desc * scale));

    fprintf(stderr, "%s: %d glifos, %ld bytes de bitmap\n", name, count, offset);
    free(ttf);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "uso: %s <saida.c> <nome>:<ttf>:<px> [...]\n", argv[0]);
        return 2;
    }
    FILE *out = fopen(argv[1], "wb");
    if (!out) { perror(argv[1]); return 1; }

    fprintf(out,
        "/*\n"
        " * GERADO por tools/gen_font. Não edite à mão.\n"
        " * Fonte: M PLUS 1p (SIL Open Font License 1.1, assets/fonts/OFL-MPLUS1p.txt).\n"
        " */\n"
        "#include \"nt/nt_font.h\"\n\n");

    for (int i = 2; i < argc; i++) {
        char spec[1024];
        snprintf(spec, sizeof spec, "%s", argv[i]);
        char *name = spec;
        char *path = strchr(name, ':');
        char *px = path ? strchr(path + 1, ':') : NULL;
        if (!path || !px) {
            fprintf(stderr, "argumento inválido: %s\n", argv[i]);
            return 2;
        }
        *path++ = '\0';
        *px++ = '\0';
        double gamma = 1.0;
        char *g = strchr(px, ':');
        if (g) {
            *g++ = '\0';
            gamma = atof(g);
        }
        if (emit_font(out, name, path, atof(px), gamma) != 0)
            return 1;
    }
    fclose(out);
    return 0;
}
