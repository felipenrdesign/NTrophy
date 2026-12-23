#include "nt/nt_http.h"

#include <string.h>

static int safe_text(const char *s)
{
    for (; *s != '\0'; s++)
        if ((unsigned char)*s < 0x20 || *s == 0x7F)
            return 0;
    return 1;
}

static int put(char *b, size_t cap, size_t *n, const char *s, size_t len)
{
    if (len > cap || *n > cap - len)
        return -1;
    memcpy(b + *n, s, len);
    *n += len;
    return 0;
}

static int puts_(char *b, size_t cap, size_t *n, const char *s)
{
    return put(b, cap, n, s, strlen(s));
}

static int put_dec(char *b, size_t cap, size_t *n, size_t v)
{
    char tmp[24];
    int k = 0;
    do { tmp[k++] = (char)('0' + v % 10u); v /= 10u; } while (v != 0);
    char out[24];
    for (int i = 0; i < k; i++)
        out[i] = tmp[k - 1 - i];
    return put(b, cap, n, out, (size_t)k);
}

int nt_http_build_post(char *req, size_t cap, const char *host, const char *path,
                       const char *ua, const char *form, size_t form_len)
{
    if (req == NULL || host == NULL || path == NULL || ua == NULL || (form == NULL && form_len))
        return NT_HTTP_E_ARG;
    if (!safe_text(host) || !safe_text(path) || !safe_text(ua) || path[0] != '/')
        return NT_HTTP_E_ARG;
    size_t n = 0;
    if (puts_(req, cap, &n, "POST ") || puts_(req, cap, &n, path)
        || puts_(req, cap, &n, " HTTP/1.1\r\nHost: ") || puts_(req, cap, &n, host)
        || puts_(req, cap, &n, "\r\nUser-Agent: ") || puts_(req, cap, &n, ua)
        || puts_(req, cap, &n, "\r\nContent-Type: application/x-www-form-urlencoded\r\n"
                               "Accept: application/json\r\nConnection: close\r\nContent-Length: ")
        || put_dec(req, cap, &n, form_len) || puts_(req, cap, &n, "\r\n\r\n")
        || put(req, cap, &n, form, form_len))
        return NT_HTTP_E_TOO_BIG;
    return (int)n;
}

int nt_form_add(char *form, size_t cap, size_t *len, const char *key, const char *value)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t n = *len;
    if ((n > 0 && put(form, cap, &n, "&", 1)) || puts_(form, cap, &n, key) || put(form, cap, &n, "=", 1))
        return -1;
    for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
        int plain = (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')
                    || *p == '-' || *p == '_' || *p == '.' || *p == '~';
        char e[3] = { '%', hex[*p >> 4], hex[*p & 15] };
        if (plain ? put(form, cap, &n, (const char *)p, 1) : put(form, cap, &n, e, 3))
            return -1;
    }
    if (n >= cap)
        return -1;
    form[n] = '\0';
    *len = n;
    return 0;
}

/* ----------------------------------------------------------- resposta */

static int lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

/* Cabeçalho "nome:" no início de [p, end), sem diferenciar maiúsculas; retorna o valor. */
static const char *header(const char *p, const char *end, const char *name)
{
    for (; *name; name++, p++)
        if (p >= end || lower((unsigned char)*p) != *name)
            return NULL;
    if (p >= end || *p != ':')
        return NULL;
    p++;
    while (p < end && (*p == ' ' || *p == '\t'))
        p++;
    return p;
}

static int parse_hex(const char **pp, const char *end, size_t *out)
{
    const char *p = *pp;
    size_t v = 0;
    int digits = 0;
    for (; p < end; p++, digits++) {
        int c = lower((unsigned char)*p), d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else break;
        if (v > (SIZE_MAX >> 4))
            return -1;
        v = (v << 4) | (size_t)d;
    }
    if (digits == 0)
        return -1;
    *pp = p;
    *out = v;
    return 0;
}

int nt_http_parse(char *buf, size_t len, nt_http_resp_t *resp)
{
    if (buf == NULL || resp == NULL)
        return NT_HTTP_E_ARG;
    resp->status = 0;
    resp->body = NULL;
    resp->body_len = 0;
    const char *end = buf + len;
    /* Fim dos cabeçalhos. */
    char *hend = NULL;
    for (size_t i = 0; i + 3 < len; i++)
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            hend = buf + i;
            break;
        }
    if (hend == NULL || len < 12 || memcmp(buf, "HTTP/1.", 7) != 0 || buf[8] != ' ')
        return NT_HTTP_E_BAD;
    int st = 0;
    for (int i = 9; i < 12; i++) {
        if (buf[i] < '0' || buf[i] > '9')
            return NT_HTTP_E_BAD;
        st = st * 10 + (buf[i] - '0');
    }
    resp->status = st;
    if (st >= 300 && st < 400)
        return NT_HTTP_E_REDIRECT;

    int chunked = 0, has_len = 0;
    size_t clen = 0;
    for (const char *line = buf; line < hend; ) {
        const char *le = line;
        while (le < hend && *le != '\r')
            le++;
        const char *v;
        if ((v = header(line, le, "content-length")) != NULL) {
            clen = 0;
            if (v == le)
                return NT_HTTP_E_BAD;
            for (; v < le; v++) {
                if (*v < '0' || *v > '9' || clen > SIZE_MAX / 10 - 1)
                    return NT_HTTP_E_BAD;
                clen = clen * 10 + (size_t)(*v - '0');
            }
            has_len = 1;
        } else if ((v = header(line, le, "transfer-encoding")) != NULL) {
            if ((size_t)(le - v) == 7 && lower(v[0]) == 'c' && memcmp(v + 1, "hunked", 6) == 0)
                chunked = 1;
            else
                return NT_HTTP_E_BAD;   /* gzip e outros: não pedimos */
        }
        line = le + 2;
    }

    char *body = hend + 4;
    size_t avail = (size_t)(end - body);
    if (chunked) {
        /* Decodifica no lugar: a escrita nunca passa a leitura. */
        const char *r = body;
        char *w = body;
        for (;;) {
            size_t n;
            if (parse_hex(&r, end, &n) != 0)
                return NT_HTTP_E_BAD;
            while (r < end && *r != '\r')   /* extensões do chunk */
                r++;
            if (end - r < 2 || r[1] != '\n')
                return NT_HTTP_E_BAD;
            r += 2;
            if (n == 0)
                break;
            if ((size_t)(end - r) < n + 2 || r[n] != '\r' || r[n + 1] != '\n')
                return NT_HTTP_E_BAD;
            memmove(w, r, n);
            w += n;
            r += n + 2;
        }
        avail = (size_t)(w - body);
    } else if (has_len) {
        if (clen > avail)
            return NT_HTTP_E_BAD;   /* conexão fechou antes do fim */
        avail = clen;
    }
    body[avail] = '\0';
    resp->body = body;
    resp->body_len = avail;
    return 0;
}

int nt_http_exchange(const nt_stream_t *s, const char *req, size_t req_len,
                     char *buf, size_t cap, nt_http_resp_t *resp)
{
    if (s == NULL || req == NULL || buf == NULL || cap < 64 || resp == NULL)
        return NT_HTTP_E_ARG;
    if (s->write(s->user, req, req_len) != 0)
        return NT_HTTP_E_WRITE;
    size_t len = 0;
    for (;;) {
        if (len >= cap - 1)
            return NT_HTTP_E_TOO_BIG;
        int r = s->read(s->user, buf + len, cap - 1 - len);
        if (r < 0)
            return NT_HTTP_E_READ;
        if (r == 0)
            break;
        len += (size_t)r;
    }
    buf[len] = '\0';
    return nt_http_parse(buf, len, resp);
}

/* ------------------------------------------------------------- SNTP */

void nt_sntp_request(uint8_t pkt[NT_SNTP_PACKET])
{
    memset(pkt, 0, NT_SNTP_PACKET);
    pkt[0] = (0u << 6) | (4u << 3) | 3u;   /* LI 0, versão 4, modo 3 (cliente) */
}

int64_t nt_sntp_parse(const uint8_t *pkt, size_t len)
{
    if (pkt == NULL || len < NT_SNTP_PACKET)
        return -1;
    unsigned li = pkt[0] >> 6, mode = pkt[0] & 7u, stratum = pkt[1];
    if (li == 3 || (mode != 4 && mode != 5) || stratum == 0 || stratum > 15)
        return -1;
    uint32_t secs = ((uint32_t)pkt[40] << 24) | ((uint32_t)pkt[41] << 16) | ((uint32_t)pkt[42] << 8) | pkt[43];
    if (secs == 0)
        return -1;
    /* Era 0 até 2036; abaixo de 2^31 é a era 1 (de 2036 em diante). */
    int64_t ntp = (int64_t)secs + ((secs & 0x80000000u) ? 0 : 4294967296LL);
    return ntp - 2208988800LL;
}
