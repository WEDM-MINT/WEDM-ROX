/* ant_ctrl.h - pilot ANT+ Controls (typ 16): licznik jest urzadzeniem STEROWANYM = MASTER kanalu, pilot jest SLAVE.
 * Czysta logika bez sprzetu (testy na PC: testy/test_ant_ctrl.c). Kanal i radio: radio.c.
 *
 * Kanal: master, siec ANT+ (klucz z klucz_antplus.h), typ urzadzenia 16, czestotliwosc 57 (2457 MHz), okres 8192 (4 Hz),
 * numer urzadzenia = mlodsze 16 bitow ID ukladu (nie 0), typ transmisji 5 (niezalezny kanal + strony wspolne).
 * Licznik nadaje: strone 0x02 "Control Device Availability" (mozliwosc: Generic Control = bit 4 = 0x10), co 65 wiadomosci
 * strony wspolne 0x50 i 0x51, po polecenia strone 0x47 "Command Status" (4 razy). Pilot wysyla strone 0x49 "Generic Command"
 * jako acknowledged na kanale mastera: [0x49, serial lo, hi, producent lo, hi, numer sekwencji, polecenie lo, hi].
 * Polecenia (kody jak openant ControlCommand i symulator): 0 menu w gore, 1 menu w dol, 2 wybierz, 3 wstecz, 4 home,
 * 32 start, 33 stop, 34 reset, 35 dlugosc, 36 okrazenie. Zdarzenia ida do tej samej kolejki co pilot BLE (pilot.h). */
#ifndef ANT_CTRL_H
#define ANT_CTRL_H
#include <stdint.h>
#include <stdbool.h>
#include "pilot.h"

#define ACTL_DEV_TYPE 16
#define ACTL_PERIOD   8192
#define ACTL_TT       5
#define ACTL_RF       57
#define ACTL_DUP_MS   2000u      /* to samo polecenie z tym samym numerem sekwencji w tym czasie = powtorzenie acknowledged */
#define ACTL_ZYWY_MS  120000u    /* tak dlugo po ostatnim poleceniu pilot ANT liczy sie jako "polaczony" (pilot nadaje tylko przy przycisku) */

enum { ACTL_ST_PASS = 0, ACTL_ST_FAIL = 3, ACTL_ST_NOTSUP = 4 };    /* Command Status (strona 0x47) */

typedef struct {
    uint16_t dev;                    /* numer urzadzenia licznika (master) */
    bool have;                       /* byla przyjeta jakas komenda (dedup ma co porownywac) */
    uint16_t serial, prod;           /* ostatni pilot (z tresci strony 0x49) */
    uint8_t sek;
    uint16_t cmd;
    uint32_t t_acc;                  /* kiedy przyjeta ostatnia komenda (ms) */
    uint32_t t_last;                 /* kiedy ostatnia wazna strona 0x49 (takze powtorzenie) */
    uint32_t ramki, zle, powt, nieobsl, zdarzenia;
    uint8_t st;                      /* status ostatniej komendy (ACTL_ST_*) */
    uint8_t kolej_47, kolej_wsp;     /* ile razy jeszcze nadac strone 0x47 / ktora strone wspolna (0x50, 0x51) nadac */
    uint8_t kolej_wsp_n;
    uint16_t licznik;                /* licznik wiadomosci mastera (rozklad stron wspolnych) */
} actl_t;

void actl_init(actl_t *a, uint16_t dev);
/* Mapa polecenia na przycisk nav.h: zwraca NAV_K_* (lub -1 = brak); *dlugi dla "home" (dlugi BK = strona 1). */
int actl_klawisz(uint16_t cmd, bool *dlugi);
/* Jedna wiadomosc od pilota (8 bajtow) odebrana przez mastera. true = powstalo zdarzenie (jest w kolejce pilot). */
bool actl_rx(actl_t *a, pilot_t *p, const uint8_t d[8], uint32_t now);
/* Nastepna strona do nadania (8 bajtow); wolane przy kazdym EVENT_TX mastera. */
void actl_tx(actl_t *a, uint8_t out[8]);
bool actl_zywy(const actl_t *a, uint32_t now);
const char *actl_cmd_name(uint16_t cmd);
#endif
