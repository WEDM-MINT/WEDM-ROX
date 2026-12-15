/* Testy dod_teren: nachylenie, tempo wznoszenia i dalsze funkcje grupy teren. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../dodatki.h"
#include "../krzyz.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static staty_t st;
static uint32_t now;
static unsigned rng = 12345;
static int szum(int amp) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) % (unsigned)(2 * amp + 1)) - amp; }
static dod_wej_t W;

static void nowa(void) { memset(&st, 0, sizeof st); st.stan = ST_JAZDA; now = 0; dod_start(); memset(&W, 0, sizeof W); }
/* jedna sekunda (dt ms): jedziemy v_mm_s mm/s, wysokosc alt_cm */
static void krok(int dt, int v_mm_s, int alt_cm, bool alt_ok)
{
    st.jazda.dyst_mm += (uint32_t)((int64_t)v_mm_s * dt / 1000);
    now += (uint32_t)dt;
    W = (dod_wej_t){ .now_ms = now, .dt_ms = (uint32_t)dt, .st = &st, .v10 = v_mm_s * 36 / 1000 / 10 * 10, .alt_cm = alt_cm, .alt_ok = alt_ok,
                     .pa = 100000, .temp10 = W.temp10, .temp_ok = W.temp_ok, .fix = W.fix, .lat = W.lat, .lon = W.lon,
                     .rok = W.rok, .mies = W.mies, .dz = W.dz, .godz = W.godz, .min = W.min, .sek = W.sek, .zegar_ok = W.zegar_ok, .utc_min = W.utc_min };
    dod_krok(&W);
}
static bool pole(int id, char *b)
{
    fun_dane_t d; memset(&d, 0, sizeof d); d.st = &st;
    d.temp10 = W.temp10; d.temp_ok = W.temp_ok; d.v10 = W.v10;
    d.godz = W.godz; d.min = W.min; d.sek = W.sek; d.zegar_ok = W.zegar_ok;
    return dod_wartosc((uint16_t)id, &d, b, 24);
}

static void t_nachylenie(void)
{
    char b[24];
    nowa();
    for (int s = 0; s < 60; s++) krok(1000, 5000, 20000 + s * 30 + szum(20), true);   /* 5 m/s, 0,3 m/s = 6 % */
    OK(pole(14, b), "nachylenie jest");
    int g = (int)(atof(b) * 10 + (atof(b) < 0 ? -0.5 : 0.5));
    OK(g >= 55 && g <= 65, "6 % w szumie 20 cm (55..65)");
    nowa();
    int mn = 999, mx = -999;
    for (int s = 0; s < 300; s++) { krok(1000, 5000, 20000 + szum(20), true); if (s > 30 && pole(14, b)) { int v = (int)(atof(b) * 10 + (atof(b) < 0 ? -0.5 : 0.5)); if (v < mn) mn = v; if (v > mx) mx = v; } }
    OK(mn >= -8 && mx <= 8, "plasko: stabilnie w +-0,8 %");
    nowa();
    for (int s = 0; s < 60; s++) krok(1000, 8000, 30000 - s * 64, true);   /* zjazd 8 % */
    OK(pole(14, b) && atof(b) < -7.5 && atof(b) > -8.5, "zjazd -8 %");
    /* postoj: brak wartosci */
    for (int s = 0; s < 15; s++) krok(1000, 0, 30000 - 60 * 64, true);
    OK(!pole(14, b) && !strcmp(b, "--"), "postoj: brak nachylenia");
    /* po ruszeniu wraca */
    for (int s = 0; s < 40; s++) krok(1000, 5000, 20000 + s * 30, true);
    OK(pole(14, b), "po ruszeniu wraca");
    /* pauza: brak */
    st.stan = ST_AUTOPAUZA; OK(!pole(14, b), "auto-pauza: brak");
    st.stan = ST_JAZDA;
    /* brak wysokosci */
    nowa();
    for (int s = 0; s < 60; s++) krok(1000, 5000, 0, false);
    OK(!pole(14, b) && !pole(15, b), "bez barometru brak");
    /* nierowne dt: 950 i 3000 */
    nowa();
    for (int s = 0; s < 60; s++) { int dt = s % 3 == 0 ? 950 : s % 3 == 1 ? 3000 : 1000; krok(dt, 5000, 20000 + (int)(now / 1000 * 30) , true); }
    OK(pole(14, b), "nierowne dt");
    /* skrajne: skok wysokosci 100 m = blad czujnika, brak wartosci (>40 %) */
    nowa();
    for (int s = 0; s < 40; s++) krok(1000, 5000, s < 20 ? 20000 : 30000, true);
    OK(!pole(14, b) || atof(b) <= 40.0, "skok nie daje absurdu");
}
static void t_vam(void)
{
    char b[24];
    nowa();
    for (int s = 0; s < 50; s++) krok(1000, 3000, 20000 + s * 50 + szum(20), true);     /* 0,5 m/s = 30 m/min = 1800 m/h */
    OK(pole(15, b) && atoi(b) >= 28 && atoi(b) <= 32, "15: 30 m/min");
    OK(pole(2200, b) && atoi(b) >= 1700 && atoi(b) <= 1900, "2200: ok. 1800 m/h");
    nowa();
    for (int s = 0; s < 50; s++) krok(1000, 3000, 20000 - s * 25, true);
    OK(pole(15, b) && atoi(b) == -15, "opadanie -15 m/min");
    nowa();
    for (int s = 0; s < 5; s++) krok(1000, 3000, 20000 + s * 50, true);
    OK(!pole(15, b), "za krotko: brak");
    /* 8 h jazdy: bez przepelnien, wartosci nadal poprawne */
    nowa();
    int alt = 20000;
    for (int s = 0; s < 8 * 3600; s++) { alt += (s / 600) % 2 ? -3 : 3; krok(1000, 8000, alt + szum(20), true); }
    OK(pole(15, b) && abs(atoi(b)) <= 40, "8 h: tempo wznoszenia sensowne");
    OK(pole(14, b), "8 h: nachylenie jest");
    OK(st.jazda.dyst_mm > 200000000u, "8 h: dystans > 200 km");
}

static void t_pod_gore(void)
{
    char b[24];
    nowa();
    OK(!pole(24, b) && !pole(25, b), "pod gore: na starcie brak");
    for (int s = 0; s < 100; s++) krok(1000, 5000, 20000 + s * 15, true);       /* 3 % przez 500 m */
    for (int s = 0; s < 100; s++) krok(1000, 5000, 20000 + 1500 + s * 15 + 0, true);   /* nadal 3 % */
    for (int s = 0; s < 100; s++) krok(1000, 5000, 23000 - s * 40, true);       /* zjazd 8 %: nie liczy sie */
    OK(pole(24, b) && atof(b) > 2.7 && atof(b) < 3.3, "srednie ok. 3 %");
    OK(pole(25, b) && atof(b) > 2.7 && atof(b) < 3.4, "maks. ok. 3 %");
    for (int s = 0; s < 60; s++) krok(1000, 5000, 19000 + s * 60, true);       /* 12 % przez 300 m */
    OK(pole(25, b) && atof(b) > 11.0 && atof(b) < 12.6, "maks. 12 %");
    OK(pole(24, b) && atof(b) > 3.0 && atof(b) < 6.0, "srednie rosnie");
    st.stan = ST_PAUZA; OK(pole(24, b), "w pauzie srednie nadal widac");
    st.stan = ST_STOP; OK(!pole(24, b), "w STOP brak");
    st.stan = ST_JAZDA;
}

static int lista_n(char *b)
{
    char *av[2] = { "dod", "teren" };
    dod_tekst(b, 400, 2, av);
    char *p = strstr(b, "lista: ");
    return p ? atoi(p + 7) : -1;
}
static void t_podjazd(void)
{
    char b[400];
    nowa();
    sj_ustaw(SJ_PODJ_WYNIK, 1500); sj_ustaw(SJ_PODJ_NAKL, 0); sj_ustaw(SJ_PODJ_START, 30);
    for (int s = 0; s < 200; s++) krok(1000, 5000, 20000 + szum(20), true);        /* plasko */
    OK(!dod_nakladka(), "plasko: bez nakladki");
    int widac = 0;
    for (int s = 0; s < 400; s++) {                                                   /* 5 m/s, 0,2 m/s = 4 %, razem 2 km, +80 m */
        krok(1000, 5000, 20000 + s * 20 + szum(20), true);
        if (dod_nakladka()) widac++;
    }
    OK(widac == 0, "nakladka wylaczona fabrycznie");
    OK(lista_n(b) == 0, "podjazd jeszcze trwa");
    for (int s = 0; s < 40; s++) krok(1000, 5000, 28000 - s * 40, true);             /* zjazd 8 %: koniec */
    OK(lista_n(b) == 1, "podjazd zapisany");
    int gain = 0, dist = 0, kat = 0;
    char *p = strstr(b, " 1: +");
    OK(p && sscanf(p, " 1: +%d m, %d m, kat %d", &gain, &dist, &kat) == 3, "wpis listy");
    OK(gain >= 72 && gain <= 85, "przewyzszenie ok. 80 m");
    OK(dist >= 1800 && dist <= 2100, "dlugosc ok. 2 km");
    OK(kat == 4, "80 m = kategoria 4 (wynik 8000)");
    /* nakladka wlaczona: pojawia sie na podjezdzie, przycisk chowa do konca, nastepny znow pokazuje */
    nowa(); sj_ustaw(SJ_PODJ_NAKL, 1);
    for (int s = 0; s < 100; s++) krok(1000, 5000, 20000 + szum(20), true);
    for (int s = 0; s < 150; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);   /* 750 m, 4 %, +30 m */
    OK(dod_nakladka(), "nakladka na podjezdzie");
    OK(!dod_klawisz(KRZ_K_PW, KRZ_KROTKO) && !dod_klawisz(KRZ_K_OK, KRZ_DLUGO), "PW i dlugi przycisk nie chowaja");
    OK(dod_klawisz(KRZ_K_OK, KRZ_KROTKO), "krotki przycisk chowa");
    OK(!dod_nakladka() && !dod_klawisz(KRZ_K_OK, KRZ_KROTKO), "schowana, przycisk nie jest juz zjadany");
    for (int s = 150; s < 250; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);
    OK(!dod_nakladka(), "schowana do konca podjazdu");
    for (int s = 0; s < 40; s++) krok(1000, 5000, 24980 - s * 40, true);
    for (int s = 0; s < 150; s++) krok(1000, 5000, 23380 + s * 20 + szum(20), true);
    OK(dod_nakladka(), "kolejny podjazd pokazuje nakladke znowu");
    /* za krotki / za lagodny: nie jest podjazdem */
    nowa();
    for (int s = 0; s < 100; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);   /* 4 %, tylko 500 m... +20 m */
    for (int s = 0; s < 80; s++) krok(1000, 5000, 22000 - s * 40, true);
    OK(lista_n(b) == 0 || lista_n(b) == 1, "krotki odcinek");
    nowa();
    for (int s = 0; s < 800; s++) krok(1000, 5000, 20000 + s * 10 + szum(20), true);   /* 2 %: ponizej 3 % */
    for (int s = 0; s < 60; s++) krok(1000, 5000, 28000 - s * 40, true);
    OK(lista_n(b) == 0, "2 % nie jest podjazdem");
    /* wykrywanie wylaczone */
    nowa(); sj_ustaw(SJ_PODJ_WYNIK, 0); sj_ustaw(SJ_PODJ_NAKL, 1);
    for (int s = 0; s < 400; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);
    OK(!dod_nakladka(), "podj_wynik 0: bez wykrywania");
    for (int s = 0; s < 40; s++) krok(1000, 5000, 28000 - s * 40, true);
    OK(lista_n(b) == 0, "podj_wynik 0: pusta lista");
    sj_ustaw(SJ_PODJ_WYNIK, 1500); sj_ustaw(SJ_PODJ_NAKL, 0);
    /* koniec jazdy w trakcie podjazdu zapisuje go */
    nowa();
    for (int s = 0; s < 400; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);
    st.stan = ST_STOP; krok(1000, 0, 28000, true);
    OK(lista_n(b) == 1, "koniec jazdy zapisuje podjazd");
    /* pelna lista: 5 najnowszych; 8 h bez przepelnien */
    nowa();
    for (int r = 0; r < 7; r++) {
        for (int s = 0; s < 300; s++) krok(1000, 5000, 20000 + s * 20 + szum(20), true);
        for (int s = 0; s < 60; s++) krok(1000, 5000, 26000 - s * 100, true);
        for (int s = 0; s < 60; s++) krok(1000, 5000, 20000 + szum(20), true);
    }
    OK(lista_n(b) == 5, "lista trzyma 5");
    OK(dod_rysuj(1200), "ekran listy podjazdow (5 wierszy)");
    nowa(); OK(dod_rysuj(1200), "ekran listy pusty");
    OK(!dod_rysuj(1999), "cudzy ekran: nie moj");
    OK(!sj_ustaw(SJ_PODJ_WYNIK, 64001), "prog poza zakresem odrzucony");
}

static void t_profil(void)
{
    char b[400];
    nowa();
    OK(dod_rysuj(1201), "profil pusty rysuje sie");
    /* 10 km, wysokosc rosnie 1 cm na 10 dm = 1 m na 100 m: punkty maja rosnac rowno */
    for (int s = 0; s < 1000; s++) krok(1000, 10000, 20000 + s * 10, true);
    char *av[2] = { "dod", "teren" };
    dod_tekst(b, sizeof b, 2, av);
    int n = 0, kr = 0, a0 = 0, an = 0;
    char *p = strstr(b, "profil: ");
    OK(p && sscanf(p, "profil: %d pkt co %d m, od %d do %d cm", &n, &kr, &a0, &an) == 4, "tekst profilu");
    OK(n > 40 && n <= 96, "punkty w buforze");
    OK(kr == 200, "10 km: odcinek 200 m (25 -> 50 -> 100 -> 200)");
    OK(a0 >= 20000 && a0 < 20000 + 1500, "pierwszy punkt = poczatek");
    OK(an > 29000 && an < 30200, "ostatni punkt = koniec (10 km, +100 m)");
    OK(dod_rysuj(1201), "profil rysuje sie");
    /* 8 h: 230 km, bufor sam zageszcza */
    nowa();
    for (int s = 0; s < 8 * 3600; s++) krok(1000, 8000, 20000 + (s % 4000) / 2 + szum(20), true);
    dod_tekst(b, sizeof b, 2, av);
    p = strstr(b, "profil: ");
    OK(p && sscanf(p, "profil: %d pkt co %d m", &n, &kr) == 2 && n > 40 && n <= 96, "8 h: punkty w buforze");
    OK(kr >= 1600, "8 h: odcinek zagescil sie");
    OK(dod_rysuj(1201), "8 h: profil rysuje sie");
    /* skrajne: stala wysokosc (zakres min. 10 m), brak wysokosci */
    nowa();
    for (int s = 0; s < 300; s++) krok(1000, 8000, 20000, true);
    OK(dod_rysuj(1201), "plaski profil");
    nowa();
    for (int s = 0; s < 300; s++) krok(1000, 8000, 0, false);
    OK(dod_rysuj(1201), "bez barometru: pusty ekran");
    /* przerwa w danych o wysokosci (np. 3 km bez odczytu) nie psuje */
    nowa();
    for (int s = 0; s < 100; s++) krok(1000, 8000, 20000, true);
    for (int s = 0; s < 400; s++) krok(1000, 8000, 0, false);
    for (int s = 0; s < 100; s++) krok(1000, 8000, 21000, true);
    OK(dod_rysuj(1201), "po przerwie rysuje sie");
}

static void t_odczuwalna(void)
{
    char b[24];
    static const struct { int t10; int kmh; double ref; } c[] = { { -50, 20, -11.55 }, { 0, 10, -3.31 }, { 100, 30, 6.57 }, { -200, 40, -34.13 },
        { -300, 60, -50.32 }, { 30, 6, 1.42 }, { 50, 8, 3.27 }, { -100, 13, -16.07 } };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        nowa(); W.temp10 = c[i].t10; W.temp_ok = true;
        for (int s = 0; s < 3; s++) krok(1000, c[i].kmh * 1000000 / 3600, 20000, true);
        OK(pole(2203, b), "odczuwalna jest");
        OK(fabs(atof(b) - c[i].ref) <= 0.6, "odczuwalna zgodna ze wzorem EC (+-0,6 po zaokragleniu)");
    }
    nowa(); W.temp_ok = true; W.temp10 = 101;
    krok(1000, 8000, 20000, true);
    OK(!pole(2203, b), "powyzej 10 C brak");
    W.temp10 = 100; krok(1000, 8000, 20000, true); OK(pole(2203, b), "10,0 C jeszcze jest");
    W.temp10 = 0; krok(1000, 1000, 20000, true); OK(!pole(2203, b), "ponizej 4,8 km/h brak");
    W.temp10 = 0; W.temp_ok = false; krok(1000, 8000, 20000, true); OK(!pole(2203, b), "bez termometru brak");
    W.temp_ok = true; W.temp10 = -400; krok(1000, 27000, 20000, true);        /* 97 km/h */
    OK(pole(2203, b) && atof(b) < -40, "skrajnie zimno i szybko, bez bledu");
}

static int alarmow(char *txt)       /* wyjmuje kolejke alarmow; zwraca ile, ostatni tekst w txt */
{
    int n = 0, dz; char t[28];
    while (dod_alarm_pop(t, sizeof t, &dz)) { n++; if (txt) strcpy(txt, t); }
    return n;
}
static void t_lod(void)
{
    char t[28] = "";
    nowa(); alarmow(0); sj_ustaw(SJ_LOD_PROG, 30);
    W.temp_ok = true; W.temp10 = 80;
    for (int s = 0; s < 5; s++) krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "8 C: cicho");
    W.temp10 = 29; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 1 && strstr(t, "Uwaga, mo"), "ponizej 3 C: ostrzezenie");
    for (int s = 0; s < 30; s++) { W.temp10 = 25 + s % 5; krok(1000, 5000, 20000, true); }
    OK(alarmow(t) == 0, "nie powtarza sie w zimnie");
    W.temp10 = 40; krok(1000, 5000, 20000, true); W.temp10 = 28; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "3-5 C (w histerezie) nie uzbraja ponownie");
    W.temp10 = 55; krok(1000, 5000, 20000, true); W.temp10 = 30; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 1, "po ociepleniu powyzej 5 C znowu ostrzega (raz)");
    OK(strlen(t) <= 27, "napis do 27 bajtow");
    nowa(); W.temp_ok = true; W.temp10 = -50; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 1, "start jazdy w mrozie: ostrzezenie");
    sj_ustaw(SJ_LOD_PROG, 0);
    nowa(); W.temp_ok = true; W.temp10 = -50; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "lod_prog 0: wylaczone");
    sj_ustaw(SJ_LOD_PROG, 30);
    nowa(); W.temp_ok = false; W.temp10 = 0; krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "bez termometru cicho");
    nowa(); W.temp_ok = true; W.temp10 = 10; st.stan = ST_AUTOPAUZA; krok(1000, 0, 20000, true);
    OK(alarmow(t) == 0, "w pauzie cicho");
    nowa(); W.temp_ok = true; W.temp10 = 10; for (int s = 0; s < 3; s++) krok(1000, 5000, 20000, true);
    OK(!sj_ustaw(SJ_LOD_PROG, 101), "prog poza zakresem odrzucony");
}

/* ustawia pozycje i czas (lokalny godz:min, strefa tz_min) */
static void sloneczko(int32_t lat, int32_t lon, int r, int m, int d, int godz, int min, int tz_min, int sek)
{
    W.fix = 1; W.lat = lat; W.lon = lon; W.rok = r; W.mies = m; W.dz = d; W.godz = godz; W.min = min; W.sek = sek; W.zegar_ok = true;
    W.utc_min = ((godz * 60 + min - tz_min) % 1440 + 1440) % 1440;
}
static int hm(const char *b) { int h, m; return sscanf(b, "%d:%d", &h, &m) == 2 ? h * 60 + m : -9999; }
#define WAR_LAT 522297000
#define WAR_LON 210122000
static void t_zachod(void)
{
    char b[24];
    /* Warszawa; wzorce: tablice timeanddate.com (zachod, koniec zmierzchu cywilnego) i wzor NOAA liczony w pythonie; dopuszczamy 2 min */
    static const struct { int r, m, d, tz; const char *zach, *zmrok; int lat, lon; } c[] = {
        { 2026, 12, 15, 60, "15:23", "16:04", WAR_LAT, WAR_LON }, { 2026, 12, 21, 60, "15:25", "16:06", WAR_LAT, WAR_LON },
        { 2026, 6, 21, 120, "21:01", "21:50", WAR_LAT, WAR_LON }, { 2026, 3, 20, 60, "17:48", "18:22", WAR_LAT, WAR_LON },
        { 2026, 3, 31, 120, "19:08", "19:42", WAR_LAT, WAR_LON }, { 2026, 9, 23, 120, "18:35", "19:08", WAR_LAT, WAR_LON },
        { 2028, 2, 29, 60, "17:13", "17:47", WAR_LAT, WAR_LON },                                    /* rok przestepny */
        { 2026, 12, 15, 660, "20:02", "20:31", -338700000, 1512100000 },                           /* polkula poludniowa, strefa +11 */
        { 2026, 12, 15, -300, "16:30", "17:00", 407100000, -740000000 },                           /* dluzsza zachodnia, strefa -5 */
    };
    for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++) {
        nowa(); sloneczko(c[i].lat, c[i].lon, c[i].r, c[i].m, c[i].d, 12, 0, c[i].tz, 0);
        krok(1000, 5000, 20000, true);
        OK(pole(2201, b), "zachod jest");
        OK(abs(hm(b) - hm(c[i].zach)) <= 2, "godzina zachodu zgodna z tablica (+-2 min)");
        if (abs(hm(b) - hm(c[i].zach)) > 2) printf("  %d-%d-%d: jest %s, ma byc %s\n", c[i].r, c[i].m, c[i].d, b, c[i].zach);
        OK(pole(2202, b), "do zmroku jest");
        int zm = hm(c[i].zmrok) - 12 * 60;            /* ile od 12:00 do zmierzchu */
        OK(abs(hm(b) - zm) <= 3, "czas do zmroku zgodny z tablica (+-3 min)");
        if (abs(hm(b) - zm) > 3) printf("  zmrok %d-%d-%d: jest %s, ma byc %d:%02d\n", c[i].r, c[i].m, c[i].d, b, zm / 60, zm % 60);
    }
    /* brak pozycji, brak czasu, noc polarna */
    nowa(); sloneczko(0, 0, 2026, 12, 15, 12, 0, 60, 0); W.fix = 0;
    krok(1000, 5000, 20000, true);
    OK(!pole(2201, b) && !pole(2202, b), "bez pozycji brak");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 12, 0, 60, 0); krok(1000, 5000, 20000, true); OK(pole(2201, b), "z fixem jest");
    W.fix = 0; krok(1000, 5000, 20000, true); OK(pole(2201, b), "po utracie fixu liczy z ostatniej pozycji");
    W.zegar_ok = false; krok(1000, 5000, 20000, true); OK(!pole(2201, b), "bez zegara brak");
    nowa(); sloneczko(780000000, 150000000, 2026, 12, 15, 12, 0, 60, 0); krok(1000, 5000, 20000, true);
    OK(!pole(2201, b), "noc polarna: brak");
    nowa(); sloneczko(780000000, 150000000, 2026, 6, 21, 12, 0, 120, 0); krok(1000, 5000, 20000, true);
    OK(!pole(2201, b), "slonce polnocy: brak");
    /* po zachodzie czas do zmroku znika, potem brak */
    nowa(); sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 15, 50, 60, 0); krok(1000, 5000, 20000, true);
    OK(pole(2202, b) && hm(b) >= 10 && hm(b) <= 18, "po zachodzie: ok. kwadrans do zmroku");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 17, 0, 60, 0); krok(1000, 5000, 20000, true);
    OK(!pole(2202, b) && pole(2201, b), "po zmroku: zachod widac, zmroku brak");
    /* wartosci skrajne daty/czasu nie wywracaja */
    nowa(); sloneczko(WAR_LAT, WAR_LON, 2026, 13, 40, 25, 61, 60, 61); krok(1000, 5000, 20000, true);
    OK(!pole(2201, b), "zla data: brak");
    nowa(); sloneczko(WAR_LAT, WAR_LON, 2026, 1, 1, 0, 0, 60, 0); krok(1000, 5000, 20000, true); OK(pole(2201, b), "1 stycznia o polnocy");
    nowa(); sloneczko(WAR_LAT, WAR_LON, 2026, 12, 31, 23, 59, 60, 59); krok(1000, 5000, 20000, true); OK(pole(2201, b), "31 grudnia 23:59");
}
static void t_zachod_alarm(void)
{
    char t[28] = "";
    nowa(); alarmow(0); sj_ustaw(SJ_ZACHOD_MIN, 30);
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 14, 40, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "dalej niz 30 min: cicho");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 15, 0, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 1 && strstr(t, "za 24 min"), "30 min przed zachodem: ostrzezenie z realna liczba minut");
    OK(strlen(t) <= 27, "napis do 27 bajtow");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 15, 15, 10, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "tylko raz dziennie");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 16, 15, 0, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 1, "nastepnego dnia znowu");
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 17, 15, 50, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "po zachodzie cicho");
    sj_ustaw(SJ_ZACHOD_MIN, 0);
    sloneczko(WAR_LAT, WAR_LON, 2026, 12, 18, 15, 10, 60, 0); krok(1000, 5000, 20000, true);
    OK(alarmow(t) == 0, "zachod_min 0: wylaczone");
    sj_ustaw(SJ_ZACHOD_MIN, 30);
    st.stan = ST_AUTOPAUZA; sloneczko(WAR_LAT, WAR_LON, 2026, 12, 19, 15, 10, 60, 0); krok(1000, 0, 20000, true);
    OK(alarmow(t) == 0, "w pauzie cicho");
    sj_ustaw(SJ_ZACHOD_MIN, 0);
    OK(!sj_ustaw(SJ_ZACHOD_MIN, 181), "poza zakresem odrzucone");
}

int main(void)
{
    t_nachylenie();
    t_vam();
    t_pod_gore();
    t_podjazd();
    t_profil();
    t_odczuwalna();
    t_lod();
    t_zachod();
    t_zachod_alarm();
    printf("dod_teren: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
