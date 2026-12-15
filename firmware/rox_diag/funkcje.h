/* funkcje.h - funkcje (pola danych) do krzyzowki: nazwa, jednostka i wartosc jako tekst.
 * Czysta logika, testy na PC: testy/test_krzyz.c.
 *
 * Numery funkcji sa stale, zeby ten sam
 * numer znaczyl to samo w liczniku, aplikacji telefonu i plikach FIT. Wlasne funkcje od 1000 (README tam).
 * Tu sa tylko funkcje, ktore licznik dzis umie policzyc; reszte z FUNKCJE.csv dopisuje sie w miare postepu. */
#ifndef FUNKCJE_H
#define FUNKCJE_H
#include <stdint.h>
#include <stdbool.h>
#include "staty.h"

/* wlasne ekrany (rysuje je main.c tak jak dotychczasowe strony) */
enum { FUN_EKRAN_JAZDA = 1001, FUN_EKRAN_CZUJNIKI = 1002, FUN_EKRAN_WYSOKOSC = 1003, FUN_EKRAN_GPS = 1004, FUN_EKRAN_TRENING = 1005 };

typedef struct {                /* odczyty dla funkcji; brak = -1 albo flaga ok = false */
    const staty_t *st;
    int v10, hr, pwr, cad;      /* biezace */
    int prawa;                  /* udzial prawej nogi w %, -1 = miernik nie podaje */
    int alt; bool alt_ok;       /* m */
    int hpa10;                  /* cisnienie x10 */
    int temp10; bool temp_ok;
    int bat;                    /* % baterii licznika */
    int sat_u, sat_v;           /* satelity uzyte / widoczne */
    int godz, min, sek; bool zegar_ok;
} fun_dane_t;

typedef struct { uint16_t id; const char *nazwa; const char *jedn; } fun_opis_t;

const fun_opis_t *fun_opis(uint16_t id);
const fun_opis_t *fun_nty(int i);                  /* i-ta znana funkcja, NULL za koncem */          /* NULL = nieznana */
bool fun_ekran(uint16_t id);                        /* wlasny ekran 1000..1999; od 2000 wlasne pola */
/* wartosc jako tekst do duzej czcionki (cyfry i znaki.: / %); false = brak danych, w b jest "--" */
bool fun_wartosc(uint16_t id, const fun_dane_t *d, char *b, int n);
#endif
