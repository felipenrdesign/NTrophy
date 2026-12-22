/*
 * Referências (pspsdk 9ca69fab):
 *  - sceIoOpen/Write/Close/Mkdir: src/user/pspiofilemgr.h:64,142,86,228,
 *    import IoFileMgrForKernel (src/kernel/IoFileMgrForKernel.S:36,51,27,87)
 *  - sceIoLseek32: src/user/pspiofilemgr.h:199, IoFileMgrForKernel 0x68963324
 *    (src/kernel/IoFileMgrForKernel.S:63)
 *  - PSP_O_*, PSP_SEEK_END: src/user/pspiofilemgr_fcntl.h:19-31
 */
#include "nt_log.h"

#include <pspiofilemgr.h>

/* Modelo 4 = PSP Go (05g), conforme sceKernelGetModel. */
#define NT_MODEL_GO 4

static char g_path[64];
static int g_ok;
static const char *g_dev = "ms0:";

const char *nt_log_dev(void)
{
    return g_dev;
}

void nt_line_start(nt_line_t *l)
{
    l->len = 0;
    l->buf[0] = '\0';
}

void nt_line_str(nt_line_t *l, const char *s)
{
    while (*s != '\0' && l->len < (int)sizeof l->buf - 3)
        l->buf[l->len++] = *s++;
    l->buf[l->len] = '\0';
}

void nt_line_uint(nt_line_t *l, uint32_t v)
{
    char tmp[11];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v != 0 && n < 10);
    while (n > 0 && l->len < (int)sizeof l->buf - 3)
        l->buf[l->len++] = tmp[--n];
    l->buf[l->len] = '\0';
}

void nt_line_hex(nt_line_t *l, uint32_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    nt_line_str(l, "0x");
    for (int i = 7; i >= 0 && l->len < (int)sizeof l->buf - 3; i--)
        l->buf[l->len++] = hex[(v >> (i * 4)) & 0xFu];
    l->buf[l->len] = '\0';
}

static int build_path(const char *dev)
{
    static const char *const dirs[] = { "/PSP", "/PSP/COMMON", "/PSP/COMMON/NTROPHY" };
    int i = 0;
    for (int j = 0; j < 3; j++) {
        const char *d = dirs[j];
        i = 0;
        while (dev[i] != '\0') { g_path[i] = dev[i]; i++; }
        while (*d != '\0') g_path[i++] = *d++;
        g_path[i] = '\0';
        sceIoMkdir(g_path, 0777);   /* erro esperado se já existir */
    }
    const char *f = "/ntrophy.log";
    while (*f != '\0') g_path[i++] = *f++;
    g_path[i] = '\0';

    SceUID fd = sceIoOpen(g_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0)
        return -1;
    int size = sceIoLseek32(fd, 0, PSP_SEEK_END);
    sceIoClose(fd);
    if (size > NT_LOG_MAX_BYTES) {
        fd = sceIoOpen(g_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
        if (fd >= 0)
            sceIoClose(fd);
    }
    return 0;
}

int nt_log_open(int model)
{
    const char *first = (model == NT_MODEL_GO) ? "ef0:" : "ms0:";
    const char *second = (model == NT_MODEL_GO) ? "ms0:" : "ef0:";
    if (build_path(first) == 0) {
        g_dev = first;
        g_ok = 1;
    } else if (build_path(second) == 0) {
        g_dev = second;
        g_ok = 1;
    }
    return g_ok ? 0 : -1;
}

void nt_log_write(nt_line_t *l)
{
    if (!g_ok)
        return;
    l->buf[l->len++] = '\r';
    l->buf[l->len++] = '\n';
    SceUID fd = sceIoOpen(g_path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0)
        return;
    sceIoWrite(fd, l->buf, (SceSize)l->len);
    sceIoClose(fd);
    l->len -= 2;
    l->buf[l->len] = '\0';
}
