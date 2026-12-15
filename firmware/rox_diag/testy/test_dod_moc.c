/* Testy dodatkow mocy: wartosci policzone recznie ze wzorow, braki danych, pauza, jazda 8 h. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "../dodatki.h"
#include "../strefy.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)
static staty_t st;
static char buf[32];
static fun_dane_t fd;

/* s sekund jazdy z odczytami p (W, -1 = brak), hr, cad; dt_ms = czas jednego kroku */
static void jedz_dt(int s, int p, int hr, int cad, uint32_t dt)
{
    for (int i = 0; i < s; i++) { dod_wej_t w = { .dt_ms = dt, .st = &st, .pwr = p, .hr = hr, .cad = cad }; dod_moc.krok(&w); }
}
static void jedz(int s, int p, int hr, int cad) { jedz_dt(s, p, hr, cad, 1000); }
static void nowa(void) { staty_init(&st); st.stan = ST_JAZDA; strefy_ust.ftp = 200; strefy_ust.hr_max = 190; dod_moc.zeruj(); fd = (fun_dane_t){ .st = &st, .pwr = -1, .hr = -1, .cad = -1 }; }
static bool wart(int id) { return dod_moc.wartosc((uint16_t)id, &fd, buf, sizeof buf); }
static bool jest(int id, const char *oczek) { return wart(id) && !strcmp(buf, oczek); }

/* ---- 1 NP / IF / TSS ---- */
static void t_np(void)
{
    nowa();
    jedz(20, 200, 140, 90);
    OK(!wart(114) && !wart(111) && !wart(115), "NP: przed 30 s brak");
    jedz(80, 200, 140, 90);                                  /* razem 100 s po 200 W */
    OK(jest(114, "200"), "NP stala moc 200 W = 200");
    OK(jest(111, "1.00"), "IF = NP/FTP = 1.00");
    OK(jest(115, "3"), "TSS 100 s przy FTP: 100 x (100/3600) = 2.78 -> 3");
    nowa(); jedz(3600, 200, 140, 90);
    OK(jest(115, "100"), "TSS 1 h w FTP = 100");
    nowa(); jedz(3600, 100, 140, 90);
    OK(jest(114, "100") && jest(111, "0.50") && jest(115, "25"), "pol FTP: IF 0.5, TSS 25");
    /* zmienna moc: 60 s po 0 W i 60 s po 400 W - wzor liczony niezaleznie w double */
    nowa(); jedz(60, 0, 100, 0); jedz(60, 400, 150, 90);
    double sw[120], s4 = 0; int n4 = 0;
    for (int i = 0; i < 120; i++) sw[i] = i < 60 ? 0 : 400;
    for (int i = 29; i < 120; i++) { double a = 0; for (int j = i - 29; j <= i; j++) a += sw[j]; a /= 30; s4 += pow(a, 4); n4++; }
    int np = (int)floor(pow(s4 / n4, 0.25));
    snprintf(buf, sizeof buf, "%d", np);
    char o[32]; wart(114); snprintf(o, sizeof o, "%s", buf);
    OK(abs(atoi(o) - np) <= 1, "NP zmienna moc zgodna ze wzorem w double");
    OK(atoi(o) > 200 && atoi(o) < 400, "NP wieksze od sredniej 200");
    /* dt 3000 i 950 nie psuje sum */
    nowa(); jedz_dt(40, 200, 140, 90, 3000);                 /* 120 s */
    OK(jest(114, "200") && jest(115, "3"), "dt 3000 ms: czas 120 s -> TSS 3 (3.3)");
    nowa(); jedz_dt(1050, 200, 140, 90, 950);                /* 997 s, ok. 996 ticks */
    OK(jest(114, "200"), "dt 950 ms: NP bez zmian");
    wart(115); int tss950 = atoi(buf);
    OK(tss950 >= 27 && tss950 <= 28, "dt 950 ms: TSS ok 27.7 (997 s)");
    /* brak czujnika mocy */
    nowa(); jedz(300, -1, 140, 90);
    OK(!wart(114) && !wart(111) && !wart(115), "bez miernika mocy brak NP");
    /* pauza nie liczy */
    nowa(); jedz(100, 200, 140, 90); st.stan = ST_AUTOPAUZA; jedz(500, 0, 100, 0); st.stan = ST_PAUZA; jedz(500, 0, 100, 0);
    st.stan = ST_JAZDA; jedz(50, 200, 140, 90);
    OK(jest(114, "200"), "NP po pauzie bez zer z pauzy");
    OK(jest(115, "4"), "TSS: 150 s = 4.2 -> 4");
    /* FTP 0 */
    nowa(); jedz(100, 200, 140, 90); strefy_ust.ftp = 0;
    OK(jest(114, "200") && !wart(111) && !wart(115), "FTP 0: NP jest, IF i TSS brak (bez dzielenia przez 0)");
    strefy_ust.ftp = 200;
    /* skrajne: 3000 W obciete do 2500, wartosci ujemne */
    nowa(); jedz(100, 3000, 140, 90);
    OK(jest(114, "2500"), "moc obcieta do 2500 W");
    /* 8 h */
    nowa(); jedz(28800, 250, 150, 90);
    OK(jest(114, "250"), "8 h: NP bez przepelnienia");
    OK(jest(111, "1.25"), "8 h: IF 1.25");
    OK(jest(115, "1250"), "8 h: TSS = 8 x 156.25 = 1250");
    /* zmiana dt nie dotyczy STOP */
    nowa(); st.stan = ST_STOP; jedz(200, 200, 140, 90);
    OK(!wart(114), "STOP nie liczy");
}

/* ---- 2 kalorie ---- */
static void t_kal(void)
{
    nowa(); SJ(MOC_WAGA) = 75; SJ(MOC_WIEK) = 40; SJ(MOC_PLEC) = 0;
    OK(!wart(7), "kalorie: przed jazda brak");
    jedz(3600, 200, 150, 90);
    OK(jest(7, "720"), "kalorie z mocy: 200 W x 1 h = 720 kJ = 720 kcal");
    jedz(3600, 0, 150, 0);
    OK(jest(7, "720"), "0 W (zjazd) nie dodaje, tetno nie liczy sie podwojnie");
    nowa(); jedz(3600, -1, 150, -1);                          /* mezczyzna 75 kg 40 lat, 150 bpm: 625161 / 1e4 kJ/min */
    OK(jest(7, "897"), "Keytel mezczyzna: 62,5 kJ/min x 60 / 4,184 = 896,5 -> 897");
    SJ(MOC_PLEC) = 1; SJ(MOC_WAGA) = 60; SJ(MOC_WIEK) = 35;
    nowa(); jedz(3600, -1, 150, -1);                          /* kobieta: 416898 -> 41,69 kJ/min -> 597,8 kcal */
    OK(jest(7, "598"), "Keytel kobieta 60 kg 35 lat");
    SJ(MOC_PLEC) = 0; SJ(MOC_WAGA) = 75; SJ(MOC_WIEK) = 40;
    nowa(); jedz(600, -1, 40, -1);
    OK(jest(7, "0"), "Keytel przy tetnie 40 < 0 -> 0 kcal (liczy sie jako dane)");
    nowa(); jedz(600, -1, -1, -1);
    OK(!wart(7), "brak mocy i tetna: brak");
    nowa(); jedz(1800, 200, -1, 90); jedz(1800, -1, 150, -1);
    OK(jest(7, "808"), "pol godziny z mocy (360) + pol godziny z tetna (448,3) = 808");
    nowa(); jedz(28800, 250, 150, 90);
    OK(jest(7, "7200"), "8 h x 250 W = 7200 kcal");
    nowa(); jedz(28800, -1, 255, -1);
    OK(wart(7) && atoi(buf) > 10000 && atoi(buf) < 40000, "8 h z tetna: duza wartosc bez przepelnienia");
    nowa(); st.stan = ST_PAUZA; jedz(100, 200, 150, 90); OK(!wart(7), "pauza nie liczy kalorii");
}

/* ---- 3 W/kg ---- */
static void t_wkg(void)
{
    nowa(); SJ(MOC_WAGA) = 80;
    OK(!wart(116), "W/kg: bez mocy brak");
    fd.pwr = 240; for (int i = 0; i < 30; i++) st.pwr_hist[i] = 240;
    OK(jest(116, "3.0"), "240 W / 80 kg = 3.0");
    for (int i = 0; i < 30; i++) st.pwr_hist[i] = 300;
    OK(jest(116, "3.8"), "300/80 = 3.75 -> 3.8 (srednia 3 s z historii)");
    for (int i = 0; i < 30; i++) st.pwr_hist[i] = -1;
    fd.pwr = 120; OK(jest(116, "1.5"), "bez historii bierze moc biezaca: 120/80 = 1.5");
    fd.pwr = 0; OK(jest(116, "0.0"), "0 W = 0.0");
    fd.pwr = 99999; OK(jest(116, "31.3"), "skrajna moc obcieta do 2500 W: 2500/80 = 31.25 -> 31.3");
    SJ(MOC_WAGA) = 30; fd.pwr = 2500; OK(jest(116, "83.3"), "najmniejsza waga 30 kg");
    SJ(MOC_WAGA) = 75;
}

/* ---- 4 W'bal ---- */
static void t_wb(void)
{
    SJ(MOC_WPRIM) = 20000;
    nowa();
    OK(!wart(2101), "W'bal przed jazda brak");
    jedz(100, 300, 150, 90);                                 /* CP 200: 100 W x 100 s = 10 kJ zuzyte */
    OK(jest(2101, "50"), "W'bal: 100 s po 300 W przy CP 200 = 50 %");
    jedz(100, 0, 100, 0);                                    /* odrost: deficyt x (1 - 200/20000) na sekunde, 100 s */
    double d = 10000; for (int i = 0; i < 100; i++) d *= 1.0 - 200.0 / 20000.0;
    int ocz = (int)((20000 - d) / 200);
    wart(2101); OK(abs(atoi(buf) - ocz) <= 1, "W'bal po 100 s odpoczynku zgodny ze wzorem rozniczkowym (ok. 82 %)");
    jedz(1500, 0, 100, 0);
    OK(jest(2101, "100"), "W'bal wraca do 100 % (ostatnie dzule tez)");
    jedz(1000, 200, 150, 90);
    OK(jest(2101, "100"), "dokladnie na CP nic sie nie zmienia");
    jedz(500, 1000, 150, 90);                                /* 800 W ponad CP x 500 s = 400 kJ -> daleko poza zapasem */
    OK(jest(2101, "0"), "W'bal ponizej zera pokazuje 0 %");
    nowa(); jedz(200, -1, 140, 90);
    OK(!wart(2101), "bez miernika mocy brak");
    nowa(); strefy_ust.ftp = 0; jedz(100, 300, 150, 90);
    OK(!wart(2101), "FTP 0: brak");
    strefy_ust.ftp = 200;
    nowa(); jedz(28800, 400, 150, 90);
    OK(jest(2101, "0"), "8 h ponad CP: bez przepelnienia");
    jedz(10, 0, 0, 0); jedz(1, 0, 0, 0);
    nowa(); st.stan = ST_PAUZA; jedz(100, 400, 150, 90); OK(!wart(2101), "pauza nie zuzywa");
    /* ekran miesci sie w 128 x 160 (stub rysowania sprawdza granice), takze bez danych i przy zerze */
    nowa(); OK(dod_moc.rysuj(1101), "ekran 1101 bez danych");
    jedz(100, 300, 150, 90); OK(dod_moc.rysuj(1101), "ekran 1101 z danymi");
    jedz(300, 900, 150, 90); OK(dod_moc.rysuj(1101), "ekran 1101 przy 0 %");
    OK(!dod_moc.rysuj(1999), "cudzy ekran nie moj");
}

/* ---- 5 rekordy mocy ---- */
static int rek(int k)
{
    char o[160]; char *a[1] = { (char *)"" };
    dod_moc.tekst(o, sizeof o, 0, a);
    const char *p = strstr(o, "rek ");
    int v[4]; if (!p || sscanf(p, "rek %d %d %d %d", &v[0], &v[1], &v[2], &v[3]) != 4) return -99;
    return v[k];
}
static void t_rek(void)
{
    nowa();
    OK(rek(0) == -1 && rek(3) == -1, "rekordy przed jazda brak");
    jedz(600, 200, 140, 90); jedz(60, 400, 160, 90); jedz(600, 200, 140, 90);
    OK(rek(0) == 400, "rekord 5 s = 400");
    OK(rek(1) == 400, "rekord 1 min = 400");
    OK(rek(2) == 240, "rekord 5 min = (60 x 400 + 240 x 200) / 300 = 240");
    OK(rek(3) == 210, "rekord 20 min = (60 x 400 + 1140 x 200) / 1200 = 210");
    nowa(); jedz(299, 300, 140, 90);
    OK(rek(0) == 300 && rek(1) == 300 && rek(2) == -1 && rek(3) == -1, "5 min i 20 min dopiero po tylu sekundach jazdy");
    jedz(1, 300, 140, 90); OK(rek(2) == 300, "po 300 s jest rekord 5 min");
    nowa(); jedz(10, 0, 0, 0); jedz(5, 1000, 140, 90); jedz(10, 0, 0, 0);
    OK(rek(0) == 1000 && rek(1) == -1, "szczyt 5 s = 1000; 1 min jeszcze nie ma (jazda 25 s)");
    nowa(); jedz(100, -1, 140, 90);
    OK(rek(0) == -1, "bez miernika mocy brak rekordow");
    nowa(); jedz_dt(400, 250, 140, 90, 3000);
    OK(rek(3) == 250, "dt 3000 ms: 1200 s po 250 W");
    nowa(); jedz(28800, 250, 150, 90); jedz(1, 3000, 150, 90);
    OK(rek(3) == 252 && rek(0) == 700, "8 h: okna kolowe bez przepelnienia, skok 3000 W obciety do 2500: 5 s = 700, 20 min = (1199 x 250 + 2500) / 1200 = 252");
    nowa(); st.stan = ST_AUTOPAUZA; jedz(2000, 300, 140, 90); OK(rek(3) == -1, "auto-pauza nie liczy");
    nowa(); jedz(600, 200, 140, 90); OK(dod_moc.rysuj(1102), "ekran 1102 z danymi");
    jedz(700, 250, 140, 90); OK(dod_moc.rysuj(1102), "ekran 1102 z 20 min");
    nowa(); OK(dod_moc.rysuj(1102), "ekran 1102 bez danych");
}

/* ---- 6 czas w strefach ---- */
static int strefa_s(const char *kto, int i)      /* sekundy w strefie i z polecenia "dod moc" */
{
    char o[400]; char *a[1] = { (char *)"" };
    dod_moc.tekst(o, sizeof o, 0, a);
    char fmt[32]; snprintf(fmt, sizeof fmt, "strefy %s", kto);
    const char *p = strstr(o, fmt);
    if (!p) return -99;
    p += strlen(fmt);
    int v = -99;
    for (int k = 0; k <= i; k++) { int d = 0; if (sscanf(p, " %d%n", &v, &d) != 1) return -98; p += d; }
    return v;
}
static void t_str(void)
{
    nowa();                                                    /* FTP 200, tetno maks. 190 */
    static const int mp[8] = { 0, 50, 109, 110, 160, 190, 220, 400 };
    for (int i = 0; i < 8; i++) jedz(10, mp[i], 100, 90);
    OK(strefa_s("moc", 0) == 30, "moc: 0, 50 i 109 W (do 54 %) = Z1: 30 s");
    OK(strefa_s("moc", 1) == 10, "moc: 110 W = 55 % = Z2");
    OK(strefa_s("moc", 2) == 10, "moc: 160 W = 80 % = Z3");
    OK(strefa_s("moc", 3) == 10, "moc: 190 W = 95 % = Z4");
    OK(strefa_s("moc", 4) == 10, "moc: 220 W = 110 % = Z5");
    OK(strefa_s("moc", 5) == 0, "moc: Z6 pusta");
    OK(strefa_s("moc", 6) == 10, "moc: 400 W = Z7");
    nowa();
    static const int mh[6] = { 80, 120, 140, 160, 180, 250 };  /* 190 bpm = 100 % */
    for (int i = 0; i < 6; i++) jedz(7, -1, mh[i], -1);
    OK(strefa_s("tetno", 0) == 7 && strefa_s("tetno", 1) == 7 && strefa_s("tetno", 2) == 7, "tetno: 80 (42 %) i 120 (63 %) i 140 (73 %)");
    OK(strefa_s("tetno", 3) == 7 && strefa_s("tetno", 4) == 14, "tetno: 160 = Z4, 180 i 250 = ostatnia");
    OK(strefa_s("moc", 0) == 0, "bez miernika mocy moc nie liczona");
    nowa(); jedz(50, 200, -1, 90); jedz(50, 200, 0, 90);
    OK(strefa_s("tetno", 0) + strefa_s("tetno", 1) + strefa_s("tetno", 2) + strefa_s("tetno", 3) + strefa_s("tetno", 4) == 0, "bez tetna tetno nie liczone");
    nowa(); strefy_ust.ftp = 0; strefy_ust.hr_max = 0; jedz(50, 200, 150, 90);
    OK(strefa_s("moc", 0) == 0 && strefa_s("tetno", 0) == 0, "FTP i tetno maks. 0: nic nie liczone, bez dzielenia przez 0");
    strefy_ust.ftp = 200; strefy_ust.hr_max = 190;
    nowa(); st.stan = ST_AUTOPAUZA; jedz(100, 200, 150, 90); OK(strefa_s("moc", 3) == 0, "auto-pauza nie liczy");
    nowa(); jedz(28800, 200, 150, 90); OK(strefa_s("moc", 3) == 28800 && strefa_s("tetno", 2) == 28800, "8 h w jednej strefie (200 W = Z4, 150 bpm = 79 % = Z3)");
    nowa(); OK(dod_moc.rysuj(1103) && dod_moc.rysuj(1104), "ekrany stref bez danych");
    jedz(4000, 150, 150, 90); jedz(10, 300, 180, 90); OK(dod_moc.rysuj(1103) && dod_moc.rysuj(1104), "ekrany stref z danymi (godzina+)");
}

/* ---- 7 EF i rozjazd ---- */
static void t_ef(void)
{
    nowa();
    OK(!wart(2106) && !wart(2107), "EF i rozjazd przed jazda brak");
    jedz(1800, 200, 140, 90); jedz(1800, 200, 147, 90);
    OK(jest(2106, "1.39"), "EF = NP 200 / srednie tetno 143,5 = 1.39");
    OK(jest(2107, "4.8"), "rozjazd: EF1 = 200/140, EF2 = 200/147 -> (1.4286 - 1.3605) / 1.4286 = 4.76 % -> 4.8");
    nowa(); jedz(3600, 200, 140, 90);
    OK(jest(2107, "0.0"), "stale tetno = rozjazd 0.0");
    nowa(); jedz(1800, 200, 150, 90); jedz(1800, 200, 140, 90);
    OK(jest(2107, "-7.1"), "tetno spada: EF2 > EF1 -> ujemny (1.3333 -> 1.4286: -7.1 %)");
    nowa(); jedz(600, 200, 140, 90);
    OK(jest(2106, "1.43") && !wart(2107), "10 min: EF jest, rozjazd jeszcze nie (potrzeba 20 min)");
    nowa(); jedz(2700, 200, 140, 90); jedz(2700, 200, 147, 90);                       /* bloki skleily sie raz (3840 s) */
    wart(2107); OK(atof(buf) > 4.3 && atof(buf) < 5.1,
                   "rozjazd po sklejeniu blokow bliski 4.7 (granica polowy w srodku bloku)");
    nowa(); jedz(1800, 200, 140, 0); jedz(1800, 0, 140, 0); jedz(1800, 200, 147, 90);
    OK(wart(2107), "zjazd bez pedalowania nie psuje liczenia");
    nowa(); jedz(3600, -1, 140, -1);
    OK(!wart(2106) && !wart(2107), "bez miernika mocy brak EF");
    nowa(); jedz(3600, 200, -1, 90);
    OK(!wart(2106) && !wart(2107), "bez tetna brak EF");
    nowa(); jedz(28800, 200, 140, 90); jedz(28800, 200, 147, 90);
    OK(wart(2107) && atoi(buf) == 4, "16 h: sklejenia blokow, rozjazd ok. 4.7");
    OK(jest(2106, "1.40") || jest(2106, "1.39"), "16 h: EF ok. 1.39-1.40");
    nowa(); st.stan = ST_PAUZA; jedz(2000, 200, 140, 90); OK(!wart(2106), "pauza nie liczy");
}

/* ---- 8 bez pedalowania ---- */
static void t_ped(void)
{
    nowa();
    OK(!wart(2108), "bez pedalowania: przed jazda brak");
    jedz(70, 150, 140, 85); jedz(30, 0, 140, 0);
    OK(jest(2108, "30"), "30 s z 100 bez pedalowania = 30 %");
    nowa(); jedz(10, -1, 140, 80); jedz(10, -1, 140, 0);
    OK(jest(2108, "50"), "tylko kadencja: 50 %");
    nowa(); jedz(10, 150, 140, -1); jedz(30, 0, 140, -1);
    OK(jest(2108, "75"), "tylko moc: 0 W = toczenie, 75 %");
    nowa(); jedz(10, 0, 140, 85); jedz(10, 120, 140, 0);
    OK(jest(2108, "0"), "kadencja albo moc dodatnia = pedaluje: 0 %");
    nowa(); jedz(100, -1, 140, -1);
    OK(!wart(2108), "bez czujnikow kadencji i mocy brak");
    nowa(); jedz(2, 100, 140, 80); jedz(1, 0, 140, 0);
    OK(jest(2108, "33"), "1 z 3 s = 33 %");
    nowa(); st.stan = ST_AUTOPAUZA; jedz(100, 0, 0, 0); OK(!wart(2108), "auto-pauza (postoj) nie liczy sie");
    nowa(); jedz(28800, 0, 140, 0); OK(jest(2108, "100"), "8 h samego toczenia = 100 %");
}

/* ---- 9 podpowiedz FTP ---- */
static int alarmy(char *t, int n)       /* ile alarmow w kolejce; pierwszy tekst do t */
{
    int k = 0, dz; char b[32];
    while (dod_alarm_pop(b, sizeof b, &dz)) { if (!k) snprintf(t, (size_t)n, "%s", b); k++; }
    return k;
}
static void koniec(void) { st.stan = ST_STOP; jedz(1, 0, 0, 0); }
static void t_ftp(void)
{
    char t[32] = "";
    alarmy(t, sizeof t);
    SJ(MOC_FTP_PODP) = 1; nowa();
    jedz(1500, 250, 150, 90);                                 /* 25 min po 250 W, FTP 200: 95 % = 237,5 -> 238 */
    OK(jest(2109, "238"), "podpowiedz: 95 % z 20 min po 250 W = 238 (zaokraglone)");
    OK(alarmy(t, sizeof t) == 0, "w czasie jazdy bez alarmu");
    koniec();
    OK(alarmy(t, sizeof t) == 1 && !strcmp(t, "Nowe FTP? 238 W"), "po jezdzie alarm z nowym FTP");
    jedz(5, 0, 0, 0); OK(alarmy(t, sizeof t) == 0, "alarm tylko raz");
    OK(jest(2109, "238"), "pole zostaje po jezdzie");
    SJ(MOC_FTP_PODP) = 0; nowa(); jedz(1500, 250, 150, 90); koniec();
    OK(alarmy(t, sizeof t) == 0 && jest(2109, "238"), "wylacznik: bez alarmu, pole nadal liczy");
    SJ(MOC_FTP_PODP) = 1;
    nowa(); jedz(1500, 210, 150, 90); koniec();                /* 199,5 -> 200 nie wyzsze od FTP 200 */
    OK(alarmy(t, sizeof t) == 0 && !wart(2109), "95 % = 200 W: nie wyzsze od FTP, brak podpowiedzi");
    nowa(); jedz(1100, 400, 150, 90); koniec();
    OK(alarmy(t, sizeof t) == 0 && !wart(2109), "krotsza niz 20 min: brak rekordu, brak podpowiedzi");
    nowa(); jedz(1500, -1, 150, 90); koniec();
    OK(alarmy(t, sizeof t) == 0 && !wart(2109), "bez miernika mocy brak");
    nowa(); jedz(1500, 3000, 150, 90); koniec();
    OK(alarmy(t, sizeof t) == 1 && !strcmp(t, "Nowe FTP? 2375 W"), "skrajne 3000 W obciete do 2500: 2375 W, tekst miesci sie w 27 znakach");
    nowa(); jedz(28800, 300, 150, 90);
    OK(jest(2109, "285"), "8 h po 300 W: 285");
    nowa(); strefy_ust.ftp = 0; jedz(1500, 100, 150, 90); OK(jest(2109, "95"), "FTP 0 w strefach: kazde FTP jest wyzsze");
    strefy_ust.ftp = 200;
    alarmy(t, sizeof t); SJ(MOC_FTP_PODP) = 0;
}

/* ---- 10 TRIMP ---- */
static double trimp_ref(int hr, int rest, int mx, int plec, int s)   /* wzor Banistera w double, wynik dla s sekund */
{
    double h = (double)(hr - rest) / (mx - rest);
    return s / 60.0 * h * 0.64 * exp((plec ? 1.67 : 1.92) * h);
}
static void t_trimp(void)
{
    SJ(MOC_HR_SPOCZ) = 60; SJ(MOC_PLEC) = 0;
    nowa();
    OK(!wart(2110), "TRIMP przed jazda brak");
    jedz(3600, -1, 150, -1);                                  /* 90 z rezerwy 130 = 69,2 % -> liczone 69 % */
    wart(2110); double ref = trimp_ref(150, 60, 190, 0, 3600);
    OK(fabs(atof(buf) - ref) < 1.5, "TRIMP mezczyzna 1 h przy tetnie 150 zgodny z wzorem Banistera (100,4)");
    OK(atoi(buf) >= 99 && atoi(buf) <= 101, "TRIMP ok. 100 (99..101)");
    SJ(MOC_PLEC) = 1;
    nowa(); jedz(3600, -1, 150, -1);
    wart(2110); ref = trimp_ref(150, 60, 190, 1, 3600);
    OK(fabs(atof(buf) - ref) < 1.5, "TRIMP kobieta (k = 1,67) zgodny z wzorem");
    SJ(MOC_PLEC) = 0;
    nowa(); jedz(3600, -1, 190, -1);                          /* 100 % rezerwy: 0,64 e^1,92 = 4,366 na minute x 60 */
    wart(2110); OK(abs(atoi(buf) - 262) <= 1, "TRIMP przy tetnie maksymalnym: 60 x 4,366 = 262");
    nowa(); jedz(3600, -1, 230, -1);
    wart(2110); OK(abs(atoi(buf) - 262) <= 1, "tetno ponad maks. liczy sie jak 100 %");
    nowa(); jedz(3600, -1, 60, -1);
    OK(jest(2110, "0"), "tetno rowne spoczynkowemu = 0 pkt (ale sa dane)");
    nowa(); jedz(3600, -1, 50, -1);
    OK(jest(2110, "0"), "tetno ponizej spoczynkowego = 0 pkt");
    nowa(); jedz(600, 200, -1, 90); jedz(600, 200, 0, 90);
    OK(!wart(2110), "bez tetna brak");
    SJ(MOC_HR_SPOCZ) = 100; strefy_ust.hr_max = 100; nowa(); strefy_ust.hr_max = 100; jedz(100, -1, 100, -1);
    OK(!wart(2110), "tetno maks. nie wieksze od spoczynkowego: brak, bez dzielenia przez 0");
    SJ(MOC_HR_SPOCZ) = 60; strefy_ust.hr_max = 190;
    nowa(); jedz(28800, -1, 190, -1);
    OK(wart(2110) && abs(atoi(buf) - 2096) <= 3, "8 h w maksimum: 480 x 4,366 = 2096 pkt, bez przepelnienia");
    nowa(); st.stan = ST_PAUZA; jedz(1000, -1, 150, -1); OK(!wart(2110), "pauza nie liczy");
    nowa(); jedz_dt(1200, -1, 150, -1, 3000);
    wart(2110); ref = trimp_ref(150, 60, 190, 0, 3600);
    OK(fabs(atof(buf) - ref) < 1.5, "dt 3000 ms: 3600 s dalej daje ten sam wynik");
}

int main(void)
{
    t_np();
    t_kal();
    t_wkg();
    t_wb();
    t_rek();
    t_str();
    t_ef();
    t_ped();
    t_ftp();
    t_trimp();
    printf("dod_moc: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
