/* ble_cps.c - patrz ble_cps.h
 *
 * Format pomiaru (Bluetooth SIG, Cycling Power Service 1.1, GATT Specification Supplement), little endian:
 *   uint16 flagi, sint16 moc chwilowa (W), potem pola w tej kolejnosci, kazde tylko gdy ustawiony bit flag:
 *   bit0 uint8 balans pedalow (jednostka 1/2 %) bit1 = odniesienie balansu (1 = lewa noga)
 *   bit2 uint16 skumulowany moment bit3 = zrodlo momentu (bez pola)
 *   bit4 uint32 obroty kola + uint16 czas (1/2048 s) bit5 uint16 obroty korby + uint16 czas (1/1024 s)
 *   bit6 2 x sint16 sily ekstremalne bit7 2 x sint16 momenty ekstremalne bit8 3 B katy ekstremalne
 *   bit9 uint16 kat gornego martwego punktu bit10 uint16 kat dolnego bit11 uint16 skumulowana energia (kJ)
 *   bit12 = wskaznik offset compensation (bez pola)
 * Uwaga: czas kola w CPS to 1/2048 s (w CSC 1/1024 s) - latwo pomylic. */
#include <string.h>
#include "ble_cps.h"

void ble_cps_init(ble_cps_t *c)
{
    memset(c, 0, sizeof *c);
    cad_init(&c->cad, 1, true);
    c->right_pct = -1;
}

bool ble_cps_update(ble_cps_t *c, const uint8_t *d, uint16_t len, uint32_t now_ms, uint32_t wheel_mm)
{
    if (len < 4) { c->n_bad++; return false; }
    uint16_t fl = (uint16_t)(d[0] | (d[1] << 8));
    int16_t w = (int16_t)(uint16_t)(d[2] | (d[3] << 8));
    static const uint8_t sz[16] = {1, 0, 2, 0, 6, 4, 4, 4, 3, 2, 2, 2, 0, 0, 0, 0};   /* rozmiar pola dla bitu */
    uint16_t off[16], pos = 4;
    for (int b = 0; b < 16; b++) {
        off[b] = pos;
        if (fl & (1u << b)) pos = (uint16_t)(pos + sz[b]);
    }
    if (len < pos) { c->n_bad++; return false; }
    if (c->known && now_ms - c->t_msg > 5000u) { c->spd.have = false; c->cad.have = false; c->wt_have = false; }

    if (w < 0) c->watts = 0;
    else if ((uint16_t)w < CPS_MAX_W) c->watts = (uint16_t)w;
    else { c->n_bad++; return false; }                       /* zaklocenie: caly pomiar odrzucony */

    c->right_pct = -1;
    if ((fl & 1u) && (fl & 2u)) {                            /* balans znany tylko, gdy odniesienie = lewa noga */
        unsigned left = d[off[0]] / 2u;
        c->right_pct = (int8_t)(left <= 100u ? 100u - left : 100u);
    }
    if (fl & (1u << 4)) {
        const uint8_t *p = d + off[4];
        uint16_t t = (uint16_t)(p[4] | (p[5] << 8));
        if (c->wt_have) c->wt_acc += (uint16_t)(t - c->wt_prev);   /* modulo 2^16 */
        else c->wt_acc = t;
        c->wt_prev = t; c->wt_have = true;
        uint16_t t1024 = (uint16_t)(c->wt_acc >> 1);
        uint8_t page[8] = {0, 0, 0, 0, (uint8_t)t1024, (uint8_t)(t1024 >> 8), p[0], p[1]};
        spd_update(&c->spd, page, now_ms, wheel_mm);
        c->has_wheel = true;
    }
    if (fl & (1u << 5)) {
        const uint8_t *p = d + off[5];
        cad_update(&c->cad, (uint16_t)(p[2] | (p[3] << 8)), (uint16_t)(p[0] | (p[1] << 8)));
        c->has_crank = true;
    }
    c->offset_comp = (fl >> 12) & 1u;
    c->known = true;
    c->t_msg = now_ms;
    c->n_ok++;
    return true;
}

int ble_cps_power(const ble_cps_t *c, uint32_t now_ms)
{
    if (!c->known) return -1;
    return now_ms - c->t_msg > 3000u ? 0 : (int)c->watts;
}

int ble_cps_rpm(const ble_cps_t *c, uint32_t now_ms)
{
    if (!c->has_crank) return -1;
    return now_ms - c->t_msg > 3000u ? 0 : (int)c->cad.rpm;
}

int ble_cps_speed10(const ble_cps_t *c, uint32_t now_ms, uint32_t wheel_mm)
{
    if (!c->has_wheel) return -1;
    return (int)spd_shown(&c->spd, now_ms, wheel_mm);
}
