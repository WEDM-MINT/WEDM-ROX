/* Test dekodera BLE CSC 0x2A5B na PC: flagi, bajty LE, przepelnienia, brak zmian. */
#include <stdio.h>
#include <string.h>
#include "../ble_csc.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)
#define WHEEL 2105u

/* sklada pomiar: kolo (n32, t) i/lub korba (n16, t) */
static uint16_t zloz(uint8_t *b, int kolo, uint32_t wn, uint16_t wt, int korba, uint16_t cn, uint16_t ct)
{
    uint16_t k = 0;
    b[k++] = (uint8_t)((kolo ? 1 : 0) | (korba ? 2 : 0));
    if (kolo) { b[k++] = wn; b[k++] = wn >> 8; b[k++] = wn >> 16; b[k++] = wn >> 24; b[k++] = wt; b[k++] = wt >> 8; }
    if (korba) { b[k++] = cn; b[k++] = cn >> 8; b[k++] = ct; b[k++] = ct >> 8; }
    return k;
}

int main(void)
{
    ble_csc_t c; uint8_t b[16]; uint16_t n;

    /* bajty LE: flagi 3, kolo 0x01020304 obr, czas 0x0506, korba 0x0708, czas 0x090A */
    const uint8_t raw[11] = {3, 0x04, 0x03, 0x02, 0x01, 0x06, 0x05, 0x08, 0x07, 0x0A, 0x09};
    ble_csc_init(&c);
    SPR(ble_csc_update(&c, raw, 11, 1000, WHEEL), "pelny pomiar");
    SPR(c.spd.t == 0x0506 && c.spd.n == 0x0304, "kolo: czas i dolne 16 bit licznika (LE)");
    SPR(c.cad.t == 0x090A && c.cad.n == 0x0708, "korba: czas i licznik (LE)");
    SPR(c.has_wheel && c.has_crank && c.known, "flagi kola i korby");

    /* za krotkie */
    ble_csc_init(&c);
    SPR(!ble_csc_update(&c, raw, 10, 0, WHEEL), "10 B przy flagach 3 = odrzucone");
    SPR(!ble_csc_update(&c, raw, 0, 0, WHEEL), "pusty");
    SPR(!ble_csc_update(&c, raw, 6, 0, WHEEL), "flagi 3, 6 B");
    SPR(c.n_bad == 3 && !c.known, "licznik bledow, brak known");

    /* tylko kolo: kadencja -1, predkosc ok. 60 km/h? 2105 mm, 1 obrot na 0,25 s -> 30,3 km/h */
    ble_csc_init(&c);
    uint32_t ms = 0, wn = 100, wt = 5000;
    for (int i = 0; i < 12; i++) {
        n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000; wn += 4; wt += 1024;                  /* 4 obroty na sekunde */
    }
    int v = ble_csc_speed10(&c, ms - 1000 + 50, WHEEL);
    SPR(v >= 300 && v <= 306, "4 obr/s * 2105 mm = 30,3 km/h");
    SPR(ble_csc_rpm(&c, ms) == -1, "bez korby kadencja -1");

    /* tylko korba: 90 obr/min = 1,5 obr/s; pomiar co 1 s, licznik 16 bit zawija sie */
    ble_csc_init(&c);
    uint16_t cn = 65530, ct = 65000;
    ms = 0;
    for (int i = 0; i < 20; i++) {
        n = zloz(b, 0, 0, 0, 1, cn, ct);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000;
        cn = (uint16_t)(cn + (i % 2 ? 2 : 1));            /* 1 i 2 obroty na sek = srednio 1,5 */
        ct = (uint16_t)(ct + (i % 2 ? 1024 : 1024));
    }
    SPR(ble_csc_rpm(&c, ms - 500) > 0, "kadencja liczy sie przez zawiniecie licznika i czasu");
    SPR(ble_csc_speed10(&c, ms, WHEEL) == -1, "bez kola predkosc -1");

    /* stala kadencja 60 obr/min: dokladnosc */
    ble_csc_init(&c);
    cn = 100; ct = 0; ms = 0;
    for (int i = 0; i < 10; i++) {
        n = zloz(b, 0, 0, 0, 1, cn, ct);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000; cn++; ct = (uint16_t)(ct + 1024);
    }
    int r = ble_csc_rpm(&c, ms - 1000 + 100);
    SPR(r >= 59 && r <= 61, "60 obr/min");

    /* brak zmian (czujnik powtarza ten sam pomiar) -> kadencja spada do 0, nie zostaje */
    for (int i = 0; i < 6; i++) {
        n = zloz(b, 0, 0, 0, 1, cn, ct);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000;
    }
    SPR(ble_csc_rpm(&c, ms - 1000 + 100) == 0, "brak nowych obrotow = 0 rpm");
    /* cisza (brak powiadomien) > 3 s = 0 */
    SPR(ble_csc_rpm(&c, ms + 4000) == 0, "cisza > 3 s = 0");

    /* licznik kola 32 bit: przejscie przez 0xFFFFFFFF -> 0 i granica 16 bit */
    ble_csc_init(&c);
    wn = 0xFFFFFFFEu; wt = 65000; ms = 0;
    for (int i = 0; i < 8; i++) {
        n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000; wn += 3; wt += 1024;                  /* 3 obr/s ~ 22,7 km/h, licznik zawija sie przy 2^32 */
    }
    v = ble_csc_speed10(&c, ms - 1000 + 50, WHEEL);
    SPR(v >= 225 && v <= 229, "zawiniecie licznika 32 bit i czasu 16 bit: ok. 22,7 km/h");
    SPR(c.spd.total >= 15 && c.spd.total <= 21, "suma obrotow rosnie przez zawiniecie");
    wn = 0x0000FFFEu;                                     /* granica dolnych 16 bitow */
    ble_csc_init(&c); ms = 0; wt = 100;
    for (int i = 0; i < 6; i++) {
        n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0);
        ble_csc_update(&c, b, n, ms, WHEEL);
        ms += 1000; wn += 3; wt += 1024;
    }
    v = ble_csc_speed10(&c, ms - 1000 + 50, WHEEL);
    SPR(v >= 225 && v <= 229, "granica 0xFFFF licznika kola");

    /* brak zmian kola: ten sam licznik i czas -> postoj, 0 km/h */
    ble_csc_init(&c);
    for (int i = 0; i < 8; i++) {
        n = zloz(b, 1, 500, 7000, 0, 0, 0);
        ble_csc_update(&c, b, n, (uint32_t)i * 1000, WHEEL);
    }
    SPR(ble_csc_speed10(&c, 8000, WHEEL) == 0, "brak zmian = 0 km/h");

    /* przerwa > 5 s: po wznowieniu nowa baza, bez skoku predkosci */
    ble_csc_init(&c);
    wn = 10; wt = 1000; ms = 0;
    for (int i = 0; i < 5; i++) { n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL); ms += 1000; wn += 3; wt += 1024; }
    ms += 20000; wn += 60; wt += 20480;
    n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);
    SPR(ble_csc_speed10(&c, ms + 10, WHEEL) == 0, "po przerwie baza od nowa (0 do drugiego pomiaru)");

    /* SPD70W po BLE milczy na postoju. Po kazdym postoju predkosc juz po 1. obrocie; wolne obroty (6 s) tez licza */
    static const uint32_t postoj[] = {3000, 20000, 62000, 70000, 600000};
    for (int k = 0; k < 5; k++)
        for (int wolno = 0; wolno < 2; wolno++) {
            uint32_t ob = wolno ? 6000 : 500, w = 100, tt = 1000; ms = 5000;
            ble_csc_init(&c);
            for (int i = 0; i < 4; i++) { n = zloz(b, 1, w++, (uint16_t)tt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL); ms += 500; tt += 512; }
            n = zloz(b, 1, w - 1, (uint16_t)tt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);         /* STOP */
            SPR(ble_csc_speed10(&c, ms, WHEEL) == 0, "stop po BLE = 0");
            ms += postoj[k]; tt += postoj[k] / 1000 * 1024;
            n = zloz(b, 1, w - 1, (uint16_t)tt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);         /* START */
            SPR(ble_csc_speed10(&c, ms, WHEEL) == 0, "ruszenie bez obrotu = jeszcze 0");
            ms += ob; tt += ob * 1024 / 1000;
            n = zloz(b, 1, w, (uint16_t)tt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);             /* 1. obrot */
            int v1 = ble_csc_speed10(&c, ms, WHEEL), ocz = (int)(WHEEL * 36u / ob);
            SPR(v1 >= ocz - 1 && v1 <= ocz + 1, "predkosc po 1. obrocie po postoju");
        }

    /* zwykly czujnik BLE: pomiar co 1 s, takze na postoju (powtarza ostatni obrot); 30,3 km/h, potem stop */
    ble_csc_init(&c); ms = 0; wn = 10; wt = 1000;
    for (int i = 0; i < 10; i++) {
        n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);
        if (i > 1) for (uint32_t x = 0; x <= 2400; x += 60) { int q = ble_csc_speed10(&c, ms + x, WHEEL); SPR(q >= 300 && q <= 306, "bez falszywego spadku miedzy pomiarami"); }
        ms += 1000; wn += 4; wt += 1024;
    }
    wn -= 4; wt -= 1024;
    for (int i = 0; i < 5; i++) { n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL); ms += 1000; }
    SPR(ble_csc_speed10(&c, ms, WHEEL) < 25, "po zatrzymaniu po 5 s ponizej v_min (2,5 km/h) = 0 na ekranie");
    /* Kolo: cisza 6 s i potem 2 obroty w 1 s czasu czujnika = wiadomosci zginely (albo
     * czujnik stal) -> nowa baza, predkosc 0, bez skoku do ok. 15 km/h; 1 obrot po takiej ciszy bazy nie kasuje. */
    for (int dn = 1; dn <= 3; dn++) {
        ble_csc_init(&c); wn = 100; wt = 1000; ms = 0;
        for (int i = 0; i < 6; i++) { n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL); ms += 500; wn += 1; wt += 512; }
        ms += 6000; wn += (uint32_t)dn - 1u; wt += 512;   /* petla juz dodala 1 obrot / 512 ticks */
        n = zloz(b, 1, wn, (uint16_t)wt, 0, 0, 0); ble_csc_update(&c, b, n, ms, WHEEL);
        int vk = ble_csc_speed10(&c, ms, WHEEL);
        if (dn == 1) SPR(vk > 0, "cisza 6 s i 1 obrot: baza zostaje, predkosc z obrotu");
        else SPR(vk == 0, "cisza 6 s i >= 2 obroty: nowa baza, predkosc 0");
    }
    /* Korba: 60 obr/min, potem cisza i 2 obroty w 1,2 s czujnika (100 obr/min). Po ciszy > 5 s to tylko nowa baza (pokazane zostaje 60),
     * po ciszy <= 5 s kadencja liczy sie dalej (100). */
    for (int cisza = 4900; cisza <= 5100; cisza += 100) {
        ble_csc_init(&c); cn = 100; ct = 0; ms = 0;
        for (int i = 0; i < 8; i++) { n = zloz(b, 0, 0, 0, 1, cn, ct); ble_csc_update(&c, b, n, ms, WHEEL); ms += 1000; cn++; ct = (uint16_t)(ct + 1024); }
        ms += (uint32_t)cisza - 1000u; cn = (uint16_t)(cn + 1); ct = (uint16_t)(ct + 205);   /* petla dodala juz 1 obrot / 1024: razem 2 obroty w 1229 */
        n = zloz(b, 0, 0, 0, 1, cn, ct); ble_csc_update(&c, b, n, ms, WHEEL);
        int rr = ble_csc_rpm(&c, ms);
        if (cisza <= 5000) SPR(rr >= 98 && rr <= 102, "cisza do 5 s: kadencja liczona dalej");
        else SPR(rr >= 58 && rr <= 62, "cisza > 5 s: nowa baza, bez kadencji z przerwy");
    }

    printf("ble_csc: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
