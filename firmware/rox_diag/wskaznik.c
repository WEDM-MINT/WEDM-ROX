/* wskaznik.c - opis w wskaznik.h. */
#include "wskaznik.h"

int wsk_licz(const krz_t *k, int x0, int x1, int cx, int y0, wsk_prost_t *out, int max)
{
    static const int8_t kol[5] = { 0, 1, -1, 2, -2 };          /* kolejnosc wyboru wierszy: srodek, potem na zewnatrz */
    static const uint8_t wys[5] = { 2, 2, 3, 2, 2 };            /* wysokosc paska wg miejsca (-2..2) */
    int np = k->np, n = 0;
    if (np <= 0 || max <= 0) return 0;
    bool uzyty[KRZ_MAXP] = { false };
    int wiersz[5] = { -1, -1, -1, -1, -1 };                     /* miejsce -2..2 -> numer wiersza */
    for (int i = 0; i < 5; i++) {
        int d = kol[i], w = k->akt + d;
        if (w < 0 || w >= np) continue;                         /* wiersze bez zapetlenia - poza brzegiem pusto */
        if (uzyty[w]) continue;
        uzyty[w] = true; wiersz[d + 2] = w;
    }
    int y = y0;
    for (int m = 0; m < 5; m++) {
        int w = wiersz[m];
        if (w >= 0) {
            const krz_poziom_t *p = &k->p[w];
            int wyb = k->wyb[w] < p->n ? k->wyb[w] : 0;
            for (int f = 0; f < p->n && n < max; f++) {
                int x = cx - WSK_PW / 2 + (f - wyb) * WSK_KROK;
                if (x < x0 || x + WSK_PW > x1) continue;        /* poza oknem - bez zawijania */
                out[n++] = (wsk_prost_t){ .x = (int16_t)x, .y = (int16_t)y, .w = WSK_PW, .h = wys[m],
                    .odl = (uint8_t)(m < 2 ? 2 - m : m - 2), .wyb = f == wyb, .fun = p->f[f], .wiersz = (uint8_t)w };
            }
        }
        y += wys[m] + 1;
    }
    return n;
}
