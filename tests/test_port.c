/* Substitutos de libc usados pelo rcheevos no PSP (core/port), testados no host. */
#include <math.h>
#include <ctype.h>

#define fmod nt_port_fmod
#include "../core/port/rc_psp_port.c"
#undef fmod

#include "nt_test.h"

/* As macros de ctype do port, com nomes próprios para comparar com a libc. */
#define P_isdigit(c)  ((unsigned)((c) - '0') < 10u)
#define P_isalpha(c)  ((unsigned)(((c) | 0x20) - 'a') < 26u)
#define P_isalnum(c)  (P_isdigit(c) || P_isalpha(c))
#define P_isspace(c)  ((c) == ' ' || (unsigned)((c) - '\t') < 5u)
#define P_isxdigit(c) (P_isdigit(c) || (unsigned)(((c) | 0x20) - 'a') < 6u)

int main(void)
{
    const double cases[][2] = {
        { 10, 3 }, { -10, 3 }, { 10, -3 }, { 5.5, 2 }, { 1e15 + 7, 10 },
        { 0.25, 0.1 }, { 3, 10 }, { 0, 5 }, { 123456789.0, 1000.0 } };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        double a = nt_port_fmod(cases[i][0], cases[i][1]);
        double b = fmod(cases[i][0], cases[i][1]);
        NT_CHECK(fabs(a - b) < 1e-9);
    }
    NT_CHECK(nt_port_fmod(1, 0) != nt_port_fmod(1, 0));   /* NaN */

    /* Iguais à libc em ASCII (o rcheevos só passa unsigned char). */
    for (int c = 0; c < 256; c++) {
        NT_CHECK(!!P_isdigit(c) == !!(c < 128 && isdigit(c)));
        NT_CHECK(!!P_isalpha(c) == !!(c < 128 && isalpha(c)));
        NT_CHECK(!!P_isalnum(c) == !!(c < 128 && isalnum(c)));
        NT_CHECK(!!P_isspace(c) == !!(c < 128 && isspace(c)));
        NT_CHECK(!!P_isxdigit(c) == !!(c < 128 && isxdigit(c)));
    }
    return NT_TEST_RESULT();
}
