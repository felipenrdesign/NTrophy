/* rc_alloc.h - Heap do plugin (malloc e companhia para o rcheevos). */
#ifndef NT_PLUGIN_RC_ALLOC_H
#define NT_PLUGIN_RC_ALLOC_H

/* Cria o heap na partição do kernel. Retorna 0 ou o erro do sistema. */
int nt_heap_init(unsigned size);

/* Bytes em uso, pico e alocações que falharam. */
void nt_heap_stats(unsigned *used, unsigned *peak, unsigned *fails);

#endif /* NT_PLUGIN_RC_ALLOC_H */
