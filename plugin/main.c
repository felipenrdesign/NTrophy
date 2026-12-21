/*
 * NTrophy - plugin de kernel (marco M0).
 *
 * Nesta fase o plugin só prova que carrega: o module_start cria uma thread de
 * baixa prioridade que grava uma linha em PSP/COMMON/NTROPHY/ntrophy.log e
 * termina. Não há hook nem leitura de RAM. Ver docs/TESTE_M0.md.
 *
 * Referências (pspsdk, commit 9ca69fab, e ARK-4, commit 7c03c373):
 *  - PSP_MODULE_INFO, PSP_MODULE_KERNEL:  src/user/pspmoduleinfo.h:43,49
 *  - sceKernelCreateThread:               src/user/pspthreadman.h:164
 *      import ThreadManForKernel 0x446D8DE6 (src/kernel/ThreadManForKernel.S:321)
 *  - sceKernelStartThread:                src/user/pspthreadman.h:183, NID 0xF475845D
 *  - sceKernelDelayThread:                src/user/pspthreadman.h:318, NID 0xCEADEB47
 *  - sceKernelExitDeleteThread:           src/user/pspthreadman.h:197, NID 0x809CE29B
 *  - sceIoOpen/Write/Close/Mkdir:         src/user/pspiofilemgr.h:64,142,86,228
 *      import IoFileMgrForKernel (src/kernel/IoFileMgrForKernel.S:36,51,27,87)
 *  - PSP_O_WRONLY/APPEND/CREAT:           src/user/pspiofilemgr_fcntl.h:19,23,24
 *  - sceKernelGetModel:                   src/kernel/pspsysmem_kernel.h:264
 *      NID 0x6373995D (src/kernel/SysMemForKernel.S:212), remapeado para
 *      0x07C586A1 no 6.60 pelo ARK (ARK-4 core/systemctrl/src/nid_660_data.c:39)
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspthreadman.h>
#include <pspiofilemgr.h>

#include "nt/nt_version.h"

PSP_MODULE_INFO("NTrophy", PSP_MODULE_KERNEL, NT_VERSION_MAJOR, NT_VERSION_MINOR);

/* Número maior = prioridade menor. Jogos costumam usar 0x10 a 0x40. */
#define NT_THREAD_PRIORITY 0x60
#define NT_THREAD_STACK    0x2000

/* Modelos conforme sceKernelGetModel: 4 = PSP Go (05g). */
#define NT_MODEL_GO 4

static int nt_strlen(const char *s)
{
    int n = 0;
    while (s[n] != '\0')
        n++;
    return n;
}

/* Grava a linha de carregamento em <dev>/PSP/COMMON/NTROPHY/ntrophy.log. */
static int nt_write_boot_line(const char *dev, int model)
{
    char path[64];
    char line[80];
    int i = 0, j;

    /* Monta os caminhos sem libc (o plugin não usa libc de usuário). */
    static const char *const dirs[] = { "/PSP", "/PSP/COMMON", "/PSP/COMMON/NTROPHY" };
    for (j = 0; j < 3; j++) {
        const char *d = dirs[j];
        i = 0;
        while (dev[i] != '\0') { path[i] = dev[i]; i++; }
        while (*d != '\0') path[i++] = *d++;
        path[i] = '\0';
        sceIoMkdir(path, 0777);   /* erro esperado se já existir */
    }
    {
        const char *f = "/ntrophy.log";
        while (*f != '\0') path[i++] = *f++;
        path[i] = '\0';
    }

    /* "NTrophy 0.0.1 M0 carregado, modelo 03g\r\n" */
    {
        static const char *const parts[] = { "NTrophy ", NT_VERSION_STRING, " ", NT_MILESTONE,
                                " carregado, modelo " };
        int k, n = 0, code = model + 1;
        for (k = 0; k < 5; k++) {
            const char *p = parts[k];
            while (*p != '\0') line[n++] = *p++;
        }
        if (code < 0 || code > 99) code = 0;
        line[n++] = (char)('0' + code / 10);
        line[n++] = (char)('0' + code % 10);
        line[n++] = 'g';
        line[n++] = '\r';
        line[n++] = '\n';
        line[n] = '\0';
    }

    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0)
        return fd;
    int len = nt_strlen(line);
    int w = sceIoWrite(fd, line, len);
    sceIoClose(fd);
    return (w == len) ? 0 : -1;
}

static int nt_main(SceSize args, void *argp)
{
    (void)args;
    (void)argp;

    /* Dá tempo ao jogo de terminar de iniciar antes de tocar no Memory Stick. */
    sceKernelDelayThread(2 * 1000 * 1000);

    int model = sceKernelGetModel();
    const char *first = (model == NT_MODEL_GO) ? "ef0:" : "ms0:";
    const char *second = (model == NT_MODEL_GO) ? "ms0:" : "ef0:";

    /* Falha aqui é silenciosa: o plugin nunca atrapalha o jogo. */
    if (nt_write_boot_line(first, model) < 0)
        nt_write_boot_line(second, model);

    sceKernelExitDeleteThread(0);
    return 0;
}

int module_start(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    SceUID th = sceKernelCreateThread("ntrophy", nt_main, NT_THREAD_PRIORITY,
                                      NT_THREAD_STACK, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);
    return 0;
}

int module_stop(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    return 0;
}
