/* rc_alloc.h - Heap do plugin (malloc e companhia para o rcheevos). */
#ifndef NT_PLUGIN_RC_ALLOC_H
#define NT_PLUGIN_RC_ALLOC_H

/* Menor heap aceito: cobre o pico de 70 KB medido no M3. */
#define NT_HEAP_MIN (128u * 1024u)

/*
 * Cria o heap na partição do kernel. Tenta *size e depois metades até
 * NT_HEAP_MIN; em *size fica o tamanho obtido. Retorna 0 ou o último erro.
 */
int nt_heap_init(unsigned *size);

/* Maior bloco livre e total livre de uma partição, em bytes. */
void nt_heap_free_mem(int partition, unsigned *max_block, unsigned *total);

/* Bytes em uso, pico e alocações que falharam. */
void nt_heap_stats(unsigned *used, unsigned *peak, unsigned *fails);

#endif /* NT_PLUGIN_RC_ALLOC_H */
