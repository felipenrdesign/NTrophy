/*
 * NTrophy - gerenciador (marco M0).
 *
 * EBOOT mínimo: mostra versão e modelo e sai com HOME. As telas da seção 10
 * da especificação entram no M4.
 *
 * Referências (pspsdk, commit 9ca69fab):
 *  - PSP_MODULE_INFO, PSP_MAIN_THREAD_ATTR: src/user/pspmoduleinfo.h:49,80
 *  - sceKernelCreateCallback:              src/user/pspthreadman.h:1073
 *  - sceKernelSleepThreadCB:               src/user/pspthreadman.h:250
 *  - sceKernelRegisterExitCallback:        src/user/psploadexec.h:50
 *  - sceKernelExitGame:                    src/user/psploadexec.h:58
 *  - pspDebugScreenInit/Printf:            src/debug/pspdebug.h
 */
#include <pspkernel.h>
#include <pspdebug.h>

#include "nt/nt_version.h"

PSP_MODULE_INFO("NTrophy Manager", PSP_MODULE_USER, NT_VERSION_MAJOR, NT_VERSION_MINOR);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static int exit_callback(int arg1, int arg2, void *common)
{
    (void)arg1;
    (void)arg2;
    (void)common;
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void)
{
    int th = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (th >= 0)
        sceKernelStartThread(th, 0, NULL);
}

int main(void)
{
    setup_callbacks();
    pspDebugScreenInit();
    pspDebugScreenPrintf("NTrophy %s (%s)\n\n", NT_VERSION_STRING, NT_MILESTONE);
    pspDebugScreenPrintf("Gerenciador vazio: o build funciona.\n");
    pspDebugScreenPrintf("Pressione HOME para sair.\n");
    sceKernelSleepThread();
    return 0;
}
