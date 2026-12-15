/* ble_csc.c - patrz ble_csc.h
 *
 * Format pomiaru (Bluetooth SIG, Cycling Speed and Cadence Service 1.0, GATT Specification Supplement):
 *   bajt 0: flagi (bit0 = dane kola, bit1 = dane korby)
 *   gdy bit0: uint32 licznik obrotow kola (calkowity), uint16 czas ostatniego zdarzenia kola (1/1024 s)
 *   gdy bit1: uint16 licznik obrotow korby, uint16 czas ostatniego zdarzenia korby (1/1024 s)
 * wszystko little endian. Licznik kola jest 32-bitowy (ANT+ ma 16), ale spd_update liczy na roznicach
 * modulo 2^16, wiec do niego idzie dolne 16 bitow - roznica jest taka sama, dopoki miedzy dwoma
 * pomiarami jest mniej niz 65536 obrotow (zawsze). */
#include <string.h>
#include "ble_csc.h"

void ble_csc_init(ble_csc_t *c)
{
    memset(c, 0, sizeof *c);
    cad_init(&c->cad, 1, true);          /* jak czujnik ANT+ 121: liczenie przy kazdym pomiarze, przerwa = nowa baza */
}

bool ble_csc_update(ble_csc_t *c, const uint8_t *d, uint16_t len, uint32_t now_ms, uint32_t wheel_mm)
{
    if (len < 1) { c->n_bad++; return false; }
    uint8_t fl = d[0];
    uint16_t need = 1u + ((fl & 1u) ? 6u : 0u) + ((fl & 2u) ? 4u : 0u);
    if (len < need) { c->n_bad++; return false; }
    /* po BLE czujnik moze milczec, gdy nic sie nie dzieje (SPD70W wysyla tylko przy zdarzeniu),
     * wiec cisza > 5 s to nie utrata danych. Nowa baza po 5 s (jak w ANT+) zjadala 1. obrot po postoju i dawala 0
     * ponizej ok. 1,5 km/h. Czas 16 bit zawija sie dopiero po 64 s - dla kola granica z formatu. */
    const uint8_t *p = d + 1;
    uint32_t cisza = c->known ? now_ms - c->t_msg : 0u;
    if (cisza > 5000u) c->cad.have = false;
    if (cisza > 5000u && (fl & 1u) && c->spd.have) {
        uint16_t dn = (uint16_t)((p[0] | (p[1] << 8)) - c->spd.n), t = (uint16_t)(p[4] | (p[5] << 8));
        if (dn > 1u) c->spd.have = false;                       /* obroty w ciszy = wiadomosci zginely: od nowa */
        else if (cisza > SPD_MAX_PRZERWA_MS) {
            c->spd.kmh10 = 0; c->spd.moving = false;
            /* nowy czas bez obrotu = ruszenie: stary czas tuz przed nowym, zeby zawiniecie (64 s) go nie ukrylo */
            if (dn == 0u && t != c->spd.t) c->spd.t = (uint16_t)(t - 1u);
            else c->spd.have = false;
        }
    }
    if (fl & 1u) {
        uint8_t page[8] = {0, 0, 0, 0, p[4], p[5], p[0], p[1]};   /* bajty 4-7 jak strona ANT+ predkosci: czas, licznik */
        spd_update(&c->spd, page, now_ms, wheel_mm);
        p += 6;
    }
    if (fl & 2u) {
        cad_update(&c->cad, (uint16_t)(p[2] | (p[3] << 8)), (uint16_t)(p[0] | (p[1] << 8)));
    }
    if (fl & 1u) c->has_wheel = true;
    if (fl & 2u) c->has_crank = true;
    c->known = true;
    c->t_msg = now_ms;
    c->n_ok++;
    return true;
}

int ble_csc_rpm(const ble_csc_t *c, uint32_t now_ms)
{
    if (!c->has_crank) return -1;
    if (now_ms - c->t_msg > 3000u) return 0;
    return c->cad.rpm;
}

int ble_csc_speed10(const ble_csc_t *c, uint32_t now_ms, uint32_t wheel_mm)
{
    if (!c->has_wheel) return -1;
    /* Zwykly czujnik BLE wysyla pomiar co ok. 1 s. Miedzy pomiarami nie wiemy nic nowego, wiec predkosc trzymamy,
     * a czas bez obrotu liczymy do ostatniego pomiaru - inaczej samo czekanie wygladalo jak hamowanie.
     * Dopiero cisza dluzsza niz dwa pomiary z zapasem liczy sie jako brak obrotow. */
    uint32_t t = now_ms - c->t_msg > 2500u ? now_ms : c->t_msg;
    return (int)spd_shown(&c->spd, t, wheel_mm);
}
