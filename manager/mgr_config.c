/*
 * Configuração e instalação do plugin.
 *
 * config.ini (PSP/COMMON/NTROPHY, lido pelo plugin): só posição e idioma.
 * PROFILE.BIN (PSP/SAVEDATA/NTRO00001DATA, só o gerenciador lê): usuário,
 * token e Web API Key, com CRC. Segredos nunca vão para o config.ini nem
 * para o log (ESPECIFICACAO.md, seção 11).
 *
 * PLUGINS.TXT do ARK-4: linha "game, ms0:/SEPLUGINS/ntrophy.prx, on",
 * confirmada no teste do M0 com ARK 5.2.2 (docs/DECISOES.md, D-006).
 */
#include "mgr.h"

#include <pspiofilemgr.h>
#include <stdlib.h>
#include <string.h>

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"
#include "nt/nt_overlay.h"

static int starts(const char *s, const char *p)
{
    while (*p) if (*s++ != *p++) return 0;
    return 1;
}

/* ---------------------------------------------------------- config.ini */

static void ini_load(mgr_config_t *c, const char *dev)
{
    char p[96];
    mgr_path(p, sizeof p, dev, "/PSP/COMMON/NTROPHY/config.ini");
    size_t len = 0;
    char *t = mgr_read_file(p, 4096, &len);
    if (t == NULL)
        return;
    for (char *line = t; *line; ) {
        char *end = line;
        while (*end && *end != '\n') end++;
        char save = *end;
        *end = '\0';
        if (starts(line, "position=")) c->position = atoi(line + 9) & 3;
        else if (starts(line, "lang=en")) c->lang = NT_LANG_EN;
        else if (starts(line, "lang=pt")) c->lang = NT_LANG_PT;
        *end = save;
        line = *end ? end + 1 : end;
    }
    free(t);
}

/*
 * Reescreve position e lang e mantém as outras linhas (duration, off,
 * ach_off e comentários), que o gerenciador ainda não edita (D-040).
 */
static int ini_save(const mgr_config_t *c, const char *dev)
{
    char p[96];
    mgr_path(p, sizeof p, dev, "/PSP/COMMON/NTROPHY/config.ini");
    size_t old_len = 0;
    char *old = mgr_read_file(p, 4096, &old_len);
    size_t cap = 64 + old_len + 1;
    char *text = malloc(cap);
    if (text == NULL) {
        free(old);
        return -1;
    }
    size_t n = 0;
    const char *head = "# NTrophy: lido pelo plugin\nposition=";
    for (const char *s = head; *s; s++) text[n++] = *s;
    text[n++] = (char)('0' + (c->position & 3));
    const char *l = c->lang == NT_LANG_EN ? "\nlang=en\n" : "\nlang=pt\n";
    for (const char *s = l; *s; s++) text[n++] = *s;
    for (size_t i = 0; old != NULL && i < old_len; ) {
        size_t a = i;
        while (i < old_len && old[i] != '\n') i++;
        size_t b = i;
        if (i < old_len) i++;
        if (b > a && old[b - 1] == '\r') b--;
        const char *line = old + a;
        size_t ll = b - a;
        if (ll == 0 || (ll >= 9 && memcmp(line, "position=", 9) == 0) || (ll >= 5 && memcmp(line, "lang=", 5) == 0)
            || (ll == 27 && memcmp(line, "# NTrophy: lido pelo plugin", 27) == 0))
            continue;
        memcpy(text + n, line, ll);
        n += ll;
        text[n++] = '\n';
    }
    free(old);
    int r = mgr_write_file(p, text, n);
    free(text);
    return r;
}

/* --------------------------------------------------------- PROFILE.BIN */

/* "NTPF", versão u16, reservado u16, send u32, user[32], token[64], key[64], CRC u32 */
#define PROFILE_SIZE (4 + 2 + 2 + 4 + 32 + 64 + 64 + 4)

static void profile_load(mgr_config_t *c, const char *dev)
{
    char p[96];
    mgr_path(p, sizeof p, dev, "/PSP/SAVEDATA/NTRO00001DATA/PROFILE.BIN");
    size_t len = 0;
    uint8_t *b = (uint8_t *)mgr_read_file(p, 1024, &len);
    if (b == NULL)
        return;
    if (len == PROFILE_SIZE && memcmp(b, "NTPF", 4) == 0 && nt_get16(b + 4) == 1
        && nt_crc32(b, PROFILE_SIZE - 4) == nt_get32(b + PROFILE_SIZE - 4)) {
        c->send_enabled = nt_get32(b + 8) != 0;
        memcpy(c->ra_user, b + 12, 32);   c->ra_user[31] = '\0';
        memcpy(c->ra_token, b + 44, 64);  c->ra_token[63] = '\0';
        memcpy(c->api_key, b + 108, 64);  c->api_key[63] = '\0';
    }
    free(b);
}

static int profile_save(const mgr_config_t *c, const char *dev)
{
    uint8_t b[PROFILE_SIZE];
    memset(b, 0, sizeof b);
    memcpy(b, "NTPF", 4);
    nt_put16(b + 4, 1);
    nt_put32(b + 8, c->send_enabled ? 1u : 0u);
    memcpy(b + 12, c->ra_user, strlen(c->ra_user));
    memcpy(b + 44, c->ra_token, strlen(c->ra_token));
    memcpy(b + 108, c->api_key, strlen(c->api_key));
    nt_put32(b + PROFILE_SIZE - 4, nt_crc32(b, PROFILE_SIZE - 4));
    char tmp[96], p[96];
    mgr_path(tmp, sizeof tmp, dev, "/PSP/SAVEDATA/NTRO00001DATA/PROFILE.TMP");
    mgr_path(p, sizeof p, dev, "/PSP/SAVEDATA/NTRO00001DATA/PROFILE.BIN");
    if (mgr_write_file(tmp, b, sizeof b) != 0)
        return -1;
    sceIoRemove(p);
    return sceIoRename(tmp, p) < 0 ? -1 : 0;
}

void mgr_config_load(mgr_config_t *c, const char *dev)
{
    memset(c, 0, sizeof *c);
    c->position = NT_POS_TOP_LEFT;
    c->lang = NT_LANG_PT;
    ini_load(c, dev);
    profile_load(c, dev);
}

int mgr_config_save(const mgr_config_t *c, const char *dev)
{
    int a = ini_save(c, dev), b = profile_save(c, dev);
    return (a == 0 && b == 0) ? 0 : -1;
}

/* --------------------------------------------------------- PLUGINS.TXT */

static const char *k_line_tail = "/SEPLUGINS/ntrophy.prx, on";

/* Procura "ntrophy.prx" numa linha "game" ativa, sem diferenciar maiúsculas. */
static int has_line(const char *t)
{
    for (const char *line = t; *line; ) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        int game = 0, prx = 0, on = 0;
        for (const char *s = line; s + 3 <= end; s++) {
            char a = (char)(s[0] | 0x20), b = (char)(s[1] | 0x20), c = (char)(s[2] | 0x20);
            if (s == line && a == 'g' && b == 'a' && c == 'm') game = 1;
            if (a == 'n' && b == 't' && c == 'r' && s + 11 <= end) {
                const char *w = "ntrophy.prx";
                int ok = 1;
                for (int k = 0; k < 11; k++) if ((char)(s[k] | 0x20) != w[k]) ok = 0;
                if (ok) prx = 1;
            }
            if (s > line && s[-1] == ' ' && a == 'o' && b == 'n' && (s + 2 == end || s[2] == '\r')) on = 1;
        }
        if (game && prx && on)
            return 1;
        line = *end ? end + 1 : end;
    }
    return 0;
}

int mgr_plugin_status(const char *dev)
{
    char p[96];
    mgr_path(p, sizeof p, dev, "/SEPLUGINS/PLUGINS.TXT");
    size_t len = 0;
    char *t = mgr_read_file(p, 64 * 1024, &len);
    if (t == NULL)
        return -1;
    int r = has_line(t);
    free(t);
    return r;
}

int mgr_plugin_install(const char *dev)
{
    char p[96], bak[96], dir[96];
    mgr_path(dir, sizeof dir, dev, "/SEPLUGINS");
    sceIoMkdir(dir, 0777);
    mgr_path(p, sizeof p, dev, "/SEPLUGINS/PLUGINS.TXT");
    mgr_path(bak, sizeof bak, dev, "/SEPLUGINS/PLUGINS.BAK");
    size_t len = 0;
    char *t = mgr_read_file(p, 64 * 1024, &len);
    if (t != NULL && has_line(t)) {
        free(t);
        return 1;
    }
    size_t tail = strlen(k_line_tail), dl = strlen(dev);
    char *out = malloc(len + tail + dl + 16);
    if (out == NULL) {
        free(t);
        return -1;
    }
    size_t n = 0;
    if (t != NULL) {
        memcpy(out, t, len);
        n = len;
        if (n > 0 && out[n - 1] != '\n') { out[n++] = '\r'; out[n++] = '\n'; }
        if (mgr_write_file(bak, t, len) != 0) {   /* backup antes de mexer */
            free(t);
            free(out);
            return -1;
        }
    }
    memcpy(out + n, "game, ", 6); n += 6;
    memcpy(out + n, dev, dl); n += dl;
    memcpy(out + n, k_line_tail, tail); n += tail;
    out[n++] = '\r';
    out[n++] = '\n';
    int r = mgr_write_file(p, out, n);
    free(t);
    free(out);
    return r;
}
