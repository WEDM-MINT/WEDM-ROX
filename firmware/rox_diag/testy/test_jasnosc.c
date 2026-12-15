/* Testy automatycznej jasnosci na PC. */
#include <stdio.h>
#include "../jasnosc.h"
static int bl;
#define OK(w, ...) do { if (!(w)) { printf("BLAD %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); bl++; } } while (0)
int main(void)
{
    OK(jas_krzywa(7, 0) == 3, "ciemno -> minimum 3 %% (%d)", jas_krzywa(7, 0));
    OK(jas_krzywa(1120, 0) == 36, "F 1120 -> 36 %% (%d)", jas_krzywa(1120, 0));
    OK(jas_krzywa(2000, 0) == 59, "F 2000 -> 59 %% (%d)", jas_krzywa(2000, 0));
    OK(jas_krzywa(20000, 0) == 100, "slonce -> 100 %%");
    OK(jas_krzywa(1120, -40) == 3 && jas_krzywa(1120, 20) == 56, "przesuniecie z ustawien");
    int p = 0;
    for (int32_t f = 0; f < 15000; f += 13) { int v = jas_krzywa(f, 0); OK(v >= p || (f >= 2000 && f < 2013), "krzywa rosnie (%d)", (int)f); p = v; }   /* uskok 62 -> 59 %% przy F 2000 */
    jas_t s0 = {0}; s0.jas = 60;
    jas_pomiar(&s0, 80); OK(s0.jas == 60 && s0.cel == 3, "start od jasnosci, ktora swieci");
    OK(jas_krok(&s0, 100) && s0.jas == 59, "potem schodzi plynnie");
    jas_t s = {0};
    jas_pomiar(&s, 80); OK(s.jas == 3 && s.cel == 3, "start bez znanej jasnosci");
    jas_pomiar(&s, 22400); OK(s.f == 1124, "filtr polowkowy (%ld)", (long)s.f);
    uint32_t t = 1000; int n = 0;
    while (jas_krok(&s, t) || s.jas != s.cel) { t += 10; n++; if (n > 10000) break; }
    OK(s.jas == s.cel, "dochodzi do celu");
    printf("jasnosc: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl ? 1 : 0;
}
