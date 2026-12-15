/* dod_teren.c - dodatki: teren. Szkielet i zasady: dodatki.h.
 * Wszystko z barometru (wysokosc, szum ok. 20 cm), dystansu z licznika i (pozniej) GPS i termometru. Bez malloc, bez libm, bez double. */
#include "dodatki.h"
#include "rys.h"
#include "ikony.h"
#include "krzyz.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define RP 32                       /* punkty nachylenia: co >= 4 m dystansu, usrednione wysokosci */
#define PN 96                       /* punkty profilu wysokosci = kolumny wykresu */
#define RV 40                       /* probki do tempa wznoszenia: co krok (okno 30 s) */
/* numery: 14, 15, 24, 25; wlasne pola 2200..2299, ekrany 1200..1299 */
enum { ID_NACH = 14, ID_VAM = 15, ID_NAW_SR = 24, ID_NAW_MAX = 25, ID_VAMH = 2200, ID_ZACHOD = 2201, ID_ZMROK = 2202, ID_ODCZ = 2203, ID_EKR_LISTA = 1200, ID_EKR_PROFIL = 1201 };
typedef struct { int32_t d, a; uint32_t t; } pkt_t;     /* dystans dm, wysokosc cm, czas jazdy ms */
typedef struct { uint32_t t; int32_t a; } probka_t;

static struct {
    int32_t dist;                   /* dystans jazdy, dm */
    uint32_t jt;                    /* czas jazdy tego treningu, ms (tylko ST_JAZDA) */
    pkt_t R[RP]; uint8_t r_n, r_i;  /* r_i = gdzie zapisac nastepny */
    int64_t acc_s; int acc_n; uint32_t od_pkt_ms;
    bool g_ok; int g10; int32_t fa_new, fa_old, d_new, d_old; uint32_t t_old;   /* nachylenie 0,1 % i dopasowana wysokosc */
    probka_t V[RV]; uint8_t v_n, v_i;
    bool rr_ok; int rr_mh;          /* tempo wznoszenia m/h */
    int32_t up_d, up_g; int up_max; /* pod gore (nachylenie >= 1 %): dystans dm, przewyzszenie cm, najwieksze nachylenie 0,1 % */
    struct { bool on, hide; int32_t sd, sa, pd, pa; uint32_t st, pt; } cl;      /* biezacy podjazd: start, szczyt dotad (dystans dm, wysokosc cm, czas ms) */
    struct { int32_t gain, dist; uint32_t t; } lst[5]; uint8_t lst_n;            /* skonczone podjazdy, najnowszy pierwszy */
    struct { int32_t a[PN]; uint8_t n; bool init; int32_t krok_dm, last; int64_t sum; int cnt; } pf;   /* profil: n punktow co krok_dm */
    bool ice_on;
    bool poz_ok; int32_t lat, lon;       /* ostatnia pozycja z fixem (zachod liczy sie tez po utracie GPS) */
    bool sl_ok; int zach_s, zmrok_s, teraz_s; int zach_dzien;   /* zachod i koniec zmierzchu cywilnego, sekundy doby czasu lokalnego */
    bool wc_ok; int wc10;           /* temperatura odczuwalna, 0,1 C */
} S;

static void zeruj(void) { memset(&S, 0, sizeof S); S.pf.krok_dm = 250; }

/* dzielenie z zaokragleniem do najblizszej */
static int64_t dziel(int64_t a, int64_t b) { return b < 0 ? dziel(-a, -b) : (a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b)); }
static const pkt_t *Rn(int k) { return &S.R[(S.r_i + RP - 1 - k) % RP]; }    /* k = 0: najnowszy */

/* Nachylenie: regresja liniowa wysokosci wzgledem drogi na odcinku do 80 m wstecz. Dlaczego: barometr szumi
 * ok. 20 cm, a 20 cm na 10 m to 2 %; na 80 m i kilkunastu punktach blad spada do ulamka procenta. */
static void nachylenie(void)
{
    S.g_ok = false;
    const pkt_t *nw = Rn(0);
    int n = 0; int64_t sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int k = 0; k < S.r_n; k++) {
        const pkt_t *p = Rn(k);
        int64_t x = (int64_t)p->d - nw->d, y = (int64_t)p->a - nw->a;
        if (x < -800) break;
        n++; sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    const pkt_t *st = Rn(n - 1);
    if (n < 4 || nw->d - st->d < 300) return;
    int64_t den = n * sxx - sx * sx, num = n * sxy - sx * sy;
    if (den <= 0) return;
    int64_t g = dziel(num * 100, den);                     /* cm na dm, x100 = 0,1 % */
    if (g > 400 || g < -400) return;                       /* ponad 40 % to blad czujnika, nie droga */
    int64_t b0 = (sy * sxx - sx * sxy);
    S.fa_new = nw->a + (int32_t)dziel(b0, den);
    S.fa_old = nw->a + (int32_t)dziel(b0 + num * (st->d - nw->d), den);
    S.g10 = (int)g; S.d_new = nw->d; S.d_old = st->d; S.t_old = st->t; S.g_ok = true;
}

/* Tempo wznoszenia: nachylenie prostej wysokosc(czas) z ostatnich 30 s jazdy (probki bez pauz, wiec postoj nie psuje) */
static void wznoszenie(void)
{
    S.rr_ok = false;
    if (S.v_n < 8) return;
    int n = 0; int64_t sx = 0, sy = 0, sxx = 0, sxy = 0;
    const probka_t *nw = &S.V[(S.v_i + RV - 1) % RV];
    for (int k = 0; k < S.v_n; k++) {
        const probka_t *p = &S.V[(S.v_i + RV - 1 - k) % RV];
        int64_t x = (int64_t)p->t - nw->t, y = (int64_t)p->a - nw->a;
        if (x < -30000) break;
        n++; sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    if (n < 8) return;
    const probka_t *st = &S.V[(S.v_i + RV - n) % RV];
    if (nw->t - st->t < 15000) return;
    int64_t den = n * sxx - sx * sx;
    if (den <= 0) return;
    S.rr_mh = (int)dziel((n * sxy - sx * sy) * 36000, den);      /* cm/ms -> m/h */
    S.rr_ok = true;
}

/* Podjazd bez mapy, progi jak ClimbPro Garmina: min. 500 m, srednio min. 3 %, wynik = dlugosc [m] x nachylenie [%]
 * >= prog (1500 wszystkie, 3500 srednie i duze, 8000 duze). Dlaczego tak: wynik = 100 x przewyzszenie [m] = przewyzszenie w cm, wiec
 * wystarczy porownac przewyzszenie z progiem. Kategorie: od 8000 kat. 4, 16000 kat. 3, 32000 kat. 2, 48000 kat. 1, 64000 HC. */
static bool podjazd_ok(int32_t dist_dm, int32_t gain_cm)
{
    return SJ(PODJ_WYNIK) > 0 && dist_dm >= 5000 && (int64_t)gain_cm * 100 >= (int64_t)SJ(PODJ_START) * dist_dm && gain_cm >= SJ(PODJ_WYNIK);
}
static int kategoria(int32_t gain_cm)       /* 4..1, 0 = HC, 5 = ponizej kategorii */
{
    return gain_cm < 8000 ? 5 : gain_cm < 16000 ? 4 : gain_cm < 32000 ? 3 : gain_cm < 48000 ? 2 : gain_cm < 64000 ? 1 : 0;
}
static void podjazd_koniec(void)
{
    int32_t dist = S.cl.pd - S.cl.sd, gain = S.cl.pa - S.cl.sa;
    if (podjazd_ok(dist, gain)) {
        memmove(&S.lst[1], &S.lst[0], sizeof S.lst[0] * 4);
        S.lst[0].gain = gain; S.lst[0].dist = dist; S.lst[0].t = S.cl.pt - S.cl.st;
        if (S.lst_n < 5) S.lst_n++;
    }
    memset(&S.cl, 0, sizeof S.cl);          /* takze hide: kolejny podjazd znow pokaze nakladke */
}
static void podjazd_krok(void)
{
    if (!S.g_ok) return;
    int g = S.g10, a = S.fa_new;
    if (!S.cl.on) {
        if (g >= SJ(PODJ_START) && SJ(PODJ_WYNIK) > 0) {
            S.cl.on = true; S.cl.sd = S.d_old; S.cl.st = S.t_old; S.cl.sa = S.fa_old;
            S.cl.pd = S.d_new; S.cl.pt = S.R[(S.r_i + RP - 1) % RP].t; S.cl.pa = a;
        }
        return;
    }
    if (a > S.cl.pa) { S.cl.pa = a; S.cl.pd = S.d_new; S.cl.pt = S.R[(S.r_i + RP - 1) % RP].t; }
    /* koniec: 150 m za szczytem, wyrazny zjazd (-2 %) albo spadek o 6 m od szczytu */
    if (S.d_new - S.cl.pd >= 1500 || g <= -20 || S.cl.pa - a >= 600) podjazd_koniec();
}
static bool nakladka_widac(void)
{
    return SJ(PODJ_NAKL) && S.cl.on && !S.cl.hide && podjazd_ok(S.cl.pd - S.cl.sd, S.cl.pa - S.cl.sa);
}

/* Profil wysokosci jazdy: PN punktow, kazdy to srednia wysokosc z odcinka dystansu. Pelny bufor scala pary i podwaja odcinek (25 m, 50 m,
 * 100 m...), wiec zmiesci dowolnie dluga jazde (8 h) w tej samej pamieci i bez zgadywania skali. */
static void prof_push(int32_t v)
{
    if (S.pf.n >= PN) {
        for (int i = 0; i < PN / 2; i++) S.pf.a[i] = (int32_t)(((int64_t)S.pf.a[2 * i] + S.pf.a[2 * i + 1]) / 2);
        S.pf.n = PN / 2; S.pf.krok_dm *= 2;
    }
    S.pf.a[S.pf.n++] = v;
}
static void prof_probka(int32_t d, int32_t alt)
{
    if (!S.pf.init) { S.pf.init = true; S.pf.last = alt; }
    while (d / S.pf.krok_dm > S.pf.n) {                    /* odcinek skonczony (albo kilka naraz po przerwie) */
        prof_push(S.pf.cnt ? (int32_t)dziel(S.pf.sum, S.pf.cnt) : S.pf.last);
        S.pf.sum = 0; S.pf.cnt = 0;
    }
    S.pf.sum += alt; S.pf.cnt++; S.pf.last = alt;
}

static void dodaj_punkt(int32_t d)
{
    pkt_t *p = &S.R[S.r_i];
    p->d = d; p->a = (int32_t)dziel(S.acc_s, S.acc_n); p->t = S.jt;
    S.r_i = (uint8_t)((S.r_i + 1) % RP); if (S.r_n < RP) S.r_n++;
    S.acc_s = 0; S.acc_n = 0; S.od_pkt_ms = 0;
    nachylenie();
    /* Srednie i maksymalne nachylenie pod gore: liczy sie tylko odcinki w gore (od 1 %), a przewyzszenie
     * bierzemy z wygladzonego nachylenia, nie z surowych wysokosci (szum 20 cm na 4 m to 5 %). */
    if (S.g_ok && S.r_n > 1 && S.g10 >= 10) {
        int32_t step = Rn(0)->d - Rn(1)->d;
        S.up_d += step; S.up_g += (int32_t)dziel((int64_t)S.g10 * step, 100);
        if (S.g10 > S.up_max) S.up_max = S.g10;
    }
    podjazd_krok();
}

/* Temperatura odczuwalna z pedu powietrza (wzor Environment Canada 2001, WZORY.md): WC = 13,12 + 0,6215 T - 11,37 v^0,16 + 0,3965 T v^0,16,
 * T w C, v w km/h; wazny tylko dla T <= 10 C i v >= 4,8 km/h (poza tym "--"). Predkosc wiatru = predkosc jazdy (bezwietrznie); potega z tablicy co
 * 2,5 km/h z interpolacja (blad < 0,05 C), bo licznik nie ma libm. Termometr jest w obudowie, wiec w sloncu i po ladowaniu pokazuje za duzo. */
static const uint16_t P16[39] = { 1294, 1380, 1445, 1498, 1542, 1581, 1615, 1646, 1674, 1699, 1723, 1745, 1766, 1786, 1804, 1822, 1839, 1855, 1870, 1885,
    1899, 1912, 1925, 1938, 1950, 1962, 1973, 1985, 1995, 2006, 2016, 2026, 2036, 2045, 2054, 2063, 2072, 2081, 2089 };   /* (5 + 2,5 i)^0,16 x 1000 */
static int potega016(int v10)
{
    if (v10 > 1000) v10 = 1000;
    int x = v10 - 50; if (x < 0) x = 0;
    int i = x / 25; if (i > 37) i = 37;
    return P16[i] + (P16[i + 1] - P16[i]) * (x - i * 25) / 25;
}
static void odczuwalna(const dod_wej_t *w)
{
    S.wc_ok = false;
    if (!w->temp_ok || w->temp10 > 100 || w->v10 < 48) return;
    int p = potega016(w->v10), t = w->temp10;
    int64_t x = 1312000 + 6215LL * t - 1137LL * p + 3965LL * t * p / 1000;     /* WC x 10 x 10000 */
    S.wc10 = (int)dziel(x, 10000); S.wc_ok = true;
}
/* Ostrzezenie o oblodzeniu: raz na wejscie w zimno (histereza 2 C), tylko w jezdzie; prog = nastawa lod (0 = wylaczone). Termometr w obudowie
 * pokazuje wiecej niz droga, wiec 3 C w licznik to juz realne ryzyko. */
static void oblodzenie(const dod_wej_t *w)
{
    int prog = (int)SJ(LOD_PROG);
    if (!prog || !w->temp_ok || w->st->stan != ST_JAZDA) return;
    if (w->temp10 > prog + 20) S.ice_on = false;
    else if (w->temp10 <= prog && !S.ice_on) { S.ice_on = true; dod_alarm("Uwaga, mo\xC5\xBC" "e l\xC3\xB3" "d", DOD_UWAGA); }
}


/* Zachod slonca i zmierzch: rownanie czasu i deklinacja ze wzorow NOAA (szereg Fouriera po kacie rocznym), kat godzinny
 * z acos; wszystko na calkowitych (sinus z tablicy co 1 stopien z interpolacja, blad < 0,01 stopnia), bez libm. Strefa czasu = roznica
 * godz:min z zegara i utc_min, wiec lato i zima dzialaja bez tablic. Dokladnosc ok. 1 min dla szerokosci do ok. 65 stopni; w nocy polarnej
 * i przy slonecu polnocy pola pokazuja "--". Zachod = gorny brzeg tarczy 0,833 stopnia pod horyzontem, zmrok = zmierzch cywilny (-6 stopni). */
static const int16_t SIN_T[91] = {
    0, 175, 349, 523, 698, 872, 1045, 1219, 1392, 1564, 1736, 1908, 2079, 2250, 2419,
    2588, 2756, 2924, 3090, 3256, 3420, 3584, 3746, 3907, 4067, 4226, 4384, 4540, 4695, 4848,
    5000, 5150, 5299, 5446, 5592, 5736, 5878, 6018, 6157, 6293, 6428, 6561, 6691, 6820, 6947,
    7071, 7193, 7314, 7431, 7547, 7660, 7771, 7880, 7986, 8090, 8192, 8290, 8387, 8480, 8572,
    8660, 8746, 8829, 8910, 8988, 9063, 9135, 9205, 9272, 9336, 9397, 9455, 9511, 9563, 9613,
    9659, 9703, 9744, 9781, 9816, 9848, 9877, 9903, 9925, 9945, 9962, 9976, 9986, 9994, 9998,
    10000 };   /* sin(k stopni) x 10000 */
static int sin100(int a)                 /* kat w 0,01 stopnia, wynik x 10000 */
{
    a %= 36000; if (a < 0) a += 36000;
    int sgn = 1;
    if (a >= 18000) { a -= 18000; sgn = -1; }
    if (a > 9000) a = 18000 - a;
    int i = a / 100, f = a % 100;
    int v = i >= 90 ? SIN_T[90] : SIN_T[i] + (SIN_T[i + 1] - SIN_T[i]) * f / 100;
    return sgn * v;
}
static int cos100(int a) { return sin100(a + 9000); }
static int acos100(int x)                /* x x 10000 w -10000..10000 -> kat w 0,01 stopnia */
{
    if (x < 0) return 18000 - acos100(-x);
    for (int k = 0; k < 90; k++) {
        int c0 = SIN_T[90 - k], c1 = SIN_T[89 - k];
        if (x <= c0 && x >= c1) return k * 100 + (c0 - x) * 100 / (c0 - c1);
    }
    return 9000;
}
static int dzien_roku(int r, int m, int d)
{
    static const int16_t kum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if (m < 1 || m > 12) m = 1;
    return kum[m - 1] + d + (m > 2 && ((r % 4 == 0 && r % 100 != 0) || r % 400 == 0) ? 1 : 0);
}
/* chwila, gdy slonce schodzi na wysokosc o sinusie sinh (x 10000; zachod -145, zmierzch cywilny -1045); wynik: sekundy doby czasu lokalnego */
static bool zachod(int rok, int mies, int dz, int32_t lat, int32_t lon, int tz_min, int sinh, int *sek)
{
    int n = dzien_roku(rok, mies, dz), dni = dzien_roku(rok, 12, 31);
    int g = (n - 1) * 36000 / dni;
    int c1 = cos100(g), s1 = sin100(g), c2 = cos100(2 * g), s2 = sin100(2 * g), c3 = cos100(3 * g), s3 = sin100(3 * g);
    int64_t e = 75LL * 10000 + 1868LL * c1 - 32077LL * s1 - 14615LL * c2 - 40849LL * s2;        /* rownanie czasu, 1e-10 */
    int64_t eq_mmin = dziel(e * 229180, 10000000000LL);                                         /* milli-minuty */
    int64_t d = 6918LL * 10000 - 399912LL * c1 + 70257LL * s1 - 6758LL * c2 + 907LL * s2 - 2697LL * c3 + 1480LL * s3;   /* deklinacja, rad x 1e10 */
    int dek = (int)dziel(d / 10000 * 5729578, 1000000000LL);                                   /* 0,01 stopnia */
    int sd = sin100(dek), cd = cos100(dek), la = (int)(lat / 100000), sp = sin100(la), cp = cos100(la);
    int64_t den = (int64_t)cp * cd / 10000;
    if (den <= 0) return false;
    int64_t ch = dziel((int64_t)(sinh - (int64_t)sp * sd / 10000) * 10000, den);
    if (ch >= 10000 || ch <= -10000) return false;                                              /* noc polarna / slonce polnocy */
    int64_t utc_mm = 720000 - (int64_t)lon * 4 / 10000 - eq_mmin + 40LL * acos100((int)ch);
    int64_t s = dziel((utc_mm + (int64_t)tz_min * 1000) * 60, 1000);
    s %= 86400; if (s < 0) s += 86400;
    *sek = (int)s;
    return true;
}
static void slonce(const dod_wej_t *w)
{
    if (w->fix > 0 && (w->lat || w->lon)) { S.lat = w->lat; S.lon = w->lon; S.poz_ok = true; }
    S.sl_ok = false;
    if (!S.poz_ok || !w->zegar_ok || w->dz < 1 || w->dz > 31 || w->mies < 1 || w->mies > 12) return;
    int tz = (w->godz * 60 + w->min) - w->utc_min;
    while (tz > 720) tz -= 1440;
    while (tz <= -720) tz += 1440;
    if (!zachod(w->rok, w->mies, w->dz, S.lat, S.lon, tz, -145, &S.zach_s) || !zachod(w->rok, w->mies, w->dz, S.lat, S.lon, tz, -1045, &S.zmrok_s)) return;
    S.teraz_s = w->godz * 3600 + w->min * 60 + w->sek;
    S.sl_ok = true;
    /* ostrzezenie N minut przed zachodem: raz dziennie, tylko w jezdzie; wartosc N z nastawy zachod_min (0 = wylaczone) */
    int za = S.zach_s - S.teraz_s, N = (int)SJ(ZACHOD_MIN);
    int dzien = w->mies * 32 + w->dz;
    if (N > 0 && w->st->stan == ST_JAZDA && za > 0 && za <= N * 60 && S.zach_dzien != dzien) {
        char t[28];
        S.zach_dzien = dzien;
        snprintf(t, sizeof t, "Zach\xC3\xB3" "d za %d min", (za + 59) / 60);
        dod_alarm(t, DOD_INFO);
    }
}

static void krok(const dod_wej_t *w)
{
    slonce(w);
    odczuwalna(w);
    oblodzenie(w);
    if (w->st->stan == ST_STOP && S.cl.on) podjazd_koniec();   /* koniec jazdy konczy tez podjazd */
    if (w->st->stan != ST_JAZDA) return;
    S.jt += w->dt_ms;
    int32_t d = (int32_t)(w->st->jazda.dyst_mm / 100);
    S.dist = d;
    if (w->alt_ok) {
        S.V[S.v_i] = (probka_t){ S.jt, w->alt_cm }; S.v_i = (uint8_t)((S.v_i + 1) % RV); if (S.v_n < RV) S.v_n++;
        wznoszenie();
        S.acc_s += w->alt_cm; S.acc_n++;
        prof_probka(d, w->alt_cm);
    }
    S.od_pkt_ms += w->dt_ms;
    if (S.acc_n && (!S.r_n || d - Rn(0)->d >= 40)) dodaj_punkt(d);
    else if (S.od_pkt_ms > 12000) S.g_ok = false;     /* postoj: brak wartosci zamiast starej */
}

static int x10(char *b, int n, int v)    /* 0,1 z minusem: -3.4 */
{
    return snprintf(b, (size_t)n, "%s%d.%d", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10);
}
/* ---- ekrany ---- */
static void wiersz(const uint8_t *ik, int cy, int kroj, const char *t, uint32_t rgb)
{
    rys_ikona(ik, 18, cy, rgb);
    rys_prawo(kroj, 125, cy + (kroj == RYS_40 ? 15 : 8), t, RYS_BIA);
}
static void dyst_txt(char *b, int n, int32_t dm)      /* dm -> km z dwoma miejscami */
{
    int m = dm / 10;
    snprintf(b, (size_t)n, "%d.%02d", m / 1000, m % 1000 / 10);
}
static bool nakladka(void)
{
    if (!nakladka_widac()) return false;
    char b[24];
    int32_t dist = S.cl.pd - S.cl.sd, gain = S.cl.pa - S.cl.sa;
    rys_prost(0, 18, 128, 142, 0x000000);
    if (S.g_ok) x10(b, sizeof b, S.g10); else snprintf(b, sizeof b, "--");
    wiersz(ico_SLOPE, 38, RYS_40, b, RYS_BIA);
    x10(b, sizeof b, (int)dziel((int64_t)gain * 100, dist));
    wiersz(ico_SLOPE, 76, RYS_20, b, RYS_SZA);
    rys_tekst(RYS_13, 36, 81, "\xC5\x9Br.", RYS_SZA);
    snprintf(b, sizeof b, "%d", (int)(gain / 100));
    wiersz(ico_MOUNT, 109, RYS_20, b, RYS_ZOL);
    dyst_txt(b, sizeof b, dist);
    wiersz(ico_ROAD, 142, RYS_20, b, RYS_NIE);
    return true;
}
/* Profil wysokosci (ekran 1201): slupki wysokosci wzgledem dystansu, kolor = nachylenie (zielony plasko/zjazd, zolty od 2 %, pomaranczowy od 6 %,
 * czerwony od 10 %), lewa kolumna to najnizsza i najwyzsza wysokosc, na dole dystans. Zakres min. 10 m, zeby szum nie udawal gor. */
static bool rysuj_profil(void)
{
    int32_t v[PN + 1]; int m = S.pf.n;
    memcpy(v, S.pf.a, sizeof(int32_t) * (size_t)m);
    if (S.pf.cnt) v[m++] = (int32_t)dziel(S.pf.sum, S.pf.cnt);
    char b[24];
    if (m < 2) { rys_ikona(ico_MOUNT, 64, 90, RYS_SZA); rys_srodek(RYS_40, 140, "--", RYS_SZA); return true; }
    int32_t lo = v[0], hi = v[0];
    for (int i = 1; i < m; i++) { if (v[i] < lo) lo = v[i]; if (v[i] > hi) hi = v[i]; }
    if (hi - lo < 1000) { lo -= (1000 - (hi - lo)) / 2; hi = lo + 1000; }
    const int X0 = 31, Y0 = 126, H = 76;
    for (int x = 0; x < PN; x++) {
        int i = x * m / PN, i0 = i > 0 ? i - 1 : 0, i1 = i < m - 1 ? i + 1 : m - 1;
        int g = i1 > i0 ? (int)dziel((int64_t)(v[i1] - v[i0]) * 100, (int64_t)(i1 - i0) * S.pf.krok_dm) : 0;
        uint32_t c = g >= 100 ? RYS_CZE : g >= 60 ? RYS_POM : g >= 20 ? RYS_ZOL : RYS_ZIE;
        int h = (int)dziel((int64_t)(v[i] - lo) * H, hi - lo);
        if (h < 1) h = 1;
        rys_prost(X0 + x, Y0 - h, 1, h, c);
    }
    { int i = m - 1, h = (int)dziel((int64_t)(v[i] - lo) * H, hi - lo); if (h < 1) h = 1; rys_prost(X0 + PN - 3, Y0 - h - 2, 3, 2, RYS_BIA); }
    snprintf(b, sizeof b, "%d", (int)dziel(hi, 100)); rys_prawo(RYS_13, 29, Y0 - H + 12, b, RYS_SZA);
    snprintf(b, sizeof b, "%d", (int)dziel(lo, 100)); rys_prawo(RYS_13, 29, Y0 - 1, b, RYS_SZA);
    snprintf(b, sizeof b, "%d", (int)dziel(S.pf.last, 100));
    rys_ikona(ico_MOUNT, 18, 36, RYS_ZOL); rys_prawo(RYS_20, 126, 44, b, RYS_BIA);
    dyst_txt(b, sizeof b, S.dist);
    rys_ikona(ico_ROAD, 18, 144, RYS_NIE); rys_prawo(RYS_20, 126, 152, b, RYS_BIA);
    return true;
}
/* Lista podjazdow (ekran 1200): kategoria, przewyzszenie, srednie nachylenie, VAM; trwajacy podjazd jako pierwszy wiersz */
static uint32_t kat_kolor(int k) { return k == 5 ? RYS_SZA : k == 4 ? RYS_ZIE : k == 3 ? RYS_ZOL : k == 2 ? RYS_POM : RYS_CZE; }
static void kat_txt(char *b, int n, int k) { snprintf(b, (size_t)n, "%s", k == 0 ? "HC" : k == 5 ? "-" : (const char[]){ (char)('0' + k), 0 }); }
static bool rysuj(uint16_t id)
{
    if (id == ID_EKR_PROFIL) return rysuj_profil();
    if (id != ID_EKR_LISTA) return false;
    char b[24];
    int32_t g[5], dd[5]; uint32_t tt[5]; bool zyw[5]; int n = 0;
    if (S.cl.on && podjazd_ok(S.cl.pd - S.cl.sd, S.cl.pa - S.cl.sa)) {
        g[0] = S.cl.pa - S.cl.sa; dd[0] = S.cl.pd - S.cl.sd; tt[0] = S.cl.pt - S.cl.st; zyw[0] = true; n = 1;
    }
    for (int i = 0; i < S.lst_n && n < 5; i++, n++) { g[n] = S.lst[i].gain; dd[n] = S.lst[i].dist; tt[n] = S.lst[i].t; zyw[n] = false; }
    rys_ikona(ico_MOUNT, 26, 32, RYS_ZOL);
    rys_ikona(ico_SLOPE, 60, 32, RYS_SZA);
    rys_prawo(RYS_13, 127, 38, "VAM", RYS_TUR);
    if (!n) { rys_srodek(RYS_40, 110, "--", RYS_SZA); return true; }
    for (int i = 0; i < n; i++) {
        int y = 64 + i * 23, k = kategoria(g[i]);
        uint32_t c = zyw[i] ? RYS_TUR : RYS_BIA;
        kat_txt(b, sizeof b, k); rys_tekst(RYS_20, 1, y, b, kat_kolor(k));
        snprintf(b, sizeof b, "%d", (int)(g[i] / 100)); rys_prawo(RYS_13, 43, y, b, c);   /* mniejsze niz kategoria: "4" i "106" czytalo sie jako 4106 */
        x10(b, sizeof b, (int)dziel((int64_t)g[i] * 100, dd[i])); rys_prawo(RYS_20, 77, y, b, c);
        snprintf(b, sizeof b, "%d", (int)dziel((int64_t)g[i] * 36, tt[i] / 1000 ? tt[i] / 1000 : 1)); rys_prawo(RYS_20, 127, y, b, c);
    }
    return true;
}
static bool klawisz(int klaw, int sposob)      /* krotki przycisk (poza PW) chowa nakladke do konca tego podjazdu */
{
    if (!nakladka_widac() || sposob != KRZ_KROTKO || klaw == KRZ_K_PW) return false;
    S.cl.hide = true;
    return true;
}

/* ---- pola ---- */
static const dod_fun_t FUN[] = {
    { ID_NACH, "Nachylenie", "%", ico_SLOPE, "", 0xFFFFFF },
    { ID_VAM, "Tempo wznoszenia", "m/min", ico_MOUNT, "m/min", 0xFFFFFF },
    { ID_NAW_SR, "\xC5\x9Ar. nachyl. w g\xC3\xB3r\xC4\x99", "%", ico_SLOPE, "\xC5\x9Br", 0xFFFFFF },
    { ID_NAW_MAX, "Maks. nachyl. w g\xC3\xB3r\xC4\x99", "%", ico_SLOPE, "max", 0xFFFFFF },
    { ID_ZACHOD, "Zach\xC3\xB3" "d s\xC5\x82o\xC5\x84" "ca", "", ico_JASNOSC, "zach\xC3\xB3" "d", 0xFFFFFF },
    { ID_ZMROK, "Do zmroku", "", ico_JASNOSC, "zmrok", 0xFFFFFF },
    { ID_ODCZ, "Odczuwalna", "\xC2\xB0" "C", ico_SPEED, "wiatr", 0xFFFFFF },
    { ID_EKR_LISTA, "Podjazdy", "", ico_MOUNT, "", 0xFFFFFF },
    { ID_EKR_PROFIL, "Profil wysoko\xC5\x9B" "ci", "", ico_MOUNT, "", 0xFFFFFF },
    { ID_VAMH, "VAM", "m/h", ico_MOUNT, "VAM", 0xFFFFFF },
};

static bool trwa_lub_stop(const fun_dane_t *d) { return d->st && d->st->stan != ST_STOP; }   /* srednie widac tez w pauzie */
static bool wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    bool trwa = d->st && d->st->stan == ST_JAZDA;
    switch (id) {
    case ID_NACH: return trwa && S.g_ok && x10(b, n, S.g10) > 0;
    case ID_VAM: return trwa && S.rr_ok && snprintf(b, (size_t)n, "%d", (int)dziel(S.rr_mh, 60)) > 0;
    case ID_NAW_SR: return trwa_lub_stop(d) && S.up_d >= 1000 && x10(b, n, (int)dziel((int64_t)S.up_g * 100, S.up_d)) > 0;   /* od 100 m pod gore */
    case ID_NAW_MAX: return trwa_lub_stop(d) && S.up_max > 0 && x10(b, n, S.up_max) > 0;
    case ID_ZACHOD: return S.sl_ok && snprintf(b, (size_t)n, "%d:%02d", S.zach_s / 3600, S.zach_s % 3600 / 60) > 0;
    case ID_ZMROK: return S.sl_ok && S.zmrok_s > S.teraz_s && snprintf(b, (size_t)n, "%d:%02d", (S.zmrok_s - S.teraz_s) / 3600, (S.zmrok_s - S.teraz_s) % 3600 / 60) > 0;
    case ID_ODCZ: return S.wc_ok && snprintf(b, (size_t)n, "%d", (int)dziel(S.wc10, 10)) > 0;
    case ID_VAMH: return trwa && S.rr_ok && snprintf(b, (size_t)n, "%d", (int)dziel(S.rr_mh, 10) * 10) > 0;
    }
    return false;
}

/* "dod teren": stan do sprawdzenia na liczniku bez jazdy */
static int tekst(char *b, int n, int argc, char **argv)
{
    (void)argc; (void)argv;
    int o = snprintf(b, (size_t)n, "nachylenie %s%d.%d%% (%s) wzn %d m/h%s pod_gore: %d m max %d.%d%%\npodjazd: %s",
                     S.g10 < 0 ? "-" : "", (S.g10 < 0 ? -S.g10 : S.g10) / 10, (S.g10 < 0 ? -S.g10 : S.g10) % 10, S.g_ok ? "ok" : "brak", S.rr_mh, S.rr_ok ? "" : " (brak)",
                     (int)(S.up_d / 10), S.up_max / 10, S.up_max % 10, S.cl.on ? "trwa" : "brak");
    if (S.cl.on) o += snprintf(b + o, (size_t)(n - o), " (+%d m, %d m)", (int)((S.cl.pa - S.cl.sa) / 100), (int)((S.cl.pd - S.cl.sd) / 10));
    o += snprintf(b + o, (size_t)(n - o), "\nprofil: %d pkt co %d m, od %d do %d cm\nlista: %d\n", S.pf.n, (int)(S.pf.krok_dm / 10), S.pf.n ? (int)S.pf.a[0] : 0, S.pf.n ? (int)S.pf.a[S.pf.n - 1] : 0, S.lst_n);
    for (int i = 0; i < S.lst_n && o < n; i++)
        o += snprintf(b + o, (size_t)(n - o), " %d: +%d m, %d m, kat %d\n", i + 1, (int)(S.lst[i].gain / 100), (int)(S.lst[i].dist / 10), kategoria(S.lst[i].gain));
    return o;
}

static const dod_pam_t PAM[] = { DOD_PAM(S) };
const dod_grupa_t dod_teren = { .nazwa = "teren", .pam = PAM, .n_pam = (int)(sizeof PAM / sizeof PAM[0]), .zeruj = zeruj, .krok = krok, .fun = FUN, .n_fun = (int)(sizeof FUN / sizeof FUN[0]), .wartosc = wartosc, .rysuj = rysuj, .nakladka = nakladka, .klawisz = klawisz, .tekst = tekst };
