/* Test dekodera BLE CPS 0x2A63 na PC: flagi, kolejnosc pol, bajty LE, przepelnienia. */
#include <stdio.h>
#include <string.h>
#include "../ble_cps.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)
#define WHEEL 2105u

static uint16_t zloz(uint8_t *b, uint16_t fl, int16_t w, int bal, uint32_t wn, uint16_t wt, uint16_t cn, uint16_t ct)
{
    uint16_t k = 0;
    b[k++] = fl; b[k++] = fl >> 8; b[k++] = (uint8_t)w; b[k++] = (uint8_t)((uint16_t)w >> 8);
    if (fl & 1) b[k++] = (uint8_t)bal;
    if (fl & 4) { b[k++] = 0x11; b[k++] = 0x22; }
    if (fl & 16) { b[k++] = wn; b[k++] = wn >> 8; b[k++] = wn >> 16; b[k++] = wn >> 24; b[k++] = wt; b[k++] = wt >> 8; }
    if (fl & 32) { b[k++] = cn; b[k++] = cn >> 8; b[k++] = ct; b[k++] = ct >> 8; }
    if (fl & 0x40) { memset(b + k, 0x55, 4); k += 4; }
    if (fl & 0x800) { b[k++] = 0x99; b[k++] = 0x88; }
    return k;
}

int main(void)
{
    ble_cps_t c; uint8_t b[40]; uint16_t n;

    /* tylko moc: 250 W, bajty LE */
    const uint8_t r1[4] = {0, 0, 0xFA, 0x00};
    ble_cps_init(&c);
    SPR(ble_cps_update(&c, r1, 4, 1000, WHEEL), "tylko moc");
    SPR(c.watts == 250 && c.known, "250 W");
    SPR(!c.has_crank && !c.has_wheel && ble_cps_rpm(&c, 1000) == -1, "brak korby -> -1");
    SPR(ble_cps_power(&c, 1500) == 250, "moc swieza");
    SPR(ble_cps_power(&c, 5000) == 0, "cisza > 3 s = 0 W");

    /* moc ujemna -> 0 */
    const uint8_t rneg[4] = {0, 0, 0xF6, 0xFF};
    SPR(ble_cps_update(&c, rneg, 4, 2000, WHEEL) && c.watts == 0, "-10 W = 0");
    /* zaklocenie >= 2000 W: odrzucone, zostaje poprzednia */
    ble_cps_init(&c);
    const uint8_t r300[4] = {0, 0, 0x2C, 0x01};
    ble_cps_update(&c, r300, 4, 0, WHEEL);
    const uint8_t r2k[4] = {0, 0, 0xD0, 0x07};
    SPR(!ble_cps_update(&c, r2k, 4, 100, WHEEL) && c.watts == 300 && c.n_bad == 1, "2000 W odrzucone");
    SPR(!ble_cps_update(&c, r2k, 3, 100, WHEEL), "za krotkie");

    /* flagi: balans (bit0+bit1 lewa) + moment (bit2) + korba (bit5) + energia (bit11): kolejnosc pol */
    ble_cps_init(&c);
    uint16_t cn = 65533, ct = 60000; uint32_t ms = 0;
    for (int i = 0; i < 12; i++) {
        n = zloz(b, 1 | 2 | 4 | 32 | 0x800, 180, 80, 0, 0, cn, ct);   /* balans 80 = 40% lewa */
        SPR(ble_cps_update(&c, b, n, ms, WHEEL), "pomiar z wieloma polami");
        ms += 1000; cn = (uint16_t)(cn + 1); ct = (uint16_t)(ct + 1024);   /* 60 obr/min, zawiniecie 16 bit */
    }
    SPR(c.watts == 180, "moc po polach opcjonalnych");
    SPR(c.right_pct == 60, "balans: lewa 40% -> prawa 60%");
    int r = ble_cps_rpm(&c, ms - 1000 + 100);
    SPR(r >= 59 && r <= 61, "kadencja 60 z korby (zawiniecie licznika i czasu)");
    /* balans bez odniesienia (bit1 = 0) -> nieznany */
    n = zloz(b, 1 | 32, 100, 80, 0, 0, cn, ct);
    ble_cps_update(&c, b, n, ms, WHEEL);
    SPR(c.right_pct == -1, "balans bez odniesienia = -1");

    /* pole sily ekstremalne (bit6) przed korba? kolejnosc: korba (5) jest przed bit6 - sprawdz, ze bit6 nie przesuwa korby */
    ble_cps_init(&c);
    n = zloz(b, 32 | 0x40, 120, 0, 0, 0, 0x0102, 0x0304);
    ble_cps_update(&c, b, n, 0, WHEEL);
    SPR(c.cad.n == 0x0102 && c.cad.t == 0x0304, "korba z bajtow LE");
    /* kolo (bit4) przed korba (bit5): oba */
    ble_cps_init(&c);
    n = zloz(b, 16 | 32, 120, 0, 0x0A0B0C0D, 0x1020, 0x0102, 0x0304);
    ble_cps_update(&c, b, n, 0, WHEEL);
    SPR(c.spd.n == 0x0C0D && c.cad.n == 0x0102 && c.cad.t == 0x0304, "kolo + korba");
    SPR(c.spd.t == 0x0810, "czas kola 1/2048 -> 1/1024 (0x1020 / 2)");

    /* predkosc z kola: czas 1/2048 s, 3 obr/s ~ 22,7 km/h, licznik zawija sie przez 2^32 */
    ble_cps_init(&c);
    uint32_t wn = 0xFFFFFFFEu; uint16_t wt = 65000; ms = 0;
    for (int i = 0; i < 8; i++) {
        n = zloz(b, 16, 100, 0, wn, wt, 0, 0);
        ble_cps_update(&c, b, n, ms, WHEEL);
        ms += 1000; wn += 3; wt = (uint16_t)(wt + 2048);
    }
    int v = ble_cps_speed10(&c, ms - 1000 + 50, WHEEL);
    SPR(v >= 225 && v <= 229, "predkosc z kola CPS: 22,7 km/h");

    /* przerwa i brak zmian: korba stoi -> 0 */
    ble_cps_init(&c);
    for (int i = 0; i < 10; i++) {
        n = zloz(b, 32, 0, 0, 0, 0, 500, 7000);
        ble_cps_update(&c, b, n, (uint32_t)i * 1000, WHEEL);
    }
    SPR(ble_cps_rpm(&c, 9100) == 0 && c.watts == 0, "korba stoi: 0 rpm, 0 W");

    /* flaga 12 (offset compensation) */
    n = zloz(b, 0x1000, 50, 0, 0, 0, 0, 0);
    ble_cps_update(&c, b, n, 20000, WHEEL);
    SPR(c.offset_comp, "wskaznik offset compensation");
    /* flagi obiecuja wiecej bajtow niz jest */
    n = zloz(b, 16 | 32, 120, 0, 1, 2, 3, 4);
    SPR(!ble_cps_update(&c, b, (uint16_t)(n - 1), 21000, WHEEL), "obciety pomiar odrzucony");

    printf("ble_cps: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
