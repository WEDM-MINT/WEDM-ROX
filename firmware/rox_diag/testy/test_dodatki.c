/* test_dodatki.c - szkielet dodatkow: nowa jazda bez danych poprzedniej, zapis i powrot danych
 * po wylaczeniu, odnawianie W'bal na postoju, kolejka alarmow, wysokosc miedzy punktami tablicy, przebieg bez gubienia metrow. */
#include "dodatki.h"
#include "dod_rower.h"
#include "strojenie.h"
#include "strefy.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int bl;
#define OK(w, ...) do { if (!(w)) { bl++; printf("BLAD %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static staty_t st;
static uint32_t t;
static void jedz(int s, int v10, int p)
{
    for (int i = 0; i < s; i++) {
        t += 1000;
        staty_wej_t w = { .v10 = v10, .hr = 140, .pwr = p, .cad = 85, .alt = 100, .alt_ok = true };
        staty_krok(&st, &w, 1000);
        dod_wej_t d = { .now_ms = t, .dt_ms = 1000, .st = &st, .v10 = v10, .hr = 140, .pwr = p, .cad = 85, .alt_cm = 10000, .alt_ok = true, .pa = 100000,
            .bat_pct = 80, .v10_gps = -1, .kolo_mm = 2105, .kolo_czuj = true };
        dod_krok(&d);
    }
}
static int pole(uint16_t id) { char b[24]; fun_dane_t f = { 0 }; f.st = &st; return dod_wartosc(id, &f, b, sizeof b) ? atoi(b) : -999; }
static void start(void) { staty_init(&st); st.auto_start = st.auto_pauza = true; dod_start(); }
int main(void)
{
    strefy_ust.ftp = 250;
    /* 1. koniec jazdy w ruchu: STOP nie jest widoczny, a nowa jazda ma liczyc od zera */
    start(); jedz(3600, 300, 200);
    int tss = pole(115), kcal = pole(7);
    OK(tss > 55 && tss < 70 && kcal > 600, "godzina 200 W: TSS %d, kcal %d", tss, kcal);
    staty_koniec(&st); jedz(600, 300, 100);
    OK(st.stan == ST_JAZDA && pole(115) <= 4 && pole(114) >= 95 && pole(114) <= 101 && pole(7) < 80, "nowa jazda od zera: NP %d TSS %d kcal %d", pole(114), pole(115), pole(7));

    /* 2. wylaczenie w trakcie: dane wracaja razem z treningiem */
    static uint32_t b[DOD_ZAPIS_SLOW]; static staty_t zap;
    start(); jedz(3600, 300, 200); tss = pole(115); kcal = pole(7); zap = st;
    int n = dod_zapis(b, DOD_ZAPIS_SLOW, 77, &st);
    OK(n > 1000 && n <= DOD_ZAPIS_SLOW, "zapis miesci sie: %d slow", n);
    OK(dod_zapis(b, n - 1, 77, &st) == 0, "za male miejsce = 0");
    n = dod_zapis(b, DOD_ZAPIS_SLOW, 77, &st);
    dod_start(); st = zap; st.stan = ST_PAUZA;
    OK(pole(115) != tss, "po starcie bez odczytu puste");
    OK(!dod_odczyt(b, DOD_ZAPIS_SLOW, 78, &st), "inna wersja programu odrzucona");
    b[500] ^= 1; OK(!dod_odczyt(b, DOD_ZAPIS_SLOW, 77, &st), "uszkodzone odrzucone"); b[500] ^= 1;
    st.jazda.dyst_mm++; OK(!dod_odczyt(b, DOD_ZAPIS_SLOW, 77, &st), "inny trening odrzucony"); st.jazda.dyst_mm--;
    OK(dod_odczyt(b, DOD_ZAPIS_SLOW, 77, &st), "dane wrocily");
    OK(pole(115) == tss && pole(7) == kcal, "TSS %d=%d kcal %d=%d", pole(115), tss, pole(7), kcal);
    jedz(60, 300, 200); OK(pole(115) >= tss && pole(115) <= tss + 2 && pole(7) >= kcal, "liczy dalej bez zerowania: %d", pole(115));
    /* bez danych: odcinki nie sa zmyslone ze sredniej calej jazdy */
    dod_start(); st = zap; st.stan = ST_JAZDA; jedz(10, 300, 200);
    { char o[200]; char *a[2] = { "ekran", "odc" }; char *av[3] = { "dod", a[0], a[1] }; dod_tekst(o, sizeof o, 3, av); OK(!strchr(o, '#'), "odcinki po wznowieniu: %s", o);
      jedz(1300, 300, 200); dod_tekst(o, sizeof o, 3, av); OK(strstr(o, "#40 29.9") && !strstr(o, "#35"), "pierwszy pelny odcinek: %s", o); }

    /* 3. W'bal wraca na postoju (autopauza i pauza) */
    start(); jedz(180, 300, 350); int wb = pole(2101); jedz(600, 0, 0); int wb2 = pole(2101);
    OK(wb < 20 && wb2 > 95, "W'bal po wysilku %d, po 10 min postoju %d", wb, wb2);

    /* 4. kolejka alarmow */
    char s[28]; int dz;
    dod_alarm_wyczysc();
    for (int i = 0; i < 5; i++) { char x[20]; snprintf(x, sizeof x, "info%d", i); dod_alarm(x, DOD_INFO); }
    dod_alarm("wazny", DOD_UWAGA); dod_alarm("", DOD_UWAGA);
    OK(dod_alarm_sam_dzwiek(&dz) && dz == DOD_UWAGA && !dod_alarm_sam_dzwiek(&dz), "sam dzwiek poza kolejnoscia");
    OK(dod_alarm_pop(s, sizeof s, &dz) && !strcmp(s, "info2"), "wazne wyparly dwa najstarsze: %s", s);
    OK(dod_alarm_pop(s, sizeof s, &dz) && !strcmp(s, "info3") && dod_alarm_pop(s, sizeof s, &dz) && !strcmp(s, "wazny") && !dod_alarm_pop(s, sizeof s, &dz), "kolejnosc, cztery miejsca");
    dod_alarm("x", DOD_INFO); dod_alarm_wyczysc(); OK(!dod_alarm_pop(s, sizeof s, &dz), "uspienie czysci");

    /* 5. wysokosc miedzy punktami tablicy jest ciagla */
    for (int pa = 109900; pa > 46000; pa -= 100) { int d = dod_wys_cm(pa - 100) - dod_wys_cm(pa); if (d < 700 || d > 1700) { OK(0, "skok wysokosci przy %d Pa: %d cm", pa, d); break; } }

    /* 6. przebieg nie gubi metrow: 13,7 km/h = 3,8 m/s */
    start(); uint32_t m0 = prz.m[0]; jedz(2, 137, 0); m0 = prz.m[0]; jedz(1000, 137, 0);
    OK(prz.m[0] - m0 >= 3795 && prz.m[0] - m0 <= 3810, "3,8 km po 3,8 m/s: %lu m", (unsigned long)(prz.m[0] - m0));
    prz_brudny = false; jedz(20, 137, 0); OK(prz_niezapisane() && !prz_niezapisane(), "przed wylaczeniem: jest co zapisac, raz");
    printf("dodatki: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
