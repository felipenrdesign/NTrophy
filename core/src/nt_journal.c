#include "nt/nt_journal.h"

#include "nt/nt_crc32.h"
#include "nt/nt_le.h"

static size_t finish(uint8_t *out, uint8_t type, uint16_t payload_len)
{
    nt_put16(out, NT_JOURNAL_MARKER);
    out[2] = NT_JOURNAL_VERSION;
    out[3] = type;
    nt_put16(out + 4, payload_len);
    size_t body = NT_JOURNAL_HEAD + payload_len;
    nt_put32(out + body, nt_crc32(out, body));
    return body + NT_JOURNAL_CRC;
}

size_t nt_journal_encode_session(const nt_je_session_t *s, uint8_t *out, size_t out_size)
{
    const size_t need = NT_JOURNAL_HEAD + NT_JE_SESSION_PAYLOAD + NT_JOURNAL_CRC;
    if (s == NULL || out == NULL || out_size < need)
        return 0;
    uint8_t *p = out + NT_JOURNAL_HEAD;
    nt_put32(p + 0, s->session_id);
    nt_put32(p + 4, s->game_id);
    nt_put64(p + 8, s->rtc);
    nt_put64(p + 16, s->mono_us);
    nt_put32(p + 24, s->flags);
    return finish(out, NT_JE_SESSION, NT_JE_SESSION_PAYLOAD);
}

size_t nt_journal_encode_trophy(const nt_je_trophy_t *t, uint8_t *out, size_t out_size)
{
    const size_t need = NT_JOURNAL_HEAD + NT_JE_TROPHY_PAYLOAD + NT_JOURNAL_CRC;
    if (t == NULL || out == NULL || out_size < need)
        return 0;
    uint8_t *p = out + NT_JOURNAL_HEAD;
    nt_put32(p + 0, t->rec.game_id);
    nt_put32(p + 4, t->rec.ach_id);
    nt_put64(p + 8, t->rec.unlock_rtc);
    nt_put32(p + 16, t->rec.session_id);
    nt_put16(p + 20, t->rec.points);
    p[22] = t->rec.tier;
    p[23] = t->rec.flags;
    nt_put64(p + 24, t->mono_us);
    return finish(out, NT_JE_TROPHY, NT_JE_TROPHY_PAYLOAD);
}

size_t nt_journal_encode_game(const nt_je_game_t *g, uint8_t *out, size_t out_size)
{
    const size_t need = NT_JOURNAL_HEAD + NT_JE_GAME_PAYLOAD + NT_JOURNAL_CRC;
    if (g == NULL || out == NULL || out_size < need)
        return 0;
    uint8_t *p = out + NT_JOURNAL_HEAD;
    for (int i = 0; i < 16; i++)
        p[i] = (uint8_t)(i < 15 ? g->serial[i] : 0);
    int ended = 0;
    for (int i = 0; i < 16; i++) {
        if (g->serial[i] == '\0') ended = 1;
        if (ended) p[i] = 0;
    }
    for (int i = 0; i < 32; i++)
        p[16 + i] = (uint8_t)g->hash[i];
    nt_put32(p + 48, g->game_id);
    return finish(out, NT_JE_GAME, NT_JE_GAME_PAYLOAD);
}

nt_journal_stats_t nt_journal_scan(const uint8_t *buf, size_t len, const nt_journal_visitor_t *v)
{
    nt_journal_stats_t st = { 0, 0, 0, 0, 0, 0 };
    if (buf == NULL)
        return st;
    size_t i = 0;
    while (i < len) {
        /* Precisa de pelo menos cabeçalho e CRC. */
        if (len - i < NT_JOURNAL_HEAD + NT_JOURNAL_CRC || nt_get16(buf + i) != NT_JOURNAL_MARKER) {
            i++;
            st.skipped_bytes++;
            continue;
        }
        size_t payload = nt_get16(buf + i + 4);
        size_t total = NT_JOURNAL_HEAD + payload + NT_JOURNAL_CRC;
        if (total > len - i
            || nt_crc32(buf + i, NT_JOURNAL_HEAD + payload) != nt_get32(buf + i + NT_JOURNAL_HEAD + payload)) {
            /* Entrada truncada ou corrompida: procura o próximo marcador depois deste. */
            st.bad_entries++;
            i++;
            st.skipped_bytes++;
            continue;
        }

        const uint8_t version = buf[i + 2], type = buf[i + 3];
        const uint8_t *p = buf + i + NT_JOURNAL_HEAD;
        if (version == NT_JOURNAL_VERSION && type == NT_JE_SESSION && payload == NT_JE_SESSION_PAYLOAD) {
            nt_je_session_t s;
            s.session_id = nt_get32(p + 0);
            s.game_id = nt_get32(p + 4);
            s.rtc = nt_get64(p + 8);
            s.mono_us = nt_get64(p + 16);
            s.flags = nt_get32(p + 24);
            st.sessions++;
            if (v != NULL && v->on_session != NULL)
                v->on_session(v->user, &s);
        } else if (version == NT_JOURNAL_VERSION && type == NT_JE_TROPHY && payload == NT_JE_TROPHY_PAYLOAD
                   && p[22] <= 3) {
            nt_je_trophy_t t;
            t.rec.game_id = nt_get32(p + 0);
            t.rec.ach_id = nt_get32(p + 4);
            t.rec.unlock_rtc = nt_get64(p + 8);
            t.rec.session_id = nt_get32(p + 16);
            t.rec.points = nt_get16(p + 20);
            t.rec.tier = p[22];
            t.rec.flags = (uint8_t)(p[23] & NT_TF_KNOWN);
            t.mono_us = nt_get64(p + 24);
            st.trophies++;
            if (v != NULL && v->on_trophy != NULL)
                v->on_trophy(v->user, &t);
        } else if (version == NT_JOURNAL_VERSION && type == NT_JE_GAME && payload == NT_JE_GAME_PAYLOAD) {
            nt_je_game_t g;
            for (int k = 0; k < 15; k++) g.serial[k] = (char)p[k];
            g.serial[15] = '\0';
            for (int k = 0; k < 32; k++) g.hash[k] = (char)p[16 + k];
            g.hash[32] = '\0';
            g.game_id = nt_get32(p + 48);
            st.games++;
            if (v != NULL && v->on_game != NULL)
                v->on_game(v->user, &g);
        } else {
            st.unknown++;   /* versão futura ou tipo novo: pula a entrada inteira */
        }
        i += total;
    }
    return st;
}
