/* ble_csc.h - dekoder pomiaru Cycling Speed and Cadence (BLE 0x1816, charakterystyka 0x2A5B).
 * Czysta logika bez sprzetu, testowana na PC (testy/test_ble_csc.c).
 * Wynik trafia do tych samych struktur co ANT+ (spd_t z ant_spd.c, cad_t z ant_cad.c), wiec
 * predkosc i kadencja licza sie identycznie jak po ANT+ (jednostka czasu 1/1024 s w obu). */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ant_spd.h"
#include "ant_cad.h"

typedef struct {
    spd_t spd;
    cad_t cad;
    bool known;             /* odebrano pierwszy pomiar - wiadomo, co czujnik podaje */
    bool has_wheel, has_crank;
    uint32_t t_msg;         /* ms ostatniego pomiaru */
    uint32_t n_ok, n_bad;
} ble_csc_t;

void ble_csc_init(ble_csc_t *c);
/* d, len: wartosc powiadomienia 0x2A5B. false = za krotkie (pomiar odrzucony). */
bool ble_csc_update(ble_csc_t *c, const uint8_t *d, uint16_t len, uint32_t now_ms, uint32_t wheel_mm);
/* kadencja obr/min: -1 = czujnik nie podaje korby; 0 = brak pomiarow od > 3 s albo stoi */
int ble_csc_rpm(const ble_csc_t *c, uint32_t now_ms);
/* predkosc km/h x10: -1 = czujnik nie podaje kola */
int ble_csc_speed10(const ble_csc_t *c, uint32_t now_ms, uint32_t wheel_mm);
