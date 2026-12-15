/* krzyz.c - menu "krzyzowka". Opis: krzyz.h. */
#include "krzyz.h"
#include "funkcje.h"
#include <string.h>

static void poziom(krz_t *k, const char *nazwa, const uint16_t *f, int n)
{
    if (k->np >= KRZ_MAXP) return;
    krz_poziom_t *p = &k->p[k->np++];
    strncpy(p->nazwa, nazwa, sizeof p->nazwa - 1);
    p->nazwa[sizeof p->nazwa - 1] = 0;
    p->n = (uint8_t)(n > KRZ_MAXF ? KRZ_MAXF : n);
    memcpy(p->f, f, p->n * sizeof f[0]);
}
#define POZIOM(k, nazwa, ...) do { static const uint16_t f_[] = { __VA_ARGS__ }; poziom(k, nazwa, f_, sizeof f_ / sizeof f_[0]); } while (0)

void krz_domyslne(krz_t *k)
{
    memset(k, 0, sizeof *k);
    /* pierwszy ekran = dotychczasowa strona Jazda,
     * zeby po wlaczeniu licznik wygladal jak dotad */
    POZIOM(k, "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87", FUN_EKRAN_JAZDA, 1, 2, 3, 4);
    POZIOM(k, "Czas", 5, 6, 8);
    POZIOM(k, "Moc", 105, 108, 109, 110, 107, 112, 113, FUN_EKRAN_TRENING);
    POZIOM(k, "T\xC4\x99tno", 126, 127, 128, 129);
    POZIOM(k, "Kadencja", 135, 136, 137);
    POZIOM(k, "Wysoko\xC5\x9B\xC4\x87", 13, 17, 26, 18, 183, 163, FUN_EKRAN_WYSOKOSC);
    POZIOM(k, "Okr\xC4\x85\xC5\xBC" "enie", 57, 58, 59, 60);
    POZIOM(k, "Status", 35, 34, 10, FUN_EKRAN_CZUJNIKI, FUN_EKRAN_GPS);
    k->start = 0;
    k->akt = 0;
    k->zawijaj = false;   /* nieuzywane, patrz krz_granica */
    krz_zestaw(k, 'A');
}

void krz_zestaw(krz_t *k, char z)
{
    memset(k->mapa, 0, sizeof k->mapa);
    k->ciagle = z == 'C';
    /* MENU tak samo we wszystkich zestawach (dzis: krotko menu szybkie, 3 s wylaczenie - obsluguje main.c) */
    k->mapa[KRZ_K_PW][KRZ_KROTKO] = KRZ_A_MENU_SZYBKIE;
    k->mapa[KRZ_K_PW][KRZ_DLUGO] = KRZ_A_MENU_GLOWNE;
    k->mapa[KRZ_K_PW][KRZ_BDLUGO] = KRZ_A_WYLACZ;
    if (z == 'B') {            /* START/STOP = trening, funkcje dlugim +/- */
        k->mapa[KRZ_K_PLUS][KRZ_KROTKO] = KRZ_A_POZ_NAST;
        k->mapa[KRZ_K_MINUS][KRZ_KROTKO] = KRZ_A_POZ_POPRZ;
        k->mapa[KRZ_K_PLUS][KRZ_DLUGO] = KRZ_A_FUN_NAST;
        k->mapa[KRZ_K_MINUS][KRZ_DLUGO] = KRZ_A_FUN_POPRZ;
        k->mapa[KRZ_K_OK][KRZ_KROTKO] = KRZ_A_TRENING;
        k->mapa[KRZ_K_BK][KRZ_KROTKO] = KRZ_A_OKRAZENIE;
        k->mapa[KRZ_K_BK][KRZ_BDLUGO] = KRZ_A_KONIEC;
    } else if (z == 'C') {     /* "proste strony": +/- idzie po wszystkich funkcjach po kolei */
        k->mapa[KRZ_K_PLUS][KRZ_KROTKO] = KRZ_A_FUN_NAST;
        k->mapa[KRZ_K_MINUS][KRZ_KROTKO] = KRZ_A_FUN_POPRZ;
        k->mapa[KRZ_K_OK][KRZ_DLUGO] = KRZ_A_TRENING;
        k->mapa[KRZ_K_BK][KRZ_DLUGO] = KRZ_A_OKRAZENIE;
        k->mapa[KRZ_K_BK][KRZ_BDLUGO] = KRZ_A_KONIEC;
    } else {                   /* A: krotkie +/- = funkcja, START/STOP = poziom */
        k->mapa[KRZ_K_PLUS][KRZ_KROTKO] = KRZ_A_FUN_NAST;
        k->mapa[KRZ_K_MINUS][KRZ_KROTKO] = KRZ_A_FUN_POPRZ;
        k->mapa[KRZ_K_PLUS][KRZ_DLUGO] = KRZ_A_ZOOM_P;
        k->mapa[KRZ_K_MINUS][KRZ_DLUGO] = KRZ_A_ZOOM_M;
        k->mapa[KRZ_K_OK][KRZ_KROTKO] = KRZ_A_POZ_NAST;
        k->mapa[KRZ_K_BK][KRZ_KROTKO] = KRZ_A_POZ_POPRZ;
        k->mapa[KRZ_K_OK][KRZ_DLUGO] = KRZ_A_TRENING;
        k->mapa[KRZ_K_BK][KRZ_DLUGO] = KRZ_A_OKRAZENIE;
        k->mapa[KRZ_K_BK][KRZ_BDLUGO] = KRZ_A_KONIEC;
    }
}

bool krz_ma_bdlugo(const krz_t *k, int klaw)
{
    return klaw >= 0 && klaw < KRZ_KLAW && k->mapa[klaw][KRZ_BDLUGO] != KRZ_A_NIC;
}

static int krok(int v, int d, int n, bool zawijaj)
{
    if (n <= 0) return 0;
    v += d;
    if (v >= n) return zawijaj ? 0 : n - 1;
    if (v < 0) return zawijaj ? n - 1 : 0;
    return v;
}

/* ani wiersze, ani funkcje sie nie zapetlaja - od granicy do granicy. Flaga k->zawijaj zostaje w krz_t tylko dla zgodnosci zapisu we flash
 * i z telefonu (stary zapis ma zawijaj=1) - nie jest czytana. Wyjatek: zestaw C przechodzi przez granice poziomow. */
bool krz_granica(const krz_t *k, int a)
{
    if (!k->np) return false;
    const krz_poziom_t *p = &k->p[k->akt];
    switch (a) {
    case KRZ_A_POZ_NAST:  return k->akt + 1 >= k->np;
    case KRZ_A_POZ_POPRZ: return k->akt == 0;
    case KRZ_A_FUN_NAST:  return k->wyb[k->akt] + 1 >= p->n && (!k->ciagle || k->akt + 1 >= k->np);
    case KRZ_A_FUN_POPRZ: return k->wyb[k->akt] == 0 && (!k->ciagle || k->akt == 0);
    default: return false;
    }
}

int krz_wykonaj(krz_t *k, int a)
{
    if (!k->np) return KRZ_A_NIC;
    krz_poziom_t *p = &k->p[k->akt];
    switch (a) {
    case KRZ_A_POZ_NAST:  k->akt = (uint8_t)krok(k->akt, 1, k->np, false); break;
    case KRZ_A_POZ_POPRZ: k->akt = (uint8_t)krok(k->akt, -1, k->np, false); break;
    case KRZ_A_FUN_NAST:
        if (k->ciagle && k->wyb[k->akt] + 1 >= p->n) {
            if (k->akt + 1 < k->np) { k->akt++; k->wyb[k->akt] = 0; }
            break;
        }
        k->wyb[k->akt] = (uint8_t)krok(k->wyb[k->akt], 1, p->n, false); break;
    case KRZ_A_FUN_POPRZ:
        if (k->ciagle && k->wyb[k->akt] == 0) {
            if (k->akt > 0) { k->akt--; k->wyb[k->akt] = (uint8_t)(k->p[k->akt].n ? k->p[k->akt].n - 1 : 0); }
            break;
        }
        k->wyb[k->akt] = (uint8_t)krok(k->wyb[k->akt], -1, p->n, false); break;
    case KRZ_A_POZ_START: k->akt = k->start < k->np ? k->start : 0; break;
    default: break;
    }
    return a;
}

int krz_przycisk(krz_t *k, int klaw, int sposob, bool zoom_jest)
{
    if (klaw < 0 || klaw >= KRZ_KLAW || sposob < 0 || sposob >= KRZ_SPOS) return KRZ_A_NIC;
    int a = k->mapa[klaw][sposob];
    if ((a == KRZ_A_ZOOM_P || a == KRZ_A_ZOOM_M) && !zoom_jest) a = KRZ_A_POZ_START;
    return krz_wykonaj(k, a);
}

uint16_t krz_funkcja_poz(const krz_t *k, int poz)
{
    if (poz < 0 || poz >= k->np || !k->p[poz].n) return 0;
    int w = k->wyb[poz] < k->p[poz].n ? k->wyb[poz] : 0;
    return k->p[poz].f[w];
}

uint16_t krz_funkcja(const krz_t *k) { return krz_funkcja_poz(k, k->akt); }

bool krz_idz(krz_t *k, uint16_t id)
{
    for (int p = 0; p < k->np; p++)
        for (int f = 0; f < k->p[p].n; f++)
            if (k->p[p].f[f] == id) { k->akt = (uint8_t)p; k->wyb[p] = (uint8_t)f; return true; }
    return false;
}
