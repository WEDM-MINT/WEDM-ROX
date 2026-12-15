/* dod_moc.c - dodatki: moc i tetno. Szkielet i zasady: dodatki.h.
 * Dlaczego tak: wszystko liczy sie w "tikach" po 1 s jazdy (ST_JAZDA), a krok() moze przyjsc
 * co 950..3000 ms - reszta ms jest pamietana, wiec sumy nie rosna ani nie maleja od zmiany dt. Postoj, pauza i auto-pauza
 * nie dodaja tikow. Dane po koncu jazdy zostaja do startu nastepnej (podpowiedz FTP, podsumowanie), zeruj() je kasuje.
 * Brak danej = -1 -> wartosc() zwraca false. Bez malloc, bez duzych tablic na stosie. */
#include <stdio.h>
#include <string.h>
#include "dodatki.h"
#include "strefy.h"
#include "ikony.h"
#include "rys.h"

#define P_MAX 2500            /* W; wiecej to blad czujnika, a 4. potega w uint64 ma zapas na 24 h */

static struct {
    uint32_t wb_rem, rem_ms;          /* reszta ms do pelnej sekundy */
    uint32_t t;               /* sekundy jazdy */
    int p_now, hr_now;        /* ostatnie odczyty (takze w pauzie) */
    /* 1 NP/IF/TSS */
    int16_t pw[30]; uint8_t pi; int32_t np_sum; uint32_t np_n, n4, pwr_n; uint64_t s4;
    /* 2 kalorie */
    uint64_t e_j, e_hr; uint32_t kal_n;
    /* 4 W'bal */
    int32_t wb, wb_min; bool wb_ok;
    /* 5 rekordy mocy */
    int16_t r[1200]; uint16_t ri; uint32_t rn, rs[4]; uint16_t rb[4];
    /* 6 czas w strefach (s): moc, tetno */
    uint32_t zs[STR_ZESTAWOW][STR_MAX];
    /* 7 EF i rozjazd tetna do mocy */
    uint32_t h_sum, h_n, blen, bt; uint8_t bi;
    struct { uint32_t ps, hs, n; } bl[64];
    /* 8 jazda bez pedalowania */
    uint32_t ped_n, ped_zero;
    /* 10 TRIMP */
    uint64_t tr_acc; uint32_t tr_n;
} S;
static uint16_t tr_tab[101];      /* 0,64 x e^(k x x) x 1000 dla x = 0..100 % rezerwy tetna; poza S, bo zalezy od plci, nie od jazdy */
static int8_t tr_plec = -1;
static uint8_t byl = ST_STOP;

static uint32_t isq(uint64_t x)    /* pierwiastek calkowity (w dol) */
{
    uint64_t r = 0, b = 1ull << 62;
    while (b > x) b >>= 2;
    while (b) { if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (uint32_t)r;
}
static int przytnij(int p) { return p < 0 ? 0 : p > P_MAX ? P_MAX : p; }

/* 1. NP (wzor): srednia kroczaca 30 s mocy, do 4. potegi, srednia z tego, pierwiastek 4. stopnia.
 * Pierwsze 29 s nie wchodzi do sredniej (niepelne okno zanizaloby NP). Brak czujnika w tiku liczy sie jako 0 W w oknie. */
static void np_tik(int p)
{
    int v = przytnij(p);
    int old = S.np_n >= 30 ? S.pw[S.pi] : 0;
    S.np_sum += v - old;
    S.pw[S.pi] = (int16_t)v;
    S.pi = (uint8_t)((S.pi + 1) % 30);
    S.np_n++;
    if (p >= 0) S.pwr_n++;
    if (S.np_n >= 30) {
        uint64_t a = (uint64_t)((S.np_sum + 15) / 30);
        S.s4 += a * a * a * a;
        S.n4++;
    }
}
static int np_war(void) { return S.n4 && S.pwr_n >= 30 ? (int)isq(isq(S.s4 / S.n4)) : -1; }

/* 2. Kalorie (id 7), zawsze SZACUNEK (dopisek "szac."). Z miernika mocy: kcal = kJ (sprawnosc ok. 24 %, 1 kJ = 0,996 kcal,
 * WZORY.md pkt 4). Bez miernika: wzor Keytel 2005 z tetna, waga, wieku i plci (kJ/min x 1e4, pkt 5), bo tetno jest zawsze dostepne.
 * Sekunda z moca nie dolicza tetna (bez podwojnego liczenia). Keytel dla niskiego tetna daje < 0 -> 0. */
static void kal_tik(int p, int hr)
{
    if (p >= 0) { S.e_j += (uint32_t)przytnij(p); S.kal_n++; }
    else if (hr > 0) {
        int h = hr > 250 ? 250 : hr, kg = (int)SJ(MOC_WAGA), wiek = (int)SJ(MOC_WIEK);
        int32_t v = SJ(MOC_PLEC) ? 4472 * h - 1263 * kg + 740 * wiek - 204022 : 6309 * h + 1988 * kg + 2017 * wiek - 550969;
        if (v > 0) S.e_hr += (uint32_t)v;
        S.kal_n++;
    }
}
static int kal_war(void)
{
    if (!S.kal_n) return -1;
    return (int)((S.e_j * 2510400u / 1000u + S.e_hr + 1255200u) / 2510400u);   /* 1e4 x 60 x 4,184 = 2510400 na kcal */
}

/* 4. W'bal - zapas sil ponad progiem (Skiba 2015, wersja rozniczkowa; GoldenCheetah "W'bal diff"). CP = FTP ze stref, W' z nastawy moc_wprim.
 * Moc ponad CP zuzywa zapas o (P - CP) J na sekunde; ponizej CP zapas wraca o (CP - P) x (W' - W'bal) / W' na sekunde, wiec im blizej pelnego,
 * tym wolniej (staly czas ok. W'/CP s przy 0 W). Dzielenie w gore, zeby ostatnie dzule tez wrocily. Brak czujnika w tiku = 0 W. */
static void wb_tik(int p)
{
    int32_t w = SJ(MOC_WPRIM), cp = strefy_ust.ftp;
    if (!S.wb_ok) { S.wb = S.wb_min = w; S.wb_ok = true; }
    if (S.wb > w) S.wb = w;                     /* W' zmniejszone w czasie jazdy */
    if (cp <= 0) return;
    int pp = przytnij(p);
    if (pp > cp) S.wb -= pp - cp;
    else if (S.wb < w) {
        int64_t x = (int64_t)(cp - pp) * (int64_t)(w - S.wb);
        S.wb += (int32_t)((x + w - 1) / w);
        if (S.wb > w) S.wb = w;
    }
    if (S.wb < -w) S.wb = -w;
    if (S.wb < S.wb_min) S.wb_min = S.wb;
}
/* procent zapasu 0..100; -1 = brak (bez miernika mocy, bez FTP albo przed jazda) */
static int wb_proc(int32_t j)
{
    int32_t w = SJ(MOC_WPRIM);
    if (!S.pwr_n || !S.wb_ok || strefy_ust.ftp <= 0 || w <= 0) return -1;
    return j <= 0 ? 0 : j >= w ? 100 : (int)((int64_t)j * 100 / w);
}

/* 5. Rekordy mocy jazdy: najlepsza srednia z 5 s, 1 min, 5 min i 20 min. Pamiec 20 min mocy (1200 x int16 = 2,4 kB), na kazde okno
 * biezaca suma (dodaje nowa probke, odejmuje ta sprzed okna) - bez petli po oknie. Brak czujnika w tiku = 0 W; bez zadnego pomiaru mocy
 * w jezdzie rekordow nie ma. Rekord okna pojawia sie dopiero, gdy jazda trwala co najmniej tyle (20 min -> po 20 min). */
static const uint16_t RL[4] = { 5, 60, 300, 1200 };
static void rek_tik(int p)
{
    int v = przytnij(p);
    for (int k = 0; k < 4; k++) {
        if (S.rn >= RL[k]) S.rs[k] -= (uint32_t)S.r[(S.ri + 1200 - RL[k]) % 1200];
        S.rs[k] += (uint32_t)v;
    }
    S.r[S.ri] = (int16_t)v;
    S.ri = (uint16_t)((S.ri + 1) % 1200);
    S.rn++;
    for (int k = 0; k < 4; k++)
        if (S.rn >= RL[k]) { uint32_t b = (S.rs[k] + RL[k] / 2u) / RL[k]; if (b > S.rb[k]) S.rb[k] = (uint16_t)b; }
}
static int rek_war(int k) { return S.pwr_n && S.rn >= RL[k] ? S.rb[k] : -1; }

static void rek_ekran(void)
{
    static const char *const nz[4] = { "5 s", "1 min", "5 min", "20 min" };
    int mx = 0;
    for (int k = 0; k < 4; k++) if (rek_war(k) > mx) mx = rek_war(k);
    for (int k = 0; k < 4; k++) {
        int y0 = 21 + k * 35, w = rek_war(k);
        char t[12];
        if (w < 0) snprintf(t, sizeof t, "--"); else snprintf(t, sizeof t, "%d", w);
        rys_tekst(RYS_13, 4, y0 + 17, nz[k], RYS_SZA);
        rys_prawo(RYS_20, 126, y0 + 20, t, w < 0 ? RYS_SZA : RYS_BIA);
        rys_prost(4, y0 + 25, 120, 6, RYS_CIE);
        if (w > 0 && mx > 0) rys_prost(4, y0 + 25, 120 * w / mx, 6, strefa_rgb(STR_MOC, w));
    }
}

/* 6. Czas w strefach mocy (7) i tetna (5): granice i kolory ze strefy.c (FTP i tetno maks. z nastaw stref). Postoj bez pedalowania (0 W) liczy sie
 * do strefy 1, jak w TrainingPeaks; sekundy bez danej (brak miernika, tetno 0) nie sa liczone nigdzie. */
static void str_tik(int p, int hr)
{
    if (p >= 0 && strefy_ust.ftp) S.zs[STR_MOC][strefa_nr(STR_MOC, p)]++;
    if (hr > 0 && strefy_ust.hr_max) S.zs[STR_HR][strefa_nr(STR_HR, hr)]++;
}
static void str_ekran(int zest)
{
    const strefy_t *sz = strefy(zest);
    uint32_t mx = 1;
    for (int i = 0; i < sz->n; i++) if (S.zs[zest][i] > mx) mx = S.zs[zest][i];
    int krok = 138 / sz->n, wys = krok > 18 ? 14 : krok - 5;
    for (int i = 0; i < sz->n; i++) {
        int y = 21 + i * krok;
        uint32_t t = S.zs[zest][i];
        char z[16], c[24];
        snprintf(z, sizeof z, "Z%d", i + 1);
        if (t < 3600) snprintf(c, sizeof c, "%lu:%02lu", (unsigned long)(t / 60), (unsigned long)(t % 60));
        else snprintf(c, sizeof c, "%lu:%02lu:%02lu", (unsigned long)(t / 3600), (unsigned long)(t / 60 % 60), (unsigned long)(t % 60));
        rys_tekst(RYS_13, 4, y + wys - 1, z, RYS_SZA);
        rys_prost(26, y, 46, wys, RYS_CIE);
        if (t) { int dl = (int)((uint64_t)46 * t / mx); rys_prost(26, y, dl < 1 ? 1 : dl, wys, sz->rgb[i]); }
        rys_prawo(RYS_13, 126, y + wys - 1, c, t ? RYS_BIA : RYS_SZA);
    }
}

/* 7. EF (efficiency factor) = NP / srednie tetno (jazda do konca; typowo 1,2..1,8) i rozjazd tetna do mocy (Pw:Hr, decoupling):
 * o ile procent spadl stosunek mocy do tetna w drugiej polowie jazdy wzgledem pierwszej (dodatni = tetno ucieka w gore - zmeczenie,
 * odwodnienie, upal; ponizej ok. 5 % to dobra baza tlenowa). Liczone tylko z sekund, w ktorych jest i moc > 0, i tetno (postoj i zjazd
 * bez pedalowania psulyby porownanie). Zamiast listy probek - 64 bloki sum; po zapelnieniu bloki skleja sie parami i robia dwa razy dluzsze
 * (blok poczatkowy 60 s; 8 h = bloki po 480 s). Polowa jazdy = polowa czasu, blok wpada tam, gdzie jest jego srodek. Wymaga min. 20 min jazdy
 * i 5 min liczonych sekund w kazdej polowie. */
static void dc_tik(int p, int hr)
{
    if (hr > 0) { S.h_sum += (uint32_t)(hr > 250 ? 250 : hr); S.h_n++; }
    if (!S.blen) S.blen = 60;
    if (p > 0 && hr > 0) {
        S.bl[S.bi].ps += (uint32_t)przytnij(p);
        S.bl[S.bi].hs += (uint32_t)(hr > 250 ? 250 : hr);
        S.bl[S.bi].n++;
    }
    if (++S.bt >= S.blen) {
        S.bt = 0;
        if (++S.bi >= 64) {
            for (int i = 0; i < 32; i++) {
                S.bl[i].ps = S.bl[2 * i].ps + S.bl[2 * i + 1].ps;
                S.bl[i].hs = S.bl[2 * i].hs + S.bl[2 * i + 1].hs;
                S.bl[i].n = S.bl[2 * i].n + S.bl[2 * i + 1].n;
            }
            memset(&S.bl[32], 0, sizeof S.bl[0] * 32);
            S.bi = 32; S.blen *= 2;
        }
    }
}
static int ef100(void)      /* EF x 100; -1 = brak */
{
    int np = np_war();
    return np < 0 || S.h_n < 30 ? -1 : (int)(((uint64_t)np * 100u * S.h_n + S.h_sum / 2) / S.h_sum);
}
static bool dc_war(int *x10)
{
    uint32_t N = S.t;
    if (N < 1200 || !S.blen) return false;
    uint64_t ps[2] = { 0, 0 }, hs[2] = { 0, 0 }, n[2] = { 0, 0 };
    uint32_t nb = (uint32_t)S.bi + (S.bt ? 1u : 0u);
    for (uint32_t j = 0; j < nb; j++) {
        uint32_t dl = j < S.bi ? S.blen : S.bt, pol = j * S.blen + dl / 2 < N / 2 ? 0u : 1u;
        ps[pol] += S.bl[j].ps; hs[pol] += S.bl[j].hs; n[pol] += S.bl[j].n;
    }
    if (n[0] < 300 || n[1] < 300 || !hs[0] || !hs[1]) return false;
    int64_t e1 = (int64_t)(ps[0] * 10000u / hs[0]), e2 = (int64_t)(ps[1] * 10000u / hs[1]), r = (e1 - e2) * 1000;
    if (e1 <= 0) return false;
    *x10 = (int)(r >= 0 ? (r + e1 / 2) / e1 : -((-r + e1 / 2) / e1));
    return true;
}

/* 8. Procent jazdy bez pedalowania (zjazdy, rozpedzenie i toczenie sie): sekunda jazdy, w ktorej kadencja i moc sa zerowe. Pedaluje: kadencja > 0
 * albo moc > 0 (kadencja z opoznieniem nie liczy sie jako toczenie). Znana jest, gdy jest chociaz jeden z czujnikow (kadencja albo moc >= 0);
 * bez zadnego z nich brak. Auto-pauza (postoj) nie wchodzi, bo to nie jazda. */
static void ped_tik(int p, int cad)
{
    if (p < 0 && cad < 0) return;
    S.ped_n++;
    if (p <= 0 && cad <= 0) S.ped_zero++;
}
static int ped_proc(void) { return S.ped_n ? (int)(((uint64_t)S.ped_zero * 100u + S.ped_n / 2) / S.ped_n) : -1; }

/* 9. Podpowiedz nowego FTP: 95 % najlepszej sredniej z 20 min (zwykly test FTP), gdy jest wyzsze od FTP ze stref. Tylko podpowiedz - FTP zmienia
 * uzytkownik sam (od niego zalezy IF, TSS, strefy i W'bal). Po koncu jazdy krotki alarm, jesli wlaczono moc_ftp_podp (fabrycznie wylaczone:
 * licznik ma milczec); pole 2109 pokazuje wartosc zawsze, gdy jest wyzsza, takze po jezdzie. Jazda krotsza niz 20 min nie ma rekordu 20 min. */
static int ftp_podp(void)
{
    int r = rek_war(3);
    if (r < 0) return -1;
    int f = (r * 95 + 50) / 100;
    return f > (int)strefy_ust.ftp ? f : -1;
}
static void koniec_jazdy(void)
{
    int f = ftp_podp();
    if (SJ(MOC_FTP_PODP) && f > 0) { char t[28]; snprintf(t, sizeof t, "Nowe FTP? %d W", f); dod_alarm(t, DOD_INFO); }
}

/* 10. Obciazenie treningowe z tetna - TRIMP Banistera (GoldenCheetah TRIMPPoints.cpp): suma po minutach HRr x 0,64 x e^(k x HRr), gdzie
 * HRr = (tetno - spoczynkowe) / (maks. - spoczynkowe), k = 1,92 mezczyzni, 1,67 kobiety. Godzina w polowie rezerwy tetna daje ok. 60-100 pkt.
 * Tablica e^x liczona przy pierwszym uzyciu (i po zmianie plci) mnozeniem przez e^0,01k z szeregu Taylora w liczbach stalych, wiec bez
 * math.h i float. Tetno maks. = hr_max ze stref; nie wieksze od spoczynkowego -> brak. Tetno ponad maks. liczy sie jak 100 %. */
static void tr_buduj(void)
{
    int plec = SJ(MOC_PLEC) ? 1 : 0;
    if (plec == tr_plec) return;
    uint64_t x = (uint64_t)(plec ? 167 : 192) * (1ull << 30) / 10000u, x2 = x * x >> 30, x3 = x2 * x >> 30, x4 = x3 * x >> 30, x5 = x4 * x >> 30;
    uint64_t r = (1ull << 30) + x + x2 / 2 + x3 / 6 + x4 / 24 + x5 / 120, v = 640ull << 20;       /* r: e^(k/100) w Q30, v: w Q20 */
    for (int i = 0; i <= 100; i++) { tr_tab[i] = (uint16_t)((v + (1u << 19)) >> 20); v = v * r >> 30; }
    tr_plec = (int8_t)plec;
}
static void tr_tik(int hr)
{
    int rest = (int)SJ(MOC_HR_SPOCZ), mx = strefy_ust.hr_max;
    if (hr <= 0 || mx <= rest) return;
    tr_buduj();
    int pct = hr <= rest ? 0 : hr >= mx ? 100 : ((hr - rest) * 100 + (mx - rest) / 2) / (mx - rest);
    S.tr_acc += (uint64_t)pct * tr_tab[pct];
    S.tr_n++;
}
static int trimp_war(void) { return S.tr_n ? (int)((S.tr_acc + 3000000u) / 6000000u) : -1; }   /* pct/100 x tab/1000 / 60 min = pct x tab / 6e6 */

static void wb_ekran(void)
{
    int pr = wb_proc(S.wb), mn = wb_proc(S.wb_min);
    uint32_t kol = pr < 0 ? RYS_SZA : pr > 50 ? RYS_ZIE : pr >= 25 ? RYS_ZOL : RYS_CZE;
    char t[24];
    rys_ikona(ico_BOLT, 16, 38, RYS_ZOL);
    if (pr < 0) snprintf(t, sizeof t, "--"); else snprintf(t, sizeof t, "%d%%", pr);
    rys_prawo(RYS_40, 126, 60, t, kol);
    rys_prost(4, 72, 120, 30, RYS_CIE);
    if (pr > 0) rys_prost(4, 72, 120 * pr / 100, 30, kol);
    for (int i = 1; i < 4; i++) rys_prost(4 + 30 * i - 1, 72, 2, 30, 0x000000u);       /* kreski co 25 % */
    int32_t w = SJ(MOC_WPRIM), uz = S.wb_ok && w > 0 ? w - S.wb : -1;
    rys_tekst(RYS_13, 4, 126, "zu\xC5\xBCyto", RYS_SZA);
    if (uz < 0) snprintf(t, sizeof t, "--"); else snprintf(t, sizeof t, "%ld.%ld kJ", (long)(uz / 1000), (long)(uz % 1000 / 100));
    rys_prawo(RYS_20, 126, 130, t, RYS_BIA);
    rys_tekst(RYS_13, 4, 150, "najni\xC5\xBC" "ej", RYS_SZA);
    if (mn < 0) snprintf(t, sizeof t, "--"); else snprintf(t, sizeof t, "%d%%", mn);
    rys_prawo(RYS_20, 126, 154, t, mn < 0 ? RYS_SZA : mn > 50 ? RYS_ZIE : mn >= 25 ? RYS_ZOL : RYS_CZE);
}
static bool rysuj(uint16_t id)
{
    if (id == 1101) { wb_ekran(); return true; }
    if (id == 1102) { rek_ekran(); return true; }
    if (id == 1103 || id == 1104) { str_ekran(id == 1103 ? STR_MOC : STR_HR); return true; }
    return false;
}

static void zeruj(void) { memset(&S, 0, sizeof S); byl = ST_STOP; }

static void tik(int p, int hr, int cad)
{
    S.t++;
    np_tik(p);
    kal_tik(p, hr);
    wb_tik(p);
    rek_tik(p);
    str_tik(p, hr);
    dc_tik(p, hr);
    ped_tik(p, cad);
    tr_tik(hr);
}

static void krok(const dod_wej_t *w)
{
    int st = w->st->stan;
    S.p_now = w->pwr; S.hr_now = w->hr;
    if (st == ST_JAZDA) {
        S.rem_ms += w->dt_ms;
        for (int n = 0; S.rem_ms >= 1000 && n < 10; n++) { S.rem_ms -= 1000; tik(w->pwr, w->hr, w->cad); }
        S.rem_ms %= 1000;
    } else {
        S.rem_ms = 0;
        if (st == ST_STOP) S.wb_rem = 0;
        else if (S.wb_ok) {                              /* postoj i pauza: sily wracaja */
            S.wb_rem += w->dt_ms;
            for (int n = 0; S.wb_rem >= 1000 && n < 7200; n++) { S.wb_rem -= 1000; wb_tik(0); }
        }
    }
    if (st == ST_STOP && byl != ST_STOP) koniec_jazdy();
    byl = (uint8_t)st;
}

static const dod_fun_t FUN[] = {
    { 114, "NP (moc znormalizowana)", "W", ico_BOLT, "NP", RYS_ZOL },
    { 111, "IF (intensywno\xC5\x9B\xC4\x87)", "", ico_BOLT, "IF", RYS_ZOL },
    { 115, "TSS", "pkt", ico_BOLT, "TSS", RYS_ZOL },
    { 2101, "Zapas si\xC5\x82 W'bal", "%", ico_BOLT, "W'", RYS_ZOL },
    { 1101, "Zapas si\xC5\x82 (ekran)", "", ico_BOLT, "", RYS_ZOL },
    { 1102, "Rekordy mocy", "", ico_BOLT, "", RYS_ZOL },
    { 1103, "Czas w strefach mocy", "", ico_BOLT, "", RYS_ZOL },
    { 1104, "Czas w strefach t\xC4\x99tna", "", ico_HEART, "", RYS_CZE },
    { 2106, "EF (moc do t\xC4\x99tna)", "", ico_HEART, "EF", RYS_CZE },
    { 2107, "Rozjazd t\xC4\x99tna", "%", ico_HEART, "rozj.", RYS_CZE },
    { 2108, "Jazda bez peda\xC5\x82""owania", "%", ico_CRANK, "bez", RYS_TUR },
    { 2109, "Podpowied\xC5\xBA nowego FTP", "W", ico_BOLT, "FTP?", RYS_NIE },
    { 2110, "Obci\xC4\x85\xC5\xBC""enie (TRIMP)", "pkt", ico_HEART, "TRIMP", RYS_CZE },
    { 116, "Moc na kg", "W/kg", ico_BOLT, "W/kg", RYS_ZOL },
    {   7, "Kalorie (szacunek)", "kcal", ico_KALORIE, "szac.", RYS_POM },
};

/* 3. W/kg (id 116): moc z 3 s (jak pole 108, zeby liczba nie skakala) / waga z nastaw, jedno miejsce po przecinku. */
static int wkg10(const fun_dane_t *d)
{
    int p = d->st ? staty_pwr_okno(d->st, 3) : -1, kg = (int)SJ(MOC_WAGA);
    if (p < 0) p = d->pwr;
    return p < 0 || kg <= 0 ? -1 : (przytnij(p) * 10 + kg / 2) / kg;
}

static bool wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    int np = np_war(), ftp = strefy_ust.ftp;
    switch (id) {
    case 114: if (np < 0) return false; snprintf(b, (size_t)n, "%d", np); return true;
    case 111: {                                   /* IF = NP / FTP, dwa miejsca po przecinku */
        if (np < 0 || !ftp) return false;
        int v = (np * 100 + ftp / 2) / ftp;
        snprintf(b, (size_t)n, "%d.%02d", v / 100, v % 100); return true; }
    case 115: {                                   /* TSS = t x NP^2 / (FTP^2 x 36) = 100 x godziny x IF^2 */
        if (np < 0 || !ftp) return false;
        uint64_t den = (uint64_t)ftp * (uint64_t)ftp * 36u, num = (uint64_t)S.t * (uint64_t)np * (uint64_t)np;
        snprintf(b, (size_t)n, "%lu", (unsigned long)((num + den / 2) / den)); return true; }
    case 2101: { int v = wb_proc(S.wb); if (v < 0) return false; snprintf(b, (size_t)n, "%d", v); return true; }
    case 2106: { int e = ef100(); if (e < 0) return false; snprintf(b, (size_t)n, "%d.%02d", e / 100, e % 100); return true; }
    case 2107: { int v; if (!dc_war(&v)) return false; snprintf(b, (size_t)n, "%s%d.%d", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10); return true; }
    case 2108: { int v = ped_proc(); if (v < 0) return false; snprintf(b, (size_t)n, "%d", v); return true; }
    case 2109: { int f = ftp_podp(); if (f < 0) return false; snprintf(b, (size_t)n, "%d", f); return true; }
    case 2110: { int v = trimp_war(); if (v < 0) return false; snprintf(b, (size_t)n, "%d", v); return true; }
    case 116: { int v = wkg10(d); if (v < 0) return false; snprintf(b, (size_t)n, "%d.%d", v / 10, v % 10); return true; }
    case 7: { int k = kal_war(); if (k < 0) return false; snprintf(b, (size_t)n, "%d", k); return true; }
    }
    return false;
}

/* polecenie konsoli "dod moc": stan wszystkich liczonych wartosci jednym rzutem (do sprawdzania na liczniku po "dod sym" i "dod przewin") */
static int tekst(char *b, int n, int argc, char **argv)
{
    (void)argc; (void)argv;
    int o = snprintf(b, (size_t)n, "moc: t=%lus np=%d kcal=%d wb=%d%% ef=%d rek %d %d %d %d\n", (unsigned long)S.t, np_war(), kal_war(),
                     wb_proc(S.wb), ef100(), rek_war(0), rek_war(1), rek_war(2), rek_war(3));
    for (int z = 0; z < STR_ZESTAWOW; z++) {
        o += snprintf(b + o, (size_t)(o < n ? n - o : 0), "strefy %s", z == STR_MOC ? "moc" : "tetno");
        for (int i = 0; i < strefy(z)->n; i++) o += snprintf(b + o, (size_t)(o < n ? n - o : 0), " %lu", (unsigned long)S.zs[z][i]);
        o += snprintf(b + o, (size_t)(o < n ? n - o : 0), "\n");
    }
    return o < n ? o : n - 1;
}

static const dod_pam_t PAM[] = { DOD_PAM(S) };
const dod_grupa_t dod_moc = { .nazwa = "moc", .pam = PAM, .n_pam = (int)(sizeof PAM / sizeof PAM[0]), .zeruj = zeruj, .krok = krok, .fun = FUN, .n_fun = (int)(sizeof FUN / sizeof FUN[0]),
                              .wartosc = wartosc, .rysuj = rysuj, .tekst = tekst };
