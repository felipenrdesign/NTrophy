#include "nt/nt_platform.h"

int nt_platform_valid(const nt_platform_t *p)
{
    if (p == NULL || p->abi != NT_PLATFORM_ABI)
        return 0;
    return p->time_us != NULL
        && p->file_open != NULL
        && p->file_read != NULL
        && p->file_write != NULL
        && p->file_close != NULL;
}
