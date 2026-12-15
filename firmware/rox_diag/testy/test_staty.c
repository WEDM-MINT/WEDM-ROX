/* Testy statystyk jazdy. */
#include <stdio.h>
#include "../staty.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static void jedz(staty_t *s, int v10, int hr, int pwr, int cad, int alt, int sek)
{
    staty_wej_t w = { .v10 = v10, .hr = hr, .pwr = pwr, .cad = cad, .alt = alt, .alt_ok = alt != -9999 };
    for (int i = 0; i < sek; i++) staty_krok(s, &w, 1000);
}

int main(void)
{
    staty_t s;
    staty_init(&s);
    /* postoj: nic nie liczy */
    jedz(&s, 0, 80, 0, 0, 100, 10);
    OK(s.stan == ST_STOP && s.jazda.czas_ms == 0 && s.czas_calk_ms == 0, "postoj przed startem");
    /* auto-start przy 3 km/h; 36 km/h przez 100 s = 1 km */
    jedz(&s, 360, 120, 200, 90, 100, 100);
    OK(s.stan == ST_JAZDA, "auto-start");
    OK(s.jazda.czas_ms == 100000, "czas jazdy 100 s");
    OK(s.jazda.dyst_mm == 1000000, "dystans 1 km");
    OK(staty_v_sr10(&s.jazda) == 360, "srednia 36.0");
    OK(s.jazda.v_max10 == 360, "maks");
    OK(staty_sr(s.jazda.hr_sum, s.jazda.hr_n) == 120 && s.jazda.hr_max == 120 && s.hr_min == 120, "tetno");
    OK(s.praca_mj / 1000000 == 20, "praca 200 W x 100 s = 20 kJ");
    OK(s.okr_nr == 1, "pierwsze okrazenie");
    /* zera mocy i kadencji nie psuja sredniej */
    jedz(&s, 180, 140, 0, 0, 100, 100);
    OK(staty_sr(s.jazda.pwr_sum, s.jazda.pwr_n) == 200, "srednia mocy bez zer");
    OK(staty_sr(s.jazda.cad_sum, s.jazda.cad_n) == 90, "srednia kadencji bez zer");
    OK(staty_sr(s.jazda.hr_sum, s.jazda.hr_n) == 130 && s.jazda.hr_max == 140, "tetno srednie 130");
    OK(staty_v_sr10(&s.jazda) == 270, "srednia (1 km + 0.5 km) / 200 s = 27.0");
    /* auto-pauza po 3 s ponizej 2 km/h: czas jazdy stoi, calkowity idzie */
    uint32_t cj = s.jazda.czas_ms;
    jedz(&s, 0, 100, -1, -1, 100, 10);
    OK(s.stan == ST_AUTOPAUZA, "auto-pauza");
    OK(s.jazda.czas_ms == cj + 2000, "czas jazdy liczy tylko do wejscia w pauze");
    OK(s.czas_calk_ms == 210000, "czas calkowity z pauza");
    jedz(&s, 300, 100, -1, -1, 100, 1);
    OK(s.stan == ST_JAZDA, "koniec auto-pauzy po ruszeniu");
    /* pauza reczna nie konczy sie sama */
    staty_start_pauza(&s);
    OK(s.stan == ST_PAUZA, "pauza reczna");
    jedz(&s, 300, 100, -1, -1, 100, 5);
    OK(s.stan == ST_PAUZA, "jazda nie konczy pauzy recznej");
    staty_start_pauza(&s);
    OK(s.stan == ST_JAZDA, "wznowienie");
    /* okrazenie zeruje odcinek, nie cala jazde */
    staty_okrazenie(&s);
    OK(s.okr_nr == 2 && s.okr.czas_ms == 0 && s.jazda.czas_ms > 0, "okrazenie");
    jedz(&s, 360, 100, -1, -1, 100, 10);
    OK(s.okr.dyst_mm == 100000 && s.okr.czas_ms == 10000, "dystans okrazenia 100 m");
    /* wysokosc: histereza 3 m */
    staty_koniec(&s);
    OK(s.stan == ST_STOP && s.jazda.czas_ms == 0 && s.okr_nr == 0, "koniec zeruje");
    staty_start_pauza(&s);
    int alt[] = { 100, 101, 102, 103, 104, 110, 108, 106, 108, 100 };   /* 106 -> 108 = 2 m szumu */
    for (int i = 0; i < 10; i++) jedz(&s, 200, -1, -1, -1, alt[i], 1);
    OK(s.alt_max == 110 && s.alt_min == 100, "wys. min/maks");
    OK(s.podj_m == 10, "podjazdy 10 m (szum 1-2 m pominiety)");
    OK(s.zjazd_m == 10, "zjazdy 10 m");
    /* okno mocy */
    staty_init(&s);
    jedz(&s, 0, -1, 100, -1, -9999, 27);
    jedz(&s, 0, -1, 400, -1, -9999, 3);
    OK(staty_pwr_okno(&s, 3) == 400, "moc 3 s");
    OK(staty_pwr_okno(&s, 30) == 130, "moc 30 s");
    jedz(&s, 0, -1, -1, -1, -9999, 30);
    OK(staty_pwr_okno(&s, 3) == -1, "brak mocy");
    /* bez predkosci (brak czujnika i GPS): auto-start nie rusza, reczny start liczy czas */
    staty_init(&s);
    jedz(&s, -1, -1, -1, -1, -9999, 5);
    OK(s.stan == ST_STOP, "bez predkosci brak auto-startu");
    staty_start_pauza(&s);
    jedz(&s, -1, -1, -1, -1, -9999, 5);
    OK(s.stan == ST_JAZDA && s.jazda.czas_ms == 5000, "reczny start bez predkosci");
    printf("staty: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
