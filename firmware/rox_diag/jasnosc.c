/* jasnosc.c - opis w jasnosc.h */
#include "jasnosc.h"

int jas_krzywa(int32_t f, int przes)
{
    float y = f < 2000 ? 0.0003f * (float)f + 0.0254f : 0.00005f * (float)f + 0.4907f;
    int p = (int)(100.0f * y) + przes;
    if (p < 3) return 3;
    if (p > 100) return 100;
    return p;
}

void jas_pomiar(jas_t *s, uint32_t surowe)
{
    int32_t x = (int32_t)(surowe / 10u);
    /* pierwszy pomiar nie ustawia s->jas - zaczynamy od jasnosci, ktora juz swieci
     * (wpisuje ja wolajacy), i schodzimy plynnie. Wczesniej jas = cel bez zmiany PWM dawalo
     * skok z 60 % na 4 % przy pierwszej zmianie swiatla. */
    if (!s->have) { s->f = x; s->have = true; if (!s->jas) s->jas = jas_krzywa(x, s->przes); }
    else s->f = s->f + (x - s->f) / 2;
    s->cel = jas_krzywa(s->f, s->przes);
}

bool jas_krok(jas_t *s, uint32_t now)
{
    if (!s->have || s->jas == s->cel) return false;
    if (now - s->t_krok < (s->jas >= 26 ? 10u : 30u)) return false;
    s->t_krok = now;
    s->jas += s->cel > s->jas ? 1 : -1;
    return true;
}
