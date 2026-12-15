/* Wzor: skopiuj jako moje_czujniki.h i wpisz numery swoich czujnikow.
 * ANT+: 0 = pierwszy uslyszany czujnik. BLE: bajty adresu od najmlodszego, same zera = nie ustawiono. */
#ifndef MOJE_CZUJNIKI_H
#define MOJE_CZUJNIKI_H
#define MOJ_TETNO        0u    /* ANT+ typ 120 */
#define MOJ_PREDKOSC     0u    /* ANT+ typ 123 */
#define MOJ_MOC          0u    /* ANT+ typ 11, daje tez kadencje */
#define MOJ_TETNO_BLE    { 0, 0, 0, 0, 0, 0 }
#define MOJ_MOC_BLE      { 0, 0, 0, 0, 0, 0 }
#define MOJ_PREDKOSC_BLE { 0, 0, 0, 0, 0, 0 }
#endif
