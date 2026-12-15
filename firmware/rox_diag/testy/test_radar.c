/* Test dekodera radaru na PC. Ramki ANT+ zlozone recznie. */
#include <stdio.h>
#include <string.h>
#include "../radar.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

/* Sklada strone 0x30/0x31 z czterech celow: poziom, strona, odleglosc (jednostki 6 bit), predkosc (4 bit) */
static void strona(uint8_t d[8], uint8_t page, const uint8_t lv[4], const uint8_t sd[4], const uint8_t rg[4], const uint8_t sp[4])
{
    memset(d, 0, 8);
    d[0] = page;
    uint32_t r = 0;
    for (int i = 0; i < 4; i++) {
        d[1] |= (uint8_t)(lv[i] << (2 * i));
        d[2] |= (uint8_t)(sd[i] << (2 * i));
        r |= (uint32_t)rg[i] << (6 * i);
        d[6 + i / 2] |= (uint8_t)(sp[i] << (4 * (i % 2)));
    }
    d[3] = (uint8_t)r; d[4] = (uint8_t)(r >> 8); d[5] = (uint8_t)(r >> 16);
}

int main(void)
{
    radar_t r; radar_view_t v; uint8_t d[8];
    const uint8_t z4[4] = {0, 0, 0, 0};

    /* po starcie: aktywny, brak celow */
    radar_init(&r); radar_view(&r, 0, &v);
    SPR(v.active && v.n == 0 && v.max_level == 0, "pusty po starcie");

    /* dwa auta: 10 jedn. = 31 m i 40 jedn. = 125 m; predkosc 2 jedn. = 6,08 m/s = 22 km/h; poziomy 2 i 1; prawa i tylem */
    { uint8_t lv[4] = {1, 2, 0, 0}, sd[4] = {0, 1, 0, 0}, rg[4] = {40, 10, 0, 0}, sp[4] = {1, 2, 0, 0};
      strona(d, 0x30, lv, sd, rg, sp); }
    SPR(radar_ant_rx(&r, d, 100), "strona 0x30 rozpoznana");
    radar_view(&r, 150, &v);
    SPR(v.n == 2, "dwa cele");
    SPR(v.nearest_m == 31 && v.t[0].dist_m == 31, "najblizszy 31 m (10 x 3,125)");
    SPR(v.t[0].threat == 2 && v.t[0].side == 1, "najblizszy: szybko, z prawej");
    SPR(v.t[0].speed_kmh == 22, "2 x 3,04 m/s = 22 km/h");
    SPR(v.t[1].dist_m == 125 && v.t[1].speed_kmh == 11, "drugi: 125 m, 11 km/h");
    SPR(v.max_level == 2, "poziom 2");

    /* kolejnosc w radarze nie ma znaczenia, widok jest od najblizszego; pierwszy z poziomem 0 konczy liste */
    { uint8_t lv[4] = {1, 0, 1, 0}, rg[4] = {5, 5, 1, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 200); }
    radar_view(&r, 250, &v);
    SPR(v.n == 1 && v.t[0].dist_m == 16, "lista konczy sie na poziomie 0 (5 x 3,125 = 15,6 -> 16 m)");

    /* cztery auta na 0x30 + dwa na 0x31 = 6 celow, 0x31 zaczyna od numeru 4 */
    { uint8_t lv[4] = {1, 1, 1, 1}, rg[4] = {10, 20, 30, 40}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 300); }
    { uint8_t lv[4] = {1, 2, 0, 0}, rg[4] = {50, 60, 0, 0}, sp[4] = {0};
      strona(d, 0x31, lv, z4, rg, sp); SPR(radar_ant_rx(&r, d, 310), "strona 0x31"); }
    radar_view(&r, 320, &v);
    SPR(v.n == 6 && v.t[5].dist_m == 188 && v.t[5].id == 5, "6 celow, najdalszy 60 x 3,125 = 188 m (id 5)");
    SPR(v.t[0].dist_m <= v.t[1].dist_m && v.t[4].dist_m <= v.t[5].dist_m, "posortowane od najblizszego");

    /* starzenie: po RADAR_STALE_MS cele znikaja; polowa 0x31 starzeje sie osobno */
    radar_view(&r, 300 + RADAR_STALE_MS + 1, &v);
    SPR(v.n == 0, "cele znikaja po braku danych");
    radar_ant_rx(&r, (uint8_t[8]){0x30, 0x55, 0, 10, 0, 0, 0, 0}, 5000);   /* 4 cele, 0x31 stare */
    radar_view(&r, 5100, &v);
    SPR(v.n == 4, "stara strona 0x31 nie dokleja celow");

    /* strona 1: stan radaru */
    radar_init(&r);
    SPR(radar_ant_rx(&r, (uint8_t[8]){0x01, 0, 0, 0, 0, 0, 0, 1}, 0) && r.active, "strona 1: dziala");
    radar_ant_rx(&r, (uint8_t[8]){0x01, 0, 0, 0, 0, 0, 0, 0}, 0);
    SPR(!r.active, "strona 1: bit 0 bajtu 7 zgaszony -> nieaktywny");
    radar_ant_rx(&r, (uint8_t[8]){0x30, 1, 0, 5, 0, 0, 0, 0}, 10);
    radar_view(&r, 20, &v);
    SPR(!v.active && v.n == 0, "nieaktywny radar: widok pusty");
    radar_ant_rx(&r, (uint8_t[8]){0x01, 2, 0, 0, 0, 0, 0, 1}, 0);
    SPR(!r.active, "strona 1: bity 0-1 bajtu 1 != 0 -> nieaktywny");
    SPR(!radar_ant_rx(&r, (uint8_t[8]){0x50, 0, 0, 0, 0, 0, 0, 0}, 0) && r.n_other == 1, "strona 0x50 (wspolna) nie jest radarowa");

    /* poziom 3 (nieznany): liczy sie jako cel, ale nie jako poziom alarmu */
    radar_init(&r);
    { uint8_t lv[4] = {3, 2, 0, 0}, rg[4] = {8, 9, 0, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 0); }
    radar_view(&r, 10, &v);
    SPR(v.n == 2 && v.max_level == 2, "nieznany poziom nie zaslania poziomu 2");

    /* skrajne wartosci pol: 63 jedn. = 197 m, predkosc 15 jedn. = 164 km/h */
    radar_init(&r);
    { uint8_t lv[4] = {2, 0, 0, 0}, rg[4] = {63, 0, 0, 0}, sp[4] = {15, 0, 0, 0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 0); }
    radar_view(&r, 1, &v);
    SPR(v.t[0].dist_m == 197 && v.t[0].speed_kmh == 164, "maksimum pol");

    /* sygnal: nowy wyzszy poziom albo nowe auto, nie powtarza sie */
    radar_init(&r);
    { uint8_t lv[4] = {1, 0, 0, 0}, rg[4] = {20, 0, 0, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 0); }
    radar_view(&r, 1, &v);
    SPR(radar_alert(&r, &v) == RADAR_ALERT_LEVEL, "pierwsze auto: poziom 0 -> 1");
    SPR(radar_alert(&r, &v) == RADAR_ALERT_NONE, "bez zmian: cisza");
    { uint8_t lv[4] = {1, 1, 0, 0}, rg[4] = {20, 30, 0, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 10); }
    radar_view(&r, 11, &v);
    SPR(radar_alert(&r, &v) == RADAR_ALERT_NEW, "drugie auto: sygnal NEW");
    { uint8_t lv[4] = {2, 1, 0, 0}, rg[4] = {20, 30, 0, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 20); }
    radar_view(&r, 21, &v);
    SPR(radar_alert(&r, &v) == RADAR_ALERT_LEVEL, "poziom 1 -> 2: sygnal LEVEL");
    { uint8_t lv[4] = {1, 0, 0, 0}, rg[4] = {20, 0, 0, 0}, sp[4] = {0};
      strona(d, 0x30, lv, z4, rg, sp); radar_ant_rx(&r, d, 30); }
    radar_view(&r, 31, &v);
    SPR(radar_alert(&r, &v) == RADAR_ALERT_NONE, "spadek poziomu: cisza");

    /* BLE Garmin Varia, starszy format 1 + 3 x N: [licznik][id odl predk]... */
    radar_init(&r);
    { const uint8_t p[] = {0xC2, 0xA0, 25, 40, 0xA1, 60, 12};
      SPR(radar_ble_rx(&r, p, sizeof p, 1000), "BLE 2 cele"); }
    radar_view(&r, 1100, &v);
    SPR(v.n == 2 && v.t[0].dist_m == 25 && v.t[0].speed_kmh == 40 && v.t[0].threat == RADAR_FAST, "BLE: 25 m, 40 km/h = szybko");
    SPR(v.t[1].dist_m == 60 && v.t[1].threat == RADAR_APPROACH && v.t[1].id == 0xA1, "BLE: 60 m, 12 km/h = zbliza sie");
    { const uint8_t p[] = {0x12}; SPR(radar_ble_rx(&r, p, sizeof p, 1200), "BLE: pusty pakiet to brak aut"); }
    radar_view(&r, 1250, &v);
    SPR(v.n == 0, "BLE: pusty pakiet czysci liste");
    { const uint8_t p[] = {1, 2, 3}; SPR(!radar_ble_rx(&r, p, sizeof p, 1300) && r.n_ble_bad == 1, "BLE: zla dlugosc odrzucona"); }
    SPR(!radar_ble_rx(&r, d, 0, 0), "BLE: pakiet 0 bajtow");
    { uint8_t big[1 + 3 * 9] = {0}; SPR(!radar_ble_rx(&r, big, sizeof big, 0), "BLE: ponad 8 celow odrzucone"); }

    /* tekst do konsoli */
    { char b[300]; radar_init(&r);
      uint8_t lv[4] = {2, 0, 0, 0}, rg[4] = {10, 0, 0, 0}, sp[4] = {2, 0, 0, 0}, sd[4] = {2, 0, 0, 0};
      strona(d, 0x30, lv, sd, rg, sp); radar_ant_rx(&r, d, 0);
      int k = radar_text(&r, 1, b, sizeof b);
      SPR(k > 0 && strstr(b, "cele=1") && strstr(b, "[0:31m 22kmh P2 L]"), "tekst konsoli"); }


    /* ekran: polozenie aut, kolor pasa, symulacja, rysowanie (wariant A) */
    SPR(radar_car_y(0, 160) == 21, "auto tuz pod rowerem: y = 21");
    SPR(radar_car_y(50, 160) == 56, "50 m: y = 21 + 35");
    SPR(radar_car_y(197, 160) == 141, "daleko: obciete do wysokosci ekranu - 19");
    SPR(radar_car_y(30, 160) < radar_car_y(60, 160), "blizej = wyzej");
    { radar_view_t e = {0}; SPR(radar_strip_level(&e) == 0, "pas zielony bez aut");
      e.n = 1; e.max_level = 0; SPR(radar_strip_level(&e) == 1, "poziom nieznany -> pomaranczowy");
      e.max_level = 2; SPR(radar_strip_level(&e) == 2, "poziom 2 -> czerwony"); }
    { static uint16_t fb[160 * 128]; radar_view_t e = {0};
      radar_draw(fb, 128, 160, &e);
      SPR(fb[100 * 128 + 5] == RADAR_C_GREEN && fb[100 * 128 + 19] == 0, "pas zielony tylko x 0-18 (x 19 nietkniete)");
      SPR(fb[5 * 128 + 15] == RADAR_C_WHITE || fb[5 * 128 + 15] == RADAR_C_BLACK, "plytka roweru");
      SPR(fb[0 * 128 + 15] == RADAR_C_WHITE, "plytka biala w rogu");
      e.n = 1; e.max_level = 2; e.t[0].dist_m = 50; e.t[0].threat = 2;
      radar_draw(fb, 128, 160, &e);
      SPR(fb[100 * 128 + 17] == RADAR_C_RED, "pas czerwony przy poziomie 2");
      int blk = 0; for (int y = 56; y < 75; y++) for (int x = 0; x < 19; x++) blk += fb[y * 128 + x] == RADAR_C_BLACK;
      SPR(blk > 100, "bitmapa auta narysowana w y 56-74");
      int out = 0; for (int y = 0; y < 160; y++) for (int x = 19; x < 128; x++) out += fb[y * 128 + x] != 0;
      SPR(out == 0, "nic poza pasem 19 px"); }
    { radar_t s; radar_view_t e; uint16_t d0[2] = {90, 45};
      radar_sim_fill(&s, 2, d0, 0, 1000); radar_view(&s, 1000, &e);
      SPR(e.n == 2 && e.t[0].dist_m == 45 && e.t[0].threat == RADAR_FAST && e.t[1].dist_m == 90 && e.t[1].threat == RADAR_APPROACH && e.max_level == 2, "symulacja: start 45 m szybko, 90 m zbliza sie");
      radar_sim_fill(&s, 2, d0, 8000, 9000); radar_view(&s, 9000, &e);
      SPR(e.n == 2 && e.t[0].dist_m == 13 && e.t[1].dist_m == 58 && e.t[1].threat == RADAR_FAST, "symulacja: po 8 s 4 m/s blizej");
      radar_sim_fill(&s, 1, d0, 60000, 61000); radar_view(&s, 61000, &e);
      SPR(e.t[0].dist_m == 3, "symulacja: nie ponizej 3 m");
      radar_sim_fill(&s, 8, (uint16_t[8]){10, 20, 30, 40, 50, 60, 70, 80}, 0, 5); radar_view(&s, 5, &e);
      SPR(e.n == 8, "symulacja: 8 aut (dwie polowki)"); }

    if (bledy) { printf("test_radar: %d bledow\n", bledy); return 1; }
    printf("test_radar: OK\n");
    return 0;
}
