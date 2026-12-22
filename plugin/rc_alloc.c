/*
 * malloc, calloc, realloc e free para o rcheevos no plugin de kernel, sobre
 * um heap próprio (docs/DECISOES.md, D-029). Só a thread principal do plugin
 * aloca, e nunca no hook de vídeo.
 *
 * Referências (pspsdk 9ca69fab, ARK-4 7c03c373):
 *  - sceKernelCreateHeap(partição, tamanho, atributo, nome): pspsdk
 *    src/kernel/pspsysmem_kernel.h:182; SysMemForKernel 0x1C1FBFE7
 *    (src/kernel/SysMemForKernel.S:11), remapeado no 6.60 pelo ARK
 *    (core/systemctrl/src/nid_660_data.c:31). Mesmo uso, com atributo 1, no
 *    ARK-4 core/inferno/isoread.c:456.
 *  - sceKernelAllocHeapMemory: pspsysmem_kernel.h:192, 0x636C953B
 *    (nid_660_data.c:28)
 *  - sceKernelFreeHeapMemory: pspsysmem_kernel.h:202, 0x7B749390
 *    (nid_660_data.c:30)
 *  - sceKernelPartitionMaxFreeMemSize e sceKernelPartitionTotalFreeMemSize:
 *    pspsysmem_kernel.h:144,135; SysMemForKernel 0xE6581468 e 0x9697CD32
 *    (SysMemForKernel.S:44,47), remapeados no 6.60 (nid_660_data.c:33,34)
 *  - PSP_MEMORY_PARTITION_KERNEL = 1: src/user/pspsysmem.h
 */
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <stddef.h>
#include <string.h>

#include "rc_alloc.h"

static SceUID g_heap = -1;
static size_t g_used, g_peak, g_fails;

/* Cabeçalho de 16 bytes antes de cada bloco: tamanho pedido (para realloc). */
#define HDR 16u

/* Tenta size e depois metades até NT_HEAP_MIN numa partição. */
static int try_partition(int partition, unsigned *size)
{
    int err = -1;
    for (unsigned s = *size; s >= NT_HEAP_MIN; s /= 2) {
        g_heap = sceKernelCreateHeap(partition, s, 1, "ntrophy_heap");
        if (g_heap >= 0) {
            *size = s;
            return 0;
        }
        err = (int)g_heap;
    }
    return err;
}

int nt_heap_init(int model, unsigned *size, int *partition, int *err9)
{
    /*
     * A partição do kernel não teve 512 KB livres durante o jogo no PSP-3000
     * (relato de 22/12/2026). Do PSP-2000 em diante, o heap vai primeiro
     * para a partição 9, a memória extra onde o ARK põe o cache de ISO
     * (ARK-4 core/compat/psp/syspatch.c:237). Ela fica vazia quando o jogo
     * usa memória alta, e por isso a partição do kernel continua como
     * alternativa. Na PSP-1000 só existe a partição do kernel
     * (docs/DECISOES.md, D-037).
     */
    unsigned want = *size;
    *err9 = 0;
    if (model != 0) {
        *err9 = try_partition(NT_HEAP_PART_EXTRA, size);
        if (*err9 == 0) {
            *partition = NT_HEAP_PART_EXTRA;
            return 0;
        }
        *size = want;
    }
    *partition = NT_HEAP_PART_KERNEL;
    return try_partition(NT_HEAP_PART_KERNEL, size);
}

void nt_heap_free_mem(int partition, unsigned *max_block, unsigned *total)
{
    *max_block = (unsigned)sceKernelPartitionMaxFreeMemSize(partition);
    *total = (unsigned)sceKernelPartitionTotalFreeMemSize(partition);
}

void nt_heap_stats(unsigned *used, unsigned *peak, unsigned *fails)
{
    *used = (unsigned)g_used;
    *peak = (unsigned)g_peak;
    *fails = (unsigned)g_fails;
}

void *malloc(size_t size)
{
    if (g_heap < 0 || size == 0 || size > 0x00FFFFFFu)
        return NULL;
    unsigned char *p = sceKernelAllocHeapMemory(g_heap, (SceSize)(size + HDR));
    if (p == NULL) {
        g_fails++;
        return NULL;
    }
    *(size_t *)p = size;
    g_used += size;
    if (g_used > g_peak)
        g_peak = g_used;
    return p + HDR;
}

void free(void *ptr)
{
    if (ptr == NULL || g_heap < 0)
        return;
    unsigned char *p = (unsigned char *)ptr - HDR;
    g_used -= *(size_t *)p;
    sceKernelFreeHeapMemory(g_heap, p);
}

void *calloc(size_t n, size_t size)
{
    if (size != 0 && n > (size_t)-1 / size)
        return NULL;
    void *p = malloc(n * size);
    if (p != NULL)
        memset(p, 0, n * size);
    return p;
}

void *realloc(void *ptr, size_t size)
{
    if (ptr == NULL)
        return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    size_t old = *(size_t *)((unsigned char *)ptr - HDR);
    if (size <= old)
        return ptr;
    void *n = malloc(size);
    if (n == NULL)
        return NULL;
    memcpy(n, ptr, old);
    free(ptr);
    return n;
}
