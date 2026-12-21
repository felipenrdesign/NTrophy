#include <string.h>

#include "nt/nt_pixel.h"
#include "nt_test.h"

static uint16_t fb16[8 * 4];
static uint32_t fb32[8 * 4];
static uint8_t px[4 * 4];   /* imagem 2x2 */

static void set_px(int i, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    px[i * 4 + 0] = r; px[i * 4 + 1] = g; px[i * 4 + 2] = b; px[i * 4 + 3] = a;
}

int main(void)
{
    /* nt_mul255 exato para todas as entradas. */
    for (uint32_t x = 0; x <= 255; x++)
        for (uint32_t y = 0; y <= 255; y++) {
            uint32_t exp = (x * y * 2 + 255) / 510;   /* round(x*y/255) */
            if (nt_mul255(x, y) != exp) { NT_CHECK(0); x = y = 256; }
        }

    /* Ida e volta sem perda em todos os valores de 16 bits. */
    const int fmts16[3] = { NT_PF_565, NT_PF_5551, NT_PF_4444 };
    nt_canvas_t c16 = { fb16, 8, 4, 8, NT_PF_565 };
    for (int f = 0; f < 3; f++) {
        c16.fmt = fmts16[f];
        int bad = 0;
        for (uint32_t v = 0; v <= 0xFFFF; v++) {
            fb16[0] = (uint16_t)v;
            uint32_t c = nt_canvas_get(&c16, 0, 0);
            nt_canvas_put(&c16, 0, 0, c);
            if (fb16[0] != v) bad++;
        }
        NT_CHECK(bad == 0);
    }

    /* Branco opaco sobre preto vira branco; alfa de destino preservado. */
    set_px(0, 255, 255, 255, 255);
    set_px(1, 0, 0, 0, 0);          /* transparente: não altera */
    set_px(2, 128, 0, 0, 128);      /* vermelho a 50% pré-multiplicado */
    set_px(3, 0, 0, 0, 255);
    nt_image_t img = { px, 2, 2 };

    nt_canvas_t c32 = { fb32, 8, 4, 8, NT_PF_8888 };
    for (int i = 0; i < 32; i++) fb32[i] = 0x7F000000u;   /* preto, alfa 0x7F */
    int n = nt_canvas_blend(&c32, 1, 1, &img, NT_OPACITY_MAX);
    NT_CHECK(n == 3);
    NT_CHECK_EQ_U32(fb32[1 * 8 + 1], 0x7FFFFFFFu);
    NT_CHECK_EQ_U32(fb32[1 * 8 + 2], 0x7F000000u);
    NT_CHECK_EQ_U32(fb32[2 * 8 + 1], 0x7F000080u);

    /* 50% de opacidade global sobre branco. */
    for (int i = 0; i < 32; i++) fb32[i] = 0xFFFFFFFFu;
    set_px(0, 0, 0, 0, 255);
    nt_canvas_blend(&c32, 0, 0, &img, 128);
    NT_CHECK_EQ_U32(fb32[0] & 0xFF, 128);

    /* 565: branco opaco vira 0xFFFF; transparente não mexe. */
    c16.fmt = NT_PF_565;
    memset(fb16, 0, sizeof fb16);
    set_px(0, 255, 255, 255, 255);
    nt_canvas_blend(&c16, 0, 0, &img, NT_OPACITY_MAX);
    NT_CHECK_EQ_U32(fb16[0], 0xFFFF);
    NT_CHECK_EQ_U32(fb16[1], 0);

    /* 5551 e 4444 preservam os bits de alfa do destino. */
    c16.fmt = NT_PF_5551;
    fb16[0] = 0x8000;
    nt_canvas_blend(&c16, 0, 0, &img, NT_OPACITY_MAX);
    NT_CHECK_EQ_U32(fb16[0], 0xFFFF);
    fb16[0] = 0x0000;
    nt_canvas_blend(&c16, 0, 0, &img, NT_OPACITY_MAX);
    NT_CHECK_EQ_U32(fb16[0], 0x7FFF);
    c16.fmt = NT_PF_4444;
    fb16[0] = 0x5000;
    nt_canvas_blend(&c16, 0, 0, &img, NT_OPACITY_MAX);
    NT_CHECK_EQ_U32(fb16[0], 0x5FFF);

    /* Recorte: fora da tela, nas bordas, stride maior que a largura. */
    nt_canvas_t c = { fb32, 6, 4, 8, NT_PF_8888 };
    for (int i = 0; i < 32; i++) fb32[i] = 0;
    set_px(0, 255, 255, 255, 255); set_px(1, 255, 255, 255, 255);
    set_px(2, 255, 255, 255, 255); set_px(3, 255, 255, 255, 255);
    NT_CHECK(nt_canvas_blend(&c, -2, 0, &img, 256) == 0);
    NT_CHECK(nt_canvas_blend(&c, 6, 0, &img, 256) == 0);
    NT_CHECK(nt_canvas_blend(&c, 0, 4, &img, 256) == 0);
    NT_CHECK(nt_canvas_blend(&c, -1, -1, &img, 256) == 1);
    NT_CHECK(nt_canvas_blend(&c, 5, 3, &img, 256) == 1);
    NT_CHECK_EQ_U32(fb32[3 * 8 + 5], 0x00FFFFFFu);
    NT_CHECK_EQ_U32(fb32[3 * 8 + 6], 0);   /* coluna além de width, dentro do stride */

    /* Caminho rápido de 8888 (imagem alinhada) igual ao caminho geral (desalinhada). */
    {
        enum { IW = 13, IH = 7, CW = 20, CH = 10 };
        static uint32_t raw32[IW * IH], rawu32[IW * IH + 2];
        uint8_t *raw = (uint8_t *)raw32;
        static uint32_t fa[CW * CH], fb2[CW * CH];
        uint8_t *aligned = raw;                 /* alinhado a 4 */
        uint8_t *unaligned = (uint8_t *)rawu32 + 1;
        uint32_t x = 12345u;
        int bad = 0;
        for (int round = 0; round < 200; round++) {
            uint8_t tmp[IW * IH * 4];
            for (int i = 0; i < IW * IH; i++) {
                x = x * 1664525u + 1013904223u;
                uint8_t a = (uint8_t)(x >> 24);
                if ((round & 3) == 0) a = (i & 1) ? 255 : 0;
                tmp[i * 4 + 3] = a;
                for (int ch = 0; ch < 3; ch++) {
                    x = x * 1664525u + 1013904223u;
                    tmp[i * 4 + ch] = (uint8_t)nt_mul255(x >> 24, a);   /* pré-multiplicado */
                }
            }
            for (int i = 0; i < CW * CH; i++) {
                x = x * 1664525u + 1013904223u;
                fa[i] = fb2[i] = x;
            }
            unsigned op = (round % 5 == 0) ? 256u : (x >> 23) % 257u;
            int ox = (int)((x >> 8) % 16) - 4, oy = (int)((x >> 16) % 8) - 2;
            memcpy(aligned, tmp, sizeof tmp);
            memmove(unaligned, tmp, sizeof tmp);
            nt_image_t ia = { aligned, IW, IH }, iu = { unaligned, IW, IH };
            nt_canvas_t ca = { fa, CW, CH, CW, NT_PF_8888 }, cb = { fb2, CW, CH, CW, NT_PF_8888 };
            int na = nt_canvas_blend(&ca, ox, oy, &ia, op);
            int nb = nt_canvas_blend(&cb, ox, oy, &iu, op);
            if (na != nb || memcmp(fa, fb2, sizeof fa) != 0) bad++;
        }
        NT_CHECK(bad == 0);
    }

    /* Mistura idempotente: repetir não muda nada; pixel redesenhado é misturado de novo. */
    {
        enum { IW = 9, IH = 5, CW = 16, CH = 8 };
        static uint32_t ipx[IW * IH], ref[CW * CH], fbm[CW * CH];
        static uint16_t mbuf[IW * IH];
        const int fmts[4] = { NT_PF_565, NT_PF_5551, NT_PF_4444, NT_PF_8888 };
        for (int fi = 0; fi < 4; fi++) {
            uint32_t r = 777u;
            for (int i = 0; i < IW * IH; i++) {
                r = r * 1664525u + 1013904223u;
                uint8_t a = (uint8_t)(r >> 24);
                uint8_t *pp = (uint8_t *)&ipx[i];
                pp[3] = a;
                pp[0] = (uint8_t)nt_mul255(0xC0, a);
                pp[1] = (uint8_t)nt_mul255(0x40, a);
                pp[2] = (uint8_t)nt_mul255(0x90, a);
            }
            for (int i = 0; i < CW * CH; i++)
                ref[i] = fbm[i] = 0x12345678u * (uint32_t)(i + 1);
            nt_image_t im = { (uint8_t *)ipx, IW, IH };
            nt_canvas_t cr = { ref, CW, CH, CW, fmts[fi] }, cm = { fbm, CW, CH, CW, fmts[fi] };
            nt_marks_t mk = { mbuf, 3, 2, IW, IH };
            memset(mbuf, 0, sizeof mbuf);

            nt_canvas_blend(&cr, 3, 2, &im, 200);
            int n1 = nt_canvas_blend_marked(&cm, 3, 2, &im, 200, &mk);
            NT_CHECK(n1 > 0);
            NT_CHECK(memcmp(ref, fbm, sizeof ref) == 0);
            int n2 = nt_canvas_blend_marked(&cm, 3, 2, &im, 200, &mk);
            NT_CHECK(n2 == 0);
            NT_CHECK(memcmp(ref, fbm, sizeof ref) == 0);

            /* O "jogo" redesenha a linha 4: só ela volta a receber o popup. */
            uint32_t orig[CW * CH];
            for (int i = 0; i < CW * CH; i++)
                orig[i] = 0x12345678u * (uint32_t)(i + 1);
            const size_t bpp = (size_t)nt_pixfmt_bpp(fmts[fi]);
            const size_t row_bytes = (size_t)CW * bpp;
            memcpy((uint8_t *)fbm + 4 * row_bytes, (uint8_t *)orig + 4 * row_bytes, row_bytes);
            int n3 = nt_canvas_blend_marked(&cm, 3, 2, &im, 200, &mk);
            NT_CHECK(n3 > 0 && n3 <= IW);
            NT_CHECK(memcmp(ref, fbm, sizeof ref) == 0);
        }
        nt_marks_t bad_mk = { NULL, 0, 0, 1, 1 };
        nt_image_t im = { (uint8_t *)ipx, IW, IH };
        nt_canvas_t cm = { fbm, CW, CH, CW, NT_PF_8888 };
        NT_CHECK(nt_canvas_blend_marked(&cm, 0, 0, &im, 256, &bad_mk) == -1);
    }

    /* Entradas inválidas. */
    nt_canvas_t bad = { fb32, 6, 4, 8, 7 };
    NT_CHECK(nt_canvas_blend(&bad, 0, 0, &img, 256) == -1);
    bad.fmt = NT_PF_8888; bad.base = NULL;
    NT_CHECK(nt_canvas_blend(&bad, 0, 0, &img, 256) == -1);
    bad.base = fb32; bad.stride = 4;
    NT_CHECK(nt_canvas_blend(&bad, 0, 0, &img, 256) == -1);
    NT_CHECK(nt_canvas_blend(&c, 0, 0, &img, 0) == 0);

    return NT_TEST_RESULT();
}
