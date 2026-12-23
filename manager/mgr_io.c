/*
 * E/S do gerenciador: nt_platform_t sobre sceIo, leitura de arquivos inteiros
 * e varredura de PSP/SAVEDATA.
 *
 * Referências (pspsdk 9ca69fab):
 *  - sceIoOpen/Read/Write/Close/Lseek32/Rename/Remove/Mkdir:
 *    src/user/pspiofilemgr.h:64-253
 *  - sceIoDopen/Dread/Dclose: src/user/pspiofilemgr.h:268,283,291;
 *    SceIoDirent em src/user/pspiofilemgr_dirent.h:37-45; FIO_S_ISDIR em
 *    src/user/pspiofilemgr_stat.h:74
 *  - sceKernelGetSystemTimeLow: src/user/pspthreadman.h:1605
 */
#include "mgr.h"

#include <pspiofilemgr.h>
#include <pspthreadman.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "nt/nt_sfo.h"

/* ---------------------------------------------------------- nt_platform */

static uint32_t p_time(void *u) { (void)u; return sceKernelGetSystemTimeLow(); }

static nt_file_t p_open(void *u, const char *path, uint32_t mode)
{
    (void)u;
    int flags = 0;
    if ((mode & NT_FILE_READ) && (mode & (NT_FILE_WRITE | NT_FILE_APPEND))) flags = PSP_O_RDWR;
    else if (mode & (NT_FILE_WRITE | NT_FILE_APPEND)) flags = PSP_O_WRONLY;
    else flags = PSP_O_RDONLY;
    if (mode & NT_FILE_CREATE) flags |= PSP_O_CREAT;
    if (mode & NT_FILE_TRUNC) flags |= PSP_O_TRUNC;
    if (mode & NT_FILE_APPEND) flags |= PSP_O_APPEND;
    return sceIoOpen(path, flags, 0777);
}

static int32_t p_read(void *u, nt_file_t f, void *b, uint32_t n) { (void)u; return sceIoRead(f, b, n); }
static int32_t p_write(void *u, nt_file_t f, const void *b, uint32_t n) { (void)u; return sceIoWrite(f, b, n); }
static int32_t p_close(void *u, nt_file_t f) { (void)u; return sceIoClose(f); }
static int32_t p_rename(void *u, const char *a, const char *b) { (void)u; return sceIoRename(a, b); }
static int32_t p_remove(void *u, const char *p) { (void)u; return sceIoRemove(p); }
static void *p_alloc(void *u, size_t n) { (void)u; return malloc(n); }
static void p_free(void *u, void *p) { (void)u; free(p); }

void mgr_platform(nt_platform_t *p)
{
    memset(p, 0, sizeof *p);
    p->abi = NT_PLATFORM_ABI;
    p->time_us = p_time;
    p->file_open = p_open;
    p->file_read = p_read;
    p->file_write = p_write;
    p->file_close = p_close;
    p->file_rename = p_rename;
    p->file_remove = p_remove;
    p->mem_alloc = p_alloc;
    p->mem_free = p_free;
}

/* ------------------------------------------------------------- arquivos */

void mgr_path(char *out, size_t cap, const char *dev, const char *rest)
{
    size_t n = 0;
    for (const char *s = dev; *s && n + 1 < cap; s++) out[n++] = *s;
    for (const char *s = rest; *s && n + 1 < cap; s++) out[n++] = *s;
    out[n] = '\0';
}

char *mgr_read_file(const char *path, size_t limit, size_t *len)
{
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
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

int mgr_write_file(const char *path, const void *data, size_t len)
{
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0)
        return -1;
    int w = sceIoWrite(fd, data, (SceSize)len);
    sceIoClose(fd);
    return w == (int)len ? 0 : -1;
}

void mgr_mkdirs(const char *dev)
{
    static const char *const dirs[] = {
        "/PSP", "/PSP/COMMON", "/PSP/COMMON/NTROPHY", "/PSP/COMMON/NTROPHY/sets",
        "/PSP/COMMON/NTROPHY/icons", "/PSP/SAVEDATA", "/PSP/SAVEDATA/NTRO00001DATA"
    };
    char p[96];
    for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        mgr_path(p, sizeof p, dev, dirs[i]);
        sceIoMkdir(p, 0777);
    }
}

/* ------------------------------------------------------------ varredura */

static SceUID g_log = -1;

static void log_str(const char *s)
{
    if (g_log >= 0)
        sceIoWrite(g_log, s, strlen(s));
}

static void log_int(int v)
{
    char b[12];
    int n = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    if (v < 0) log_str("-");
    do { b[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    char r[12];
    for (int i = 0; i < n; i++) r[i] = b[n - 1 - i];
    r[n] = '\0';
    log_str(r);
}

static void log_hex(unsigned v)
{
    char b[11] = "0x";
    for (int i = 0; i < 8; i++)
        b[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 0xF];
    b[10] = '\0';
    log_str(b);
}

int mgr_scan_saves(nt_library_t *lib, const char *dev)
{
    char dir[96], lp[96];
    mgr_path(lp, sizeof lp, dev, "/PSP/COMMON/NTROPHY/manager.log");
    g_log = sceIoOpen(lp, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    log_str("varredura de saves\r\n");
    mgr_path(dir, sizeof dir, dev, "/PSP/SAVEDATA");
    SceUID d = sceIoDopen(dir);
    if (d < 0) {
        log_str("  nao abriu ");
        log_str(dir);
        log_str("\r\n");
        if (g_log >= 0) sceIoClose(g_log);
        g_log = -1;
        return -1;
    }
    static SceIoDirent ent;
    int found = 0;
    for (;;) {
        memset(&ent, 0, sizeof ent);
        if (sceIoDread(d, &ent) <= 0)
            break;
        if (!FIO_S_ISDIR(ent.d_stat.st_mode) || ent.d_name[0] == '.')
            continue;
        /* Título do jogo no PARAM.SFO do save. */
        char sfo_path[192], title[NT_SET_TITLE_MAX];
        title[0] = '\0';
        size_t n = 0;
        for (const char *s = dir; *s && n < sizeof sfo_path - 1; s++) sfo_path[n++] = *s;
        sfo_path[n++] = '/';
        for (const char *s = ent.d_name; *s && n < sizeof sfo_path - 12; s++) sfo_path[n++] = *s;
        memcpy(sfo_path + n, "/PARAM.SFO", 11);
        size_t len = 0;
        log_str("  ");
        log_str(ent.d_name);
        SceUID fd = sceIoOpen(sfo_path, PSP_O_RDONLY, 0);
        if (fd < 0) {
            log_str(": PARAM.SFO nao abriu ");
            log_hex((unsigned)fd);
        } else {
            log_str(": PARAM.SFO ");
            log_int(sceIoLseek32(fd, 0, PSP_SEEK_END));
            log_str(" bytes");
            sceIoClose(fd);
        }
        char *sfo = mgr_read_file(sfo_path, NT_SFO_MAX_SIZE, &len);
        if (sfo != NULL) {
            int r = nt_sfo_get_str((const uint8_t *)sfo, len, "TITLE", title, sizeof title);
            log_str(r == 0 ? ", TITLE \"" : ", sem TITLE, magic ");
            if (r == 0) { log_str(title); log_str("\""); }
            else log_hex(len >= 4 ? ((unsigned)(uint8_t)sfo[0] << 24 | (unsigned)(uint8_t)sfo[1] << 16
                                     | (unsigned)(uint8_t)sfo[2] << 8 | (uint8_t)sfo[3]) : 0);
            free(sfo);
        } else {
            log_str(", leitura falhou");
        }
        int gi = nt_lib_add_save(lib, ent.d_name, title);
        log_str(gi >= 0 ? ", jogo reconhecido\r\n" : ", ignorado\r\n");
        if (gi >= 0)
            found++;
    }
    sceIoDclose(d);
    log_str("fim: ");
    log_int(found);
    log_str(" pastas de jogo\r\n");
    if (g_log >= 0) sceIoClose(g_log);
    g_log = -1;
    return found;
}

void mgr_text(char *out, size_t cap, ...)
{
    va_list ap;
    va_start(ap, cap);
    size_t n = 0;
    for (const char *s; (s = va_arg(ap, const char *)) != NULL; )
        for (; *s && n + 1 < cap; s++)
            out[n++] = *s;
    va_end(ap);
    if (cap > 0)
        out[n] = '\0';
}

void mgr_textf(char *out, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(out, cap, fmt, ap);
    va_end(ap);
}
