/* bat.h - bateria czujnika: ANT+ strona wspolna 0x52 (Battery Status), strona 7 tetna (HRM),
 * BLE Battery Service 0x180F / Battery Level 0x2A19. Czysta logika bez sprzetu, testy: testy/test_bat.c.
 *  (dodatek: poziom baterii kazdego czujnika). Wynik: bat_t - znany, procent albo -1,
 * stan 1-5 (nowa, dobra, ok, niska, krytyczna) albo 0, napiecie mV albo 0, czas ostatniej aktualizacji. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BAT_ST_NEW   1
#define BAT_ST_GOOD  2
#define BAT_ST_OK    3
#define BAT_ST_LOW   4
#define BAT_ST_CRIT  5

typedef struct {
    bool known;             /* cokolwiek odebrano */
    int8_t pct;             /* 0-100, -1 = czujnik nie podaje procentu */
    uint8_t status;         /* BAT_ST_*, 0 = nieznany */
    uint16_t mv;            /* napiecie mV, 0 = nieznane */
    uint32_t t_ms;          /* zegar (ms) ostatniej aktualizacji */
} bat_t;

void bat_init(bat_t *b);
/* ANT+ strona wspolna 0x52 (d[0] & 0x7F == 0x52): bajt 6 ulamek napiecia /256 V, bajt 7: bity 0-3 pelne wolty (0xF = brak), bity 4-6 stan.
 * false = to nie ta strona. */
bool bat_ant_common(bat_t *b, const uint8_t d[8], uint32_t now_ms);
/* ANT+ tetno, strona 7 (d[0] & 0x7F == 7): bajt 1 procent (0xFF = brak), bajt 2 ulamek napiecia, bajt 3 bity 0-3 wolty, 4-6 stan */
bool bat_ant_hrm(bat_t *b, const uint8_t d[8], uint32_t now_ms);
/* BLE Battery Level 0x2A19: 1 bajt 0-100 */
bool bat_ble_level(bat_t *b, const uint8_t *d, uint16_t len, uint32_t now_ms);
uint8_t bat_status_from_pct(int pct);
const char *bat_status_name(int status);     /* "nowa" "dobra" "ok" "niska" "krytyczna" "?" */
bool bat_warn(const bat_t *b);               /* stan niski albo krytyczny (albo procent <= 15) */
uint32_t bat_age_ms(const bat_t *b, uint32_t now_ms);
