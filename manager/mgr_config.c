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
#include "nt/nt_profile.h"
#include "nt/nt_secret.h"
#include <pspopenpsid.h>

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

/*
 * Versão 2 (core/src/nt_profile.c, D-044): o token e a Web API Key vão
 * cifrados com uma chave derivada do OpenPSID deste console
 * (sceOpenPSIDGetOpenPSID, pspsdk src/openpsid/pspopenpsid.h:24, NID
 * 0xC69BEBCE, biblioteca de usuário sceOpenPSID). A versão 1 (texto) é lida
 * e regravada na versão 2.
 */
static uint8_t g_key[32];
static int g_key_ok = -1;

static int device_key(void)
{
    if (g_key_ok < 0) {
        PspOpenPSID id;
        memset(&id, 0, sizeof id);
        g_key_ok = sceOpenPSIDGetOpenPSID(&id) >= 0;
        if (g_key_ok)
            nt_secret_key(id.data, g_key);
        memset(&id, 0, sizeof id);
    }
    return g_key_ok;
}

static void copy_secret(char *dst, size_t cap, const char *src)
{
    size_t n = 0;
    for (; src[n] && n + 1 < cap; n++)
        dst[n] = src[n];
    dst[n] = '\0';
}

static int profile_load(mgr_config_t *c, const char *dev)
{
    char p[96];
    mgr_path(p, sizeof p, dev, "/PSP/SAVEDATA/NTRO00001DATA/PROFILE.BIN");
    size_t len = 0;
    uint8_t *b = (uint8_t *)mgr_read_file(p, 1024, &len);
    if (b == NULL)
        return 0;
    nt_profile_t pr;
    int migrate = 0;
    if (nt_profile_decode(b, len, &pr) == 0) {
        c->send_enabled = pr.send;
        copy_secret(c->ra_user, sizeof c->ra_user, pr.user);
        if (pr.version == 1) {
            char t[65];
            memcpy(t, pr.token, 64); t[64] = '\0';
            copy_secret(c->ra_token, sizeof c->ra_token, t);
            memcpy(t, pr.key, 64); t[64] = '\0';
            copy_secret(c->api_key, sizeof c->api_key, t);
            migrate = 1;
        } else if (device_key()) {
            char t[NT_SECRET_MAX + 1];
            if (nt_secret_open(g_key, "token", pr.token, t) == 0)
                copy_secret(c->ra_token, sizeof c->ra_token, t);
            else
                c->secrets_lost = 1;   /* cifrado em outro PSP */
            if (nt_secret_open(g_key, "key", pr.key, t) == 0)
                copy_secret(c->api_key, sizeof c->api_key, t);
            else
                c->secrets_lost = 1;
            memset(t, 0, sizeof t);
        }
        memset(&pr, 0, sizeof pr);
    }
    memset(b, 0, len);
    free(b);
    return migrate;
}

static int profile_save(const mgr_config_t *c, const char *dev)
{
    nt_profile_t pr;
    memset(&pr, 0, sizeof pr);
    pr.send = c->send_enabled;
    copy_secret(pr.user, sizeof pr.user, c->ra_user);
    if (device_key()) {
        uint8_t nonce[12];
        if (mgr_random(nonce, sizeof nonce) == 0) {
            nt_secret_seal(g_key, nonce, "token", c->ra_token, pr.token);
            if (mgr_random(nonce, sizeof nonce) == 0)
                nt_secret_seal(g_key, nonce, "key", c->api_key, pr.key);
        }
    }
    uint8_t b[NT_PROFILE_SIZE];
    nt_profile_encode(&pr, b);
    memset(&pr, 0, sizeof pr);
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
    c->secrets_ok = device_key();
    if (profile_load(c, dev) && c->secrets_ok)
        profile_save(c, dev);   /* versão 1 (texto) vira 2 (cifrada) */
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
