/* Test baterii czujnikow na PC: ANT+ 0x52, tetno strona 7, BLE 0x2A19. */
#include <stdio.h>
#include <string.h>
#include "../bat.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

int main(void)
{
    bat_t b; bat_init(&b);
    SPR(!b.known && b.pct == -1 && b.status == 0 && b.mv == 0 && bat_age_ms(&b, 5) == 0xFFFFFFFFu, "pusty");

    /* strona 0x52: napiecie 2,5 V + 128/256 = 2,5 V (2 + 0,5 -> bajt 6 = 128, bity 0-3 = 2), stan 4 (niska) */
    const uint8_t p52[8] = {0x52, 0xFF, 0x01, 0, 0, 0, 128, 0x42};
    SPR(bat_ant_common(&b, p52, 1000), "strona 0x52");
    SPR(b.mv == 2500 && b.status == BAT_ST_LOW && b.pct == -1 && b.known && b.t_ms == 1000, "0x52: 2500 mV, niska, bez procentu");
    SPR(bat_warn(&b), "niska = ostrzezenie");
    SPR(bat_age_ms(&b, 4000) == 3000, "wiek");
    const uint8_t p52b[8] = {0xD2, 0xFF, 0x01, 0, 0, 0, 0, 0x2F};   /* z bitem przelaczania; wolty 0xF = brak; stan 2 */
    SPR(bat_ant_common(&b, p52b, 2000) && b.mv == 2500 && b.status == BAT_ST_GOOD && !bat_warn(&b), "0x52 z bitem 7 w bajcie 0, napiecie 0xF = bez zmiany, dobra");
    const uint8_t p52c[8] = {0x52, 0, 0, 0, 0, 0, 0, 0x71};         /* stan 7 = nieprawidlowy: bez zmiany */
    bat_ant_common(&b, p52c, 3000);
    SPR(b.status == BAT_ST_GOOD && b.mv == 1000, "stan 7 ignorowany, napiecie 1 V + 0 -> 1000");
    SPR(!bat_ant_common(&b, (const uint8_t[8]){0x10}, 0), "inna strona");

    /* tetno strona 7: 87 %, napiecie 3 V + 64/256 = 3250 mV, stan 2 */
    bat_init(&b);
    const uint8_t p7[8] = {0x87, 87, 64, 0x23, 0, 0, 0, 0};
    SPR(bat_ant_hrm(&b, p7, 10) && b.pct == 87 && b.mv == 3250 && b.status == BAT_ST_GOOD, "HRM strona 7");
    const uint8_t p7b[8] = {0x07, 0xFF, 0, 0x4F, 0, 0, 0, 0};
    bat_init(&b);
    SPR(bat_ant_hrm(&b, p7b, 10) && b.pct == -1 && b.status == BAT_ST_LOW && b.mv == 0, "HRM: brak procentu, stan 4, brak napiecia");
    bat_init(&b);
    const uint8_t p7c[8] = {0x07, 10, 0, 0x0F, 0, 0, 0, 0};
    bat_ant_hrm(&b, p7c, 10);
    SPR(b.pct == 10 && b.status == BAT_ST_CRIT && bat_warn(&b), "HRM: stan z procentu gdy czujnik nie podaje stanu");
    SPR(!bat_ant_hrm(&b, p52, 0), "HRM: inna strona");

    /* BLE */
    bat_init(&b);
    const uint8_t l80[1] = {80};
    SPR(bat_ble_level(&b, l80, 1, 5) && b.pct == 80 && b.status == BAT_ST_GOOD && !bat_warn(&b), "BLE 80 %");
    const uint8_t l20[1] = {20}, l12[1] = {12}, l40[1] = {40}, l0[1] = {0};
    bat_ble_level(&b, l40, 1, 6); SPR(b.status == BAT_ST_OK, "40 % = ok");
    bat_ble_level(&b, l20, 1, 7); SPR(b.status == BAT_ST_LOW && bat_warn(&b), "20 % = niska");
    bat_ble_level(&b, l12, 1, 8); SPR(b.status == BAT_ST_CRIT && bat_warn(&b), "12 % = krytyczna");
    bat_ble_level(&b, l0, 1, 9);  SPR(b.pct == 0 && b.status == BAT_ST_CRIT, "0 %");
    const uint8_t zly[1] = {101};
    SPR(!bat_ble_level(&b, zly, 1, 10) && b.pct == 0, "101 odrzucone");
    SPR(!bat_ble_level(&b, l80, 0, 10), "pusty");
    SPR(!strcmp(bat_status_name(4), "niska") && !strcmp(bat_status_name(5), "krytyczna") && !strcmp(bat_status_name(9), "?"), "nazwy");
    printf("bat: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
