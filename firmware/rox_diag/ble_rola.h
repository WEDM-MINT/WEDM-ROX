/* ble_rola.h - wybor roli (rodzaju polaczenia) dla reklamy BLE. Czysta logika, testy: testy/test_ble_rola.c.
 * Kadencja ma ten sam adres co miernik mocy (gdy jest na liscie, kadencja idzie z niego), a rola
 * "kadencja" byla sprawdzana pierwsza, wiec licznik laczyl miernik jako CSC (0x1816), nie znajdowal
 * uslugi, rozlaczal i tak w kolko. Teraz taka rola laczy jako CPS. */
#pragma once
#include <stdbool.h>
#include "czujnik.h"

enum { ROLA_NIC = 0, ROLA_HR, ROLA_CSC, ROLA_CPS, ROLA_REMOTE };    /* rodzaj polaczenia (= CT_* w ble_cen.c) */

typedef struct {
    bool otwarta;          /* rola chce BLE i nie ma jeszcze polaczenia */
    bool ma_adres;         /* zapamietany adres (lista "Dodane" albo "ble polacz") */
    bool adres_zgodny;     /* i to jest adres tej reklamy */
} rola_wej_t;

/* w[CZJ_N] = stan rol, mask = uslugi z reklamy (ADV_*). Zwraca rodzaj polaczenia albo ROLA_NIC. */
int rola_wybierz(const rola_wej_t *w, unsigned mask);
