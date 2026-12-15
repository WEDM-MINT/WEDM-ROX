/* strefy.h - strefy mocy i tetna oraz pamiec 5 minut do wykresu.
 * Wzor: licznik ESP32 (settings.c zones_default, ui.c zone/zbar/w_graph). Czysta logika, testy: testy/test_strefy.c. */
#ifndef STREFY_H
#define STREFY_H
#include <stdint.h>
#include <stdbool.h>

enum { STR_MOC = 0, STR_HR, STR_ZESTAWOW };
#define STR_MAX 7

typedef struct {
    uint8_t n;                  /* liczba stref */
    uint8_t b[STR_MAX + 1];     /* granice: moc w % FTP, tetno w % max; b[0] = poczatek paska, b[n] = koniec */
    uint32_t rgb[STR_MAX];      /* kolor strefy 0xRRGGBB */
} strefy_t;

typedef struct { uint16_t ftp, hr_max; } strefy_ust_t;
extern strefy_ust_t strefy_ust;              /* FTP i tetno maks. (domyslnie 200 W, 190 bpm) */

const strefy_t *strefy(int zestaw);
unsigned strefy_proc(int zestaw, int wart);  /* wartosc w % FTP albo % tetna maks. */
int strefa_nr(int zestaw, int wart);         /* 0..n-1 */
uint32_t strefa_rgb(int zestaw, int wart);

#define WYK_N 300                            /* 5 minut co 1 s */
typedef struct { int16_t pwr[WYK_N]; uint8_t hr[WYK_N]; uint16_t glowa, ile; } wykres_t;
void wykres_dodaj(wykres_t *w, int pwr, int hr);   /* brak danych: < 0 */
/* probka sprzed wiek sekund (0 = najnowsza); false = jeszcze jej nie ma */
bool wykres_probka(const wykres_t *w, int wiek, int *pwr, int *hr);
#endif
