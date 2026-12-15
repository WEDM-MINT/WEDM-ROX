/* Test odbioru wlasnego protokolu SPD70W: dlugosci, zawiniecie czasu i numerow, luka w paczkach,
 * cisza > 5 s, start/stop, wybor charakterystyki (powrot do CSC). */
#include <stdio.h>
#include <string.h>
#include "../spd_wlasny.h"
#include "../ble_csc.h"
#include "../strojenie.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)
#define WHEEL 2105u

static void m1(uint8_t *b, int jedzie, int start, uint8_t nr, uint16_t okres, uint32_t obr, uint16_t t)
{
    b[0] = (uint8_t)(1 | (jedzie ? 0x10 : 0) | (start ? 0x20 : 0)); b[1] = nr; b[2] = (uint8_t)okres; b[3] = (uint8_t)(okres >> 8);
    for (int i = 0; i < 4; i++) b[4 + i] = (uint8_t)(obr >> (8 * i));
    b[8] = (uint8_t)t; b[9] = (uint8_t)(t >> 8);
}
/* paczka n obrotow, ostatni = ost, czas t, odstepy od najstarszego */
static int m2(uint8_t *b, int n, uint32_t ost, uint16_t t, const uint16_t *od)
{
    b[0] = 2; b[1] = (uint8_t)n;
    for (int i = 0; i < 4; i++) b[2 + i] = (uint8_t)(ost >> (8 * i));
    b[6] = (uint8_t)t; b[7] = (uint8_t)(t >> 8);
    for (int i = 0; i < n - 1; i++) { b[8 + 2 * i] = (uint8_t)od[i]; b[9 + 2 * i] = (uint8_t)(od[i] >> 8); }
    return 8 + 2 * (n - 1);
}

int main(void)
{
    spdw_t s; uint8_t b[20];
    spdw_init(&s);
    OK(spdw_speed10(&s, 0, WHEEL) == -1 && !spdw_zywy(&s, 0), "nic nie odebrano = brak danych");

    /* predkosc: okres 1/1024 s: 2105 mm, okres 256 (0,25 s) = 8,42 m/s = 30,3 km/h */
    m1(b, 1, 0, 0, 256, 1000, 500);
    OK(spdw_wiad(&s, b, 10, 100) == SPDW_PREDKOSC, "wiadomosc 1 przyjeta");
    OK(spdw_speed10(&s, 100, WHEEL) == 303, "okres 256 -> 30,3 km/h");
    m1(b, 1, 0, 1, 1024, 1001, 1500);
    spdw_wiad(&s, b, 10, 200);
    OK(spdw_speed10(&s, 200, WHEEL) == 76, "okres 1 s -> 7,6 km/h");
    OK(s.obroty == 1001 && s.t_zdarz == 1500 && s.w1 == 2, "pola");

    /* za krotkie / zly rodzaj / nr poza zakresem */
    OK(spdw_wiad(&s, b, 9, 210) == SPDW_ZLA, "wiadomosc 1 9 B odrzucona");
    OK(spdw_wiad(&s, b, 1, 210) == SPDW_ZLA && spdw_wiad(&s, b, 0, 210) == SPDW_ZLA, "1 B i pusta");
    b[0] = 0x07; OK(spdw_wiad(&s, b, 10, 210) == SPDW_ZLA, "nieznany rodzaj");
    OK(s.w1_zle == 4, "licznik odrzuconych");
    OK(spdw_speed10(&s, 220, WHEEL) == 76, "odrzucone nie psuja stanu");
    uint8_t d11[11]; m1(d11, 1, 0, 2, 512, 1002, 2000); d11[10] = 0xEE;
    OK(spdw_wiad(&s, d11, 11, 230) == SPDW_PREDKOSC && spdw_speed10(&s, 230, WHEEL) == 152, "dluzsza wiadomosc (rozszerzenie) przyjeta");

    /* stop: flaga jedzie = 0 -> od razu 0, takze gdy okres jeszcze niezerowy */
    m1(b, 0, 0, 3, 512, 1002, 2500);
    spdw_wiad(&s, b, 10, 300);
    OK(spdw_speed10(&s, 300, WHEEL) == 0 && !s.jedzie, "stop = 0 km/h od razu");
    m1(b, 1, 0, 4, 0, 1002, 2500);
    spdw_wiad(&s, b, 10, 400);
    OK(spdw_speed10(&s, 400, WHEEL) == 0, "okres 0 = 0 km/h");
    /* start: faza startu pokazuje predkosc i jest widoczna we fladze */
    m1(b, 1, 1, 5, 2048, 1002, 3000);
    spdw_wiad(&s, b, 10, 500);
    OK(s.start && spdw_speed10(&s, 500, WHEEL) == 38, "faza startu: predkosc jest, flaga start");
    m1(b, 1, 0, 6, 2048, 1003, 4000);
    spdw_wiad(&s, b, 10, 600);
    OK(!s.start, "po pierwszym obrocie flaga startu zdjeta");

    /* cisza: do 5 s jeszcze zywy, po 5 s brak danych (nie postoj) */
    OK(spdw_speed10(&s, 600 + 5000, WHEEL) == 38, "dokladnie 5 s: jeszcze dane");
    OK(spdw_speed10(&s, 600 + 5001, WHEEL) == -1 && !spdw_zywy(&s, 600 + 5001), "ponad 5 s: brak danych");
    OK(spdw_speed10(&s, 600 + 0xFFFFFFF0u, WHEEL) == -1, "zawiniety zegar ms: brak danych, bez bledu");

    /* ciaglosc wiadomosci 1: numer zawija 255 -> 0, luka liczy zgubione */
    spdw_init(&s);
    m1(b, 1, 0, 254, 300, 10, 1); spdw_wiad(&s, b, 10, 0);
    m1(b, 1, 0, 255, 300, 11, 2); spdw_wiad(&s, b, 10, 10);
    m1(b, 1, 0, 0, 300, 12, 3);   spdw_wiad(&s, b, 10, 20);
    OK(s.w1 == 3 && s.w1_zg == 0, "numer 254,255,0 bez luki (zawiniecie)");
    m1(b, 1, 0, 4, 300, 13, 4);   spdw_wiad(&s, b, 10, 30);
    OK(s.w1_zg == 3, "luka 0 -> 4 = 3 zgubione");
    m1(b, 1, 0, 4, 300, 13, 4);   spdw_wiad(&s, b, 10, 40);
    OK(s.w1 == 4 && s.w1_zg == 3, "powtorka numeru nie liczy sie");
    m1(b, 1, 0, 2, 300, 14, 5);   spdw_wiad(&s, b, 10, 50);
    OK(s.w1_zg == 3, "cofniecie numeru (restart czujnika) nie liczy zgubionych");

    /* paczki: zwykla ciaglosc */
    spdw_init(&s);
    const uint16_t od[6] = { 250, 251, 252, 253, 254, 255 };
    int n = m2(b, 7, 100, 60000, od);
    OK(n == 20, "paczka 7 obrotow = 20 B");
    OK(spdw_wiad(&s, b, 20, 0) == SPDW_PACZKA && s.p_n == 1 && s.p_obr == 7 && s.p_zg == 0 && s.p_odstep == 255, "pierwsza paczka");
    n = m2(b, 3, 103, 61000, od);
    OK(spdw_wiad(&s, b, (uint16_t)n, 10) == SPDW_PACZKA && s.p_obr == 10 && s.p_zg == 0, "ciaglosc: 101-103 po 94-100");
    /* luka: paczka konczy sie na 120 (3 obroty 118-120), brakuje 104-117 = 14 obrotow */
    n = m2(b, 3, 120, 62000, od);
    spdw_wiad(&s, b, (uint16_t)n, 20);
    OK(s.p_zg == 14 && s.p_obr == 13, "luka 14 obrotow");
    /* powtorzona paczka */
    spdw_wiad(&s, b, (uint16_t)n, 30);
    OK(s.p_powt == 1 && s.p_n == 3, "powtorka paczki nie liczy sie");
    /* nakladanie: paczka 4 obroty konczaca sie na 122 (119-122), znane do 120 -> 2 nowe */
    n = m2(b, 4, 122, 63000, od);
    spdw_wiad(&s, b, (uint16_t)n, 40);
    OK(s.p_obr == 15 && s.p_zg == 14, "nakladanie: tylko nowe obroty");
    /* zle: za krotka, n = 0, n = 8 */
    OK(spdw_wiad(&s, b, 12, 50) == SPDW_ZLA, "paczka 4 obroty w 12 B (potrzeba 14) odrzucona");
    b[1] = 0; OK(spdw_wiad(&s, b, 20, 50) == SPDW_ZLA, "n = 0");
    b[1] = 8; OK(spdw_wiad(&s, b, 20, 50) == SPDW_ZLA, "n = 8");
    OK(s.p_zle == 3, "licznik zlych paczek");

    /* zawiniecie numeru obrotu (32 bit) */
    spdw_init(&s);
    n = m2(b, 3, 0xFFFFFFFEu, 100, od); spdw_wiad(&s, b, (uint16_t)n, 0);
    n = m2(b, 3, 1, 200, od); spdw_wiad(&s, b, (uint16_t)n, 10);   /* 0xFFFFFFFF, 0, 1 */
    OK(s.p_zg == 0 && s.p_obr == 6 && s.p_restart == 0, "numer obrotu zawija 0xFFFFFFFF -> 0 bez luki");
    /* cofniecie numeracji = wznowienie, nie "zgubione" */
    n = m2(b, 2, 0, 300, od); spdw_wiad(&s, b, (uint16_t)n, 20);
    OK(s.p_restart == 1 && s.p_zg == 0 && s.p_ost == 0, "restart numeracji czujnika");
    /* zawiniecie czasu 16 bit: opoznienie wiadomosci 1 wzgledem paczki */
    spdw_init(&s);
    n = m2(b, 1, 50, 65530, od); spdw_wiad(&s, b, (uint16_t)n, 0);
    m1(b, 1, 0, 0, 300, 50, 5); spdw_wiad(&s, b, 10, 10);
    char t[200]; spdw_status(&s, 20, t, sizeof t);
    OK(strstr(t, "opozn=11") != 0, "czas 16 bit zawija: 5 - 65530 = 11");
    OK(s.p_odstep == 0xFFFF, "paczka z jednym obrotem: odstep nieznany");

    /* wybor charakterystyki: FF70 ma pierwszenstwo, brak = po staremu, powrot do CSC */
    OK(spdw_wybierz(true, true) == 2, "jest FF70: tylko ona");
    OK(spdw_wybierz(true, false) == 1, "bez FF70: stare CSC");
    OK(spdw_wybierz(false, true) == 2, "tylko FF70");
    OK(spdw_wybierz(false, false) == 0, "ani jednej: odrzuc");
    spdw_init(&s);   /* nowe polaczenie ze starym programem czujnika: stan wlasny pusty, predkosc -1 -> licznik bierze CSC */
    OK(spdw_speed10(&s, 0, WHEEL) == -1 && s.w1 == 0 && s.p_n == 0, "reset stanu przy powrocie do CSC");
    /* trzy rozmiary kola przy TYM SAMYM okresie obrotu (256 = 0,25 s): predkosc proporcjonalna do obwodu, bez restartu */
    {
        static const unsigned obw[3] = { 2105, 2288, 1925 };
        sj_domyslne();
        for (int r = 0; r < 3; r++) {
            OK(sj_ustaw(SJ_KOLO_ROZM, r) && KOLO_MM() == obw[r], "KOLO_MM zgodne z wyborem");
            spdw_t z; uint8_t bb[10];
            spdw_init(&z);
            m1(bb, 1, 0, 0, 256, 1000, 500);
            spdw_wiad(&z, bb, 10, 100);
            int oczek = (int)(obw[r] * 1024.0 * 36.0 / (256.0 * 1000.0) + 0.5);
            OK(spdw_speed10(&z, 100, KOLO_MM()) == oczek, "0xFF70: predkosc z obwodu wybranego kola");
            /* BLE CSC: 4 obr/s, ta sama para pomiarow, obwod zmieniany MIEDZY pomiarami = nowa wartosc od nastepnego obrotu, bez skoku wstecz */
            ble_csc_t c; ble_csc_init(&c);
            uint8_t cb[7] = {1, 0, 0, 0, 0, 0, 0};
            uint32_t ms = 0, wn = 100, wt = 5000;
            for (int i = 0; i < 12; i++) {
                cb[1] = (uint8_t)wn; cb[2] = (uint8_t)(wn >> 8); cb[3] = 0; cb[4] = 0; cb[5] = (uint8_t)wt; cb[6] = (uint8_t)(wt >> 8);
                ble_csc_update(&c, cb, 7, ms, KOLO_MM());
                ms += 1000; wn += 4; wt += 1024;
            }
            int v = ble_csc_speed10(&c, ms - 1000 + 50, KOLO_MM()), cz = (int)(obw[r] * 4 * 36 / 1000);
            OK(v >= cz - 2 && v <= cz + 2, "CSC: 4 obr/s przy wybranym kole");
        }
        OK(KOLO_MM() == 1925 && !sj_ustaw(SJ_KOLO_24, KOLO_MIN - 1) && !sj_ustaw(SJ_KOLO_24, KOLO_MAX + 1) && KOLO_MM() == 1925, "korekta poza KOLO_MIN..KOLO_MAX odrzucona");
        OK(sj_ustaw(SJ_KOLO_24, 1900) && KOLO_MM() == 1900 && sj_w[SJ_KOLO_700] == 2105 && sj_w[SJ_KOLO_29] == 2288, "korekta pamietana osobno dla kazdego rozmiaru");
        OK(sj_ustaw(SJ_KOLO_ROZM, 0) && KOLO_MM() == 2105, "powrot do 700C: jego obwod bez zmian");
        sj_domyslne();
    }
    printf("spd_wlasny: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
