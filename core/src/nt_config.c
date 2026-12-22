#include "nt/nt_config.h"

#include "nt/nt_popup.h"
#include "nt/nt_set.h"

void nt_config_defaults(nt_config_t *c)
{
    c->position = 0;
    c->lang = NT_LANG_PT;
    c->duration_s = NT_CONFIG_DURATION_DEF;
    c->game_off = 0;
    c->n_ach_off = 0;
}

/* "chave=" no início de [p, end): retorna o valor ou 0. */
static const char *value(const char *p, const char *end, const char *key)
{
    for (; *key != '\0'; key++, p++)
        if (p >= end || *p != *key)
            return 0;
    return p;
}

/* Decimal sem sinal, até 9 dígitos, ocupando [p, end) inteiro. */
static int number(const char *p, const char *end, uint32_t *out)
{
    if (p >= end || end - p > 9)
        return -1;
    uint32_t v = 0;
    for (; p < end; p++) {
        if (*p < '0' || *p > '9')
            return -1;
        v = v * 10u + (uint32_t)(*p - '0');
    }
    *out = v;
    return 0;
}

void nt_config_parse(const char *buf, size_t len, const char *serial, nt_config_t *c)
{
    char want[NT_SERIAL_MAX];
    nt_serial_normalize(serial, want);
    size_t i = 0;
    while (buf != 0 && i < len) {
        const char *p = buf + i;
        while (i < len && buf[i] != '\n' && buf[i] != '\0')
            i++;
        const char *end = buf + i;
        if (i < len)
            i++;
        if (end > p && end[-1] == '\r')
            end--;
        while (end > p && (end[-1] == ' ' || end[-1] == '\t'))
            end--;
        if (p == end || *p == '#')
            continue;

        const char *v;
        uint32_t n;
        if ((v = value(p, end, "position=")) != 0) {
            if (number(v, end, &n) == 0 && n <= 3)
                c->position = (int)n;
        } else if ((v = value(p, end, "lang=")) != 0) {
            if (end - v == 2 && v[0] == 'p' && v[1] == 't')
                c->lang = NT_LANG_PT;
            else if (end - v == 2 && v[0] == 'e' && v[1] == 'n')
                c->lang = NT_LANG_EN;
        } else if ((v = value(p, end, "duration=")) != 0) {
            if (number(v, end, &n) == 0 && n >= NT_CONFIG_DURATION_MIN && n <= NT_CONFIG_DURATION_MAX)
                c->duration_s = n;
        } else if ((v = value(p, end, "ach_off=")) != 0) {
            if (number(v, end, &n) == 0 && n != 0 && c->n_ach_off < NT_CONFIG_ACH_OFF_MAX)
                c->ach_off[c->n_ach_off++] = n;
        } else if ((v = value(p, end, "off=")) != 0) {
            char s[NT_SERIAL_MAX], got[NT_SERIAL_MAX];
            size_t k = 0;
            for (; v + k < end && k < NT_SERIAL_MAX - 1; k++)
                s[k] = v[k];
            s[k] = '\0';
            nt_serial_normalize(s, got);
            if (want[0] != '\0' && v + k == end) {
                int same = 1;
                for (size_t j = 0; same && (got[j] != '\0' || want[j] != '\0'); j++)
                    same = got[j] == want[j];
                if (same)
                    c->game_off = 1;
            }
        }
    }
}
