/* Test dekodera predkosci ANT+ na PC. */
#include <stdio.h>
#include <string.h>
#include "../ant_spd.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

static void strona(uint8_t d[8], uint16_t t, uint16_t n)
{
    memset(d, 0, 8);
    d[4] = (uint8_t)t; d[5] = (uint8_t)(t >> 8); d[6] = (uint8_t)n; d[7] = (uint8_t)(n >> 8);
}

int main(void)
{
    spd_t s; uint8_t d[8];
    spd_krok_spadku_ms = 0; spd_okno_sr_ms = 0;   /* starsze testy: bez skokow spadku i bez sredniej */
    /* 2 obroty w 256/1024 s przy 2105 mm: 8 obr/s x 2,105 m = 16,84 m/s = 60,6 km/h */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);      /* pierwszy obrot po postoju: tylko start */
    SPR(s.kmh10 == 0 && s.moving, "start bez predkosci");
    strona(d, 1256, 12); spd_update(&s, d, 350, 2105);
    SPR(s.kmh10 == 606, "60,6 km/h"); SPR(s.total == 3, "suma obrotow");
    SPR(spd_shown(&s, 400, 2105) == 606, "pokazana zaraz po obrocie");
    /* hamowanie: 1 s bez obrotu -> najwyzej 2105 mm / 1 s = 7,5 km/h */
    /* czekanie na nastepna strone (co 250-500 ms) to nie hamowanie - bez skokow przy 60 km/h */
    SPR(spd_shown(&s, 650, 2105) == 606, "bez skoku miedzy stronami (300 ms)");
    SPR(spd_shown(&s, 850, 2105) == 606, "bez skoku po zgubionej stronie (500 ms)");
    SPR(spd_shown(&s, 1150, 2105) == 606, "bez skoku po 2 zgubionych stronach (800 ms)");
    SPR(spd_shown(&s, 1300, 2105) == 505, "hamowanie: obwod / (czas - zapas)");
    /* bez zgloszenia postoju nie ma zera - tylko granica obwod / czas */
    SPR(spd_shown(&s, 1450, 2105) == 252, "1,1 s bez obrotu: najwyzej 25,2 km/h");
    SPR(spd_shown(&s, 4350, 2105) == 23, "4 s bez obrotu: 2,3 km/h, nie 0");
    SPR(spd_shown(&s, 30350, 2105) == 2, "30 s bez obrotu: 0,2 km/h");
    /* 30 km/h: 1 obrot co 256/1024 s; strony co 248 ms, dwie zgubione -> nastepna po 744 ms: bez 0.0 */
    memset(&s, 0, sizeof s);
    strona(d, 0, 0); spd_update(&s, d, 0, 2105);
    strona(d, 256, 1); spd_update(&s, d, 248, 2105);
    strona(d, 512, 2); spd_update(&s, d, 496, 2105);
    for (uint32_t ms = 496; ms < 496 + 744; ms += 4) SPR(spd_shown(&s, ms, 2105) == s.kmh10 && s.kmh10 > 290, "30 km/h, 2 zgubione strony: bez spadku");
    /* zawiniecie licznikow 16 bit */
    memset(&s, 0, sizeof s);
    strona(d, 65000, 65534); spd_update(&s, d, 0, 2105);
    strona(d, 65400, 65535); spd_update(&s, d, 100, 2105);
    strona(d, 120, 1); spd_update(&s, d, 350, 2105);    /* dt = 256, dn = 2 */
    SPR(s.kmh10 == 606, "zawiniecie");
    /* dn=1, dt=1: bez przepelnienia, probka odrzucona (> 150 km/h) */
    memset(&s, 0, sizeof s);
    strona(d, 50, 4); spd_update(&s, d, 0, 2105);
    strona(d, 100, 5); spd_update(&s, d, 5, 2105);
    strona(d, 101, 6); spd_update(&s, d, 10, 2105);
    SPR(s.kmh10 == 0 && s.total == 1, "dn=1 dt=1 odrzucone");
    /* brak obrotu przez 3 s to jeszcze nie postoj */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 350, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 3400, 2105);
    SPR(s.moving && spd_shown(&s, 3400, 2105) > 0, "3 s bez obrotu: jeszcze nie 0");
    /* postoj zgloszony stroną 5 (bajt 1 bit 0) */
    strona(d, 1256, 12); d[0] = 0x85; d[1] = 1; spd_update(&s, d, 3650, 2105);
    SPR(!s.moving && spd_shown(&s, 3650, 2105) == 0, "strona 5: stoi -> 0");
    /* strona 5 z bitem "jedzie" (bajt 1 = 0) nie zatrzymuje */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); d[0] = 0x05; spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); d[0] = 0x85; spd_update(&s, d, 250, 2105);
    strona(d, 1256, 11); d[0] = 0x05; spd_update(&s, d, 500, 2105);
    SPR(s.moving && s.kmh10 > 0 && spd_shown(&s, 500, 2105) > 0, "strona 5 bez bitu postoju: jedzie dalej");
    /* per_ms = 0 nie dzieli przez 0 */
    s.per_ms = 0; s.t_move = 0;
    (void)spd_shown(&s, 800, 2105); (void)spd_shown(&s, 1300, 2105);
    SPR(1, "per_ms 0: bez dzielenia przez 0");
    /* histereza - 25,5 przy pokazanym 25,0 zostaje 25,0 */
    { int pok = 250; SPR(spd_ekran(&pok, 255, 5, 3) == 250 && spd_ekran(&pok, 259, 5, 3) == 260, "histereza na granicy"); }
    /* nowy czas bez obrotu w jezdzie (SPD70W przy STOP, takze BLE) = postoj; po postoju = ruszenie */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 350, 2105);
    strona(d, 2000, 12); spd_update(&s, d, 1100, 2105);
    SPR(!s.moving && spd_shown(&s, 1100, 2105) == 0, "nowy czas bez obrotu: stoi -> 0");
    strona(d, 9000, 12); spd_update(&s, d, 8000, 2105);              /* ruszenie: znow nowy czas bez obrotu */
    SPR(s.moving && s.kmh10 == 0, "ruszenie: punkt startu, jeszcze bez predkosci");
    strona(d, 9512, 13); spd_update(&s, d, 8500, 2105);
    SPR(s.kmh10 == 151, "1. obrot po ruszeniu: 2,105 m / 0,5 s = 15,2 km/h (obciete 15,1)");
    /* obrot co 62 s: jeszcze predkosc (0,12 km/h); 63 s bez obrotu: granica zawijania czasu -> 0 */
    { spd_t q = s; strona(d, (uint16_t)(9512 + 62 * 1024), 14); spd_update(&q, d, 8500 + 62000, 2105); SPR(q.moving && q.kmh10 == 1, "obrot co 62 s = 0,1 km/h"); }
    strona(d, 9512, 13); spd_update(&s, d, 8500 + 63001, 2105);
    SPR(!s.moving && spd_shown(&s, 8500 + 63001, 2105) == 0, "63 s bez obrotu -> 0");
    /* postoj z GPS */
    {
        spd_gps_t g = {0};
        SPR(spd_gps_stoi(&g, 25, 5, 0, 10, 3000, 30) == 25, "GPS wolno dopiero od chwili");
        SPR(spd_gps_stoi(&g, 22, 5, 2900, 10, 3000, 30) == 22, "GPS wolno 2,9 s: jeszcze nie");
        SPR(spd_gps_stoi(&g, 20, 5, 3000, 10, 3000, 30) == 0, "GPS wolno 3 s + czujnik < 3 km/h -> 0");
        SPR(spd_gps_stoi(&g, 150, 5, 3100, 10, 3000, 30) == 150, "czujnik jedzie (15 km/h): GPS nie zeruje");
        SPR(spd_gps_stoi(&g, 20, 40, 3200, 10, 3000, 30) == 20, "GPS 4 km/h: nie stoi");
        SPR(spd_gps_stoi(&g, 20, -1, 9000, 10, 3000, 30) == 20, "bez fixu GPS: nie zeruje");
    }
    /* skok licznika >= 50 obrotow odrzucony */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);
    strona(d, 2000, 70); spd_update(&s, d, 350, 2105);
    SPR(s.total == 1, "skok 60 obrotow odrzucony");
    /* postoj ponad 64 s: zawiniety czas nie daje skoku predkosci */
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 350, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 4000, 2105);       /* stoi */
    strona(d, 1460, 13); spd_update(&s, d, 70000, 2105);      /* rusza po 70 s: dt zawiniete = 0,2 s */
    SPR(s.kmh10 == 0, "brak skoku po dlugim postoju");
    /* spadek skokami co 500 ms - miedzy skokami liczba stoi */
    spd_krok_spadku_ms = 500;
    memset(&s, 0, sizeof s);
    strona(d, 744, 9); spd_update(&s, d, 0, 2105);
    strona(d, 1000, 10); spd_update(&s, d, 100, 2105);
    strona(d, 1256, 12); spd_update(&s, d, 350, 2105);          /* 60,6 km/h, okres ok. 125 ms, trzyma do 1275 */
    {
        int v1 = spd_shown(&s, 1300, 2105), v2 = spd_shown(&s, 1700, 2105), v3 = spd_shown(&s, 1800, 2105);
        SPR(v1 == v2, "spadek: 1300 i 1700 ms ta sama wartosc (bez odliczania co odswiezenie)");
        SPR(v3 < v2, "spadek: skok po 500 ms");
    }
    spd_krok_spadku_ms = 0;
    /* srednia z obrotow z ostatniej sekundy */
    spd_okno_sr_ms = 1000;
    memset(&s, 0, sizeof s);
    strona(d, 0, 0); spd_update(&s, d, 0, 2105);
    strona(d, 300, 1); spd_update(&s, d, 250, 2105);              /* start */
    strona(d, 600, 2); spd_update(&s, d, 500, 2105);              /* 2,105 m / 300/1024 s = 25,8 */
    strona(d, 880, 3); spd_update(&s, d, 750, 2105);              /* 280 -> 27,7 */
    SPR(spd_shown(&s, 760, 2105) == (s.hv[0] + s.hv[1] + 1) / 2, "srednia z 2 obrotow");
    strona(d, 880, 3); spd_update(&s, d, 2900, 2105);              /* brak obrotu - nic nowego */
    strona(d, 1180, 4); spd_update(&s, d, 3000, 2105);             /* po 2 s: stare obroty poza oknem */
    SPR(spd_shown(&s, 3010, 2105) == s.kmh10, "stare obroty poza oknem 1 s");
    strona(d, 2000, 4); d[0] = 5; d[1] = 1; spd_update(&s, d, 3250, 2105);
    SPR(spd_shown(&s, 3260, 2105) == 0 && s.hv[0] == 0 && s.hv[3] == 0, "postoj zeruje srednia");
    spd_okno_sr_ms = 0;
    /* ekran co 0,5 km/h z progiem 0,3 */
    {
        int p = -1;
        SPR(spd_ekran(&p, 247, 5, 3) == 245, "pierwsza wartosc zaokraglona");
        int ok = 1;
        const int rowno[] = { 249, 251, 248, 252, 247, 250, 251 };   /* szum +-0,3 wokol 25,0 */
        p = 250;
        for (int i = 0; i < 7; i++) if (spd_ekran(&p, rowno[i], 5, 3) != 250) ok = 0;
        SPR(ok, "rowna jazda 24,7-25,2: stoi 25,0");
        SPR(spd_ekran(&p, 244, 5, 3) == 245, "24,4 przy pokazanych 25,0 -> 24,5");
        SPR(spd_ekran(&p, 262, 5, 3) == 260, "przyspieszenie 26,2 -> 26,0");
        SPR(spd_ekran(&p, 0, 5, 3) == 0, "stop od razu 0");
        SPR(spd_ekran(&p, 32, 5, 3) == 30, "rusza 3,2 -> 3,0");
        p = 0; SPR(spd_ekran(&p, 4, 5, 3) == 0, "0,4 po postoju: dalej 0 (prog)");
        SPR(spd_ekran(&p, -1, 5, 3) == -1, "brak czujnika -1");
        p = 250; SPR(spd_ekran(&p, 253, 1, 3) == 253, "krok 1: bez zaokraglania");
    }
    printf("%s (%d bledow)\n", bledy ? "TESTY: BLAD" : "TESTY: OK", bledy);
    return bledy != 0;
}
