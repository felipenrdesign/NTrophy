/*
 * Detecção de conquistas no PSP (ESPECIFICACAO.md, seção 6; M3).
 *
 * Referências (pspsdk 9ca69fab, ARK-4 7c03c373, rcheevos v12.5.0):
 *  - sctrlGetInitPARAM(nome, tipo, tamanho, buffer): ARK-4
 *    common/include/systemctrl.h:138; SystemCtrlForKernel 0xFCE44FB8
 *    (libs/SystemCtrlForKernel/SystemCtrlForKernel.S:144). O ARK lê o
 *    DISC_ID assim em core/systemctrl/src/gameinfo.c:54.
 *  - disc0:/UMD_DATA.BIN, alternativa para o serial: ARK-4
 *    core/systemctrl/src/gameinfo.c:32-46.
 *  - sceKernelFindModuleByName: pspsdk src/kernel/psploadcore.h:617,
 *    LoadCoreForKernel 0xCF8A41B1, remapeado (nid_660_data.c:154).
 *  - sceRtcGetCurrentClockLocalTime e sceRtcGetTime_t: pspsdk
 *    src/rtc/psprtc.h:63,237, sceRtc_driver 0xE7C27D1B e 0x27C4594C,
 *    remapeados (nid_660_data.c:638,645). O firmware grava um time_t de 32
 *    bits; o plugin passa um u64 zerado e lê os 4 bytes baixos.
 *  - sceKernelGetSystemTimeWide: pspsdk src/user/pspthreadman.h:1598,
 *    ThreadManForKernel 0x82BC5777 (src/kernel/ThreadManForKernel.S:246)
 *  - sceIoRead e sceIoLseek32: pspsdk src/user/pspiofilemgr.h,
 *    IoFileMgrForKernel (src/kernel/IoFileMgrForKernel.S)
 *  - Hash do RA de disco: MD5 de PSP_GAME/PARAM.SFO + PSP_GAME/SYSDIR/EBOOT.BIN
 *    (cada um até 64 MB), rcheevos src/rhash/hash_disc.c:1021-1070. O ARK monta
 *    UMD e ISO/CSO em disc0:. md5_* de src/rhash/md5.h (já no nt_rcheevos).
 *  - sceKernelReferThreadRunStatus e SceKernelThreadRunStatus (contadores
 *    de preempção): pspsdk src/user/pspthreadman.h:122-133,463;
 *    ThreadManForKernel 0xFFC36A14 (src/kernel/ThreadManForKernel.S:396).
 *    sceKernelGetThreadId: pspthreadman.h:401, 0x293B45B8 (.S:360). O ARK
 *    não remapeia o ThreadManForKernel no 6.60 (nid_660_data.c não o cita),
 *    como já acontece com sceKernelGetSystemTimeWide.
 *  - Mapa de memória do RA para o PSP: rcheevos
 *    src/rcheevos/consoleinfo.c:826-831 (docs/DECISOES.md, D-002).
 */
#include "ach_psp.h"

#include <pspkernel.h>
#include <pspiofilemgr.h>
#include <psploadcore.h>
#include <psprtc.h>
#include <pspthreadman.h>
#include <stdlib.h>
#include <string.h>

#include "nt_log.h"
#include "rc_alloc.h"
#include "nt/nt_ach.h"
#include "nt/nt_config.h"
#include "nt/nt_journal.h"
#include "nt/nt_store.h"
#include "rhash/md5.h"

int sctrlGetInitPARAM(const char *paramName, u16 *paramType, u32 *paramLength, void *paramBuffer);

#define NT_JOURNAL_READ_LIMIT (256 * 1024)
#define NT_ACH_CAP_LIMIT      1024

static const char *g_dev = "ms0:";
static uint32_t g_ram_size = NT_PSP_RAM_64MB;
static nt_overlay_t *g_ov;
static nt_ach_engine_t g_engine;
static int g_active;
static uint32_t g_session_id;
static int g_session_written;
static uint32_t g_session_flags;
static uint32_t g_game_id;

/* Custo da avaliação. */
static uint32_t g_eval_frames, g_eval_sum, g_eval_max, g_eval_last_log;
/*
 * Custo real da avaliação: só quadros em que a thread não foi interrompida
 * (sem preempção) e sem desbloqueio, que grava no Memory Stick. O tempo de
 * relógio inclui o jogo rodando no meio (relato de 22/12/2026).
 */
static uint32_t g_pure_frames, g_pure_sum, g_pure_max;
static uint32_t g_unlock_frames, g_unlock_max;
static SceUID g_eval_thid = -1;
static int g_unlocked_now;

/* config.ini (RF-10); g_cfg.ach_off precisa durar até o fim do carregamento. */
static nt_config_t g_cfg;

/*
 * Só avalia alguns segundos depois do conjunto carregado: no início do jogo
 * a memória ainda está sendo montada e pode dar falso positivo (seção 15).
 */
#define NT_EVAL_WARMUP_US (5u * 1000u * 1000u)
static uint32_t g_eval_from;
static int g_warm;

const char *nt_dev(void)
{
    return g_dev;
}

/* ------------------------------------------------------------ utilidades */

static void path(char *out, size_t cap, const char *a, const char *b, const char *c)
{
    size_t n = 0;
    const char *parts[3] = { a, b, c };
    for (int k = 0; k < 3; k++)
        for (const char *s = parts[k]; s != NULL && *s != '\0' && n + 1 < cap; s++)
            out[n++] = *s;
    out[n] = '\0';
}

static void logs(const char *a, const char *b)
{
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, a);
    if (b != NULL)
        nt_line_str(&l, b);
    nt_log_write(&l);
}

static void logu(const char *a, uint32_t v, const char *b)
{
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, a);
    nt_line_uint(&l, v);
    if (b != NULL)
        nt_line_str(&l, b);
    nt_log_write(&l);
}

/* Lê o arquivo inteiro num bloco do heap, com 1 byte a mais para o terminador. */
static char *read_all(const char *p, size_t limit, size_t *len)
{
    SceUID fd = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (fd < 0)
        return NULL;
    int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
    sceIoLseek32(fd, 0, PSP_SEEK_SET);
    if (size < 0 || (size_t)size > limit) {
        sceIoClose(fd);
        return NULL;
    }
    char *buf = malloc((size_t)size + 1);
    if (buf == NULL) {
        sceIoClose(fd);
        return NULL;
    }
    int got = size > 0 ? sceIoRead(fd, buf, (SceSize)size) : 0;
    sceIoClose(fd);
    if (got != size) {
        free(buf);
        return NULL;
    }
    buf[size] = '\0';
    *len = (size_t)size;
    return buf;
}

/* Segundos do RTC (hora local); 0 se falhar. */
static uint64_t rtc_now(void)
{
    ScePspDateTime t;
    uint64_t v = 0;
    if (sceRtcGetCurrentClockLocalTime(&t) < 0)
        return 0;
    if (sceRtcGetTime_t(&t, (time_t *)&v) < 0)
        return 0;
    return v & 0xFFFFFFFFull;
}

static uint64_t mono_now(void)
{
    return (uint64_t)sceKernelGetSystemTimeWide();
}

/* --------------------------------------------------------------- journal */

static void journal_append(const uint8_t *data, size_t len)
{
    char p[96];
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/journal.bin", NULL);
    SceUID fd = sceIoOpen(p, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0) {
        logs("journal: nao abriu ", p);
        return;
    }
    int w = sceIoWrite(fd, data, (SceSize)len);
    sceIoClose(fd);
    if (w != (int)len)
        logs("journal: escrita incompleta (Memory Stick cheio?)", NULL);
}

static void write_session(void)
{
    if (g_session_written)
        return;
    nt_je_session_t s;
    s.session_id = g_session_id;
    s.game_id = g_game_id;
    s.rtc = rtc_now();
    s.mono_us = mono_now();
    s.flags = g_session_flags;
    uint8_t buf[NT_JE_MAX_SIZE];
    size_t n = nt_journal_encode_session(&s, buf, sizeof buf);
    journal_append(buf, n);
    g_session_written = 1;
}

static void write_trophy(uint32_t game_id, uint32_t ach_id, uint16_t points, uint8_t tier)
{
    write_session();
    nt_je_trophy_t t;
    memset(&t, 0, sizeof t);
    t.rec.game_id = game_id;
    t.rec.ach_id = ach_id;
    t.rec.unlock_rtc = rtc_now();
    t.rec.session_id = g_session_id;
    t.rec.points = points;
    t.rec.tier = tier;
    t.rec.flags = (g_session_flags & NT_SF_CHEATS) ? NT_TF_ASSISTED : 0;
    t.mono_us = mono_now();
    uint8_t buf[NT_JE_MAX_SIZE];
    size_t n = nt_journal_encode_trophy(&t, buf, sizeof buf);
    journal_append(buf, n);
}

void nt_ach_test_entry(uint8_t tier, uint16_t points)
{
    write_trophy(0, (uint32_t)mono_now(), points, tier);
}

/* ---------------------------------------------------------------- cheats */

/*
 * Nomes de módulo de plugins de cheat conhecidos. A confirmar no hardware:
 * o log registra qual foi encontrado (D-030).
 */
static const char *const k_cheat_modules[] = {
    "CWCheat", "cwcheat", "CWCHEAT", "TempAR", "TempAR_Lite", "nitePR",
    "MKULTRA", "CheatMaster", "PSPCheat", "Cheat_Plugin"
};

static void detect_cheats(void)
{
    for (unsigned i = 0; i < sizeof k_cheat_modules / sizeof k_cheat_modules[0]; i++) {
        if (sceKernelFindModuleByName(k_cheat_modules[i]) != NULL) {
            g_session_flags |= NT_SF_CHEATS;
            logs("rc: modulo de cheats carregado: ", k_cheat_modules[i]);
            logs("rc: desbloqueios desta sessao ficam marcados como assistidos", NULL);
            return;
        }
    }
}

/* --------------------------------------------------------- jogo e serial */

static int game_serial(char out[NT_SERIAL_MAX])
{
    char raw[32];
    u32 n = sizeof raw - 1;
    memset(raw, 0, sizeof raw);
    if (sctrlGetInitPARAM("DISC_ID", NULL, &n, raw) >= 0 && raw[0] != '\0') {
        nt_serial_normalize(raw, out);
        return 0;
    }
    SceUID fd = sceIoOpen("disc0:/UMD_DATA.BIN", PSP_O_RDONLY, 0);
    if (fd >= 0) {
        memset(raw, 0, sizeof raw);
        sceIoRead(fd, raw, 10);   /* "ULUS-10160" */
        sceIoClose(fd);
        nt_serial_normalize(raw, out);
        return out[0] != '\0' ? 0 : -1;
    }
    return -1;
}

/* ------------------------------------------------- identificação por hash */

/* Acrescenta o arquivo ao MD5 (até 64 MB), em blocos, cedendo a CPU entre eles. */
static int md5_file(md5_state_t *md5, const char *p, uint8_t *buf, int bufsize)
{
    SceUID fd = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (fd < 0) {
        logs("rc: hash: nao abriu ", p);
        nt_line_t l;
        nt_line_start(&l);
        nt_line_str(&l, "rc: hash: erro ");
        nt_line_hex(&l, (uint32_t)fd);
        nt_log_write(&l);
        return -1;
    }
    uint32_t left = 64u * 1024u * 1024u;
    for (;;) {
        int n = sceIoRead(fd, buf, (SceSize)(left < (uint32_t)bufsize ? left : (uint32_t)bufsize));
        if (n < 0) {
            sceIoClose(fd);
            logs("rc: hash: erro de leitura em ", p);
            return -1;
        }
        if (n == 0)
            break;
        md5_append(md5, buf, n);
        left -= (uint32_t)n;
        if (left == 0)
            break;
        sceKernelDelayThread(1000);   /* não disputa o Memory Stick com o jogo */
    }
    sceIoClose(fd);
    return 0;
}

static int disc_hash(char out[33])
{
    uint8_t *buf = malloc(64 * 1024);
    if (buf == NULL)
        return -1;
    md5_state_t md5;
    md5_init(&md5);
    int r = md5_file(&md5, "disc0:/PSP_GAME/PARAM.SFO", buf, 64 * 1024);
    if (r == 0)
        r = md5_file(&md5, "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN", buf, 64 * 1024);
    free(buf);
    if (r != 0)
        return -1;
    md5_byte_t d[16];
    md5_finish(&md5, d);
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        out[2 * i] = hex[d[i] >> 4];
        out[2 * i + 1] = hex[d[i] & 15];
    }
    out[32] = '\0';
    return 0;
}

static int read_fd(void *user, char *buf, int n)
{
    return sceIoRead(*(SceUID *)user, buf, (SceSize)n);
}

/*
 * Jogo fora do index.dat: calcula o hash do RA pelo disco e procura no
 * hashes.dat (catálogo baixado pelo pc_sync). Achando, grava no journal para
 * o gerenciador acrescentar ao index.dat e não precisar calcular de novo.
 */
static int identify_by_hash(const char *serial, uint32_t *game_id, char set_file[NT_SET_FILE_MAX])
{
    char p[96];
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/hashes.dat", NULL);
    SceUID fd = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (fd < 0) {
        logs("rc: hashes.dat ausente (pc_sync catalogo cria)", NULL);
        return -1;
    }
    char hash[33];
    uint32_t t0 = sceKernelGetSystemTimeLow();
    if (disc_hash(hash) != 0) {
        sceIoClose(fd);
        logs("rc: hash do disco nao calculado (jogo PSN/PBP?)", NULL);
        return -1;
    }
    logu("rc: hash calculado em ", (sceKernelGetSystemTimeLow() - t0) / 1000u, " ms");
    logs("rc: hash ", hash);
    int found = nt_hashlist_lookup(read_fd, &fd, hash, game_id);
    sceIoClose(fd);
    if (found != 0) {
        logs("rc: hash fora do catalogo do RA", NULL);
        return -1;
    }
    uint32_t v = *game_id;
    char num[12];
    int k = 0, n = 0;
    do { num[k++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (k) set_file[n++] = num[--k];
    memcpy(set_file + n, ".set", 5);

    nt_je_game_t g;
    memset(&g, 0, sizeof g);
    for (int i = 0; serial[i] && i < 15; i++) g.serial[i] = serial[i];
    memcpy(g.hash, hash, 33);
    g.game_id = *game_id;
    uint8_t buf[NT_JE_MAX_SIZE];
    journal_append(buf, nt_journal_encode_game(&g, buf, sizeof buf));
    return 0;
}

/* ----------------------------------------------------------- callbacks */

static uint32_t peek(void *user, uint32_t addr, uint32_t n)
{
    (void)user;
    if (nt_ra_addr_ok(addr, n, g_ram_size) != 0)
        return 0;
    const volatile uint8_t *p = (const volatile uint8_t *)(NT_PSP_RAM_BASE + addr);
    uint32_t v = 0;
    for (uint32_t i = 0; i < n; i++)
        v |= (uint32_t)p[i] << (8 * i);
    return v;
}

/* Ícone 36x36 RGBA de icons/<badge>.raw (gerado pelo gerenciador). */
static int load_icon(void *user, const char *badge, uint8_t *rgba)
{
    (void)user;
    char p[96];
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/icons/", badge);
    size_t n = strlen(p);
    if (n + 5 >= sizeof p)
        return -1;
    memcpy(p + n, ".raw", 5);
    SceUID fd = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (fd < 0)
        return -1;
    int got = sceIoRead(fd, rgba, NT_ICON_BYTES);
    sceIoClose(fd);
    return got == NT_ICON_BYTES ? 0 : -1;
}

static void copy_title(char *dst, const char *src)
{
    size_t k = 0;
    for (; src[k] != '\0' && k < NT_TITLE_MAX - 1; k++)
        dst[k] = src[k];
    dst[k] = '\0';
}

static void on_unlock(void *user, const nt_ach_engine_t *e, const nt_ach_info_t *a, int platinum)
{
    (void)user;
    g_unlocked_now = 1;
    nt_popup_content_t c;
    memset(&c, 0, sizeof c);
    c.lang = g_cfg.lang;
    if (platinum) {
        write_trophy(e->game.game_id, NT_ACH_PLATINUM, 0, NT_TIER_PLATINUM);
        c.kind = NT_POPUP_PLATINUM;
        c.tier = NT_TIER_PLATINUM;
        copy_title(c.title, e->game.title);
        logu("rc: PLATINA do jogo ", e->game.game_id, NULL);
    } else {
        write_trophy(e->game.game_id, a->id, a->points, a->tier);
        c.kind = NT_POPUP_TROPHY;
        c.tier = a->tier;
        c.points = a->points;
        copy_title(c.title, a->title);
        size_t k = 0;
        for (; a->badge[k] != '\0' && k < NT_BADGE_MAX - 1; k++)
            c.badge[k] = a->badge[k];
        nt_line_t l;
        nt_line_start(&l);
        nt_line_str(&l, "rc: DESBLOQUEADA ");
        nt_line_uint(&l, a->id);
        nt_line_str(&l, " (");
        nt_line_uint(&l, a->points);
        nt_line_str(&l, " pts): ");
        nt_line_str(&l, a->title);
        nt_log_write(&l);
    }
    if (g_ov != NULL && nt_overlay_push(g_ov, &c) != 0)
        logs("rc: fila de popups cheia (o trofeu foi gravado)", NULL);
}

static void engine_log(void *user, const char *msg)
{
    (void)user;
    logs(msg, NULL);
}

/* ---------------------------------------------------------------- início */

/* Acrescenta "; particao N livre X KB, maior bloco Y KB". */
static void line_free_mem(nt_line_t *l, int partition)
{
    unsigned max_block, total;
    nt_heap_free_mem(partition, &max_block, &total);
    nt_line_str(l, "; particao ");
    nt_line_uint(l, (uint32_t)partition);
    nt_line_str(l, " livre ");
    nt_line_uint(l, total / 1024);
    nt_line_str(l, " KB, maior bloco ");
    nt_line_uint(l, max_block / 1024);
    nt_line_str(l, " KB");
}

/*
 * Uma linha com o resultado do heap e a memória livre das partições, para
 * dimensionar o heap pelo que o hardware mostra. A partição 9 só é
 * consultada fora da PSP-1000, onde ela existe.
 */
static void log_heap(int model, int err, unsigned size, int partition, int err9)
{
    nt_line_t l;
    nt_line_start(&l);
    if (err != 0) {
        nt_line_str(&l, "rc: heap nao criado, erro ");
        nt_line_hex(&l, (uint32_t)err);
    } else {
        nt_line_str(&l, "rc: heap ");
        nt_line_uint(&l, size / 1024);
        nt_line_str(&l, " KB na particao ");
        nt_line_uint(&l, (uint32_t)partition);
    }
    if (err9 != 0) {
        nt_line_str(&l, "; particao 9 recusou, erro ");
        nt_line_hex(&l, (uint32_t)err9);
    }
    if (model != 0)
        line_free_mem(&l, NT_HEAP_PART_EXTRA);
    line_free_mem(&l, NT_HEAP_PART_KERNEL);
    if (err != 0)
        nt_line_str(&l, "; plugin dormente");
    nt_log_write(&l);
}

/* config.ini: aplica posição, duração e idioma ao popup. */
static void load_config(const char *serial)
{
    nt_config_defaults(&g_cfg);
    char p[96];
    size_t len = 0;
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/config.ini", NULL);
    char *t = read_all(p, 4096, &len);
    if (t != NULL)
        nt_config_parse(t, len, serial, &g_cfg);
    free(t);
    g_ov->position = g_cfg.position;
    g_ov->timing.hold_us = g_cfg.duration_s * 1000u * 1000u;
}

int nt_ach_lang(void)
{
    return g_cfg.lang;
}

int nt_ach_start(int model, nt_overlay_t *ov, const char *dev)
{
    g_dev = dev;
    g_ov = ov;
    g_ram_size = (model == 0) ? NT_PSP_RAM_32MB : NT_PSP_RAM_64MB;
    g_session_id = (uint32_t)(rtc_now() ^ (mono_now() << 7) ^ 0x4E545250u);
    ov->load_icon = load_icon;

    nt_config_defaults(&g_cfg);

    /*
     * Heap: 256 KB na PSP-1000 e 1 MB nos outros, o máximo da seção 2. Os
     * conjuntos grandes do catálogo (até 761 KB de texto) precisam do 1 MB
     * para o rcheevos (D-039).
     */
    unsigned heap = (model == 0) ? 256u * 1024u : 1024u * 1024u;
    int heap_part = 0, err9 = 0;
    int herr = nt_heap_init(model, &heap, &heap_part, &err9);
    log_heap(model, herr, heap, heap_part, err9);
    if (herr != 0)
        return 0;
    detect_cheats();

    char serial[NT_SERIAL_MAX];
    if (game_serial(serial) != 0) {
        logs("rc: serial do jogo nao encontrado; plugin dormente", NULL);
        return 0;
    }
    logs("rc: jogo ", serial);
    load_config(serial);
    if (g_cfg.game_off) {
        logs("rc: jogo desligado no config.ini; plugin dormente", NULL);
        return 0;
    }

    char p[128];
    size_t len = 0;
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/index.dat", NULL);
    char *index = read_all(p, 64 * 1024, &len);
    char set_file[NT_SET_FILE_MAX];
    int found = index != NULL ? nt_index_lookup(index, len, serial, &g_game_id, set_file) : -1;
    if (index == NULL)
        logs("rc: index.dat ausente ou ilegivel", NULL);
    else if (found != 0)
        logs("rc: serial fora do index.dat", NULL);
    free(index);
    if (found != 0 && identify_by_hash(serial, &g_game_id, set_file) != 0) {
        logs("rc: jogo fora do index.dat e do catalogo; plugin dormente", NULL);
        return 0;
    }

    /*
     * .set em fluxo (D-039): primeiro conta as conquistas para dimensionar a
     * tabela, depois carrega. Só uma linha fica na memória de cada vez.
     */
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/sets/", set_file);
    SceUID sfd = sceIoOpen(p, PSP_O_RDONLY, 0);
    if (sfd < 0) {
        logs("rc: .set nao encontrado: ", p);
        return 0;
    }
    size_t line_cap = (model == 0) ? 32u * 1024u : 64u * 1024u;
    char *line = malloc(line_cap);
    nt_set_stats_t st;
    uint32_t cap = 0;
    if (line != NULL && nt_set_parse_stream(read_fd, &sfd, line, line_cap, NULL, NULL, NULL, &st) == 0)
        cap = st.achievements;
    if (cap == 0 || cap > NT_ACH_CAP_LIMIT) {
        logu("rc: quantidade de conquistas invalida ou .set ilegivel: ", cap, NULL);
        sceIoClose(sfd);
        free(line);
        return 0;
    }

    /* Já obtidas: TROPHY.BIN (save data) e journal.bin. */
    uint32_t *earned = malloc(cap * sizeof(uint32_t));
    nt_ach_info_t *achs = malloc(cap * sizeof(nt_ach_info_t));
    void *rt = calloc(1, nt_ach_runtime_size());
    if (earned == NULL || achs == NULL || rt == NULL) {
        logs("rc: sem memoria para o conjunto; plugin dormente", NULL);
        sceIoClose(sfd);
        free(line); free(earned); free(achs); free(rt);
        return 0;
    }
    uint32_t n_earned = 0;
    int platinum = 0;
    size_t tl = 0, jl = 0;
    path(p, sizeof p, g_dev, "/PSP/SAVEDATA/NTRO00001DATA/TROPHY.BIN", NULL);
    char *tb = read_all(p, NT_TROPHY_HEADER_SIZE + 4096u * NT_TROPHY_RECORD_SIZE, &tl);
    path(p, sizeof p, g_dev, "/PSP/COMMON/NTROPHY/journal.bin", NULL);
    char *jb = read_all(p, NT_JOURNAL_READ_LIMIT, &jl);
    n_earned = nt_collect_earned((const uint8_t *)tb, tl, (const uint8_t *)jb, jl,
                                 g_game_id, earned, 0, cap, &platinum);
    free(tb);
    free(jb);

    nt_ach_init(&g_engine, rt, achs, cap, peek, on_unlock, engine_log, NULL);
    nt_ach_set_off(&g_engine, g_cfg.ach_off, g_cfg.n_ach_off);
    int r = -1;
    if (sceIoLseek32(sfd, 0, PSP_SEEK_SET) == 0)
        r = nt_ach_load_stream(&g_engine, read_fd, &sfd, line, line_cap, earned, n_earned, platinum);
    sceIoClose(sfd);
    free(line);     /* o rcheevos guardou o que precisava */
    free(earned);
    if (r != 0)
        return 0;

    unsigned used, peak, fails;
    nt_heap_stats(&used, &peak, &fails);
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, "rc: conjunto ");
    nt_line_uint(&l, g_engine.game.game_id);
    nt_line_str(&l, " (");
    nt_line_str(&l, g_engine.game.title);
    nt_line_str(&l, "), conquistas ");
    nt_line_uint(&l, g_engine.stats.loaded);
    nt_line_str(&l, ", ja obtidas ");
    nt_line_uint(&l, g_engine.stats.already);
    nt_line_str(&l, ", ativas ");
    nt_line_uint(&l, g_engine.stats.active);
    nt_line_str(&l, ", recusadas ");
    nt_line_uint(&l, g_engine.stats.rejected);
    nt_line_str(&l, ", desligadas ");
    nt_line_uint(&l, g_engine.stats.user_off);
    nt_line_str(&l, ", longas demais ");
    nt_line_uint(&l, g_engine.stats.too_long);
    nt_line_str(&l, ", heap ");
    nt_line_uint(&l, used / 1024);
    nt_line_str(&l, " KB (pico ");
    nt_line_uint(&l, peak / 1024);
    nt_line_str(&l, " KB)");
    nt_log_write(&l);

    g_active = g_engine.stats.active > 0;
    if (!g_active)
        logs("rc: nada a avaliar neste jogo", NULL);
    g_eval_last_log = sceKernelGetSystemTimeLow();
    g_eval_from = g_eval_last_log + NT_EVAL_WARMUP_US;
    g_warm = 0;
    return g_active;
}

void nt_ach_tick(void)
{
    if (!g_active)
        return;
    if (!g_warm) {
        if ((int32_t)(sceKernelGetSystemTimeLow() - g_eval_from) < 0)
            return;
        g_warm = 1;
        logs("rc: avaliacao iniciada", NULL);
    }
    if (g_eval_thid < 0)
        g_eval_thid = sceKernelGetThreadId();
    SceKernelThreadRunStatus s0, s1;
    s0.size = s1.size = sizeof s0;
    int ok = sceKernelReferThreadRunStatus(g_eval_thid, &s0) == 0;
    g_unlocked_now = 0;
    uint32_t t0 = sceKernelGetSystemTimeLow();
    nt_ach_frame(&g_engine);
    uint32_t dt = sceKernelGetSystemTimeLow() - t0;
    ok = ok && sceKernelReferThreadRunStatus(g_eval_thid, &s1) == 0;
    g_eval_frames++;
    g_eval_sum += dt;
    if (dt > g_eval_max)
        g_eval_max = dt;
    if (g_unlocked_now) {
        g_unlock_frames++;
        if (dt > g_unlock_max)
            g_unlock_max = dt;
    } else if (ok && s0.intrPreemptCount == s1.intrPreemptCount
               && s0.threadPreemptCount == s1.threadPreemptCount) {
        g_pure_frames++;
        g_pure_sum += dt;
        if (dt > g_pure_max)
            g_pure_max = dt;
    }
}

void nt_ach_log_periodic(void)
{
    if (!g_active)
        return;
    uint32_t now = sceKernelGetSystemTimeLow();
    if (now - g_eval_last_log < 60u * 1000u * 1000u)
        return;
    uint32_t got, total;
    nt_ach_progress(&g_engine, &got, &total);
    nt_line_t l;
    nt_line_start(&l);
    nt_line_str(&l, "rc: 60 s, quadros ");
    nt_line_uint(&l, g_eval_frames);
    nt_line_str(&l, ", media ");
    nt_line_uint(&l, g_eval_frames ? g_eval_sum / g_eval_frames : 0);
    nt_line_str(&l, " us, max ");
    nt_line_uint(&l, g_eval_max);
    nt_line_str(&l, " us; sem preempcao ");
    nt_line_uint(&l, g_pure_frames);
    nt_line_str(&l, " quadros, media ");
    nt_line_uint(&l, g_pure_frames ? g_pure_sum / g_pure_frames : 0);
    nt_line_str(&l, " us, max ");
    nt_line_uint(&l, g_pure_max);
    nt_line_str(&l, " us; com desbloqueio ");
    nt_line_uint(&l, g_unlock_frames);
    nt_line_str(&l, ", max ");
    nt_line_uint(&l, g_unlock_max);
    nt_line_str(&l, " us; progresso ");
    nt_line_uint(&l, got);
    nt_line_str(&l, "/");
    nt_line_uint(&l, total);
    nt_log_write(&l);
    g_eval_frames = g_eval_sum = g_eval_max = 0;
    g_pure_frames = g_pure_sum = g_pure_max = 0;
    g_unlock_frames = g_unlock_max = 0;
    g_eval_last_log = now;
}
