/* dod_ekran.c - dodatki: ekran. Szkielet i zasady: dodatki.h.
 * Pola 2400-2499, ekrany 1400-1499. Kazdy pomysl ma swoja sekcje "---- N ----"; dane statystyczne bierzemy z staty_t (juz
 * liczone tylko w jezdzie), wlasny stan mamy tylko tam, gdzie staty go nie ma (okrazenia, wykres, odcinki, interwaly).
 * Dlaczego ostatni krok kopiujemy do "ost": rysuj(id) nie dostaje danych, a ekrany maja pokazac to, co widzial licznik w tej sekundzie. */
#include "dodatki.h"
#include "rys.h"
#include "ikony.h"
#include "krzyz.h"                   /* tylko numery przyciskow KRZ_K_*, KRZ_DLUGO */
#include <stdio.h>
#include <string.h>

static dod_wej_t ost;                 /* ostatni krok (kopia) */
static bool ost_ok;

/* ---- wspolne ---- */
static void czas_txt(char *b, int n, uint32_t ms)       /* m:ss, od godziny h:mm:ss (jak funkcje.c) */
{
    uint32_t s = ms / 1000;
    if (s < 3600) snprintf(b, (size_t)n, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    else snprintf(b, (size_t)n, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
}
static void x10_txt(char *b, int n, int v)              /* 123 -> "12.3"; ujemne ze znakiem */
{
    int a = v < 0 ? -v : v;
    snprintf(b, (size_t)n, "%s%d.%d", v < 0 ? "-" : "", a / 10, a % 10);
}
static void dyst_txt(char *b, int n, uint32_t mm)       /* km: 12.34, od 100 km 123.4 */
{
    uint32_t m = mm / 1000;
    if (m < 100000) snprintf(b, (size_t)n, "%lu.%02lu", (unsigned long)(m / 1000), (unsigned long)(m % 1000 / 10));
    else snprintf(b, (size_t)n, "%lu.%lu", (unsigned long)(m / 1000), (unsigned long)(m % 1000 / 100));
}
static bool trwa_ost(void) { return ost_ok && ost.st && ost.st->stan != ST_STOP; }
/* wiersz ekranu: ikona z lewej, wartosc do prawej; brak danych = szare "--" */
static void wiersz(int y0, const uint8_t *ik, uint32_t rgb, const char *t, uint32_t kol)
{
    rys_ikona(ik, 16, y0 + 11, rgb);
    rys_prawo(RYS_20, 124, y0 + 18, t, kol);
}

/* ---- 1: podsumowanie jazdy (ekran 1400) ----
 * Dlaczego 6 liczb: czytelnosc; maksima pomijamy (sa jako osobne pola 3, 112, 128). */
static char pods[6][12];                        /* po zakonczeniu jazdy podsumowanie zostaje do startu nastepnej */
static void ek1_teksty(char t[6][12])           /* dyst, czas, srednia, podjazd, moc sr., tetno sr.; "--" = brak */
{
    const staty_t *s = trwa_ost() ? ost.st : 0;
    for (int i = 0; i < 6; i++) snprintf(t[i], 12, "--");
    if (!s) { if (pods[0][0]) memcpy(t, pods, sizeof pods); return; }
    dyst_txt(t[0], 12, s->jazda.dyst_mm);
    czas_txt(t[1], 12, s->jazda.czas_ms);
    int sr = staty_v_sr10(&s->jazda), pw = staty_sr(s->jazda.pwr_sum, s->jazda.pwr_n), hr = staty_sr(s->jazda.hr_sum, s->jazda.hr_n);
    if (sr >= 0) x10_txt(t[2], 12, sr);
    if (s->alt_bylo) snprintf(t[3], 12, "%lu", (unsigned long)s->podj_m);
    if (pw >= 0) snprintf(t[4], 12, "%d", pw);
    if (hr >= 0) snprintf(t[5], 12, "%d", hr);
    if (s->jazda.dyst_mm) memcpy(pods, t, sizeof pods);
}
static void ek1_rysuj(void)
{
    static const uint8_t *const ik[6] = { ico_ROAD, ico_WATCH, ico_SPEED, ico_MOUNT, ico_BOLT, ico_HEART };
    static const uint32_t kol[6] = { RYS_NIE, RYS_ZOL, RYS_ZIE, RYS_POM, RYS_ZOL, RYS_CZE };
    char t[6][12];
    ek1_teksty(t);
    /* 5 wierszy co 28 px: przy 6 ikony nachodzily na siebie (zrzut z licznika). Bez miernika mocy w ostatnim wierszu tetno. */
    for (int w = 0; w < 5; w++) {
        int i = w == 4 && t[4][0] == '-' && t[5][0] != '-' ? 5 : w;
        wiersz(20 + w * 28, ik[i], kol[i], t[i], t[i][0] == '-' ? RYS_SZA : RYS_BIA);
    }
}

/* ---- 2: predkosc wzgledem sredniej z jazdy (pole 2400, ekran 1401) ----
 * Dlaczego: "jade szybciej czy wolniej niz zwykle w tej jezdzie" - roznica ze znakiem, zielona gdy >= 0, czerwona gdy ponizej.
 * Srednia = staty jazda (bez postojow), wiec po dluzszym postoju nie przesuwa sie sama. */
static bool delta_v10(int v10, const staty_t *s, int *dv, int *sr)
{
    if (!s || s->stan == ST_STOP || v10 < 0) return false;
    *sr = staty_v_sr10(&s->jazda);
    if (*sr < 0) return false;
    *dv = v10 - *sr;
    return true;
}
static void znak_x10(char *b, int n, int v) { snprintf(b, (size_t)n, "%s%d.%d", v < 0 ? "-" : "+", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10); }
static void ek2_rysuj(void)
{
    int dv = 0, sr = 0;
    bool ok = delta_v10(ost_ok ? ost.v10 : -1, ost_ok ? ost.st : 0, &dv, &sr);
    char b[16];
    if (ok) x10_txt(b, sizeof b, ost.v10); else snprintf(b, sizeof b, "--");
    wiersz(20, ico_SPEED, RYS_ZIE, b, ok ? RYS_BIA : RYS_SZA);
    if (ok) x10_txt(b, sizeof b, sr); else snprintf(b, sizeof b, "--");
    rys_tekst(RYS_20, 4, 78, "\xC5\x9Ar.", RYS_SZA);
    rys_prawo(RYS_20, 124, 78, b, ok ? RYS_BIA : RYS_SZA);
    if (ok) znak_x10(b, sizeof b, dv); else snprintf(b, sizeof b, "--");
    rys_prawo(RYS_40, 124, 136, b, ok ? (dv >= 0 ? RYS_ZIE : RYS_CZE) : RYS_SZA);
}

/* ---- 3: porownanie okrazen (ekran 1402) ----
 * Dlaczego z kopii: staty_okrazenie() zeruje licznik okrazenia w chwili klikniecia, a my wolamy co 1 s - ostatnie dane
 * zakonczonego okrazenia mamy wiec z poprzedniego kroku (brakuje najwyzej ostatniej sekundy). Nowe okrazenie = zmiana st->okr_nr. */
#define OKR_N 5
typedef struct { uint32_t czas_s; uint16_t v10; int16_t pwr; uint16_t nr; } okr_t;   /* v10 i pwr: -1 = brak */
static okr_t okr_l[OKR_N];                 /* [0] = najnowsze */
static uint8_t okr_ile;
static staty_odc_t okr_prev;                /* licznik okrazenia z poprzedniego kroku */
static uint16_t okr_nr_prev;

static void okr_zeruj(void) { memset(okr_l, 0, sizeof okr_l); okr_ile = 0; memset(&okr_prev, 0, sizeof okr_prev); okr_nr_prev = 0; }
static void okr_krok(const dod_wej_t *w)
{
    const staty_t *s = w->st;
    if (s->stan == ST_STOP || s->okr_nr == 0) { okr_nr_prev = 0; return; }
    if (okr_nr_prev && s->okr_nr > okr_nr_prev && okr_prev.czas_ms >= 1000) {
        memmove(&okr_l[1], &okr_l[0], sizeof okr_l[0] * (OKR_N - 1));
        okr_l[0] = (okr_t){ okr_prev.czas_ms / 1000, 0, 0, okr_nr_prev };
        int v = staty_v_sr10(&okr_prev), p = staty_sr(okr_prev.pwr_sum, okr_prev.pwr_n);
        okr_l[0].v10 = (uint16_t)(v < 0 ? 0 : v); okr_l[0].pwr = (int16_t)p;
        if (okr_ile < OKR_N) okr_ile++;
    }
    okr_nr_prev = s->okr_nr;
    okr_prev = s->okr;
}
static void ek3_rysuj(void)
{
    if (!okr_ile) { rys_srodek(RYS_13, 90, "Brak okr\xC4\x85\xC5\xBC" "e\xC5\x84", RYS_SZA); rys_ikona(ico_LAP, 64, 60, RYS_SZA); return; }
    int naj = 0;                                        /* najszybsze okrazenie (wg sredniej) - zielone */
    for (int i = 1; i < okr_ile; i++) if (okr_l[i].v10 > okr_l[naj].v10) naj = i;
    for (int i = 0; i < okr_ile; i++) {
        char b[16];
        int y = 40 + i * 28;
        uint32_t kol = i == naj && okr_ile > 1 ? RYS_ZIE : RYS_BIA;
        uint32_t c = okr_l[i].czas_s;
        if (c < 3600) snprintf(b, sizeof b, "%lu:%02lu", (unsigned long)(c / 60), (unsigned long)(c % 60));
        else snprintf(b, sizeof b, "%lu:%02lu", (unsigned long)(c / 3600), (unsigned long)(c / 60 % 60));
        rys_tekst(RYS_20, 2, y, b, c < 3600 ? kol : RYS_POM);
        x10_txt(b, sizeof b, okr_l[i].v10);
        rys_prawo(RYS_20, 126, y, b, kol);
        if (okr_l[i].pwr >= 0) snprintf(b, sizeof b, "%d", okr_l[i].pwr); else snprintf(b, sizeof b, "--");
        rys_prawo(RYS_13, 76 + 6, y - 2, b, kol == RYS_ZIE ? RYS_ZIE : RYS_ZOL);
    }
}

/* ---- 4: cel dystansu (pola 2401 i 2402, nastawa cel_km) ----
 * Dlaczego: "ile jeszcze i o ktorej bede" bez liczenia w glowie. Godzina dojazdu = zegar + pozostalo / srednia z jazdy
 * (bez postojow, jak pole Sr. predkosc), wiec liczy sie na jazde bez dalszych przerw. Cel 0 = pola puste. */
static bool cel_ile_mm(const staty_t *s, uint32_t *zostalo_mm)
{
    uint32_t cel = (uint32_t)SJ(EK_CEL_KM);
    if (!cel || !s || s->stan == ST_STOP) return false;
    uint32_t cel_mm = cel * 1000000u;                    /* 2000 km = 2e9 mm miesci sie w uint32 */
    *zostalo_mm = s->jazda.dyst_mm >= cel_mm ? 0 : cel_mm - s->jazda.dyst_mm;
    return true;
}
static bool cel_dojazd(const staty_t *s, const fun_dane_t *d, char *b, int n)
{
    uint32_t mm;
    if (!d->zegar_ok || !cel_ile_mm(s, &mm)) return false;
    int sr = staty_v_sr10(&s->jazda);
    if (sr <= 0 && mm) return false;                       /* nie ma sredniej - nie zgadujemy */
    uint64_t sek = mm ? (uint64_t)mm * 36u / ((uint64_t)sr * 1000u) : 0;   /* mm / (sr10 x 1000 / 36 mm na s) */
    uint32_t min = ((uint32_t)d->godz * 60u + (uint32_t)d->min + (uint32_t)((sek + (uint32_t)d->sek) / 60u % 1440u)) % 1440u;
    snprintf(b, (size_t)n, "%02lu:%02lu", (unsigned long)(min / 60), (unsigned long)(min % 60));
    return true;
}

/* ---- 5: cel sredniej predkosci (pole 2403, nastawa cel_v) ----
 * Dlaczego: wirtualny partner o stalej predkosci, ktory jedzie od startu jazdy. Liczymy na czasie jazdy (bez postojow, jak
 * srednia na liczniku): przed planem = przejechane ponad to, co zrobilby partner, podzielone przez jego predkosc.
 * Wynik "+m:ss" = jestes przed, "-m:ss" = za planem; zerowa roznica = srednia rowna celowi. */
static bool cel_partner(const staty_t *s, char *b, int n)
{
    int64_t cel = SJ(EK_CEL_V);
    if (cel <= 0 || !s || s->stan == ST_STOP || s->jazda.czas_ms < 1000) return false;
    int64_t plan_mm = cel * (int64_t)s->jazda.czas_ms / 36;                 /* mm: cel x 100 / 36 mm/s x s */
    int64_t diff = (int64_t)s->jazda.dyst_mm - plan_mm, den = cel * 1000;
    int64_t sek = (2 * diff * 36 + (diff < 0 ? -den : den)) / (2 * den);     /* zaokraglone do sekundy */
    int64_t a = sek < 0 ? -sek : sek;
    if (a > 5999) a = 5999;                                                  /* 99:59 */
    snprintf(b, (size_t)n, "%c%ld:%02ld", sek < 0 ? '-' : '+', (long)(a / 60), (long)(a % 60));
    return true;
}

/* ---- 6: wykres predkosci z ostatnich 10 min (ekran 1403) ----
 * Dlaczego slupki po 5 s: 600 probek x 2 B = 1,2 kB bylo by ok, ale ekran ma 120 px szerokosci - 1 slupek = 1 px = srednia z 5 s,
 * czyli 240 B i bez ostrych szpilek od zakrecania. Czas liczy sie tylko w jezdzie (postoje nie rozciagaja osi). */
#define WYK_BIN 120
#define WYK_BIN_MS 5000u
static uint16_t wyk_v[WYK_BIN];                 /* srednia z 5 s, km/h x10; indeks wyk_gl = nastepne miejsce */
static uint16_t wyk_gl, wyk_ile;
static uint64_t wyk_sum;                        /* v10 x ms biezacego (niepelnego) slupka */
static uint32_t wyk_ms;

static void wyk_zeruj(void) { memset(wyk_v, 0, sizeof wyk_v); wyk_gl = wyk_ile = 0; wyk_sum = 0; wyk_ms = 0; }
static void wyk_krok(const dod_wej_t *w)
{
    if (w->st->stan != ST_JAZDA || w->v10 < 0) return;
    wyk_sum += (uint64_t)w->v10 * w->dt_ms;
    wyk_ms += w->dt_ms;
    if (wyk_ms >= WYK_BIN_MS) {
        uint64_t v = wyk_sum / wyk_ms;
        wyk_v[wyk_gl] = (uint16_t)(v > 65535u ? 65535u : v);
        wyk_gl = (uint16_t)((wyk_gl + 1) % WYK_BIN);
        if (wyk_ile < WYK_BIN) wyk_ile++;
        wyk_sum = 0; wyk_ms = 0;
    }
}
/* slupek sprzed k slupkow (0 = najnowszy, razem z niepelnym biezacym, jesli ma >= 1 s); -1 = brak */
static int wyk_slupek(int k)
{
    int mam = wyk_ms >= 1000u;
    if (mam) { if (k == 0) return (int)(wyk_sum / wyk_ms); k--; }
    if (k >= wyk_ile) return -1;
    return wyk_v[(wyk_gl + WYK_BIN - 1 - k) % WYK_BIN];
}
static void ek6_rysuj(void)
{
    int mx = 0, n = 0;
    for (int k = 0; k < WYK_BIN + 1; k++) { int v = wyk_slupek(k); if (v < 0) break; n++; if (v > mx) mx = v; }
    int skala = mx < 200 ? 200 : (mx + 49) / 50 * 50;                        /* do pelnych 5 km/h, najmniej 20 */
    rys_ikona(ico_SPEED, 16, 34, RYS_ZIE);
    char b[16];
    if (n) x10_txt(b, sizeof b, mx); else snprintf(b, sizeof b, "--");
    rys_prawo(RYS_20, 124, 40, b, n ? RYS_BIA : RYS_SZA);
    const int y0 = 150, h = 96;                                               /* dol i wysokosc wykresu */
    rys_prost(4, y0 + 1, 120, 1, RYS_SZA);
    for (int k = 0; k < n; k++) {
        int v = wyk_slupek(k), hh = v * h / skala;
        if (hh < 1 && v > 0) hh = 1;
        rys_prost(123 - k, y0 - hh, 1, hh, v * 2 >= mx ? RYS_ZIE : RYS_NIE);
    }
}

/* ---- 7: odcinki co 5 km ze srednia (ekran 1404) ----
 * Dlaczego z interpolacja: licznik liczy co 1 s, a 5 km przy 40 km/h mija w ulamku sekundy - bez wyliczenia chwili przekroczenia
 * kazdy odcinek mialby blad do 1 s (0,1 km/h na wolnym podjezdzie). Czas i dystans bierzemy z jazdy (bez postojow). */
#define ODC_MM 5000000u
#define ODC_N 6
typedef struct { uint16_t km; uint16_t v10; } odc_t;      /* km = koniec odcinka (5, 10, ...) */
static odc_t odc_l[ODC_N];                                /* [0] = najnowszy */
static uint8_t odc_ile;
static uint32_t odc_nast_mm, odc_start_ms, odc_pd, odc_pc;   /* nastepna granica, poczatek odcinka, poprzednie d i czas */
static uint16_t odc_nr;
static bool odc_niep;                      /* pierwszy odcinek zaczety w srodku (wznowienie bez danych): nie trafia na liste */

static void odc_zeruj(void) { memset(odc_l, 0, sizeof odc_l); odc_ile = 0; odc_nast_mm = ODC_MM; odc_start_ms = 0; odc_pd = 0; odc_pc = 0; odc_nr = 0; odc_niep = false; }
static void odc_krok(const dod_wej_t *w)
{
    if (w->st->stan == ST_STOP) return;
    uint32_t d = w->st->jazda.dyst_mm, c = w->st->jazda.czas_ms;
    if (d < odc_pd || c < odc_pc) odc_zeruj();             /* nowy trening bez zeruj() (np. koniec jazdy w srodku) */
    if (!odc_pd && !odc_pc && d > 1000000u && d <= 0xFFFFFFFFu - ODC_MM) {   /* bez zmyslonych odcinkow ze sredniej calej jazdy */
        odc_nr = (uint16_t)(d / ODC_MM); odc_nast_mm = (odc_nr + 1u) * ODC_MM; odc_pd = d; odc_pc = c; odc_niep = true;
    }
    while (d >= odc_nast_mm) {
        uint32_t t = c;
        if (d > odc_pd) t = odc_pc + (uint32_t)((uint64_t)(c - odc_pc) * (odc_nast_mm - odc_pd) / (d - odc_pd));
        uint32_t dur = t > odc_start_ms ? t - odc_start_ms : 1;
        odc_nr++;
        if (odc_niep) { odc_niep = false; odc_start_ms = t; odc_nast_mm += ODC_MM; continue; }
        memmove(&odc_l[1], &odc_l[0], sizeof odc_l[0] * (ODC_N - 1));
        uint32_t v = 180000000u / dur;
        odc_l[0] = (odc_t){ (uint16_t)(odc_nr * 5u), (uint16_t)(v > 65535u ? 65535u : v) };
        if (odc_ile < ODC_N) odc_ile++;
        odc_start_ms = t;
        if (odc_nast_mm > 0xFFFFFFFFu - ODC_MM) { odc_pd = d; odc_pc = c; return; }   /* 4290 km: koniec zakresu uint32 */
        odc_nast_mm += ODC_MM;
    }
    odc_pd = d; odc_pc = c;
}
static void ek7_rysuj(void)
{
    if (!odc_ile) { rys_ikona(ico_ROAD, 64, 60, RYS_SZA); rys_srodek(RYS_13, 100, "pierwsze 5 km...", RYS_SZA); return; }
    int naj = 0;
    for (int i = 1; i < odc_ile; i++) if (odc_l[i].v10 > odc_l[naj].v10) naj = i;
    for (int i = 0; i < odc_ile; i++) {
        char b[16];
        int y = 40 + i * 23;
        uint32_t kol = i == naj && odc_ile > 1 ? RYS_ZIE : RYS_BIA;
        snprintf(b, sizeof b, "%u", odc_l[i].km);
        rys_tekst(RYS_20, 4, y, b, i == naj && odc_ile > 1 ? RYS_ZIE : RYS_SZA);
        x10_txt(b, sizeof b, odc_l[i].v10);
        rys_prawo(RYS_20, 124, y, b, kol);
    }
}

/* ---- 8: interwaly praca/odpoczynek (ekran 1405, nastawy int_praca, int_odp, int_powt) ----
 * Start i stop: OK przytrzymany, ale tylko gdy ekran interwalow jest widoczny. Dlaczego tak: klawisz() jest wolany zawsze
 * w widoku jazdy, a rysuj() tylko dla ekranu na wierzchu - zapamietujemy numer kroku ostatniego rysuj() i uznajemy ekran za
 * widoczny, jesli od niego minal najwyzej jeden krok (1 s). Na innych ekranach klawisz() oddaje false i OK dziala jak dotad.
 * Odliczanie idzie zawsze od zegara (dt), takze w pauzie i w STOP - to minutnik, nie dane treningu. Zmiana fazy = napis
 * i 3 tony (alarm UWAGA), bo w interwalach trzeba to uslyszec, nie patrzac. */
enum { INT_STOI = 0, INT_PRACA, INT_ODP, INT_KONIEC };
static uint8_t int_f, int_nr;
static int32_t int_ms, int_ms_calk;                     /* ile zostalo do konca fazy i ile trwa cala faza */
static uint32_t kroki_n, int_rys_n;                     /* licznik krokow i jego wartosc przy ostatnim rysuj() ekranu 1405 */
static bool int_rys_bylo;

static bool int_widoczny(void);
/* na ekranie interwalow sam dzwiek - napis zaslanialby odliczanie na 5 s; na innych ekranach takze napis */
static void int_alarm(const char *t, int dz) { dod_alarm(int_widoczny() ? "" : t, dz); }
static void int_nowa_faza(uint8_t f)
{
    char t[28];
    int_f = f;
    if (f == INT_PRACA) { int_ms_calk = (int32_t)SJ(EK_INT_PRACA) * 1000; snprintf(t, sizeof t, "Praca %u/%ld", int_nr, (long)SJ(EK_INT_POWT)); int_alarm(t, DOD_UWAGA); }
    else if (f == INT_ODP) { int_ms_calk = (int32_t)SJ(EK_INT_ODP) * 1000; snprintf(t, sizeof t, "Odpoczynek %u/%ld", int_nr, (long)SJ(EK_INT_POWT)); int_alarm(t, DOD_UWAGA); }
    else { int_ms_calk = 0; if (f == INT_KONIEC) int_alarm("Koniec interwa\xC5\x82\xC3\xB3w", DOD_UWAGA); }
    int_ms = int_ms_calk;
}
static void int_start(void) { int_nr = 1; int_nowa_faza(INT_PRACA); }
static void int_stop(void) { int_f = INT_STOI; int_ms = int_ms_calk = 0; int_nr = 0; }
static void int_krok(const dod_wej_t *w)
{
    if (int_f != INT_PRACA && int_f != INT_ODP) return;
    int_ms -= (int32_t)(w->dt_ms > 600000u ? 600000u : w->dt_ms);
    while (int_ms <= 0 && (int_f == INT_PRACA || int_f == INT_ODP)) {
        int32_t zapas = -int_ms;                        /* ile minelo za granice fazy - przechodzi na nastepna */
        if (int_f == INT_PRACA) {
            if (int_nr >= SJ(EK_INT_POWT)) { int_nowa_faza(INT_KONIEC); return; }
            if (SJ(EK_INT_ODP) > 0) int_nowa_faza(INT_ODP); else { int_nr++; int_nowa_faza(INT_PRACA); }
        } else { int_nr++; int_nowa_faza(INT_PRACA); }
        int_ms -= zapas;
    }
}
static bool int_widoczny(void) { return int_rys_bylo && kroki_n - int_rys_n <= 1; }
static bool ek8_klawisz(int klaw, int sposob)
{
    if (klaw != KRZ_K_OK || sposob != KRZ_DLUGO || !int_widoczny()) return false;
    if (int_f == INT_PRACA || int_f == INT_ODP) { int_stop(); dod_alarm("Stop interwa\xC5\x82\xC3\xB3w", DOD_CICHO); }
    else int_start();
    return true;
}
static void ek8_rysuj(void)
{
    int_rys_n = kroki_n; int_rys_bylo = true;
    char b[16];
    if (int_f == INT_STOI) {
        snprintf(b, sizeof b, "%ld:%02ld", (long)(SJ(EK_INT_PRACA) / 60), (long)(SJ(EK_INT_PRACA) % 60));
        wiersz(24, ico_BOLT, RYS_ZIE, b, RYS_BIA);
        snprintf(b, sizeof b, "%ld:%02ld", (long)(SJ(EK_INT_ODP) / 60), (long)(SJ(EK_INT_ODP) % 60));
        wiersz(56, ico_USPIENIE, RYS_NIE, b, RYS_BIA);
        snprintf(b, sizeof b, "x%ld", (long)SJ(EK_INT_POWT));
        wiersz(88, ico_LAP, RYS_ZOL, b, RYS_BIA);
        rys_srodek(RYS_13, 140, "OK dlugo = start", RYS_SZA);
        return;
    }
    if (int_f == INT_KONIEC) {
        rys_ikona(ico_LAP, 64, 60, RYS_ZOL);
        rys_srodek(RYS_20, 100, "Koniec", RYS_BIA);
        snprintf(b, sizeof b, "x%ld", (long)SJ(EK_INT_POWT));
        rys_srodek(RYS_20, 126, b, RYS_SZA);
        rys_srodek(RYS_13, 150, "OK dlugo = start", RYS_SZA);
        return;
    }
    uint32_t kol = int_f == INT_PRACA ? RYS_ZIE : RYS_NIE;
    int s = (int_ms + 999) / 1000;                                            /* w gore: 0:00 dopiero na zmianie fazy */
    rys_tekst(RYS_20, 4, 40, int_f == INT_PRACA ? "PRACA" : "PRZERWA", kol);
    if (s < 60) { snprintf(b, sizeof b, "%d", s); rys_prawo(RYS_80, 124, 128, b, kol); }
    else { snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); rys_prawo(RYS_40, 124, 110, b, kol); }
    snprintf(b, sizeof b, "%u/%ld", int_nr, (long)SJ(EK_INT_POWT));
    rys_prawo(RYS_20, 124, 150, b, RYS_BIA);
    int px = int_ms_calk > 0 ? (int)((int64_t)(int_ms_calk - int_ms) * 120 / int_ms_calk) : 0;   /* pasek postepu fazy */
    if (px < 0) px = 0;
    if (px > 120) px = 120;
    rys_prost(4, 154, 120, 3, RYS_CIE);
    rys_prost(4, 154, px, 3, kol);
}

/* ---- 9: gotowosc do jazdy (ekran 1406) ----
 * Dlaczego: przed wyjazdem jeden rzut oka zamiast szukania po ekranach, czy GPS ma pozycje, bateria starczy i czujniki sa
 * podlaczone. Ikona w kolorze stanu: zielony = gotowe, zolty = slabo (tylko bateria 15-29 %), czerwony = brak. Tetno i moc
 * tez swieca na czerwono, gdy czujnika nie ma - kto jezdzi bez nich, po prostu to ignoruje. Czujnik kola: kolo_czuj
 * (predkosc z czujnika, nie z GPS). Moc 0 W to czujnik jest, wiec zielony (brak = -1). */
enum { GOT_GPS, GOT_BAT, GOT_HR, GOT_PWR, GOT_KOLO, GOT_N };
static void got_stany(uint8_t st[GOT_N], int wart[GOT_N])       /* st: 0 czerwony, 1 zolty, 2 zielony; wart: liczba do pokazania lub -1 */
{
    const dod_wej_t *w = &ost;
    for (int i = 0; i < GOT_N; i++) { st[i] = 0; wart[i] = -1; }
    if (!ost_ok) return;
    st[GOT_GPS] = w->fix > 0 ? 2 : 0; wart[GOT_GPS] = w->sat >= 0 ? w->sat : -1;
    wart[GOT_BAT] = w->bat_pct;
    st[GOT_BAT] = w->bat_pct < 0 ? 0 : w->bat_pct >= 30 ? 2 : w->bat_pct >= 15 ? 1 : 0;
    st[GOT_HR] = w->hr > 0 ? 2 : 0; wart[GOT_HR] = w->hr > 0 ? w->hr : -1;
    st[GOT_PWR] = w->pwr >= 0 ? 2 : 0; wart[GOT_PWR] = w->pwr;
    st[GOT_KOLO] = w->kolo_czuj ? 2 : 0;
}
static void ek9_rysuj(void)
{
    static const uint8_t *const ik[GOT_N] = { ico_GPS, ico_BATERIA, ico_HEART, ico_BOLT, ico_WHEEL };
    uint8_t st[GOT_N]; int wa[GOT_N];
    got_stany(st, wa);
    for (int i = 0; i < GOT_N; i++) {
        char b[16];
        uint32_t kol = st[i] == 2 ? RYS_ZIE : st[i] == 1 ? RYS_ZOL : RYS_CZE;
        if (i == GOT_KOLO) snprintf(b, sizeof b, "%s", st[i] ? "OK" : "--");
        else if (wa[i] >= 0) snprintf(b, sizeof b, "%d", wa[i]);
        else snprintf(b, sizeof b, "--");
        wiersz(20 + i * 28, ik[i], kol, b, st[i] ? RYS_BIA : RYS_SZA);
    }
}

/* ---- 10: procent czasu w ruchu i czas postojow (pola 2404, 2405) ----
 * Dlaczego: sama srednia nie mowi, czy wolno jechalem, czy duzo stalem. Ruch = czas jazdy, calosc = czas od startu (z pauzami
 * i auto-pauza), postoje = roznica. Dane z staty_t, bez wlasnego stanu. */
static bool ruch_proc(const staty_t *s, char *b, int n)
{
    if (!s || s->stan == ST_STOP || s->czas_calk_ms < 1000) return false;
    uint64_t p = ((uint64_t)s->jazda.czas_ms * 100u + s->czas_calk_ms / 2) / s->czas_calk_ms;   /* zaokraglone */
    snprintf(b, (size_t)n, "%u", (unsigned)(p > 100 ? 100 : p));
    return true;
}
static bool postoje_czas(const staty_t *s, char *b, int n)
{
    if (!s || s->stan == ST_STOP) return false;
    czas_txt(b, n, s->czas_calk_ms > s->jazda.czas_ms ? s->czas_calk_ms - s->jazda.czas_ms : 0);
    return true;
}

/* ---- tablica pol i ekranow ---- */
static const dod_fun_t F[] = {
    { 1400, "Podsumowanie jazdy", "", ico_STATUS, "", RYS_ZIE },
    { 1401, "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87 vs \xC5\x9Ar.", "", ico_SPEED, "", RYS_ZIE },
    { 1402, "Por\xC3\xB3" "wnanie okr\xC4\x85\xC5\xBC" "e\xC5\x84", "", ico_LAP, "", RYS_TUR },
    { 2401, "Do celu", "km", ico_ROAD, "cel", RYS_NIE },
    { 2402, "Dojazd o", "", ico_ZEGAR, "cel", RYS_NIE },
    { 1403, "Wykres pr\xC4\x99" "dko\xC5\x9B" "ci 10 min", "", ico_SPEED, "", RYS_ZIE },
    { 1404, "Odcinki co 5 km", "", ico_ROAD, "", RYS_NIE },
    { 1405, "Interwa\xC5\x82y", "", ico_LAP, "", RYS_ZIE },
    { 1406, "Gotowo\xC5\x9B\xC4\x87 do jazdy", "", ico_STATUS, "", RYS_ZIE },
    { 2404, "Czas w ruchu", "%", ico_WATCH, "ruch", RYS_ZIE },
    { 2405, "Czas postoj\xC3\xB3w", "", ico_WATCH, "stoi", RYS_POM },
    { 2403, "Partner (\xC5\x9Ar. cel)", "min", ico_WATCH, "cel", RYS_ZIE },
    { 2400, "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87 - \xC5\x9Ar.", "km/h", ico_SPEED, "", RYS_ZIE },
};

static void ek_zeruj(void) { pods[0][0] = 0; okr_zeruj(); wyk_zeruj(); odc_zeruj(); if (int_f == INT_KONIEC) int_stop(); }

static void ek_krok(const dod_wej_t *w)
{
    ost = *w; ost_ok = true;
    okr_krok(w);
    wyk_krok(w);
    odc_krok(w);
    kroki_n++;
    int_krok(w);
}

static bool ek_wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    int dv, sr;
    switch (id) {
    case 2400:
        if (!d->st || !delta_v10(d->v10, d->st, &dv, &sr)) return false;
        znak_x10(b, n, dv);
        return true;
    case 2401: {
        uint32_t mm;
        if (!d->st || !cel_ile_mm(d->st, &mm)) return false;
        /* jak pole Dystans - do 99.9 z dziesiatymi, dalej bez */
        uint32_t hm = mm / 100000u;
        if (hm < 1000) x10_txt(b, n, (int)hm); else snprintf(b, (size_t)n, "%lu", (unsigned long)(hm / 10));
        return true;
    }
    case 2404: return d->st && ruch_proc(d->st, b, n);
    case 2405: return d->st && postoje_czas(d->st, b, n);
    case 2403: return d->st && cel_partner(d->st, b, n);
    case 2402: return d->st && cel_dojazd(d->st, d, b, n);
    default: return false;
    }
}

static int ek_tekst(char *b, int n, int argc, char **argv)       /* "dod ekran sum": liczby podsumowania jazdy */
{
    if (argc >= 1 && !strcmp(argv[0], "sum")) {
        char t[6][12];
        ek1_teksty(t);
        return snprintf(b, (size_t)n, "dyst %s czas %s sr %s podj %s moc %s hr %s\n", t[0], t[1], t[2], t[3], t[4], t[5]);
    }
    if (argc >= 1 && !strcmp(argv[0], "okr")) {        /* "dod ekran okr": ostatnie okrazenia nr czas_s v10 moc */
        int k = snprintf(b, (size_t)n, "okr %d:", okr_ile);
        for (int i = 0; i < okr_ile && k < n - 30; i++)
            k += snprintf(b + k, (size_t)(n - k), " #%u %lus %u.%u %dW", okr_l[i].nr, (unsigned long)okr_l[i].czas_s, okr_l[i].v10 / 10, okr_l[i].v10 % 10, okr_l[i].pwr);
        return k + snprintf(b + k, (size_t)(n - k), "\n");
    }
    if (argc >= 1 && !strcmp(argv[0], "wyk")) {         /* "dod ekran wyk": liczba slupkow i 8 najnowszych (km/h x10) */
        int k = snprintf(b, (size_t)n, "wyk %d:", wyk_ile);
        for (int i = 0; i < 8 && wyk_slupek(i) >= 0 && k < n - 10; i++) k += snprintf(b + k, (size_t)(n - k), " %d", wyk_slupek(i));
        return k + snprintf(b + k, (size_t)(n - k), "\n");
    }
    if (argc >= 1 && !strcmp(argv[0], "odc")) {         /* "dod ekran odc": odcinki 5 km, najnowszy pierwszy */
        int k = snprintf(b, (size_t)n, "odc %d:", odc_ile);
        for (int i = 0; i < odc_ile && k < n - 16; i++) k += snprintf(b + k, (size_t)(n - k), " #%u %u.%u", odc_l[i].km, odc_l[i].v10 / 10, odc_l[i].v10 % 10);
        return k + snprintf(b + k, (size_t)(n - k), "\n");
    }
    if (argc >= 1 && !strcmp(argv[0], "int")) {         /* "dod ekran int start|stop": minutnik interwalow bez przycisku */
        if (argc >= 2 && !strcmp(argv[1], "start")) int_start();
        else if (argc >= 2 && !strcmp(argv[1], "stop")) int_stop();
        return snprintf(b, (size_t)n, "int faza %u nr %u zostalo %ld ms\n", int_f, int_nr, (long)int_ms);
    }
    if (argc >= 1 && !strcmp(argv[0], "got")) {         /* "dod ekran got": stan 0/1/2 i wartosc: gps bat hr moc kolo */
        uint8_t st[GOT_N]; int wa[GOT_N];
        got_stany(st, wa);
        return snprintf(b, (size_t)n, "got gps %u/%d bat %u/%d hr %u/%d moc %u/%d kolo %u\n", st[0], wa[0], st[1], wa[1], st[2], wa[2], st[3], wa[3], st[4]);
    }
    return snprintf(b, (size_t)n, "dod ekran sum | okr | wyk | odc | int start|stop | got\n");
}

static bool ek_rysuj(uint16_t id)
{
    switch (id) {
    case 1400: ek1_rysuj(); return true;
    case 1401: ek2_rysuj(); return true;
    case 1402: ek3_rysuj(); return true;
    case 1403: ek6_rysuj(); return true;
    case 1404: ek7_rysuj(); return true;
    case 1405: ek8_rysuj(); return true;
    case 1406: ek9_rysuj(); return true;
    default: return false;
    }
}

static const dod_pam_t PAM[] = { DOD_PAM(okr_l), DOD_PAM(okr_ile), DOD_PAM(okr_prev), DOD_PAM(okr_nr_prev), DOD_PAM(wyk_v), DOD_PAM(wyk_gl), DOD_PAM(wyk_ile),
    DOD_PAM(wyk_sum), DOD_PAM(wyk_ms), DOD_PAM(odc_l), DOD_PAM(odc_ile), DOD_PAM(odc_nast_mm), DOD_PAM(odc_start_ms), DOD_PAM(odc_pd), DOD_PAM(odc_pc), DOD_PAM(odc_nr), DOD_PAM(odc_niep) };
const dod_grupa_t dod_ekran = { .nazwa = "ekran", .pam = PAM, .n_pam = (int)(sizeof PAM / sizeof PAM[0]), .zeruj = ek_zeruj, .krok = ek_krok, .fun = F, .n_fun = (int)(sizeof F / sizeof F[0]),
                                .wartosc = ek_wartosc, .rysuj = ek_rysuj, .klawisz = ek8_klawisz, .tekst = ek_tekst };
