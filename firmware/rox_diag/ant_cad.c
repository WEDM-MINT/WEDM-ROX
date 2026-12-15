/* ant_cad.c - patrz ant_cad.h
 *
 * Zasady:
 *  - rpm = obroty * 60 * 1024 / czas zdarzen, zaokraglone (614400 = 60*1024*10, potem (x+5)/10),
 *    liczone co 4 wiadomosci (122) albo co wiadomosc (121);
 *  - wynik idzie przez filtr skokow (cad_filter), sufit 254;
 *  - brak nowych zdarzen = rpm 0, ale filtr trzyma poprzednia wartosc przez 3 odczyty zerowe.
 *  - zawiniecie licznika obrotow liczymy w 16 bitach. */
#include "ant_cad.h"

void cad_init(cad_t *c, uint8_t every, bool gap_check)
{
    c->t = 0; c->n = 0; c->have = false; c->cnt = 0;
    c->every = every ? every : 1;
    c->gap_check = gap_check;
    c->rpm = 0; c->total = 0;
    c->f_rej = 0; c->f_zero = 0; c->f_prev = CAD_NONE;
}

/* Filtr skokow: nw = nowy odczyt,
 * old = dotychczasowa wartosc pokazywana. Zwraca wartosc do pokazania. */
static uint16_t cad_filter(cad_t *c, uint16_t nw, uint16_t old)
{
    if (nw == 0) {
        if (c->f_zero > 2) { c->f_prev = 0; return 0; }              /* 4. zero z rzedu = stoi */
        c->f_zero++;
        if (c->f_prev == CAD_NONE) { c->f_prev = 0; return 0; }     /* nic jeszcze nie bylo */
        return old;                                                  /* trzymamy stara wartosc */
    }
    c->f_zero = 0;
    if (c->f_prev == CAD_NONE) { c->f_prev = nw; return nw; }
    bool jump;
    if (c->f_prev < 50) jump = nw >= 101;                            /* z wolnej na raz > 100 */
    else jump = (int32_t)nw >= c->f_prev + 50;                       /* wzrost o 50 i wiecej naraz */
    if (!jump) { c->f_rej = 0; c->f_prev = nw; return nw; }
    /* skok: dwa razy trzymamy stara wartosc, za trzecim razem uznajemy go za prawdziwy,
     * ale pokazany bedzie dopiero nastepny odczyt */
    if (c->f_rej > 1) { c->f_rej = 0; c->f_prev = nw; }
    else c->f_rej++;
    return old;
}

void cad_update(cad_t *c, uint16_t t, uint16_t n)
{
    if (!c->have) {
        c->t = t; c->n = n; c->have = true; c->cnt = 0;
        return;
    }
    if (c->gap_check && (uint16_t)(t - c->t) >= 4097u) {             /* dluga przerwa: tylko nowa baza */
        c->t = t; c->n = n; c->cnt = 0;
        return;
    }
    if (++c->cnt < c->every) return;
    c->cnt = 0;
    uint16_t dt = (uint16_t)(t - c->t);       /* zawiniecie 16 bit; dt = 0 = brak nowego zdarzenia */
    uint16_t dn = (uint16_t)(n - c->n);
    c->total += dn < 50 ? dn : 0;             /* skok >= 50 obrotow to zaklocenie, nie liczymy do sumy */
    uint16_t raw = 0;
    if (dt && dn) {
        uint64_t v = ((uint64_t)dn * 614400u / dt + 5u) / 10u;
        raw = v > 0xFFFFu ? 0xFFFFu : (uint16_t)v;
    }
    uint16_t r = cad_filter(c, raw, c->rpm);
    c->rpm = r >= 255u ? (uint16_t)CAD_MAX_RPM : r;
    c->t = t; c->n = n;
}
