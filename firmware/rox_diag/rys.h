/* rys.h - rysowanie dla ekranow dodatkow: modul nie widzi bufora ekranu ani fontow, a podglad na PC
 * (firmware/makiety/dod_podglad.c) podstawia to samo. Ekran 128 x 160; pasek krzyzowki zajmuje y 0..17 - rysowac od y 19.
 * y tekstu = linia bazowa. Kolory 0xRRGGBB. Zasady wygladu: liczby do prawej, ikona zamiast nazwy i jednostki. */
#ifndef RYS_H
#define RYS_H
#include <stdint.h>
enum { RYS_13 = 0, RYS_20, RYS_40, RYS_80 };              /* wysokosc kroju w px; 40 i 80 maja tylko cyfry i:. - % */
void rys_prost(int x, int y, int w, int h, uint32_t rgb);
int  rys_szer(int kroj, const char *t);
void rys_tekst(int kroj, int x, int y, const char *t, uint32_t rgb);
void rys_prawo(int kroj, int x_prawa, int y, const char *t, uint32_t rgb);
void rys_srodek(int kroj, int y, const char *t, uint32_t rgb);
void rys_ikona(const uint8_t *ik, int cx, int cy, uint32_t rgb);   /* srodek ikony */
#define RYS_BIA 0xFFFFFFu
#define RYS_SZA 0x909090u
#define RYS_CIE 0x303030u
#define RYS_CZE 0xE63232u
#define RYS_ZOL 0xFFD200u
#define RYS_ZIE 0x3CDC5Au
#define RYS_NIE 0x3CAAFFu
#define RYS_TUR 0x28DCD2u
#define RYS_POM 0xFF8C1Eu
#endif
