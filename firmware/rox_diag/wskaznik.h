/* wskaznik.h - wskaznik krzyzowki w pasku u gory. Czysta logika, testy: testy/test_wskaznik.c.
 * Wskaznik krzyzowki: 5 poziomych paskow = wiersze
 * krzyzowki, srodkowy = biezacy (wyzszy, jasny), sasiednie przygaszone, skrajne bardziej. Prostokaciki = funkcje
 * wiersza. Wybrana funkcja stoi zawsze na srodku (cx), pasek przesuwa sie pod nia jak suwak. Wiersze i funkcje
 * BEZ zawijania (puste miejsce = brzeg). */
#ifndef WSKAZNIK_H
#define WSKAZNIK_H
#include <stdint.h>
#include <stdbool.h>
#include "krzyz.h"

#define WSK_KROK 7          /* prostokacik 5 px + 2 px odstepu */
#define WSK_PW 5
#define WSK_MAX 64

typedef struct {
    int16_t x, y;
    uint8_t w, h;
    uint8_t odl;            /* odleglosc wiersza od srodka: 0, 1, 2 */
    bool wyb;               /* zapamietana (wybrana) funkcja tego wiersza */
    uint16_t fun;           /* numer funkcji (do koloru ikony) */
    uint8_t wiersz;         /* numer wiersza krzyzowki (wariant kolorow 3 - kolor wiersza) */
} wsk_prost_t;

/* Liczy prostokaciki dla okna [x0, x1) z wybrana funkcja na srodku cx; y0 = gora pierwszego paska.
 * Zwraca liczbe prostokatow (najwyzej max). Gdy wierszy mniej niz 5, kazdy wiersz jest pokazany raz. */
int wsk_licz(const krz_t *k, int x0, int x1, int cx, int y0, wsk_prost_t *out, int max);
#endif
