/* rox_font.h - maly renderer czcionek ROX. Bez zaleznosci od sprzetu.
 * Czcionka = wskaznik na jej poczatek w bloku danych (flash, RAM albo QSPI mapowany).
 * Format: patrz gen_rox.py. Rysuje do bufora RGB565 (uint16), miesza 4 poziomy alfa z tlem w buforze.
 * Kolejnosc kanalow (RGB/BGR) bez znaczenia: mieszanie idzie po polach 5-6-5 osobno. */
#ifndef ROX_FONT_H
#define ROX_FONT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* rysuje tekst UTF-8; baseline_y = linia bazowa (dol cyfr/wielkich liter); zwraca x za ostatnim znakiem.
 * fb = bufor uint16, szerokosc fb_w (stride), wysokosc fb_h; wszystko poza buforem jest obcinane.
 * Nieznany znak jest pomijany. Znak 0xC2 0xB0 = stopien. */
int rf_draw(uint16_t *fb, int fb_w, int fb_h, const uint8_t *font, int x, int baseline_y, const char *utf8, uint16_t fg);

/* szerokosc tekstu w px (suma przesuwow, ostatni znak z odstepem) */
int rf_width(const uint8_t *font, const char *utf8);

int rf_size(const uint8_t *font);     /* wysokosc cyfry */
int rf_ascent(const uint8_t *font);   /* px nad linia bazowa */
int rf_descent(const uint8_t *font);  /* px pod linia bazowa */

#ifdef __cplusplus
}
#endif
#endif
