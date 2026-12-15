/* czujnik.h - wybor radia (ANT+ / BLE / auto) dla kazdego czujnika oraz pomocnicze funkcje
 * tekstowe (adres BLE, reklama). Czysta logika bez sprzetu, testy: testy/test_czujnik.c.
 *  Kazdy czujnik przez ANT+ albo BLE, radio wybiera
 * uzytkownik; "auto" = pierwsze, ktore sie polaczy, ANT+ ma pierwszenstwo, gdy dziala oba. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* CZJ_PILOT: pilot Remote One tez ma wybor radia i adres jak czujnik; dzis tylko BLE (ANT: TODO, ANT+ Controls) */
typedef enum { CZJ_TETNO = 0, CZJ_PREDKOSC, CZJ_KADENCJA, CZJ_MOC, CZJ_PILOT, CZJ_N } czj_t;
typedef enum { CZJM_AUTO = 0, CZJM_ANT, CZJM_BLE } czj_mode_t;
typedef enum { CZJS_NONE = 0, CZJS_ANT, CZJS_BLE } czj_src_t;

const char *czj_name(int s);                       /* "tetno" ... */
int czj_find(const char *name);                    /* nazwa -> numer czujnika, -1 gdy nieznana */
const char *czj_mode_name(int m);                  /* "auto" / "ant" / "ble" */
int czj_mode_find(const char *name);               /* -1 gdy nieznany */
void czj_mode_set(int s, int m);
int czj_mode(int s);                               /* domyslnie CZJM_AUTO */

/* Ktore zrodlo pokazac: ant_live / ble_live = zrodlo daje swieze dane. */
czj_src_t czj_pick(int mode, bool ant_live, bool ble_live);
/* Czy trzeba szukac/laczyc po BLE: tryb ble zawsze, auto tylko gdy ANT+ nie dziala, ant nigdy. */
bool czj_wants_ble(int mode, bool ant_live);

/* "AA:BB:CC:DD:EE:FF" -> addr[0] = ostatni bajt (kolejnosc SoftDevice: najmlodszy pierwszy). false = zly zapis. */
bool czj_parse_addr(const char *s, uint8_t addr[6]);
void czj_fmt_addr(const uint8_t addr[6], char out[18]);

/* Reklama BLE: maska uslug 16-bitowych z list 0x02/0x03 i nazwa (0x08/0x09). */
#define ADV_SVC_HR  1u      /* 0x180D */
#define ADV_SVC_CSC 2u      /* 0x1816 */
#define ADV_SVC_CPS 4u      /* 0x1818 */
#define ADV_REMOTE  8u      /* nazwa zaczyna sie od "Remote One" (pilot; UUID w reklamie nie jest sprawdzany) */
unsigned adv_parse(const uint8_t *d, uint16_t n, char *name, size_t name_n);
