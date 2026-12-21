/*
 * fmod para o rcheevos no PSP (sem libm no plugin de kernel). Usado só no
 * operador de módulo com valores de ponto flutuante (rcheevos
 * src/rcheevos/operand.c e value.c).
 */
double fmod(double x, double y);

double fmod(double x, double y)
{
    if (y == 0.0 || x != x || y != y)
        return 0.0 / 0.0;
    double ay = y < 0 ? -y : y;
    double ax = x < 0 ? -x : x;
    if (ax < ay)
        return x;
    /* Quociente truncado; os valores do RA cabem com folga em 2^53. */
    double q = ax / ay;
    if (q >= 9007199254740992.0)
        return 0.0;
    long long iq = (long long)q;
    double r = ax - (double)iq * ay;
    if (r >= ay) r -= ay;
    if (r < 0) r += ay;
    return x < 0 ? -r : r;
}
