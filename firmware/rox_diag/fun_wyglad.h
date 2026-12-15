/* fun_wyglad.h - jak funkcja krzyzowki wyglada na ekranie: ikona, dopisek, kolor ikony, male pola.
 * Czysta logika, testy na PC: testy/test_fun_wyglad.c. - pole z ikona bez
 * nazwy i jednostki, obok ikony tylko to, czego ikona nie powie ("3 s", "sr", "max"). Kolory na razie stale
 * (RGB 8 bit), potem z aplikacji telefonu. */
#ifndef FUN_WYGLAD_H
#define FUN_WYGLAD_H
#include <stdint.h>

typedef struct {
    const uint8_t *ikona;   /* ikony.h; NULL = brak ikony (wtedy nazwa z funkcje.c) */
    const char *dopisek;    /* "" albo krotki dopisek obok ikony */
    uint32_t rgb;           /* kolor ikony 0xRRGGBB */
} fun_wyglad_t;

fun_wyglad_t fun_wyglad(uint16_t id);
/* dwa male pola pod duza liczba: funkcje inne niz glowna, pasujace do niej (np. przy wysokosci temperatura) */
void fun_male(uint16_t id, uint16_t *a, uint16_t *b);
/* wariant 3: kolor calego wiersza krzyzowki = najczestszy NIESZARY kolor ikon jego funkcji
 * (remis: pierwszy w wierszu). Nie kolor wybranej funkcji - wtedy wiersz Status bywal czerwony jak alarm, a Predkosc
 * szara przez ekran Jazda. Sam szary -> szary. */
uint32_t fun_kolor_wiersza(const uint16_t *f, int n);
#endif
