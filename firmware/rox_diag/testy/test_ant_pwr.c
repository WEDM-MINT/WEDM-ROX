/* Test dekodera miernika mocy ANT+ na PC. */
#include <stdio.h>
#include <string.h>
#include "../ant_pwr.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

static void p10(uint8_t d[8], uint8_t ev, uint8_t ped, uint8_t cad, uint16_t acc, uint16_t inst)
{
    d[0] = 0x10; d[1] = ev; d[2] = ped; d[3] = cad;
    d[4] = (uint8_t)acc; d[5] = (uint8_t)(acc >> 8); d[6] = (uint8_t)inst; d[7] = (uint8_t)(inst >> 8);
}
static void ptq(uint8_t d[8], uint8_t page, uint8_t ev, uint8_t ticks, uint8_t cad, uint16_t per, uint16_t tq)
{
    d[0] = page; d[1] = ev; d[2] = ticks; d[3] = cad;
    d[4] = (uint8_t)per; d[5] = (uint8_t)(per >> 8); d[6] = (uint8_t)tq; d[7] = (uint8_t)(tq >> 8);
}

int main(void)
{
    pwr_t p; uint8_t d[8];
    /* strona 0x10: 200 W, 90 obr/min, prawa noga 52 % */
    pwr_init(&p);
    p10(d, 10, 0xFF, 0xFF, 1000, 0xFFFF); pwr_update(&p, d);
    SPR(p.watts == 0 && p.cad == 0, "pierwsza strona: tylko baza");
    p10(d, 12, 0x80 | 52, 90, 1400, 205); pwr_update(&p, d);
    SPR(p.watts == 200, "moc = delta mocy / delta zdarzen (400/2)");
    SPR(p.cad == 90 && p.right_pct == 52 && p.inst_w == 205, "kadencja, balans, moc chwilowa");

    /* to samo zdarzenie: 2 razy trzymamy, 3. raz zero */
    p10(d, 12, 0x80 | 52, 90, 1400, 205); pwr_update(&p, d);
    SPR(p.watts == 200, "powtorka 1: trzyma moc");
    pwr_update(&p, d);
    SPR(p.watts == 200, "powtorka 2: trzyma moc");
    pwr_update(&p, d);
    SPR(p.watts == 0 && p.cad == 0 && p.right_pct == -1, "powtorka 3: moc, kadencja, balans = 0");
    p10(d, 13, 0xFF, 80, 1500, 100); pwr_update(&p, d);
    SPR(p.watts == 100 && p.cad == 80 && p.right_pct == -1, "wraca po postoju; brak bitu balansu");

    /* zawiniecie licznika zdarzen i mocy skumulowanej */
    pwr_init(&p);
    p10(d, 254, 0xFF, 70, 65500, 0); pwr_update(&p, d);
    p10(d, 1, 0xFF, 70, 64, 0); pwr_update(&p, d);       /* 3 zdarzenia, 100 W skumulowane = 33 W */
    SPR(p.watts == 33, "zawiniecie: 100 W / 3 zdarzenia");

    /* odczyt >= 2000 W odrzucony */
    pwr_init(&p);
    p10(d, 1, 0xFF, 70, 0, 0); pwr_update(&p, d);
    p10(d, 2, 0xFF, 70, 250, 0); pwr_update(&p, d);
    SPR(p.watts == 250, "250 W");
    p10(d, 3, 0xFF, 70, 3250, 0); pwr_update(&p, d);
    SPR(p.watts == 250, "3000 W odrzucone, zostaje poprzednia");

    /* brak kadencji (0xFF) */
    pwr_init(&p);
    p10(d, 1, 0xFF, 0xFF, 0, 0); pwr_update(&p, d);
    p10(d, 2, 0xFF, 0xFF, 150, 0); pwr_update(&p, d);
    SPR(p.cad == 0, "kadencja 0xFF = brak");

    /* strona 0x12: 150 W; P = 128*pi*dT/dP. dP=2048 (1 s), dT=373 -> 128*pi*373/2048 = 73.2 W; dT=750 -> 147.2 W */
    pwr_init(&p);
    ptq(d, 0x12, 10, 5, 90, 1000, 100); pwr_update(&p, d);
    ptq(d, 0x12, 12, 7, 90, 1000 + 1365, 100 + 500); pwr_update(&p, d);   /* dP = 1365 (2/3 s), dT = 500 */
    SPR(p.watts >= 147 && p.watts <= 148, "strona 0x12: 128*pi*500/1365 = 147,3 W");
    SPR(p.cad == 90, "kadencja z bajtu 3");
    /* kadencja z okresu, gdy bajt = 0xFF: 2 zdarzenia w 1365/2048 s = 180 rpm */
    ptq(d, 0x12, 14, 9, 0xFF, 1000 + 2 * 1365, 100 + 1000); pwr_update(&p, d);
    SPR(p.cad == 180, "kadencja z okresu");
    /* 13 powtorek zdarzenia -> zero */
    for (int i = 0; i < 12; i++) pwr_update(&p, d);
    SPR(p.watts != 0, "12 powtorek: jeszcze trzyma");
    pwr_update(&p, d);
    SPR(p.watts == 0 && p.cad == 0, "13 powtorek: zero");

    /* strona 0x11 liczona tak samo */
    pwr_init(&p);
    ptq(d, 0x11, 10, 5, 80, 1000, 100); pwr_update(&p, d);
    ptq(d, 0x11, 12, 7, 80, 1000 + 1365, 100 + 500); pwr_update(&p, d);
    SPR(p.watts >= 147 && p.watts <= 148, "strona 0x11");

    /* strona 0x13: skutecznosc i gladkosc, polowki procenta */
    pwr_init(&p);
    d[0] = 0x13; d[1] = 5; d[2] = 170; d[3] = 0xFF; d[4] = 100; d[5] = 120; d[6] = 0; d[7] = 0;
    pwr_update(&p, d);
    SPR(p.lte == 85 && p.rte == PWR_NONE && p.lps == 50 && p.rps == 60, "strona 0x13");

    /* inne strony nie psuja stanu */
    pwr_init(&p);
    p10(d, 1, 0xFF, 70, 0, 0); pwr_update(&p, d);
    p10(d, 2, 0xFF, 70, 200, 0); pwr_update(&p, d);
    d[0] = 0x50; pwr_update(&p, d);
    d[0] = 0x01; pwr_update(&p, d);
    SPR(p.watts == 200, "strony wspolne i kalibracja pomijane");

    printf("%s (%d bledow)\n", bledy ? "TESTY: BLAD" : "TESTY: OK", bledy);
    return bledy != 0;
}
