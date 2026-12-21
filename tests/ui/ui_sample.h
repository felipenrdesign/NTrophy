/* ui_sample.h - Biblioteca de exemplo para o teste e a prévia da interface. */
#ifndef NT_UI_SAMPLE_H
#define NT_UI_SAMPLE_H

#include "nt/nt_ui.h"

/* Monta a biblioteca e os troféus de exemplo e prepara a interface. */
void ui_sample_setup(nt_ui_t *ui, nt_library_t *lib, nt_trophy_rec_t *recs, uint32_t *nrecs);

#endif
