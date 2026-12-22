/* rc_alloc.h - Heap do plugin (malloc e companhia para o rcheevos). */
#ifndef NT_PLUGIN_RC_ALLOC_H
#define NT_PLUGIN_RC_ALLOC_H

/* Menor heap aceito: cobre o pico de 70 KB medido no M3. */
#define NT_HEAP_MIN (128u * 1024u)

/* Partições usadas (pspsdk src/user/pspsysmem.h; ARK-4 core/compat/psp). */
#define NT_HEAP_PART_KERNEL 1
#define NT_HEAP_PART_EXTRA  9

/*
 * Cria o heap: na partição 9 (fora da PSP-1000) e, se falhar, na partição do
 * kernel. Em cada uma tenta *size e depois metades até NT_HEAP_MIN. Saídas:
 * *size com o tamanho obtido, *partition com a partição usada e *err9 com o
 * erro da partição 9 (0 se nem tentou). Retorna 0 ou o último erro.
 */
int nt_heap_init(int model, unsigned *size, int *partition, int *err9);

/* Maior bloco livre e total livre de uma partição, em bytes. */
void nt_heap_free_mem(int partition, unsigned *max_block, unsigned *total);

/* Bytes em uso, pico e alocações que falharam. */
void nt_heap_stats(unsigned *used, unsigned *peak, unsigned *fails);

#endif /* NT_PLUGIN_RC_ALLOC_H */
