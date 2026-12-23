#include "nt/nt_ui.h"
#include "nt/nt_version.h"

#include <string.h>

#include "nt/nt_draw.h"
#include "nt/nt_font.h"
#include "nt/nt_overlay.h"
#include "nt/nt_popup.h"

/* ------------------------------------------------------------- paleta */
/* Tema escuro do popup (seção 7), com o azul do XMB nos destaques. */
#define C_BG_TOP     NT_ARGB(255, 0x1B, 0x22, 0x33)
#define C_BG_BOTTOM  NT_ARGB(255, 0x0B, 0x0D, 0x12)
#define C_BAR        NT_ARGB(200, 0x15, 0x17, 0x1C)
#define C_LINE       NT_ARGB(40, 0xFF, 0xFF, 0xFF)
#define C_ROW        NT_ARGB(60, 0x15, 0x17, 0x1C)
#define C_SEL        NT_ARGB(255, 0x2E, 0x5C, 0x9E)
#define C_SEL_EDGE   NT_ARGB(255, 0x8F, 0xD3, 0xE8)
#define C_TEXT       NT_ARGB(255, 0xF2, 0xF2, 0xF2)
#define C_DIM        NT_ARGB(255, 0xA9, 0xAD, 0xB5)
#define C_FAINT      NT_ARGB(255, 0x6B, 0x70, 0x7A)
#define C_BAR_BG     NT_ARGB(255, 0x30, 0x34, 0x3D)
#define C_BAR_FILL   NT_ARGB(255, 0x4A, 0x90, 0xD9)
#define C_WARN       NT_ARGB(255, 0xE8, 0xB0, 0x4A)
#define C_ICON_BG    NT_ARGB(255, 0x26, 0x2A, 0x33)

#define W 480
#define H 272
#define TOP 30          /* altura da barra do título */
#define BOTTOM 22       /* altura da barra de botões */

static uint32_t tier_argb(int tier)
{
    uint32_t c = nt_tier_color((nt_tier_t)(tier <= 3 ? tier : 0));   /* 0x00BBGGRR */
    return NT_ARGB(255, c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF);
}

/* ------------------------------------------------------------ texto */

static int L(const nt_ui_t *ui) { return ui->lang == NT_LANG_EN; }
#define T(pt, en) (L(ui) ? (en) : (pt))

static char *put(char *p, char *end, const char *s)
{
    while (*s != '\0' && p < end)
        *p++ = *s++;
    *p = '\0';
    return p;
}

static char *put_u(char *p, char *end, uint32_t v)
{
    char tmp[11];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v != 0);
    while (n > 0 && p < end)
        *p++ = tmp[--n];
    *p = '\0';
    return p;
}

/* Dias desde 1970-01-01 para ano, mês e dia (algoritmo civil de Howard Hinnant). */
static void civil(int64_t days, int *y, int *m, int *d)
{
    days += 719468;
    int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    unsigned doe = (unsigned)(days - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t yy = (int64_t)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    *y = (int)(yy + (*m <= 2));
}

void nt_ui_format_date(uint64_t rtc, char out[20])
{
    int y, m, d;
    civil((int64_t)(rtc / 86400u), &y, &m, &d);
    uint32_t sec = (uint32_t)(rtc % 86400u);
    char *p = out, *end = out + 19;
    if (d < 10) p = put(p, end, "0");
    p = put_u(p, end, (uint32_t)d);
    p = put(p, end, m < 10 ? "/0" : "/");
    p = put_u(p, end, (uint32_t)m);
    p = put(p, end, "/");
    p = put_u(p, end, (uint32_t)y);
    p = put(p, end, sec / 3600 < 10 ? " 0" : " ");
    p = put_u(p, end, sec / 3600);
    p = put(p, end, (sec / 60) % 60 < 10 ? ":0" : ":");
    put_u(p, end, (sec / 60) % 60);
}

/* ---------------------------------------------------------- moldura */

/*
 * O fundo não muda: é desenhado uma vez num buffer 8888 e depois copiado
 * linha a linha (no PSP, desenhar o degradê por pixel custava dezenas de ms).
 */
static uint32_t g_bg[W * H];
static int g_bg_ready;

static void background_paint(const nt_canvas_t *cv)
{
    nt_draw_vgradient(cv, 0, 0, W, H, C_BG_TOP, C_BG_BOTTOM);
    /* Faixa suave em diagonal, só como textura (arte própria). */
    for (int x = 0; x < W; x += 2) {
        int y = 140 + (x * 3) / 10 - ((x * x) / 2400);
        nt_draw_rect(cv, x, y, 2, 1, NT_ARGB(18, 0x8F, 0xD3, 0xE8));
        nt_draw_rect(cv, x, y + 9, 2, 1, NT_ARGB(10, 0x8F, 0xD3, 0xE8));
    }
    /* Barras de título e de botões: iguais em todas as telas. */
    nt_draw_rect(cv, 0, 0, W, TOP, C_BAR);
    nt_draw_rect(cv, 0, TOP - 1, W, 1, C_LINE);
    nt_draw_rect(cv, 0, H - BOTTOM, W, BOTTOM, C_BAR);
    nt_draw_rect(cv, 0, H - BOTTOM, W, 1, C_LINE);
}

static void background(const nt_canvas_t *cv)
{
    if (cv->fmt != NT_PF_8888 || cv->width != W || cv->height != H) {
        background_paint(cv);
        return;
    }
    if (!g_bg_ready) {
        nt_canvas_t bg = { g_bg, W, H, W, NT_PF_8888 };
        background_paint(&bg);
        g_bg_ready = 1;
    }
    for (int y = 0; y < H; y++)
        memcpy((uint32_t *)cv->base + (size_t)y * (size_t)cv->stride, g_bg + (size_t)y * W, W * 4u);
}

static void title_bar(const nt_ui_t *ui, const nt_canvas_t *cv, const char *title)
{
    nt_draw_trophy(cv, 10, 7, 16, C_TEXT);
    nt_draw_text_fit(cv, &nt_font_large, 32, 21, 300, title, C_TEXT);
    /* Usuário do RA à direita. */
    const char *who = ui->ra_user[0] ? ui->ra_user : T("Sem conta RA", "No RA account");
    nt_draw_text_right(cv, &nt_font_small, W - 10, 19, who, ui->ra_user[0] ? C_DIM : C_FAINT);
}

/* Símbolo de botão do PSP desenhado por código, 11 x 11, na cor dada. */
static void button_glyph(const nt_canvas_t *cv, int x, int y, char b, uint32_t c)
{
    switch (b) {
    case 'X':   /* cruz */
        for (int i = 0; i < 9; i++) {
            nt_draw_rect(cv, x + 1 + i, y + 1 + i, 2, 1, c);
            nt_draw_rect(cv, x + 8 - i, y + 1 + i, 2, 1, c);
        }
        break;
    case 'O':   /* círculo */
        for (int yy = 0; yy < 11; yy++)
            for (int xx = 0; xx < 11; xx++) {
                int dx = 2 * xx - 10, dy = 2 * yy - 10, d = dx * dx + dy * dy;
                if (d <= 100 && d >= 52)
                    nt_draw_rect(cv, x + xx, y + yy, 1, 1, c);
            }
        break;
    case 'T':   /* triângulo */
        for (int i = 0; i < 9; i++) {
            nt_draw_rect(cv, x + 5 - i / 2, y + 1 + i, 1, 1, c);
            nt_draw_rect(cv, x + 5 + i / 2, y + 1 + i, 1, 1, c);
        }
        nt_draw_rect(cv, x + 1, y + 9, 9, 1, c);
        break;
    default:    /* L, R: letra */
        break;
    }
}

/*
 * Legenda dos botões: pares "botão|texto" separados por ';'. Botão: X, O, T
 * (desenhados) ou texto curto como "L/R". Da direita para a esquerda.
 */
static const char *g_build_id;

static void button_bar(const nt_canvas_t *cv, const char *items)
{
    if (g_build_id != 0)
        nt_draw_text(cv, &nt_font_small, 8, H - 7, g_build_id, C_FAINT);
    char buf[200];
    int n = 0;
    while (items[n] != '\0' && n < (int)sizeof buf - 1) {
        buf[n] = items[n];
        n++;
    }
    buf[n] = '\0';
    int x = W - 10, end = n;
    while (end > 0) {
        int start = end;
        while (start > 0 && buf[start - 1] != ';')
            start--;
        buf[end] = '\0';
        char *item = buf + start, *bar = item;
        while (*bar != '\0' && *bar != '|')
            bar++;
        const char *label = (*bar == '|') ? bar + 1 : "";
        *bar = '\0';
        int lw = nt_text_width(&nt_font_small, label);
        nt_draw_text(cv, &nt_font_small, x - lw, H - 7, label, C_DIM);
        x -= lw + 5;
        int single = item[0] != '\0' && item[1] == '\0' && (item[0] == 'X' || item[0] == 'O' || item[0] == 'T');
        if (single) {
            static const uint32_t colors[3] = { NT_ARGB(255, 0x8F, 0xB4, 0xE8), NT_ARGB(255, 0xE8, 0x8F, 0x8F),
                                                NT_ARGB(255, 0x8F, 0xE8, 0xB4) };
            uint32_t c = item[0] == 'X' ? colors[0] : item[0] == 'O' ? colors[1] : colors[2];
            button_glyph(cv, x - 11, H - 16, item[0], c);
            x -= 11;
        } else {
            int sw = nt_text_width(&nt_font_small, item);
            nt_draw_text(cv, &nt_font_small, x - sw, H - 7, item, C_TEXT);
            x -= sw;
        }
        x -= 14;
        end = start > 0 ? start - 1 : 0;
    }
}

static void progress_bar(const nt_canvas_t *cv, int x, int y, int w, int h, uint32_t got, uint32_t total)
{
    nt_draw_rect(cv, x, y, w, h, C_BAR_BG);
    if (total > 0) {
        int fill = (int)((uint64_t)w * got / total);
        nt_draw_rect(cv, x, y, fill, h, C_BAR_FILL);
    }
}

/* Contagem por tier: quatro troféus pequenos com o número ao lado. */
static int tier_counts(const nt_canvas_t *cv, int x, int baseline, const uint32_t c[4])
{
    char num[12];
    for (int t = 3; t >= 0; t--) {
        nt_draw_trophy(cv, x, baseline - 10, 11, tier_argb(t));
        put_u(num, num + 11, c[t]);
        x += 13 + nt_draw_text(cv, &nt_font_small, x + 13, baseline, num, C_TEXT) + 8;
    }
    return x;
}

static int same_str(const char *a, const char *b)
{
    for (int k = 0; k < 16; k++) {
        if (a[k] != b[k]) return 0;
        if (a[k] == '\0') return 1;
    }
    return 1;
}

/* Ícone do cache (carrega se preciso, troca o mais antigo). NULL se não há. */
static const uint8_t *icon_get(nt_ui_t *ui, const char *badge)
{
    if (ui->load_icon == 0 || badge == 0 || badge[0] == '\0')
        return 0;
    ui->icon_clock++;
    int slot = -1, oldest = 0;
    for (int i = 0; i < NT_UI_ICONS; i++) {
        if (ui->icon_badge[i][0] != '\0' && same_str(ui->icon_badge[i], badge)) { slot = i; break; }
        if (ui->icon_age[i] < ui->icon_age[oldest]) oldest = i;
    }
    if (slot < 0) {
        slot = oldest;
        int k = 0;
        for (; k < 15 && badge[k] != '\0'; k++) ui->icon_badge[slot][k] = badge[k];
        ui->icon_badge[slot][k] = '\0';
        ui->icon_ok[slot] = ui->load_icon(ui->user, badge, ui->icon[slot]) == 0;
    }
    ui->icon_age[slot] = ui->icon_clock;
    return ui->icon_ok[slot] ? ui->icon[slot] : 0;
}

/* Ícone 36x36 do troféu, ou o padrão (troféu do tier); escurecido se não obtido. */
static void ach_icon(nt_ui_t *ui, const nt_canvas_t *cv, int x, int y, const char *badge, int tier, int earned)
{
    const uint8_t *img = icon_get(ui, badge);
    if (img != 0) {
        nt_draw_image(cv, x, y, img, 36, 36);
    } else {
        nt_draw_rect(cv, x, y, 36, 36, C_ICON_BG);
        nt_draw_trophy(cv, x + 8, y + 8, 20, earned ? tier_argb(tier) : C_FAINT);
    }
    if (!earned)
        nt_draw_rect(cv, x, y, 36, 36, NT_ARGB(150, 0x0B, 0x0D, 0x12));
}

/* ------------------------------------------------------------- listas */

#define ROW_H 44
#define LIST_Y (TOP + 34)
#define LIST_ROWS 4

static void clamp_scroll(nt_ui_t *ui, nt_ui_screen_t s, int count, int rows)
{
    int *sel = &ui->sel[s], *scr = &ui->scroll[s];
    if (count <= 0) { *sel = 0; *scr = 0; return; }
    if (*sel < 0) *sel = 0;
    if (*sel >= count) *sel = count - 1;
    if (*sel < *scr) *scr = *sel;
    if (*sel >= *scr + rows) *scr = *sel - rows + 1;
    if (*scr < 0) *scr = 0;
}

static void scrollbar(const nt_canvas_t *cv, int y, int h, int first, int rows, int count)
{
    if (count <= rows)
        return;
    nt_draw_rect(cv, W - 6, y, 3, h, C_BAR_BG);
    int th = h * rows / count, ty = y + h * first / count;
    if (th < 8) th = 8;
    nt_draw_rect(cv, W - 6, ty, 3, th, C_DIM);
}

static void row_bg(const nt_canvas_t *cv, int y, int selected)
{
    if (selected) {
        nt_draw_rect(cv, 8, y, W - 20, ROW_H - 4, C_SEL);
        nt_draw_frame(cv, 8, y, W - 20, ROW_H - 4, C_SEL_EDGE);
    } else {
        nt_draw_rect(cv, 8, y, W - 20, ROW_H - 4, C_ROW);
    }
}

/* -------------------------------------------------------------- telas */

static void draw_home(nt_ui_t *ui, const nt_canvas_t *cv)
{
    nt_library_t *lib = ui->lib;
    title_bar(ui, cv, T("Troféus", "Trophies"));

    /* Resumo: totais por tier e pendentes. */
    nt_lib_totals_t t = nt_lib_totals(lib);
    char line[96], *p = line, *end = line + sizeof line - 1;
    p = put_u(p, end, t.trophies);
    p = put(p, end, T(" troféus  ·  ", " trophies  ·  "));
    p = put_u(p, end, t.points);
    put(p, end, " pts");
    nt_draw_text(cv, &nt_font_small, 12, TOP + 20, line, C_DIM);
    tier_counts(cv, 200, TOP + 20, t.by_tier);
    if (t.pending > 0) {
        p = put_u(line, end, t.pending);
        put(p, end, T(" a enviar", " to send"));
        nt_draw_text_right(cv, &nt_font_small, W - 12, TOP + 20, line, C_WARN);
    }

    clamp_scroll(ui, NT_SCR_HOME, (int)lib->count, LIST_ROWS);
    if (lib->count == 0) {
        nt_draw_text(cv, &nt_font_body, 24, 120, T("Nenhum jogo encontrado.", "No games found."), C_TEXT);
        nt_draw_text(cv, &nt_font_small, 24, 140,
                     T("Os jogos aparecem pelos saves em PSP/SAVEDATA e pelo index.dat.",
                       "Games come from saves in PSP/SAVEDATA and from index.dat."), C_DIM);
    }
    for (int r = 0; r < LIST_ROWS; r++) {
        int i = ui->scroll[NT_SCR_HOME] + r;
        if (i >= (int)lib->count)
            break;
        const nt_lib_game_t *g = &lib->games[i];
        int y = LIST_Y + r * ROW_H, sel = (i == ui->sel[NT_SCR_HOME]);
        row_bg(cv, y, sel);
        /*
         * Ícone do jogo: icons/g<game_id>.raw (baixado pelo pc_sync, D-042) ou,
         * sem ele, o troféu do melhor tier obtido, ou cinza.
         */
        const uint8_t *gimg = 0;
        if (g->game_id != 0) {
            char gname[16], *q = gname;
            *q++ = 'g';
            put_u(q, gname + sizeof gname - 1, g->game_id);
            gimg = icon_get(ui, gname);
        }
        if (gimg != 0) {
            nt_draw_image(cv, 12, y + 2, gimg, 36, 36);
        } else {
            int best = g->platinum ? 3 : g->by_tier[2] ? 2 : g->by_tier[1] ? 1 : 0;
            nt_draw_rect(cv, 12, y + 2, 36, 36, C_ICON_BG);
            nt_draw_trophy(cv, 20, y + 10, 20, (g->earned || g->platinum) ? tier_argb(best) : C_FAINT);
        }

        const char *name = g->title[0] ? g->title : g->serial;
        nt_draw_text_fit(cv, &nt_font_body, 56, y + 16, 250, name, C_TEXT);
        if (g->flags & NT_GF_SET) {
            p = put_u(line, end, g->earned);
            p = put(p, end, "/");
            p = put_u(p, end, g->total);
            p = put(p, end, "  ·  ");
            p = put_u(p, end, g->points_earned);
            p = put(p, end, "/");
            p = put_u(p, end, g->points_total);
            put(p, end, " pts");
            nt_draw_text(cv, &nt_font_small, 56, y + 32, line, sel ? C_TEXT : C_DIM);
            uint32_t pct = g->total ? g->earned * 100u / g->total : 0;
            progress_bar(cv, 320, y + 12, 110, 6, g->earned, g->total);
            p = put_u(line, end, pct);
            put(p, end, "%");
            nt_draw_text_right(cv, &nt_font_body, W - 16, y + 18, line, C_TEXT);
            if (g->platinum)
                nt_draw_trophy(cv, 320, y + 23, 12, tier_argb(3));
            if (g->pending)
                nt_draw_text(cv, &nt_font_small, 338, y + 33, T("a enviar", "to send"), C_WARN);
        } else {
            const char *why = (g->flags & NT_GF_INDEX)
                ? T("Conjunto não baixado", "Set not downloaded")
                : T("Sem conjunto do RA associado", "No RA set linked");
            p = put(line, end, g->serial);
            p = put(p, end, "  ·  ");
            put(p, end, why);
            nt_draw_text_fit(cv, &nt_font_small, 56, y + 32, 380, line, C_FAINT);
        }
    }
    scrollbar(cv, LIST_Y, LIST_ROWS * ROW_H - 4, ui->scroll[NT_SCR_HOME], LIST_ROWS, (int)lib->count);
    button_bar(cv, L(ui) ? "T|Menu;X|Open" : "T|Menu;X|Abrir");
}

static void open_game(nt_ui_t *ui, int index)
{
    ui->game = index;
    ui->ndetail = 0;
    const nt_lib_game_t *g = &ui->lib->games[index];
    if (!(g->flags & NT_GF_SET) || ui->load_set == 0)
        return;
    size_t len = 0;
    char *buf = ui->load_set(ui->user, g->game_id, &len);
    if (buf == 0)
        return;
    ui->ndetail = nt_lib_game_detail(buf, len, ui->recs, ui->nrecs, ui->filter, ui->detail, NT_UI_DETAIL_MAX);
    if (ui->free_mem)
        ui->free_mem(ui->user, buf);
}

static void draw_game(nt_ui_t *ui, const nt_canvas_t *cv)
{
    const nt_lib_game_t *g = &ui->lib->games[ui->game];
    title_bar(ui, cv, g->title[0] ? g->title : g->serial);

    /* Filtro (L e R) e progresso do jogo. */
    static const char *const fpt[3] = { "Todos", "Obtidos", "Não obtidos" };
    static const char *const fen[3] = { "All", "Earned", "Not earned" };
    int fx = 12;
    for (int f = 0; f < 3; f++) {
        const char *name = L(ui) ? fen[f] : fpt[f];
        int w = nt_text_width(&nt_font_small, name) + 12;
        if (f == ui->filter)
            nt_draw_rect(cv, fx, TOP + 7, w, 15, C_SEL);
        nt_draw_text(cv, &nt_font_small, fx + 6, TOP + 18, name, f == ui->filter ? C_TEXT : C_DIM);
        fx += w + 4;
    }
    uint32_t tiers[4] = { g->by_tier[0], g->by_tier[1], g->by_tier[2], g->by_tier[3] };
    tier_counts(cv, 250, TOP + 19, tiers);
    progress_bar(cv, 380, TOP + 12, 60, 5, g->earned, g->total);
    char line[96], *p, *end = line + sizeof line - 1;
    p = put_u(line, end, g->total ? g->earned * 100u / g->total : 0);
    put(p, end, "%");
    nt_draw_text_right(cv, &nt_font_small, W - 12, TOP + 19, line, C_TEXT);

    clamp_scroll(ui, NT_SCR_GAME, (int)ui->ndetail, LIST_ROWS);
    if (ui->ndetail == 0)
        nt_draw_text(cv, &nt_font_body, 24, 130,
                     (g->flags & NT_GF_SET) ? T("Nada neste filtro.", "Nothing in this filter.")
                                            : T("Baixe o conjunto deste jogo para ver os troféus.",
                                                "Download this game's set to see its trophies."), C_DIM);
    for (int r = 0; r < LIST_ROWS; r++) {
        int i = ui->scroll[NT_SCR_GAME] + r;
        if (i >= (int)ui->ndetail)
            break;
        const nt_lib_ach_t *a = &ui->detail[i];
        int y = LIST_Y + r * ROW_H, sel = (i == ui->sel[NT_SCR_GAME]);
        row_bg(cv, y, sel);
        ach_icon(ui, cv, 12, y + 2, a->badge, a->tier, a->earned);
        nt_draw_trophy(cv, 56, y + 6, 12, a->earned ? tier_argb(a->tier) : C_FAINT);
        nt_draw_text_fit(cv, &nt_font_body, 72, y + 16, 260, a->title, a->earned ? C_TEXT : C_DIM);
        nt_draw_text_fit(cv, &nt_font_small, 56, y + 32, 280, a->desc, sel ? C_TEXT : C_FAINT);
        p = put_u(line, end, a->points);
        put(p, end, " pts");
        nt_draw_text_right(cv, &nt_font_small, W - 16, y + 16, line, C_DIM);
        if (a->earned) {
            char date[20];
            nt_ui_format_date(a->unlock_rtc, date);
            nt_draw_text_right(cv, &nt_font_small, W - 16, y + 32, date, C_DIM);
        }
    }
    scrollbar(cv, LIST_Y, LIST_ROWS * ROW_H - 4, ui->scroll[NT_SCR_GAME], LIST_ROWS, (int)ui->ndetail);
    button_bar(cv, L(ui) ? "L/R|Filter;O|Back;X|Details" : "L/R|Filtro;O|Voltar;X|Detalhes");
}

static void draw_trophy_detail(nt_ui_t *ui, const nt_canvas_t *cv)
{
    const nt_lib_game_t *g = &ui->lib->games[ui->game];
    title_bar(ui, cv, g->title[0] ? g->title : g->serial);
    if (ui->ndetail == 0)
        return;
    const nt_lib_ach_t *a = &ui->detail[ui->sel[NT_SCR_GAME]];
    nt_draw_rect(cv, 20, TOP + 16, W - 40, 168, C_ROW);
    nt_draw_frame(cv, 20, TOP + 16, W - 40, 168, C_LINE);
    ach_icon(ui, cv, 36, TOP + 32, a->badge, a->tier, a->earned);
    nt_draw_trophy(cv, 86, TOP + 32, 16, a->earned ? tier_argb(a->tier) : C_FAINT);
    nt_draw_text_fit(cv, &nt_font_large, 108, TOP + 46, 330, a->title, C_TEXT);
    static const char *const tpt[4] = { "Bronze", "Prata", "Ouro", "Platina" };
    static const char *const ten[4] = { "Bronze", "Silver", "Gold", "Platinum" };
    char line[128], *p, *end = line + sizeof line - 1;
    p = put(line, end, L(ui) ? ten[a->tier & 3] : tpt[a->tier & 3]);
    p = put(p, end, "  ·  ");
    p = put_u(p, end, a->points);
    put(p, end, " pts");
    nt_draw_text(cv, &nt_font_small, 108, TOP + 64, line, C_DIM);

    /* Descrição em até 4 linhas, quebrando em espaços. */
    const char *d = a->desc;
    int y = TOP + 96;
    for (int ln = 0; ln < 4 && *d != '\0'; ln++) {
        char buf[NT_LIB_DESC_MAX];
        int n = 0, last_space = -1;
        while (d[n] != '\0' && n < (int)sizeof buf - 1) {
            buf[n] = d[n];
            buf[n + 1] = '\0';
            if (nt_text_width(&nt_font_body, buf) > W - 90) break;
            if (d[n] == ' ') last_space = n;
            n++;
        }
        if (d[n] != '\0' && last_space > 0)
            n = last_space;
        buf[n] = '\0';
        nt_draw_text(cv, &nt_font_body, 36, y, buf, C_TEXT);
        d += n;
        while (*d == ' ') d++;
        y += 17;
    }
    if (a->earned) {
        char date[20];
        nt_ui_format_date(a->unlock_rtc, date);
        p = put(line, end, T("Obtido em ", "Earned on "));
        put(p, end, date);
        nt_draw_text(cv, &nt_font_small, 36, TOP + 172, line, C_DIM);
        const char *st = (a->flags & NT_TF_SYNCED) ? T("Enviado ao RetroAchievements", "Sent to RetroAchievements")
                       : (a->flags & NT_TF_ASSISTED) ? T("Obtido com cheat: não será enviado", "Earned with cheats: won't be sent")
                       : (a->flags & NT_TF_REJECTED) ? T("Recusado pelo RetroAchievements", "Rejected by RetroAchievements")
                       : T("Aguardando envio", "Waiting to be sent");
        nt_draw_text_right(cv, &nt_font_small, W - 36, TOP + 172, st,
                           (a->flags & NT_TF_SYNCED) ? C_DIM : C_WARN);
    } else {
        nt_draw_text(cv, &nt_font_small, 36, TOP + 172, T("Ainda não obtido", "Not earned yet"), C_FAINT);
    }
    button_bar(cv, L(ui) ? "O|Back" : "O|Voltar");
}

typedef struct { nt_ui_t *ui; uint32_t game_id; } recent_ctx_t;

static void recent_ach(void *user, const nt_set_ach_t *a)
{
    recent_ctx_t *c = (recent_ctx_t *)user;
    nt_ui_t *ui = c->ui;
    for (uint32_t i = 0; i < ui->nrecent; i++) {
        const nt_trophy_rec_t *r = &ui->recs[ui->recent[i]];
        if (r->game_id != c->game_id || r->ach_id != a->id)
            continue;
        size_t k = 0;
        for (; a->title[k] != '\0' && k < NT_SET_TITLE_MAX - 1; k++)
            ui->recent_title[i][k] = a->title[k];
        ui->recent_title[i][k] = '\0';
    }
}

/* Calcula os recentes e busca o nome de cada um no .set do jogo (uma vez por jogo). */
static void open_recent(nt_ui_t *ui)
{
    ui->nrecent = nt_lib_recent(ui->recs, ui->nrecs, ui->recent, NT_UI_RECENT_MAX);
    for (uint32_t i = 0; i < ui->nrecent; i++)
        ui->recent_title[i][0] = '\0';
    if (ui->load_set == 0)
        return;
    for (uint32_t i = 0; i < ui->nrecent; i++) {
        uint32_t gid = ui->recs[ui->recent[i]].game_id;
        int seen = 0;
        for (uint32_t j = 0; j < i; j++)
            if (ui->recs[ui->recent[j]].game_id == gid) seen = 1;
        if (seen)
            continue;
        size_t len = 0;
        char *buf = ui->load_set(ui->user, gid, &len);
        if (buf == 0)
            continue;
        recent_ctx_t c = { ui, gid };
        nt_set_parse(buf, len, 0, recent_ach, &c, 0);
        if (ui->free_mem)
            ui->free_mem(ui->user, buf);
    }
}

static void draw_recent(nt_ui_t *ui, const nt_canvas_t *cv)
{
    title_bar(ui, cv, T("Troféus recentes", "Recent trophies"));
    clamp_scroll(ui, NT_SCR_RECENT, (int)ui->nrecent, 5);
    if (ui->nrecent == 0)
        nt_draw_text(cv, &nt_font_body, 24, 120, T("Nenhum troféu ainda.", "No trophies yet."), C_DIM);
    for (int r = 0; r < 5; r++) {
        int i = ui->scroll[NT_SCR_RECENT] + r;
        if (i >= (int)ui->nrecent)
            break;
        const nt_trophy_rec_t *rec = &ui->recs[ui->recent[i]];
        int y = TOP + 8 + r * 40, sel = (i == ui->sel[NT_SCR_RECENT]);
        nt_draw_rect(cv, 8, y, W - 20, 36, sel ? C_SEL : C_ROW);
        nt_draw_trophy(cv, 16, y + 8, 20, tier_argb(rec->tier));
        int gi = nt_lib_find_game(ui->lib, rec->game_id);
        const char *game = gi >= 0 ? (ui->lib->games[gi].title[0] ? ui->lib->games[gi].title
                                                                  : ui->lib->games[gi].serial) : "?";
        char line[96], *p, *end = line + sizeof line - 1;
        if (rec->ach_id == NT_ACH_PLATINUM) {
            put(line, end, T("Platina", "Platinum"));
        } else if (ui->recent_title[i][0] != '\0') {
            put(line, end, ui->recent_title[i]);
        } else {
            p = put(line, end, T("Conquista ", "Achievement "));
            put_u(p, end, rec->ach_id);
        }
        nt_draw_text_fit(cv, &nt_font_body, 44, y + 15, 260, line, C_TEXT);
        nt_draw_text_fit(cv, &nt_font_small, 44, y + 30, 260, game, C_DIM);
        char date[20];
        nt_ui_format_date(rec->unlock_rtc, date);
        nt_draw_text_right(cv, &nt_font_small, W - 16, y + 15, date, C_DIM);
        const char *st = (rec->flags & NT_TF_SYNCED) ? T("enviado", "sent")
                       : (rec->flags & NT_TF_ASSISTED) ? T("com cheat", "cheats")
                       : T("a enviar", "to send");
        nt_draw_text_right(cv, &nt_font_small, W - 16, y + 30, st,
                           (rec->flags & NT_TF_SYNCED) ? C_FAINT : C_WARN);
    }
    button_bar(cv, L(ui) ? "O|Back" : "O|Voltar");
}

/* Itens do menu do △. */
typedef struct { const char *pt, *en; nt_ui_screen_t to; nt_ui_action_t act; } menu_item_t;
static const menu_item_t k_menu[] = {
    { "Troféus recentes", "Recent trophies", NT_SCR_RECENT, NT_ACT_NONE },
    { "Sincronizar com o RA", "Sync with RA", NT_SCR_SYNC, NT_ACT_NONE },
    { "Comparar com amigos", "Compare with friends", NT_SCR_FRIENDS, NT_ACT_NONE },
    { "Procurar jogos de novo", "Scan games again", NT_SCR_HOME, NT_ACT_SCAN },
    { "Configurações", "Settings", NT_SCR_SETTINGS, NT_ACT_NONE },
    { "Sobre", "About", NT_SCR_ABOUT, NT_ACT_NONE },
    { "Sair", "Exit", NT_SCR_HOME, NT_ACT_EXIT },
};
#define MENU_N ((int)(sizeof k_menu / sizeof k_menu[0]))

static void draw_list_menu(nt_ui_t *ui, const nt_canvas_t *cv, nt_ui_screen_t s, const char *const *items,
                           const char *const *values, int n, int x, int y, int w)
{
    clamp_scroll(ui, s, n, n);
    for (int i = 0; i < n; i++) {
        int yy = y + i * 24, sel = (i == ui->sel[s]);
        if (sel) {
            nt_draw_rect(cv, x, yy, w, 22, C_SEL);
            nt_draw_frame(cv, x, yy, w, 22, C_SEL_EDGE);
        }
        nt_draw_text_fit(cv, &nt_font_body, x + 10, yy + 16, values ? w - 140 : w - 20, items[i], C_TEXT);
        if (values != 0 && values[i] != 0)
            nt_draw_text_right(cv, &nt_font_small, x + w - 10, yy + 15, values[i], sel ? C_TEXT : C_DIM);
    }
}

static void draw_menu(nt_ui_t *ui, const nt_canvas_t *cv)
{
    /* O menu aparece sobre a tela de onde veio. */
    nt_ui_screen_t s = ui->screen;
    ui->screen = ui->prev;
    nt_ui_draw(ui, cv);
    ui->screen = s;
    nt_draw_rect(cv, 0, 0, W, H, NT_ARGB(120, 0, 0, 0));
    int x = 250, w = 222, y = TOP + 10, h = MENU_N * 24 + 12;
    nt_draw_rect(cv, x, y, w, h, NT_ARGB(240, 0x15, 0x17, 0x1C));
    nt_draw_frame(cv, x, y, w, h, C_LINE);
    const char *items[MENU_N];
    for (int i = 0; i < MENU_N; i++)
        items[i] = L(ui) ? k_menu[i].en : k_menu[i].pt;
    draw_list_menu(ui, cv, NT_SCR_MENU, items, 0, MENU_N, x + 4, y + 6, w - 8);
}

static void paragraph(const nt_canvas_t *cv, int x, int y, const char *const *lines, int n, uint32_t color)
{
    for (int i = 0; i < n; i++)
        nt_draw_text(cv, &nt_font_small, x, y + i * 15, lines[i], color);
}

static void draw_sync(nt_ui_t *ui, const nt_canvas_t *cv)
{
    title_bar(ui, cv, T("Sincronização", "Sync"));
    nt_lib_totals_t t = nt_lib_totals(ui->lib);
    char line[96], *p, *end = line + sizeof line - 1;
    p = put_u(line, end, t.pending);
    put(p, end, T(" troféus aguardando envio", " trophies waiting to be sent"));
    nt_draw_text(cv, &nt_font_large, 24, TOP + 34, line, t.pending ? C_WARN : C_TEXT);

    const char *items[4], *values[4];
    items[0] = T("Conta do RetroAchievements", "RetroAchievements account");
    values[0] = ui->ra_user[0] ? ui->ra_user : T("entrar", "sign in");
    items[1] = T("Enviar troféus ao RA", "Send trophies to RA");
    values[1] = ui->send_enabled ? T("ligado", "on") : T("desligado", "off");
    items[2] = T("Sincronizar agora", "Sync now");
    values[2] = 0;
    items[3] = T("Testar conexão (Wi-Fi)", "Test connection (Wi-Fi)");
    values[3] = 0;
    draw_list_menu(ui, cv, NT_SCR_SYNC, items, values, 4, 16, TOP + 52, W - 32);

    static const char *const info_pt[] = {
        "A sincronização envia os troféus pendentes, do mais antigo ao mais novo,",
        "e baixa os conjuntos dos seus jogos. Troféus obtidos com cheat nunca são enviados.",
        "O envio fica desligado até o NTrophy ser aprovado pela equipe do RA.",
    };
    static const char *const info_en[] = {
        "Sync sends pending trophies, oldest first, and downloads the sets",
        "for your games. Trophies earned with cheats are never sent.",
        "Sending stays off until NTrophy is approved by the RA team.",
    };
    if (ui->report[0] != 0) {
        for (int i = 0; i < NT_UI_REPORT_LINES && ui->report[i] != 0; i++)
            nt_draw_text_fit(cv, &nt_font_small, 24, TOP + 160 + i * 15, W - 48, ui->report[i], C_DIM);
    } else {
        paragraph(cv, 24, TOP + 160, L(ui) ? info_en : info_pt, 3, C_DIM);
    }
    if (ui->status != 0)
        nt_draw_text_fit(cv, &nt_font_body, 24, TOP + 217, W - 48, ui->status, C_TEXT);
    button_bar(cv, L(ui) ? "O|Back;X|Select" : "O|Voltar;X|Escolher");
}

static void draw_friends(nt_ui_t *ui, const nt_canvas_t *cv)
{
    title_bar(ui, cv, T("Amigos", "Friends"));
    const char *items[1], *values[1];
    items[0] = T("Web API Key do RetroAchievements", "RetroAchievements Web API Key");
    values[0] = ui->has_api_key ? T("configurada", "set") : T("digitar", "enter");
    draw_list_menu(ui, cv, NT_SCR_FRIENDS, items, values, 1, 16, TOP + 14, W - 32);
    static const char *const pt[] = {
        "Aqui aparecem as pessoas que você segue no RetroAchievements,",
        "com pontos e a comparação de troféus jogo a jogo.",
        "A lista vem do site e precisa de conexão (próxima versão).",
        "A Web API Key fica em retroachievements.org > Settings.",
    };
    static const char *const en[] = {
        "People you follow on RetroAchievements show up here,",
        "with points and a per-game trophy comparison.",
        "The list comes from the site and needs a connection (next version).",
        "The Web API Key is at retroachievements.org > Settings.",
    };
    paragraph(cv, 24, TOP + 64, L(ui) ? en : pt, 4, C_DIM);
    button_bar(cv, L(ui) ? "O|Back;X|Select" : "O|Voltar;X|Escolher");
}

static void draw_settings(nt_ui_t *ui, const nt_canvas_t *cv)
{
    title_bar(ui, cv, T("Configurações", "Settings"));
    static const char *const pos_pt[4] = { "esquerda", "direita", "centro em cima", "centro embaixo" };
    static const char *const pos_en[4] = { "left", "right", "top center", "bottom center" };
    const char *items[4], *values[4];
    items[0] = T("Plugin do NTrophy no ARK", "NTrophy plugin in ARK");
    values[0] = ui->plugin_installed ? T("instalado", "installed") : T("instalar", "install");
    items[1] = T("Posição do popup", "Popup position");
    values[1] = (L(ui) ? pos_en : pos_pt)[ui->position & 3];
    items[2] = T("Idioma", "Language");
    values[2] = L(ui) ? "English" : "Português";
    items[3] = T("Conta do RetroAchievements", "RetroAchievements account");
    values[3] = ui->ra_user[0] ? ui->ra_user : T("entrar", "sign in");
    draw_list_menu(ui, cv, NT_SCR_SETTINGS, items, values, 4, 16, TOP + 14, W - 32);
    if (ui->status != 0)
        nt_draw_text_fit(cv, &nt_font_body, 24, TOP + 130, W - 48, ui->status, C_TEXT);
    button_bar(cv, L(ui) ? "O|Back;X|Change" : "O|Voltar;X|Mudar");
}

static void draw_about(nt_ui_t *ui, const nt_canvas_t *cv)
{
    title_bar(ui, cv, T("Sobre", "About"));
    static const char *const pt[] = {
        "NTrophy " NT_VERSION_STRING ": troféus para o PSP com as conquistas do RetroAchievements.",
        "Não é afiliado ao RetroAchievements nem à Sony.",
        "",
        "Conquistas: RetroAchievements.org. rcheevos (MIT), stb (domínio público),",
        "fonte M PLUS 1p (SIL OFL 1.1), ARK-4 SystemCtrl (GPLv3).",
        "",
        "Código: github.com/felipenrdesign/PSPTrophy",
    };
    static const char *const en[] = {
        "NTrophy " NT_VERSION_STRING ": PSP trophies powered by RetroAchievements.",
        "Not affiliated with RetroAchievements or Sony.",
        "",
        "Achievements: RetroAchievements.org. rcheevos (MIT), stb (public domain),",
        "M PLUS 1p font (SIL OFL 1.1), ARK-4 SystemCtrl (GPLv3).",
        "",
        "Code: github.com/felipenrdesign/PSPTrophy",
    };
    paragraph(cv, 24, TOP + 30, L(ui) ? en : pt, 7, C_TEXT);
    button_bar(cv, L(ui) ? "O|Back" : "O|Voltar");
}

/* ------------------------------------------------------------- API */

void nt_ui_set_build_id(const char *id)
{
    g_build_id = id;
}

void nt_ui_init(nt_ui_t *ui, nt_library_t *lib, const nt_trophy_rec_t *recs, uint32_t nrecs)
{
    uint8_t *p = (uint8_t *)ui;
    for (size_t k = 0; k < sizeof *ui; k++)
        p[k] = 0;
    ui->lib = lib;
    ui->recs = recs;
    ui->nrecs = nrecs;
    ui->screen = NT_SCR_HOME;
    ui->position = NT_POS_TOP_LEFT;
}

void nt_ui_reload(nt_ui_t *ui, const nt_trophy_rec_t *recs, uint32_t nrecs)
{
    ui->recs = recs;
    ui->nrecs = nrecs;
    for (int i = 0; i < NT_UI_ICONS; i++)
        ui->icon_badge[i][0] = '\0';
    if (ui->screen == NT_SCR_RECENT)
        open_recent(ui);
    if (ui->screen == NT_SCR_GAME || ui->screen == NT_SCR_TROPHY) {
        if (ui->game < (int)ui->lib->count)
            open_game(ui, ui->game);
        else
            ui->screen = NT_SCR_HOME;
    }
}

/* Quantos itens cada tela tem, para a seleção não sair da lista. */
static int item_count(const nt_ui_t *ui, nt_ui_screen_t s)
{
    switch (s) {
    case NT_SCR_HOME:     return (int)ui->lib->count;
    case NT_SCR_GAME:     return (int)ui->ndetail;
    case NT_SCR_RECENT:   return (int)ui->nrecent;
    case NT_SCR_MENU:     return MENU_N;
    case NT_SCR_SYNC:     return 4;
    case NT_SCR_FRIENDS:  return 1;
    case NT_SCR_SETTINGS: return 4;
    default:              return 0;
    }
}

static void move(nt_ui_t *ui, nt_ui_screen_t s, int d)
{
    int n = item_count(ui, s);
    int v = ui->sel[s] + d;
    if (v >= n) v = n - 1;
    if (v < 0) v = 0;
    ui->sel[s] = v;
}

nt_ui_action_t nt_ui_key(nt_ui_t *ui, nt_ui_key_t key)
{
    nt_ui_screen_t s = ui->screen;
    if (key == NT_KEY_UP) { move(ui, s, -1); return NT_ACT_NONE; }
    if (key == NT_KEY_DOWN) { move(ui, s, 1); return NT_ACT_NONE; }
    if (key == NT_KEY_LEFT && (s == NT_SCR_HOME || s == NT_SCR_GAME)) { move(ui, s, -LIST_ROWS); return NT_ACT_NONE; }
    if (key == NT_KEY_RIGHT && (s == NT_SCR_HOME || s == NT_SCR_GAME)) { move(ui, s, LIST_ROWS); return NT_ACT_NONE; }

    if (key == NT_KEY_MENU && s != NT_SCR_MENU && s != NT_SCR_TROPHY) {
        ui->prev = s;
        ui->screen = NT_SCR_MENU;
        ui->sel[NT_SCR_MENU] = 0;
        return NT_ACT_NONE;
    }

    switch (s) {
    case NT_SCR_HOME:
        if (key == NT_KEY_CONFIRM && ui->lib->count > 0) {
            ui->filter = NT_FILTER_ALL;
            ui->sel[NT_SCR_GAME] = ui->scroll[NT_SCR_GAME] = 0;
            open_game(ui, ui->sel[NT_SCR_HOME]);
            ui->screen = NT_SCR_GAME;
        }
        break;
    case NT_SCR_GAME:
        if (key == NT_KEY_L || key == NT_KEY_R) {
            ui->filter = (ui->filter + (key == NT_KEY_R ? 1 : 2)) % 3;
            ui->sel[NT_SCR_GAME] = ui->scroll[NT_SCR_GAME] = 0;
            open_game(ui, ui->game);
        } else if (key == NT_KEY_CONFIRM && ui->ndetail > 0) {
            ui->screen = NT_SCR_TROPHY;
        } else if (key == NT_KEY_BACK) {
            ui->screen = NT_SCR_HOME;
        }
        break;
    case NT_SCR_TROPHY:
        if (key == NT_KEY_BACK || key == NT_KEY_CONFIRM)
            ui->screen = NT_SCR_GAME;
        break;
    case NT_SCR_MENU:
        if (key == NT_KEY_BACK || key == NT_KEY_MENU) {
            ui->screen = ui->prev;
        } else if (key == NT_KEY_CONFIRM) {
            const menu_item_t *m = &k_menu[ui->sel[NT_SCR_MENU]];
            ui->screen = m->to;
            if (m->to == NT_SCR_RECENT)
                open_recent(ui);
            ui->status = 0;
            return m->act;
        }
        break;
    case NT_SCR_SYNC:
        if (key == NT_KEY_BACK) {
            ui->screen = NT_SCR_HOME;
        } else if (key == NT_KEY_CONFIRM) {
            switch (ui->sel[NT_SCR_SYNC]) {
            case 0: return NT_ACT_LOGIN;
            case 1: return NT_ACT_TOGGLE_SEND;
            case 2: return NT_ACT_SYNC_NOW;
            default: return NT_ACT_NET_TEST;
            }
        }
        break;
    case NT_SCR_FRIENDS:
        if (key == NT_KEY_BACK)
            ui->screen = NT_SCR_HOME;
        else if (key == NT_KEY_CONFIRM)
            return NT_ACT_API_KEY;
        break;
    case NT_SCR_SETTINGS:
        if (key == NT_KEY_BACK) {
            ui->screen = NT_SCR_HOME;
        } else if (key == NT_KEY_CONFIRM) {
            switch (ui->sel[NT_SCR_SETTINGS]) {
            case 0: return NT_ACT_INSTALL_PLUGIN;
            case 1: return NT_ACT_SET_POSITION;
            case 2: return NT_ACT_SET_LANGUAGE;
            default: return NT_ACT_LOGIN;
            }
        }
        break;
    case NT_SCR_RECENT:
    case NT_SCR_ABOUT:
        if (key == NT_KEY_BACK)
            ui->screen = NT_SCR_HOME;
        break;
    default:
        break;
    }
    return NT_ACT_NONE;
}

void nt_ui_draw(nt_ui_t *ui, const nt_canvas_t *cv)
{
    if (ui->screen != NT_SCR_MENU)
        background(cv);
    switch (ui->screen) {
    case NT_SCR_HOME:     draw_home(ui, cv); break;
    case NT_SCR_GAME:     draw_game(ui, cv); break;
    case NT_SCR_TROPHY:   draw_trophy_detail(ui, cv); break;
    case NT_SCR_RECENT:   draw_recent(ui, cv); break;
    case NT_SCR_MENU:     draw_menu(ui, cv); break;
    case NT_SCR_SYNC:     draw_sync(ui, cv); break;
    case NT_SCR_FRIENDS:  draw_friends(ui, cv); break;
    case NT_SCR_SETTINGS: draw_settings(ui, cv); break;
    case NT_SCR_ABOUT:    draw_about(ui, cv); break;
    default:              break;
    }
}
