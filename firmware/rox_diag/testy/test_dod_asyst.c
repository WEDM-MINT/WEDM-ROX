/* Testy asystenta jazdy: wartosci liczone recznie, braki danych, pauza, jazda 8 h. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "../dodatki.h"
#include "../strojenie.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static staty_t st;
static dod_wej_t W;
static char al[64][40]; static int aldz[64], nal;

static void nowy(void)
{
    char b[64]; char *a[1] = { "reset" };
    sj_domyslne(); staty_init(&st);
    memset(&W, 0, sizeof W);
    W.st = &st; W.bat_pct = -1; W.pa = -1; W.fix = 0; W.kolo_mm = 2105; W.kolo_czuj = true; W.hr = -1; W.pwr = -1; W.cad = -1;
    dod_asyst.tekst(b, sizeof b, 1, a);
    nal = 0;
    while (dod_alarm_pop(b, sizeof b, &(int){ 0 })) { }
}
/* jeden krok: najpierw statystyki jazdy (jak main.c), potem asystent */
static void krok(int v10, int hr, int pwr, int cad, uint32_t dt)
{
    char t[28]; int dz;
    staty_wej_t s = { .v10 = v10, .hr = hr, .pwr = pwr, .cad = cad, .alt = W.alt_cm / 100, .alt_ok = W.alt_ok };
    staty_krok(&st, &s, dt);
    W.v10 = v10; W.hr = hr; W.pwr = pwr; W.cad = cad; W.dt_ms = dt; W.now_ms += dt;
    dod_asyst.krok(&W);
    while (dod_alarm_pop(t, sizeof t, &dz)) if (nal < 64) { snprintf(al[nal], sizeof al[0], "%s", t); aldz[nal++] = dz; }
}
static void seria(int s, int v10, int hr, int pwr, int cad) { for (int i = 0; i < s; i++) krok(v10, hr, pwr, cad, 1000); }
static void start(void) { staty_start_pauza(&st); }   /* STOP -> jazda */

/* udawany GPS: pozycja w stopniach, ruch po kursie (0 = polnoc, 90 = wschod), v w m/s liczone na sekunde dt */
static double glat, glon, ghdg;
static void gnowy(double lat, double lon, double hdg)
{
    nowy(); start(); glat = lat; glon = lon; ghdg = hdg; W.fix = 1; W.sat = 10; W.alt_ok = true; W.alt_cm = 20000;
}
static void gkrok(int v10_kolo, double v_mps, uint32_t dt, int dalt_cm, double dhdg)
{
    double d = v_mps * dt / 1000.0, r = ghdg * M_PI / 180.0;
    ghdg += dhdg;
    glat += d * cos(r) / 111320.0;
    glon += d * sin(r) / (111320.0 * cos(glat * M_PI / 180.0));
    W.lat = (int32_t)lround(glat * 1e7); W.lon = (int32_t)lround(glon * 1e7); W.alt_cm += dalt_cm;
    krok(v10_kolo, -1, -1, -1, dt);
}
static void gseria(int s, int v10_kolo, double v_mps, int dalt_cm, double dhdg) { for (int i = 0; i < s; i++) gkrok(v10_kolo, v_mps, 1000, dalt_cm, dhdg); }

int main(void)
{
    /* ASYST-1: zapomniana pauza */
    nowy(); st.stan = ST_PAUZA;
    seria(60, 250, -1, -1, -1);
    OK(nal == 0, "wylaczone fabrycznie: cisza");
    SJ(ASY_WL) = 1;
    seria(19, 250, -1, -1, -1); OK(nal == 0, "19 s jazdy w pauzie: jeszcze cicho");
    seria(1, 250, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "Pauza! Jedziesz"), "20 s: przypomnienie o pauzie");
    seria(290, 250, -1, -1, -1); OK(nal == 1, "dalej jedzie: bez powtorki przez 5 min");
    seria(11, 250, -1, -1, -1); OK(nal == 2, "po 5 min jedna powtorka");
    nowy(); SJ(ASY_WL) = 1; st.stan = ST_PAUZA;
    seria(15, 250, -1, -1, -1); seria(1, 20, -1, -1, -1); seria(15, 250, -1, -1, -1);
    OK(nal == 0, "zatrzymanie w trakcie zeruje odliczanie");
    nowy(); SJ(ASY_WL) = 1; st.stan = ST_PAUZA;
    krok(250, -1, -1, -1, 3000); for (int i = 0; i < 6; i++) krok(250, -1, -1, -1, 3000);
    OK(nal == 1, "dt 3 s: alarm po 21 s");
    nowy(); SJ(ASY_WL) = 1; st.stan = ST_PAUZA;
    seria(30, -1, -1, -1, -1); OK(nal == 0, "brak predkosci: cicho");
    nowy(); SJ(ASY_WL) = 1;                              /* STOP z auto-startem: robi to staty.c, nie my */
    seria(30, 250, -1, -1, -1); OK(nal == 0 && st.stan == ST_JAZDA, "STOP z auto-startem: nie dublujemy");
    nowy(); SJ(ASY_WL) = 1; st.auto_start = false;
    seria(30, 250, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "Stop! Jedziesz") && st.stan == ST_STOP, "STOP bez auto-startu");
    nowy(); SJ(ASY_WL) = 1; start();                     /* zwykla jazda: cicho */
    seria(100, 250, -1, -1, -1); OK(nal == 0, "jazda: cicho");
    /* ASYST-2: picie */
    nowy(); start(); seria(7200, 250, -1, -1, -1);
    OK(nal == 0, "picie wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_PICIE) = 20;
    seria(1199, 250, -1, -1, -1); OK(nal == 0, "przed 20 min cicho");
    seria(1, 250, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "Czas na picie") && aldz[0] == DOD_INFO, "20 min: picie");
    seria(1200, 250, -1, -1, -1); OK(nal == 2, "40 min: drugie picie");
    nowy(); start(); SJ(ASY_PICIE) = 20; seria(600, 250, -1, -1, -1);
    seria(300, 0, -1, -1, -1);                         /* postoj: auto-pauza nie liczy sie do czasu jazdy */
    seria(597, 250, -1, -1, -1); OK(nal == 0, "postoj nie liczy sie do jazdy");
    seria(60, 250, -1, -1, -1); OK(nal == 1, "po dojechaniu do 20 min jazdy");
    nowy(); start(); SJ(ASY_PICIE) = 10; seria(900, 250, -1, -1, -1);
    SJ(ASY_PICIE) = 5; seria(10, 250, -1, -1, -1); OK(nal == 1, "zmiana okresu w jezdzie: bez natychmiastowego dzwonka");
    nowy(); start(); SJ(ASY_PICIE) = 30;                /* 8 h: uint32 w ms nie przepelnia sie */
    for (int i = 0; i < 28800; i++) krok(250, -1, -1, -1, 1000);
    OK(nal == 16, "8 h jazdy co 30 min = 16 dzwonkow (4 kolejka)");
    nowy(); start(); SJ(ASY_PICIE) = 1; krok(250, -1, -1, -1, 61000); krok(250, -1, -1, -1, 1000);
    OK(nal == 0, "duzy dt tylko synchronizuje");
    /* ASYST-3: jedzenie */
    nowy(); start(); seria(7200, 250, -1, -1, -1); OK(nal == 0, "jedzenie wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_JEDZ) = 45; seria(2699, 250, -1, -1, -1); OK(nal == 0, "przed 45 min cicho");
    seria(1, 250, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "Czas na jedzenie"), "45 min: jedzenie");
    seria(2700, 250, -1, -1, -1); OK(nal == 2, "90 min: drugie");
    nowy(); start(); SJ(ASY_JEDZ) = 30; SJ(ASY_PICIE) = 30; seria(1800, 250, -1, -1, -1);
    OK(nal == 2 && strcmp(al[0], al[1]), "picie i jedzenie razem: dwa rozne napisy");
    nowy(); SJ(ASY_JEDZ) = 1; seria(600, 250, -1, -1, -1); st.stan = ST_PAUZA; seria(600, 250, -1, -1, -1);
    OK(nal == 10, "w pauzie nie liczy (10 dzwonkow z pierwszych 10 min)");
    /* ASYST-4: co N km. 36 km/h = 10 m/s: 1000 m w 100 s; 5 km w 500 s */
    nowy(); start(); seria(2000, 360, -1, -1, -1); OK(nal == 0, "km wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_KM) = 5; seria(499, 360, -1, -1, -1); OK(nal == 0, "przed 5 km cicho");
    seria(1, 360, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "5 km: 36.0  8:20"), "5 km w 8:20 = 36,0 km/h");
    seria(400, 180, -1, -1, -1);                              /* 400 s po 5 m/s = 2000 m */
    seria(299, 360, -1, -1, -1); OK(nal == 1, "bez dojechania 10 km cicho");
    seria(1, 360, -1, -1, -1);                                /* razem 5000 m w 700 s = 25,7 km/h */
    OK(nal == 2 && !strcmp(al[1], "10 km: 25.7  11:40"), "drugi odcinek liczony osobno od pierwszego");
    nowy(); start(); SJ(ASY_KM) = 1; seria(100, 360, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "1 km: 36.0  1:40"), "1 km w 1:40");
    nowy(); start(); SJ(ASY_KM) = 100; for (int i = 0; i < 28800; i++) krok(450, -1, -1, -1, 1000);
    OK(nal == 3 && !strcmp(al[2], "300 km: 45.0  2h13"), "8 h po 45 km/h = 360 km: 3 napisy co 100 km");
    /* ASYST-5: tetno */
    nowy(); start(); seria(100, 250, 190, -1, -1); OK(nal == 0, "tetno wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_HR) = 170;
    seria(9, 250, 175, -1, -1); OK(nal == 0, "9 s ponad progiem: cicho");
    seria(1, 250, 175, -1, -1); OK(nal == 1 && !strcmp(al[0], "Za wysokie t\xC4\x99tno") && aldz[0] == DOD_UWAGA, "10 s ponad progiem: alarm");
    seria(100, 250, 175, -1, -1); OK(nal == 1, "dalej wysoko: bez powtorki przez 2 min");
    seria(20, 250, 175, -1, -1); OK(nal == 2, "po 2 min jedna powtorka");
    seria(30, 250, 168, -1, -1); seria(30, 250, 175, -1, -1); OK(nal == 2, "histereza: 168 > 165 nie uzbraja");
    seria(5, 250, 160, -1, -1); seria(10, 250, 171, -1, -1); OK(nal == 3, "po spadku ponizej 165 znow alarm po 10 s");
    nowy(); start(); SJ(ASY_HR) = 170; seria(8, 250, 180, -1, -1); seria(1, 250, 150, -1, -1); seria(8, 250, 180, -1, -1);
    OK(nal == 0, "przerwa zeruje odliczanie");
    nowy(); start(); SJ(ASY_HR) = 170; seria(9, 250, 180, -1, -1); seria(1, 250, -1, -1, -1); seria(9, 250, 180, -1, -1);
    OK(nal == 0, "brak tetna zeruje odliczanie, bez bledu");
    nowy(); start(); SJ(ASY_HR) = 170; seria(100, 250, 0, -1, -1); OK(nal == 0, "tetno 0 = brak danych");
    nowy(); start(); SJ(ASY_HR) = 170; st.stan = ST_PAUZA; seria(100, 250, 190, -1, -1); OK(nal == 0, "w pauzie cicho");
    nowy(); start(); SJ(ASY_HR) = 230; seria(50, 250, 230, 99999, 99999); OK(nal == 1, "wartosci skrajne");
    /* ASYST-6: moc i kadencja */
    nowy(); start(); seria(100, 300, -1, 500, 50); OK(nal == 0, "moc i kadencja wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_MOC) = 300;
    seria(29, 300, -1, 320, 90); OK(nal == 0, "29 s ponad progiem: jeszcze cicho");
    seria(1, 300, -1, 320, 90); OK(nal == 1 && !strcmp(al[0], "Moc ponad progiem"), "30 s ponad 300 W: alarm");
    seria(200, 300, -1, 320, 90); OK(nal == 1, "dalej ponad: bez powtorki przez 5 min");
    seria(100, 300, -1, 320, 90); OK(nal == 2, "powtorka po 5 min");
    nowy(); start(); SJ(ASY_MOC) = 300; seria(20, 300, -1, 400, 90); seria(5, 300, -1, 200, 90); seria(20, 300, -1, 400, 90);
    OK(nal == 0, "krotki spadek zeruje odliczanie");
    nowy(); start(); SJ(ASY_MOC) = 300; seria(100, 300, -1, -1, -1); OK(nal == 0, "brak miernika mocy: cicho");
    nowy(); start(); SJ(ASY_KAD) = 70;
    seria(14, 300, -1, 250, 60); OK(nal == 0, "14 s: cicho");
    seria(1, 300, -1, 250, 60); OK(nal == 1 && !strcmp(al[0], "Za niska kadencja"), "kadencja 60 < 70 pod 250 W przez 15 s");
    seria(100, 300, -1, 250, 60); OK(nal == 1, "bez powtorki przez 2 min");
    nowy(); start(); SJ(ASY_KAD) = 70; seria(60, 300, -1, 80, 50); OK(nal == 0, "niska kadencja przy malej mocy: cicho");
    nowy(); start(); SJ(ASY_KAD) = 70; seria(60, 300, -1, 250, 0); OK(nal == 0, "kadencja 0 (wybieg): cicho");
    nowy(); start(); SJ(ASY_KAD) = 70; seria(60, 300, -1, 250, -1); OK(nal == 0, "brak kadencji: cicho");
    nowy(); start(); SJ(ASY_KAD) = 70; seria(30, 300, -1, 250, 60); seria(10, 300, -1, 250, 80); seria(10, 300, -1, 250, 65);
    OK(nal == 1, "histereza: 80 >= 75 uzbraja, ale 10 s to za malo");
    seria(10, 300, -1, 250, 65); OK(nal == 2, "po uzbrojeniu kolejne 15 s -> drugi alarm");
    /* ASYST-7: bateria. 91 % przez 60 s, potem po 600 s na kazdym z 90, 89, 88, 87 % */
    nowy(); W.bat_pct = 91; seria(60, 0, -1, -1, -1);
    char pb[32]; fun_dane_t fd = { .st = &st };
    OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "bez spadku: brak czasu");
    W.bat_pct = 90; seria(600, 0, -1, -1, -1); W.bat_pct = 89; seria(600, 0, -1, -1, -1);
    OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "spadek o 2 %: jeszcze nie wiarygodne");
    W.bat_pct = 88; seria(600, 0, -1, -1, -1); OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "spadek o 2 % w chwili 88: pomiar od 90, 90->88 = 2");
    W.bat_pct = 87; seria(1, 0, -1, -1, -1);
    OK(dod_asyst.wartosc(2301, &fd, pb, sizeof pb) && !strcmp(pb, "14:30"), "87 % po 1800 s od 90 %: 87 x 600 s = 14:30");
    W.usb = true; seria(1, 0, -1, -1, -1); OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "ladowanie: brak czasu");
    W.usb = false; W.bat_pct = 100; seria(5, 0, -1, -1, -1); OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "po ladowaniu pomiar od nowa");
    W.bat_pct = -1; seria(5, 0, -1, -1, -1); OK(!dod_asyst.wartosc(2301, &fd, pb, sizeof pb) && nal == 0, "brak danych baterii");
    nowy(); W.bat_pct = 26; seria(10, 0, -1, -1, -1);
    for (int p = 25; p >= 5; p--) { W.bat_pct = p; seria(120, 0, -1, -1, -1); }
    OK(nal == 0, "ostrzezenia wylaczone fabrycznie");
    nowy(); SJ(ASY_WL) = 2; W.bat_pct = 26; seria(10, 0, -1, -1, -1);
    for (int p = 25; p >= 5; p--) { W.bat_pct = p; seria(120, 0, -1, -1, -1); }
    OK(nal == 2 && aldz[0] == DOD_INFO && aldz[1] == DOD_UWAGA && !strncmp(al[0], "Bateria 20%", 11) && !strncmp(al[1], "Bateria 10%", 11), "20 % i 10 %: po jednym razie");
    OK(!strcmp(al[0], "Bateria 20% 0:40"), "20 %: 5 % spadku po 600 s = 120 s/% -> 20 x 120 = 40 min");
    W.bat_pct = 80; seria(5, 0, -1, -1, -1); W.bat_pct = 20; seria(5, 0, -1, -1, -1); OK(nal == 3, "po naladowaniu znow ostrzega");
    nowy(); SJ(ASY_WL) = 2; W.bat_pct = 15; seria(3, 0, -1, -1, -1); OK(nal == 1 && !strcmp(al[0], "Bateria 15%"), "start przy 15 %: ostrzezenie bez czasu");
    nowy(); SJ(ASY_WL) = 2; W.bat_pct = 40; seria(3, 0, -1, -1, -1); W.bat_pct = 5; seria(3, 0, -1, -1, -1);
    OK(nal == 1 && aldz[0] == DOD_UWAGA, "skok z 40 do 5 %: jeden alarm 10 %");
    nowy(); SJ(ASY_WL) = 2; W.bat_pct = 15; W.usb = true; seria(10, 0, -1, -1, -1); OK(nal == 0, "przy ladowaniu cicho");
    nowy(); W.bat_pct = 100;                           /* 8 h: acc uint32 w ms (28800000) bez przepelnienia */
    for (int p = 100; p > 0; p--) { W.bat_pct = p; seria(288, 0, -1, -1, -1); }
    OK(dod_asyst.wartosc(2301, &fd, pb, sizeof pb), "8 h: wynik jest");
    /* ASYST-8: utrata czujnika */
    nowy(); start(); seria(100, 250, 140, 200, 90); seria(100, 250, -1, -1, -1); OK(nal == 0, "czujniki wylaczone fabrycznie");
    nowy(); start(); SJ(ASY_WL) = 4; seria(60, 250, 140, 200, 90);
    seria(14, 250, -1, 200, 90); OK(nal == 0, "14 s bez tetna: cicho");
    seria(1, 250, -1, 200, 90); OK(nal == 1 && !strcmp(al[0], "Brak t\xC4\x99tna"), "15 s bez tetna po 60 s dzialania: alarm");
    seria(100, 250, -1, 200, 90); OK(nal == 1, "dalej brak: bez powtorki");
    seria(30, 250, 140, 200, 90); seria(20, 250, -1, 200, 90); OK(nal == 1, "po powrocie 30 s i utracie: za krotko dzialal, cisza");
    seria(80, 250, 140, 200, 90); seria(15, 250, -1, 200, 90); OK(nal == 2, "po 60+ s dzialania kolejna utrata znow alarmuje");
    nowy(); start(); SJ(ASY_WL) = 4; seria(60, 250, 140, 200, 90); seria(10, 250, -1, 200, 90); seria(5, 250, 140, 200, 90); seria(10, 250, -1, 200, 90);
    OK(nal == 0, "krotki zanik 10 s i powrot: cicho");
    nowy(); start(); SJ(ASY_WL) = 4; seria(60, 250, 140, 200, 90); seria(15, 250, 140, -1, -1); OK(nal == 1 && !strcmp(al[0], "Brak mocy"), "brak mocy (kadencja idzie z miernika - nie osobno)");
    nowy(); start(); SJ(ASY_WL) = 4; seria(30, 250, 140, 200, 90); seria(100, 250, -1, -1, -1); OK(nal == 0, "czujnik dzialal tylko 30 s: cicho");
    nowy(); start(); SJ(ASY_WL) = 4; seria(60, 250, 140, 200, 90); st.stan = ST_PAUZA; seria(100, 250, -1, -1, -1); OK(nal == 0, "pauza: nie liczy");
    nowy(); start(); SJ(ASY_WL) = 4; seria(60, 250, 140, 0, 0); seria(20, 250, 0, 0, 0); OK(nal == 1 && !strcmp(al[0], "Brak t\xC4\x99tna"), "tetno 0 = brak (moc 0 W = jest, wybieg)");
    nowy(); start(); SJ(ASY_WL) = 4; for (int i = 0; i < 28800; i++) krok(250, 140, 200, 90, 1000);
    seria(15, 250, -1, 200, 90); OK(nal == 1, "po 8 h dzialania (licznik z limitem) nadal dziala");
    /* ASYST-9: przelozenie. 28,5 km/h przy 90 obr/min: 285 x 5000 / 270 = 5277 mm na obrot, stosunek 5277 / 2105 = 2,507 */
    nowy(); start(); SJ(ASY_WL) = 0;
    OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb) && !dod_asyst.wartosc(2303, &fd, pb, sizeof pb), "przed jazda: brak");
    seria(4, 285, -1, 200, 90); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "4 s: jeszcze nie ustabilizowane");
    seria(1, 285, -1, 200, 90);
    OK(dod_asyst.wartosc(2302, &fd, pb, sizeof pb) && !strcmp(pb, "5.28"), "metry na obrot 5,28");
    OK(dod_asyst.wartosc(2303, &fd, pb, sizeof pb) && !strcmp(pb, "2.51"), "przelozenie 2,51");
    seria(3, 285, -1, 0, 0); OK(dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "wybieg 3 s: wartosc jeszcze trzymana");
    seria(5, 285, -1, 0, 0); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "wybieg 8 s: znika");
    nowy(); start(); seria(1, 285, -1, 200, 90); seria(1, 330, -1, 200, 90); seria(1, 285, -1, 200, 90); seria(1, 330, -1, 200, 90); seria(1, 285, -1, 200, 90);
    OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "predkosc skacze o 14 %: niestabilne");
    nowy(); start(); seria(20, 285, -1, 0, 90); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "moc 0 W = bez pedalowania: brak");
    nowy(); start(); seria(20, 285, -1, -1, 90); OK(dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "brak miernika mocy, ale kadencja jest: liczy");
    nowy(); start(); seria(20, 285, -1, 200, 30); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "kadencja 30 < 40: brak");
    nowy(); start(); seria(20, 60, -1, 200, 90); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "6 km/h: brak");
    nowy(); start(); W.kolo_czuj = false; seria(20, 285, -1, 200, 90); OK(!dod_asyst.wartosc(2302, &fd, pb, sizeof pb), "predkosc z GPS: brak");
    nowy(); start(); seria(20, 990, -1, 2000, 40); OK(dod_asyst.wartosc(2302, &fd, pb, sizeof pb) && !strcmp(pb, "41.25"), "skraj: 99 km/h, 40 obr/min = 41,25 m, bez przepelnienia");
    nowy(); start(); seria(20, 285, -1, 200, 90); W.kolo_mm = 0; seria(1, 285, -1, 200, 90); OK(!dod_asyst.wartosc(2303, &fd, pb, sizeof pb), "obwod 0: bez dzielenia przez zero");
    /* ASYST-10: obwod kola z GPS. 30 km/h = 8,333 m/s; czujnik "widzi" 30,9 km/h (obwod za duzy o 3 %), dobry obwod = 2105 / 1,03 = 2044 mm */
    gnowy(52.23, 21.01, 90);
    gseria(60, 309, 25.0 / 3, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "pol kilometra: jeszcze brak propozycji");
    gseria(70, 309, 25.0 / 3, 0, 0);
    OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2042 && atoi(pb) <= 2046, "obwod za duzy o 3 %: propozycja ok. 2044 mm");
    OK(W.kolo_mm == 2105 && nal == 0, "obwodu nie zmienia, nastawa 0: cicho");
    gseria(130, 309, 25.0 / 3, 0, 0);
    OK(nal == 0 && dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2042 && atoi(pb) <= 2046, "2 km: dalej ok. 2044, cicho");
    gnowy(52.23, 21.01, 90); SJ(ASY_KOLO) = 20; gseria(100, 309, 25.0 / 3, 0, 0); OK(nal == 0, "przed 2 km cicho");
    gseria(200, 309, 25.0 / 3, 0, 0);
    OK(nal == 1 && !strncmp(al[0], "Ko\xC5\x82o? 204", 10), "roznica 2,9 % > 2,0 %: napis z proponowanym obwodem");
    gseria(600, 309, 25.0 / 3, 0, 0); OK(nal == 1, "napis tylko raz na jazde");
    gnowy(52.23, 21.01, 90); SJ(ASY_KOLO) = 50; gseria(400, 309, 25.0 / 3, 0, 0); OK(nal == 0, "roznica 2,9 % < 5,0 %: cicho");
    gnowy(52.23, 21.01, 90); SJ(ASY_KOLO) = 20; gseria(400, 300, 25.0 / 3, 0, 0);
    OK(nal == 0 && dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2102 && atoi(pb) <= 2108, "dobry obwod: propozycja ok. 2105, cicho");
    gnowy(52.23, 21.01, 90); SJ(ASY_KOLO) = 20; gseria(400, 309, 25.0 / 3, 0, 8.0);   /* zakret ok. 8 stopni na s: 120 m promienia */
    OK(nal == 0 && !dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "kolo: nie jest prosto - odrzucone");
    gnowy(52.23, 21.01, 0); gseria(400, 309, 25.0 / 3, 150, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "podjazd 18 %: odrzucone");
    gnowy(52.23, 21.01, 0); W.fix = 0; gseria(400, 309, 25.0 / 3, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "bez fixu: brak");
    gnowy(52.23, 21.01, 0); W.sat = 5; gseria(400, 309, 25.0 / 3, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "5 satelitow: brak");
    gnowy(52.23, 21.01, 0); gseria(1000, 100, 25.0 / 9, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "10 km/h: za wolno");
    gnowy(52.23, 21.01, 0); W.kolo_czuj = false; gseria(400, 309, 25.0 / 3, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "predkosc z GPS: bez sensu");
    gnowy(52.23, 21.01, 0); W.alt_ok = false; gseria(400, 309, 25.0 / 3, 0, 0); OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "bez wysokosci nie wiemy czy rowno");
    gnowy(52.23, 21.01, 0); gseria(30, 309, 25.0 / 3, 0, 0); glat += 0.05; gseria(100, 309, 25.0 / 3, 0, 0);
    OK(!dod_asyst.wartosc(2304, &fd, pb, sizeof pb), "skok pozycji o 5 km: odcinek od nowa (do 1 km jeszcze brak)");
    gseria(900, 309, 25.0 / 3, 0, 0); OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2042 && atoi(pb) <= 2046, "po skoku znow liczy");
    gnowy(-33.0, -70.0, 270); gseria(300, 309, 25.0 / 3, 0, 0);
    OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2040 && atoi(pb) <= 2048, "polkula poludniowa i zachodnia");
    gnowy(70.0, 20.0, 90); gseria(300, 309, 25.0 / 3, 0, 0);
    OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2040 && atoi(pb) <= 2048, "70 N");
    gnowy(89.9, 20.0, 180); gseria(300, 309, 25.0 / 3, 0, 0); OK(1, "w poblizu bieguna bez bledu");
    gnowy(52.23, 21.01, 0); for (int i = 0; i < 130; i++) gkrok(309, 25.0 / 3, 3000, 0, 0);
    OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2040 && atoi(pb) <= 2048, "dt 3 s");
    gnowy(10.0, 10.0, 0); for (int i = 0; i < 28800; i++) gkrok(800, 80.0 / 3.6 / 1.03, 1000, 0, 0);
    OK(dod_asyst.wartosc(2304, &fd, pb, sizeof pb) && atoi(pb) >= 2040 && atoi(pb) <= 2048, "8 h po 80 km/h = 640 km: bez przepelnienia sum");
    (void)aldz;
    printf("dod_asyst: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
