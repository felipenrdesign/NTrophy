#include <stdlib.h>
#include <string.h>

#include "nt/nt_platform.h"
#include "nt/nt_version.h"
#include "nt_test.h"

static uint32_t fake_time(void *u) { (void)u; return 1234u; }
static nt_file_t fake_open(void *u, const char *p, uint32_t m) { (void)u; (void)p; (void)m; return 3; }
static int32_t fake_read(void *u, nt_file_t f, void *b, uint32_t n) { (void)u; (void)f; (void)b; (void)n; return 0; }
static int32_t fake_write(void *u, nt_file_t f, const void *b, uint32_t n) { (void)u; (void)f; (void)b; return (int32_t)n; }
static int32_t fake_close(void *u, nt_file_t f) { (void)u; (void)f; return 0; }

int main(void)
{
    nt_platform_t p;
    memset(&p, 0, sizeof p);

    NT_CHECK(!nt_platform_valid(NULL));
    NT_CHECK(!nt_platform_valid(&p));          /* ABI zerada */

    p.abi = NT_PLATFORM_ABI;
    NT_CHECK(!nt_platform_valid(&p));          /* faltam callbacks */

    p.time_us = fake_time;
    p.file_open = fake_open;
    p.file_read = fake_read;
    p.file_write = fake_write;
    p.file_close = fake_close;
    NT_CHECK(nt_platform_valid(&p));           /* opcionais podem ser NULL */

    p.abi = NT_PLATFORM_ABI + 1;
    NT_CHECK(!nt_platform_valid(&p));          /* ABI diferente */

    NT_CHECK(strcmp(NT_VERSION_STRING, "0.0.1") == 0);

    return NT_TEST_RESULT();
}
