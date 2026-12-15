/* ble_cps.h - dekoder pomiaru Cycling Power (BLE 0x1818, charakterystyka 0x2A63).
 * Czysta logika bez sprzetu, testowana na PC (testy/test_ble_cps.c).
 * Moc, kadencja (z obrotow korby) i opcjonalnie predkosc (z obrotow kola) trafiaja do tych samych
 * struktur co ANT+ (cad_t, spd_t). Zerowanie miernika: ant_pwr_cal.c (pcal_*), transport w ble_cen.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ant_spd.h"
#include "ant_cad.h"

typedef struct {
    cad_t cad;
    spd_t spd;
    bool known, has_crank, has_wheel;
    uint16_t watts;         /* moc W; ujemna z miernika = 0 */
    int8_t right_pct;       /* udzial prawej nogi 0-100, -1 = brak */
    bool offset_comp;       /* flaga "offset compensation indicator" (bit 12) z ostatniego pomiaru */
    /* czas kola: miernik daje 1/2048 s, spd_update chce 1/1024 s (modulo 2^16) -> liczymy czas narastajaco */
    uint32_t wt_acc; uint16_t wt_prev; bool wt_have;
    uint32_t t_msg;
    uint32_t n_ok, n_bad;
} ble_cps_t;

#define CPS_MAX_W 2000u     /* jak ANT+ (PWR_MAX_W): odczyt >= 2000 W odrzucony, zostaje poprzedni */

void ble_cps_init(ble_cps_t *c);
bool ble_cps_update(ble_cps_t *c, const uint8_t *d, uint16_t len, uint32_t now_ms, uint32_t wheel_mm);
int ble_cps_power(const ble_cps_t *c, uint32_t now_ms);     /* W; 0 gdy brak pomiarow > 3 s */
int ble_cps_rpm(const ble_cps_t *c, uint32_t now_ms);       /* -1 = miernik nie podaje korby */
int ble_cps_speed10(const ble_cps_t *c, uint32_t now_ms, uint32_t wheel_mm);   /* -1 = brak kola */
