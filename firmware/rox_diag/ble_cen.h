/* ble_cen.h - czujniki BLE w roli central: tetno 0x180D, predkosc/kadencja 0x1816 (CSC), moc 0x1818 (CPS).
 *  Wolane z radio.c (SoftDevice juz wlaczony). Dekodery: ble_csc.c, ble_cps.c (testy na PC),
 * wybor radia: czujnik.c.. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ble.h"
#include "ble_gap.h"
#include "bat.h"

#define BLEC_CONN_TAG 2          /* konfiguracja polaczen czujnikow (MTU domyslne); tag 1 ma telefon (MTU 247) */
#define BLEC_MAX 4               /* tetno, predkosc, kadencja, moc (CSC moze byc jeden na predkosc i kadencje) */

/* moje czujniki BLE (moje_czujniki.h) - tetno i moc tylko z moich adresow, predkosc/kadencja BLE wylaczone
 *; false = dowolne (testy z symulatorem). Adres z "ble polacz" ma pierwszenstwo. */
void blec_moje(bool moje);
void blec_skan_zadaj(uint32_t now);                            /* skan dla listy czujnikow na kolejne 4 s */
bool blec_urz_stan(const uint8_t addr[6], int *bat, char *name);   /* dodane urzadzenie polaczone? bateria % albo -1 */
void blec_reset(void);                                         /* po sd_softdevice_enable i przy wylaczeniu radia */
void blec_adv(const ble_gap_evt_adv_report_t *r);
void blec_connected(const ble_gap_evt_t *g);                   /* rola central */
bool blec_disconnected(uint16_t h);                            /* true = to bylo nasze polaczenie z czujnikiem */
void blec_gap_timeout(const ble_gap_evt_t *g);
bool blec_gattc(const ble_evt_t *e);                           /* true = zdarzenie obsluzone */
/* ant_live: bit na czujnik (czj_t) - ANT+ daje swieze dane; pwr_ble: miernik mocy wybrany po BLE (karmi zerowanie) */
void blec_poll(uint32_t now, unsigned ant_live, bool pwr_ble);
void blec_enable(bool on);
bool blec_wyl(void);                                           /* BLE wylaczone (blec_enable(false)) */                                     /* "hr ble 0/1" */

int blec_hr(void);                                             /* bpm, -1 = brak */
int blec_speed10(uint32_t wheel_mm);                           /* km/h x10, -1 = brak */
bool blec_speed_wlasny(void);                                  /* ta predkosc jest gotowa z czujnika (0xFF70) */
int blec_cadence(void);                                        /* obr/min, -1 = brak */
int blec_balans(void);                                         /* udzial prawej nogi %, -1 = brak */
int blec_power(void);                                          /* W, -1 = brak */
int blec_hr_state(void);                                       /* 0 wyl, 1 szuka, 2 laczy, 3 odkrywa, 4 odbiera (jak dawniej "state") */

uint32_t blec_uuid_init(void);                                 /* po sd_ble_enable: baza UUID pilota Remote One */
bool blec_pilot_pop(int *key, bool *dlugi);                    /* zdarzenie pilota jako przycisk nav.h (NAV_K_*) */
int blec_pilot_status(char *b, int n);                         /* linia "pilot: ..." do rox stan / czujniki */
int blec_status(char *b, int n);                               /* linie do "hr" / "ble stan" */
int blec_cmd(char *b, int n, int argc, char **argv);           /* polecenie konsoli "ble ..." */
uint32_t blec_hr_info(char *name, int8_t *rssi, uint8_t addr[6], uint32_t *count);   /* do pierwszej linii statusu */
bool blec_sensor(int s, uint8_t addr[6], const char **name, const bat_t **bat);   /* polaczenie BLE obslugujace czujnik s */
