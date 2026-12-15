/* dod_rower.c - patrz dod_rower.h. */
#include "dodatki.h"
#include "dod_rower.h"
#include "strojenie.h"
#include "ikony.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define PRZ_MAGIC 0x31525A50u

prz_t prz;
bool prz_brudny;
static uint32_t dyst_bylo, reszta_mm, reszta_ms, zapis_m;
static bool rowno = true, przyp;
static uint8_t stan_bylo;

#define PRZ_MAGIC2 0x32525A50u         /* v0.58-v0.59: 7 kol */
#define PRZ_MAGIC3 0x33525A50u         /* 9 kol */
_Static_assert(2 + 3 * PRZ_N < PRZ_SLOT, "przebiegi nie mieszcza sie we wpisie");
static uint32_t suma(const uint32_t *b, int n)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}
void prz_spakuj(const prz_t *p, uint32_t nr, uint32_t b[PRZ_SLOT])
{
    memset(b, 0, PRZ_SLOT * 4);
    b[0] = PRZ_MAGIC3; b[1] = nr;
    for (int i = 0; i < PRZ_N; i++) { b[2 + i] = p->m[i]; b[2 + PRZ_N + i] = p->s[i]; b[2 + 2 * PRZ_N + i] = p->serw_m[i]; }
    b[PRZ_SLOT - 1] = suma(b, PRZ_SLOT - 1);
}
int prz_najnowszy(const uint32_t *o, prz_t *p, uint32_t *nr)
{
    int naj = -1; uint32_t n = 0;                          /* naj w krokach po 16 slow - wtedy widac oba rodzaje wpisow */
    for (int i = 0; i < PRZ_MIEJSC * 2; i++) {
        const uint32_t *b = o + i * PRZ_SLOT1;
        bool ok = b[0] == PRZ_MAGIC ? b[PRZ_SLOT1 - 1] == suma(b, PRZ_SLOT1 - 1) : (b[0] == PRZ_MAGIC2 || b[0] == PRZ_MAGIC3) && !(i & 1) && b[PRZ_SLOT - 1] == suma(b, PRZ_SLOT - 1);
        if (ok && (naj < 0 || b[1] > n)) { naj = i; n = b[1]; }
    }
    if (naj >= 0) {
        const uint32_t *b = o + naj * PRZ_SLOT1;
        int k = b[0] == PRZ_MAGIC ? 3 : b[0] == PRZ_MAGIC2 ? 7 : PRZ_N;
        memset(p, 0, sizeof *p);
        for (int i = 0; i < k; i++) { p->m[i] = b[2 + i]; p->s[i] = b[2 + k + i]; p->serw_m[i] = b[2 + 2 * k + i]; }
        if (nr) *nr = n;
        return naj / 2;
    }
    return -1;
}
static bool pusty(const uint32_t *b) { for (int i = 0; i < PRZ_SLOT; i++) if (b[i] != 0xFFFFFFFFu) return false; return true; }
int prz_wolne(const uint32_t *o)
{
    prz_t p; int n = prz_najnowszy(o, &p, 0);
    for (int k = 1; k <= PRZ_MIEJSC; k++) { int i = (n + k) % PRZ_MIEJSC; if (pusty(o + i * PRZ_SLOT)) return i; }
    return -1;
}
int prz_do_kasowania(const uint32_t *o)
{
    prz_t p; int n = prz_najnowszy(o, &p, 0);
    for (int s = 0; s < 2; s++) {
        if (n >= 0 && n / PRZ_NA_STR == s) continue;
        for (int i = 0; i < PRZ_NA_STR; i++) if (!pusty(o + (s * PRZ_NA_STR + i) * PRZ_SLOT)) return s;
    }
    return -1;
}

bool prz_niezapisane(void) { bool n = zapis_m > 0 || prz_brudny; zapis_m = 0; return n; }   /* wylaczanie: nic nie ginie */
static int rower(void) { int r = (int)SJ(KOLO_ROZM); return r < 0 || r >= PRZ_N ? 0 : r; }
static void zeruj(void) { rowno = true; przyp = false; }
static void krok(const dod_wej_t *w)
{
    uint32_t d = w->st->jazda.dyst_mm;
    int r = rower();
    if (dod_sym.wl || dod_sym.proba) { rowno = true; return; }   /* udawana jazda nie dolicza km */
    if (rowno || d < dyst_bylo) { rowno = false; dyst_bylo = d; stan_bylo = w->st->stan; return; }
    uint32_t dd = d - dyst_bylo;
    dyst_bylo = d;
    if (dd <= 60u * w->dt_ms) {                          /* 60 m/s: wiekszy skok to nie jazda */
        reszta_mm += dd;
        if (reszta_mm >= 1000) { prz.m[r] += reszta_mm / 1000; zapis_m += reszta_mm / 1000; reszta_mm %= 1000; }
    }
    if (w->st->stan == ST_JAZDA) { reszta_ms += w->dt_ms; prz.s[r] += reszta_ms / 1000; reszta_ms %= 1000; }
    if (zapis_m >= 5000 || (zapis_m >= 1000 && stan_bylo == ST_JAZDA && w->st->stan != ST_JAZDA)) { zapis_m = 0; prz_brudny = true; }
    stan_bylo = w->st->stan;
    if (SJ(SERWIS_KM) > 0 && !przyp && w->st->stan == ST_JAZDA && prz.m[r] - prz.serw_m[r] >= (uint32_t)SJ(SERWIS_KM) * 1000u) {
        przyp = true;                                    /* raz na jazde, na jej poczatku */
        dod_alarm("Nasmaruj \xC5\x82" "a\xC5\x84" "cuch", DOD_INFO);
    }
}
static const dod_fun_t FUN[] = {
    { 2500, "Przebieg roweru", "km", ico_ROAD, "ca\xC5\x82y", 0xFFFFFF },
    { 2501, "Od smarowania", "km", ico_WHEEL, "smar", 0xFF8C1E },
    { 2502, "Przebieg wszystkich", "km", ico_ROAD, "razem", 0x909090 },
};
static bool wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    (void)d;
    int r = rower();
    uint32_t m = id == 2500 ? prz.m[r] : id == 2501 ? prz.m[r] - prz.serw_m[r] : 0;
    if (id == 2502) for (int i = 0; i < PRZ_N; i++) m += prz.m[i];
    if (m < 1000000u) snprintf(b, (size_t)n, "%lu.%lu", (unsigned long)(m / 1000), (unsigned long)(m % 1000 / 100));
    else snprintf(b, (size_t)n, "%lu", (unsigned long)(m / 1000));
    return true;
}
static int tekst(char *b, int n, int argc, char **argv)
{
    static const char *const NAZ[PRZ_N] = { "700C", "29", "24", "27.5", "26", "20", "32", "18", "16" };
    int r = rower();
    if (argc >= 1 && !strcmp(argv[0], "smar")) { prz.serw_m[r] = prz.m[r]; prz_brudny = true; }
    else if (argc >= 2 && !strcmp(argv[0], "km")) {      /* przebieg z poprzedniego licznika */
        long km = strtol(argv[1], 0, 10);
        if (km < 0 || km > 999999) return snprintf(b, (size_t)n, "blad: km 0..999999\n");
        uint32_t od = prz.m[r] - prz.serw_m[r];
        prz.m[r] = (uint32_t)km * 1000u;
        prz.serw_m[r] = prz.m[r] > od ? prz.m[r] - od : 0;
        prz_brudny = true;
    }
    int k = 0;
    for (int i = 0; i < PRZ_N; i++)
        k += snprintf(b + k, (size_t)(n - k), "%s%-5s przebieg=%lu m czas=%lu s od_smarowania=%lu m\n", i == r ? "* " : "  ", NAZ[i],
                      (unsigned long)prz.m[i], (unsigned long)prz.s[i], (unsigned long)(prz.m[i] - prz.serw_m[i]));
    return k;
}
const dod_grupa_t dod_rower = { .nazwa = "rower", .zeruj = zeruj, .krok = krok, .fun = FUN, .n_fun = 3, .wartosc = wartosc, .tekst = tekst };
