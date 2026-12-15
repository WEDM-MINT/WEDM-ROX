/* dod_asyst.c - dodatki: asystent jazdy. Szkielet i zasady: dodatki.h.
 * Dlaczego: licznik ma sam przypominac i ostrzegac (pauza, picie, jedzenie, kilometry, tetno, moc, bateria,
 * czujniki, kola), ale ekran ma byc prosty, a licznik cichy - wiec wszystko jest fabrycznie WYLACZONE (0 = wylaczone),
 * a ekranu nie ma: pola do krzyzowki i krotkie napisy na 5 s. Nastawy: sj_asyst.h (rox stroj asy_...).
 * Dane liczone tylko przy st->stan == ST_JAZDA (poza pauza i bateria); RAM: kilkadziesiat bajtow, bez malloc. */
#include "dodatki.h"
#include "ikony.h"
#include "strojenie.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

enum { B_PAUZA = 1, B_BAT = 2, B_CZUJ = 4 };           /* bity nastawy asy_wl */
static bool wl(int b) { return (SJ(ASY_WL) & b) != 0; }

/* ASYST-1: zapomniana pauza. Reczna PAUZA (ST_PAUZA) nigdy nie konczy sie sama, a STOP konczy sie sam tylko
 * przy wlaczonym auto-starcie (staty.c) - wiec STOP liczymy tylko bez auto-startu, zeby nie dublowac. */
#define ZAP_V10   80        /* 8 km/h */
#define ZAP_MS    20000
#define ZAP_POWT  300000    /* powtorka, gdy dalej jedzie */

/* Licznik "co N" po rosnacej wartosci (czas jazdy, droga): true w kroku, w ktorym przekroczono kolejna wielokrotnosc okresu.
 * Zmiana okresu w trakcie jazdy albo cofniecie wartosci tylko synchronizuje, bez alarmu (zeby nie dzwonilo od razu). */
typedef struct { uint32_t okres, idx; } co_t;
static bool co_licz(co_t *c, uint32_t wart, uint32_t okres)
{
    if (!okres) { c->okres = 0; return false; }
    uint32_t i = wart / okres;
    if (c->okres != okres || i < c->idx) { c->okres = okres; c->idx = i; return false; }
    if (i > c->idx) { c->idx = i; return true; }
    return false;
}

/* Alarm progowy z histereza i powtorka: "pow" = wartosc powyzej progu, "pon" = wyraznie ponizej (histereza). Alarm po T ms ciaglego
 * "pow", potem uzbraja sie dopiero "pon" albo po R ms dalszego "pow" (przypomnienie, nie co chwile). Brak danych = ani pow, ani
 * pon (zeruje tylko odliczanie). */
typedef struct { uint32_t ms; bool uzbr; } pr_t;
static bool pr_krok(pr_t *p, bool pow, bool pon, uint32_t dt, uint32_t T, uint32_t R)
{
    if (pon) { p->uzbr = true; p->ms = 0; return false; }
    if (!pow) { p->ms = 0; return false; }
    p->ms += dt;
    if (p->uzbr ? p->ms >= T : (R && p->ms >= R)) { p->uzbr = false; p->ms = 0; return true; }
    return false;
}

static struct {
    pr_t hr, moc, kad;
    uint16_t pm_r[5]; uint8_t pm_n, pm_i, pm_wiek; uint16_t pm_mm; int pm_kolo;   /* przelozenie: ostatnie 5 s, stabilna wartosc (mm/obr), jej wiek */
    bool gk_on, gk_pow; int gk_kolo; uint8_t gk_n;                 /* sprawdzenie obwodu: odcinek trwa, napis juz byl, obwod uzyty, ile odcinkow */
    int32_t gk_la0, gk_lo0, gk_la, gk_lo, gk_alt0, gk_cq;          /* poczatek odcinka, ostatnia pozycja, wysokosc, cos(szerokosci) Q15 */
    uint32_t gk_path, gk_d0, gk_gps, gk_whl;                       /* droga GPS po krokach, droga z czujnika na starcie odcinka, sumy z odcinkow (mm) */
    uint32_t cz_ok[2], cz_brak[2];   /* tetno, moc: ms obecnosci / ms braku */
    int32_t zap_ms;
    co_t pic, jedz, km;
    uint32_t km_d0, km_t0;      /* poczatek biezacego odcinka: droga (mm) i czas jazdy (ms) */
} A;

static void zeruj(void) { memset(&A, 0, sizeof A); A.hr.uzbr = A.moc.uzbr = A.kad.uzbr = true; }

static void zap_pauza(const dod_wej_t *w)
{
    uint8_t s = w->st->stan;
    bool czeka = s == ST_PAUZA || (s == ST_STOP && !w->st->auto_start);
    if (!czeka || w->v10 < ZAP_V10) { A.zap_ms = 0; return; }
    A.zap_ms += (int32_t)w->dt_ms;
    if (A.zap_ms >= ZAP_MS) {
        dod_alarm(s == ST_PAUZA ? "Pauza! Jedziesz" : "Stop! Jedziesz", DOD_INFO);
        A.zap_ms = ZAP_MS - ZAP_POWT;
    }
}

/* ASYST-2: picie co N minut jazdy (czas jazdy ze staty: bez pauz i postojow) */
static void picie(const dod_wej_t *w)
{
    if (co_licz(&A.pic, w->st->jazda.czas_ms, (uint32_t)SJ(ASY_PICIE) * 60000u)) dod_alarm("Czas na picie", DOD_INFO);
}

/* ASYST-3: jedzenie co N minut jazdy. Wariant "co N kcal" pominiety: nastaw jest tylko 8 na grupe, a kcal z pracy
 * (staty.praca_mj, 1 kJ = ok. 1 kcal) znaja tylko ci, co maja miernik mocy - czas dziala dla wszystkich. */
static void jedzenie(const dod_wej_t *w)
{
    if (co_licz(&A.jedz, w->st->jazda.czas_ms, (uint32_t)SJ(ASY_JEDZ) * 60000u)) dod_alarm("Czas na jedzenie", DOD_INFO);
}

/* ASYST-4: napis co N km. Staty maja tylko jedno okrazenie reczne (staty_okrazenie zmienialoby dane innych pol, a st
 * jest const), wiec odcinki licze tu: poczatek odcinka = droga i czas jazdy z chwili poprzedniego napisu. */
static void fmt_czas(char *b, int n, uint32_t s)
{
    if (s < 3600) snprintf(b, (size_t)n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
    else snprintf(b, (size_t)n, "%uh%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60));
}
static void kilometry(const dod_wej_t *w)
{
    const staty_odc_t *j = &w->st->jazda;
    uint32_t o0 = A.km.okres, i0 = A.km.idx, okres = (uint32_t)SJ(ASY_KM) * 1000000u;
    if (co_licz(&A.km, j->dyst_mm, okres)) {
        uint32_t dt = j->czas_ms - A.km_t0, dd = j->dyst_mm - A.km_d0;
        if (j->czas_ms > A.km_t0 && j->dyst_mm >= A.km_d0) {
            uint32_t v10 = (uint32_t)((uint64_t)dd * 36 / dt);
            char tc[12], t[40];
            fmt_czas(tc, sizeof tc, (dt + 500) / 1000);
            snprintf(t, sizeof t, "%u km: %u.%u  %s", (unsigned)(A.km.idx * (uint32_t)SJ(ASY_KM)), (unsigned)(v10 / 10), (unsigned)(v10 % 10), tc);
            dod_alarm(t, DOD_INFO);
        }
        A.km_d0 = j->dyst_mm; A.km_t0 = j->czas_ms;
    } else if (A.km.okres != o0 || A.km.idx != i0 || j->dyst_mm < A.km_d0) {   /* synchronizacja: odcinek liczy sie od teraz */
        bool poczatek = A.km.idx == 0;                    /* przed pierwszym progiem: odcinek od startu jazdy */
        A.km_d0 = poczatek ? 0 : j->dyst_mm; A.km_t0 = poczatek ? 0 : j->czas_ms;
    }
}

/* ASYST-5: za wysokie tetno: >= progu przez 10 s; ponowne uzbrojenie po spadku o 5 bpm, przypomnienie co 2 min. Tetno 0 i brak = nieznane. */
#define HR_T_MS   10000
#define HR_HIST   5
#define HR_POWT   120000
static void tetno(const dod_wej_t *w)
{
    int p = (int)SJ(ASY_HR);
    if (p <= 0) { A.hr = (pr_t){ 0, true }; return; }
    bool zn = w->hr > 0;
    if (pr_krok(&A.hr, zn && w->hr >= p, zn && w->hr < p - HR_HIST, w->dt_ms, HR_T_MS, HR_POWT))
        dod_alarm("Za wysokie t\xC4\x99tno", DOD_UWAGA);
}

/* ASYST-6: (a) moc ponad progiem: srednia 3 s (staty_pwr_okno) >= progu przez 30 s, uzbrojenie po spadku ponizej 90 %
 * progu, przypomnienie co 5 min. (b) za niska kadencja pod obciazeniem: moc 3 s >= 120 W, kadencja 1..prog-1 przez 15 s;
 * uzbrojenie po kadencji >= prog+5 albo po zluzowaniu ponizej 100 W; kadencja 0 (wybieg) i brak danych tylko zeruja odliczanie. */
#define MOC_T_MS   30000
#define MOC_POWT   300000
#define KAD_OBC_W  120
#define KAD_LUZ_W  100
#define KAD_HIST   5
#define KAD_T_MS   15000
#define KAD_POWT   120000
static void moc_kad(const dod_wej_t *w)
{
    int p = (int)SJ(ASY_MOC), k = (int)SJ(ASY_KAD), p3 = staty_pwr_okno(w->st, 3);
    if (p <= 0) A.moc = (pr_t){ 0, true };
    else if (pr_krok(&A.moc, p3 >= p, p3 >= 0 && p3 < p * 9 / 10, w->dt_ms, MOC_T_MS, MOC_POWT))
        dod_alarm("Moc ponad progiem", DOD_INFO);
    if (k <= 0) A.kad = (pr_t){ 0, true };
    else if (pr_krok(&A.kad, p3 >= KAD_OBC_W && w->cad > 0 && w->cad < k,
                     (w->cad >= k + KAD_HIST) || (p3 >= 0 && p3 < KAD_LUZ_W), w->dt_ms, KAD_T_MS, KAD_POWT))
        dod_alarm("Za niska kadencja", DOD_INFO);
}

/* ASYST-7: czas pracy baterii z tempa spadku procentow. Odcinek pomiaru zaczyna sie w chwili PIERWSZEJ zmiany procentu
 * (wtedy znamy moment co do sekundy), wiarygodny dopiero po spadku o 3 % (procenty baterii skacza co 1 %, a zuzycie zalezy od
 * podswietlenia i radia - to szacunek, nie obietnica). Ladowanie (USB) albo wzrost procentu zaczyna pomiar od nowa. Stan zostaje
 * miedzy jazdami (nie zeruje sie w zeruj()), bo licznik zyje dluzej niz jedna jazda. Czas liczony z sum dt (nie z zegara),
 * wiec spanie licznika (krok nie dziala) lekko zawyza wynik. Ostrzezenia przy 20 % i 10 % (nastawa asy_wl bit 2). */
#define BAT_SPADEK_MIN 3
typedef struct { int prev, base; uint32_t acc, base_ms; int min_left; bool w20, w10; int sim; bool sim_usb; } bt_t;
static bt_t BT = { -1, -1, 0, 0, -1, false, false, -2, false };

static void bateria(const dod_wej_t *w)
{
    int pct = BT.sim != -2 ? BT.sim : w->bat_pct;
    bool usb = BT.sim != -2 ? BT.sim_usb : w->usb;
    BT.acc += w->dt_ms;
    BT.min_left = -1;
    if (pct < 0 || usb) { BT.base = -1; BT.prev = pct < 0 ? -1 : pct; BT.w20 = BT.w10 = false; return; }
    if (BT.prev >= 0 && pct > BT.prev) BT.base = -1;
    if (BT.prev >= 0 && pct < BT.prev && BT.base < 0) { BT.base = pct; BT.base_ms = BT.acc; }
    BT.prev = pct;
    if (BT.base >= 0 && BT.base - pct >= BAT_SPADEK_MIN) {
        uint64_t m = (uint64_t)pct * (BT.acc - BT.base_ms) / (uint32_t)(BT.base - pct) / 60000u;
        BT.min_left = m > 99 * 60 + 59 ? 99 * 60 + 59 : (int)m;
    }
    if (!wl(B_BAT)) return;
    if (pct > 25) { BT.w20 = BT.w10 = false; return; }
    bool d10 = pct <= 10 && !BT.w10, d20 = !d10 && pct <= 20 && !BT.w20;
    if (!d10 && !d20) return;
    BT.w20 = true; if (d10) BT.w10 = true;
    char t[40];
    if (BT.min_left >= 0) snprintf(t, sizeof t, "Bateria %d%% %d:%02d", pct, BT.min_left / 60, BT.min_left % 60);
    else snprintf(t, sizeof t, "Bateria %d%%", pct);
    dod_alarm(t, d10 ? DOD_UWAGA : DOD_INFO);
}

/* ASYST-9: przelozenie z predkosci i kadencji. Droga na obrot korby: v / (obr/s) = v10 x 5000 / (3 x kadencja) mm
 * (km/h x10 -> m/s = v10/36; x 60 / kadencja; x 1000 mm). Stosunek = ta droga / obwod kola (ile obrotow kola na obrot korby).
 * Tylko przy pedalowaniu (kadencja >= 40, moc 0 = wybieg odpada), predkosc z czujnika kola (GPS spoznia sie i szumi) i
 * po ustabilizowaniu: 5 kolejnych sekund w granicach 5 %. Wartosc trzymana 5 s po ustaniu warunkow, potem "--". */
#define PM_V10_MIN  80
#define PM_CAD_MIN  40
#define PM_N        5
#define PM_TRZYMAJ  5
static void przelozenie(const dod_wej_t *w)
{
    A.pm_kolo = w->kolo_mm;
    bool pedaluje = w->st->stan == ST_JAZDA && w->v10 >= PM_V10_MIN && w->cad >= PM_CAD_MIN && w->kolo_czuj && w->pwr != 0 && w->kolo_mm > 0;
    if (A.pm_wiek < 250) A.pm_wiek++;
    if (!pedaluje) { A.pm_n = 0; return; }
    uint32_t mm = (uint32_t)w->v10 * 5000u / (3u * (uint32_t)w->cad);
    A.pm_r[A.pm_i] = (uint16_t)(mm > 65535u ? 65535u : mm);
    A.pm_i = (uint8_t)((A.pm_i + 1) % PM_N);
    if (A.pm_n < PM_N) A.pm_n++;
    if (A.pm_n < PM_N) return;
    uint32_t mn = 65535, mx = 0, sum = 0;
    for (int i = 0; i < PM_N; i++) { uint32_t r = A.pm_r[i]; sum += r; if (r < mn) mn = r; if (r > mx) mx = r; }
    if ((mx - mn) * 100 <= mx * 5) { A.pm_mm = (uint16_t)(sum / PM_N); A.pm_wiek = 0; }
}

/* ASYST-10: sprawdzenie obwodu kola z GPS. Odcinek: >= 1 km, GPS z fixem i >= 6 satelitami, predkosc z czujnika kola
 * >= 15 km/h, bez skokow pozycji, PROSTY (cieciwa >= 99,8 % drogi z krokow - krzywa zanizylaby GPS) i ROWNY (roznica wysokosci z
 * barometru <= 3 % cieciwy). Droga GPS = cieciwa (szum 1 Hz zawyzalby sume krokow), droga z czujnika = przyrost staty.jazda.dyst_mm
 * na tym samym odcinku. Proponowany obwod = obwod uzyty x droga GPS / droga z czujnika, z sum odcinkow. Obwodu NIE zmieniamy sami. */
#define GK_ODC_MM    1000000u
#define GK_V10_MIN   150
#define GK_SAT_MIN   6
#define GK_PROSTO    998      /* cieciwa / droga, promile */
#define GK_PLASKO    3        /* % cieciwy */
#define GK_ODC_NAPIS 2        /* tyle odcinkow (ok. 2 km) trzeba do napisu */
static int32_t cos_q15(int32_t lat)
{
    static const int16_t T[91] = {          /* cos(0..90 stopni) x 32768, interpolacja liniowa (blad < 0,005 %) */
        32768, 32763, 32748, 32723, 32688, 32643, 32588, 32524, 32449, 32365, 32270, 32166, 32052, 31928, 31795,
        31651, 31499, 31336, 31164, 30983, 30792, 30592, 30382, 30163, 29935, 29698, 29452, 29197, 28932, 28660,
        28378, 28088, 27789, 27482, 27166, 26842, 26510, 26170, 25822, 25466, 25102, 24730, 24351, 23965, 23571,
        23170, 22763, 22348, 21926, 21498, 21063, 20622, 20174, 19720, 19261, 18795, 18324, 17847, 17364, 16877,
        16384, 15886, 15384, 14876, 14365, 13848, 13328, 12803, 12275, 11743, 11207, 10668, 10126, 9580, 9032,
        8481, 7927, 7371, 6813, 6252, 5690, 5126, 4560, 3993, 3425, 2856, 2286, 1715, 1144, 572,
        0 };
    int64_t a = lat < 0 ? -(int64_t)lat : lat;
    int i = (int)(a / 10000000), f = (int)(a % 10000000);
    if (i >= 90) return 0;
    return T[i] + (int32_t)((int64_t)(T[i + 1] - T[i]) * f / 10000000);
}
static uint32_t isqrt64(uint64_t x)
{
    uint64_t r = 0, b = 1ull << 62;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (uint32_t)r;
}
static uint32_t odl_mm(int32_t la0, int32_t lo0, int32_t la1, int32_t lo1, int32_t cq)   /* 1e-7 stopnia = 11,132 mm */
{
    int64_t dy = (int64_t)(la1 - la0) * 11132 / 1000;
    int64_t dx = (int64_t)(lo1 - lo0) * 11132 / 1000 * cq / 32768;
    return isqrt64((uint64_t)(dx * dx + dy * dy));
}
static void gk_start(const dod_wej_t *w)
{
    A.gk_on = true; A.gk_la0 = A.gk_la = w->lat; A.gk_lo0 = A.gk_lo = w->lon; A.gk_cq = cos_q15(w->lat);
    A.gk_path = 0; A.gk_d0 = w->st->jazda.dyst_mm; A.gk_alt0 = w->alt_cm;
}
static int gk_obwod(void)      /* proponowany obwod, mm; -1 = jeszcze za malo danych */
{
    if (A.gk_n < 1 || !A.gk_whl || A.gk_kolo <= 0) return -1;
    return (int)((uint64_t)(uint32_t)A.gk_kolo * A.gk_gps / A.gk_whl);
}
static void kolo_gps(const dod_wej_t *w)
{
    const staty_odc_t *j = &w->st->jazda;
    bool ok = w->st->stan == ST_JAZDA && w->fix > 0 && w->sat >= GK_SAT_MIN && w->kolo_czuj && w->v10 >= GK_V10_MIN && w->alt_ok && w->kolo_mm > 0;
    if (!ok) { A.gk_on = false; return; }
    if (w->kolo_mm != A.gk_kolo) { A.gk_kolo = w->kolo_mm; A.gk_gps = A.gk_whl = 0; A.gk_n = 0; A.gk_on = false; }
    if (!A.gk_on || j->dyst_mm < A.gk_d0) { gk_start(w); return; }
    uint32_t krok_mm = odl_mm(A.gk_la, A.gk_lo, w->lat, w->lon, A.gk_cq);
    uint32_t spodz_mm = (uint32_t)((uint64_t)w->v10 * w->dt_ms / 36);
    if (krok_mm > 2 * spodz_mm + 30000u) { gk_start(w); return; }          /* skok pozycji: odcinek od nowa */
    A.gk_path += krok_mm; A.gk_la = w->lat; A.gk_lo = w->lon;
    if (A.gk_path < GK_ODC_MM) return;
    uint32_t ciec = odl_mm(A.gk_la0, A.gk_lo0, w->lat, w->lon, A.gk_cq), kolo = j->dyst_mm - A.gk_d0;
    int32_t dh_mm = (w->alt_cm - A.gk_alt0) * 10;
    if (dh_mm < 0) dh_mm = -dh_mm;
    if ((uint64_t)ciec * 1000 >= (uint64_t)A.gk_path * GK_PROSTO && (uint64_t)dh_mm * 100 <= (uint64_t)ciec * GK_PLASKO && kolo > 0) {
        if (A.gk_gps > 2000000000u) { A.gk_gps /= 2; A.gk_whl /= 2; }     /* nie przepelni sie przy kilku tysiacach km */
        A.gk_gps += ciec; A.gk_whl += kolo;
        if (A.gk_n < 255) A.gk_n++;
    }
    gk_start(w);
    int o = gk_obwod(), prog = (int)SJ(ASY_KOLO);
    if (prog > 0 && !A.gk_pow && A.gk_n >= GK_ODC_NAPIS && o > 0) {
        int roz = o > w->kolo_mm ? o - w->kolo_mm : w->kolo_mm - o;
        if ((int64_t)roz * 1000 > (int64_t)prog * w->kolo_mm) {
            char t[40];
            snprintf(t, sizeof t, "Ko\xC5\x82o? %d mm", o);
            dod_alarm(t, DOD_INFO);
            A.gk_pow = true;
        }
    }
}

static bool wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    (void)d;
    if (id == 2304 && gk_obwod() > 0) { snprintf(b, (size_t)n, "%d", gk_obwod()); return true; }
    if ((id == 2302 || id == 2303) && A.pm_mm && A.pm_wiek <= PM_TRZYMAJ && A.pm_kolo > 0) {
        uint32_t k = (uint32_t)A.pm_kolo;                  /* v w setnych: metry albo stosunek, zaokraglone */
        uint32_t v = id == 2302 ? ((uint32_t)A.pm_mm + 5u) / 10u : ((uint32_t)A.pm_mm * 100u + k / 2) / k;
        snprintf(b, (size_t)n, "%u.%02u", (unsigned)(v / 100), (unsigned)(v % 100));
        return true;
    }
    if (id == 2301 && BT.min_left >= 0) { snprintf(b, (size_t)n, "%d:%02d", BT.min_left / 60, BT.min_left % 60); return true; }
    return false;
}

static const dod_fun_t FUN[] = {
    { 2304, "Obwod kola z GPS", "mm", ico_WHEEL, "", 0x3CAAFFu },    /* propozycja, nie zmienia ustawionego obwodu */
    { 2302, "Metry na obrot", "m", ico_CRANK, "", 0x28DCD2u },       /* droga na jeden obrot korby */
    { 2303, "Przelozenie", "", ico_PRZERZUTKA, "", 0xFFFFFFu },       /* obroty kola na obrot korby */
    { 2301, "Czas baterii", "", ico_BATERIA, "", 0x3CDC5Au },   /* h:min do rozladowania */
};

/* ASYST-8: utrata czujnika w jezdzie. Czujnik musial dzialac >= 60 s (inaczej to tylko niepolaczony), a brak trwa 15 s:
 * jeden napis, po powrocie cisza, kolejny alarm dopiero po nastepnych 60 s dzialania. Kadencja idzie z miernika mocy, wiec nie jest
 * zglaszana osobno. Tetno 0 i moc -1 = brak. Liczy tylko w jezdzie (w pauzie czujnik moze byc celowo wylaczony). */
#define CZ_OK_MS    60000
#define CZ_BRAK_MS  15000
static bool czujnik(int i, bool jest, uint32_t dt)
{
    if (jest) { A.cz_brak[i] = 0; if (A.cz_ok[i] < 3600000u) A.cz_ok[i] += dt; return false; }
    if (A.cz_ok[i] < CZ_OK_MS) { A.cz_ok[i] = 0; A.cz_brak[i] = 0; return false; }
    A.cz_brak[i] += dt;
    if (A.cz_brak[i] < CZ_BRAK_MS) return false;
    A.cz_ok[i] = 0; A.cz_brak[i] = 0;
    return true;
}
static void czujniki(const dod_wej_t *w)
{
    if (czujnik(0, w->hr > 0, w->dt_ms)) dod_alarm("Brak t\xC4\x99tna", DOD_INFO);
    if (czujnik(1, w->pwr >= 0, w->dt_ms)) dod_alarm("Brak mocy", DOD_INFO);
}

static void krok(const dod_wej_t *w)
{
    bateria(w);
    przelozenie(w);
    kolo_gps(w);
    if (wl(B_PAUZA)) zap_pauza(w); else A.zap_ms = 0;
    if (w->st->stan == ST_JAZDA) { picie(w); jedzenie(w); kilometry(w); tetno(w); moc_kad(w); if (wl(B_CZUJ)) czujniki(w); }
}

static int tekst(char *b, int n, int argc, char **argv)
{
    if (argc >= 1 && !strcmp(argv[0], "reset")) {
        zeruj();
        BT = (bt_t){ -1, -1, 0, 0, -1, false, false, -2, false };
        return snprintf(b, (size_t)n, "asyst: wyzerowany\n");
    }
    if (argc >= 2 && !strcmp(argv[0], "bat")) {      /* test bez rozladowywania: "dod asyst bat 21 [usb]", "dod asyst bat off" */
        BT.sim = strcmp(argv[1], "off") ? atoi(argv[1]) : -2; BT.sim_usb = argc >= 3 && !strcmp(argv[2], "usb");
        BT.base = -1; BT.prev = -1; BT.w20 = BT.w10 = false;
        return snprintf(b, (size_t)n, "asyst: bateria udawana %d%s\n", BT.sim, BT.sim_usb ? " usb" : "");
    }
    return snprintf(b, (size_t)n, "asyst: bat=%d%% zostalo=%d min, pauza=%ld\n", BT.prev, BT.min_left, (long)A.zap_ms);
}

static const dod_pam_t PAM[] = { DOD_PAM(A) };
const dod_grupa_t dod_asyst = { .nazwa = "asyst", .pam = PAM, .n_pam = (int)(sizeof PAM / sizeof PAM[0]), .zeruj = zeruj, .krok = krok, .wartosc = wartosc, .fun = FUN, .n_fun = (int)(sizeof FUN / sizeof FUN[0]), .tekst = tekst };
