/* Alvo do libFuzzer para nt_journal_scan e nt_merge_journal. */
#include <stddef.h>
#include <stdint.h>

#include "nt/nt_store.h"

static nt_trophy_rec_t recs[512];

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    nt_trophy_set_t set = { recs, 0, 512 };
    nt_merge_journal(&set, data, size);
    uint32_t before = set.count;
    nt_merge_stats_t st = nt_merge_journal(&set, data, size);
    if (st.added != 0 || set.count != before)
        __builtin_trap();   /* incorporação precisa ser idempotente */
    return 0;
}
