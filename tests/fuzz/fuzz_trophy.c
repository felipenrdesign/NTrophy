/* Alvo do libFuzzer para nt_trophy_decode. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "nt/nt_trophy.h"

static nt_trophy_rec_t out[NT_TROPHY_MAX_RECORDS];
static uint8_t again[NT_TROPHY_HEADER_SIZE + NT_TROPHY_MAX_RECORDS * NT_TROPHY_RECORD_SIZE];

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint32_t count = 0;
    if (nt_trophy_decode(data, size, out, NT_TROPHY_MAX_RECORDS, &count) == NT_OK) {
        long n = nt_trophy_encode(out, count, again, sizeof again);
        if (n != (long)size || memcmp(again, data, size) != 0)
            __builtin_trap();
    }
    return 0;
}
