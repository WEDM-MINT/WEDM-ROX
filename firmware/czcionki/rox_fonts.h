/* AUTOGENEROWANE przez gen_rox.py Czcionki ROX (jeden blok bajtow, bez wskaznikow). */
#ifndef ROX_FONTS_H
#define ROX_FONTS_H
#include <stdint.h>
#include "rox_font.h"

#define ROX_FONTS_SIZE 22139
extern const uint8_t rox_fonts_data[ROX_FONTS_SIZE];

/* Offsety czcionek w bloku. Po przeniesieniu bloku do QSPI: base = adres_qspi + offset. */
#define ROXF_BIG60_OFF 0   /* wysokosc cyfry 60 px */
#define ROXF_BIG40_OFF 3628   /* wysokosc cyfry 40 px */
#define ROXF_BIG80_OFF 7020   /* wysokosc cyfry 80 px */
#define ROXF_MID20_OFF 10940   /* wysokosc cyfry 20 px */
#define ROXF_SMALL13_OFF 18088   /* wysokosc cyfry 13 px */

/* wskaznik czcionki gdy blok jest w pamieci adresowalnej (flash lub QSPI mapowany) */
#define ROXF_BIG60(base) ((base) + ROXF_BIG60_OFF)
#define ROXF_BIG40(base) ((base) + ROXF_BIG40_OFF)
#define ROXF_BIG80(base) ((base) + ROXF_BIG80_OFF)
#define ROXF_MID20(base) ((base) + ROXF_MID20_OFF)
#define ROXF_SMALL13(base) ((base) + ROXF_SMALL13_OFF)

#endif
