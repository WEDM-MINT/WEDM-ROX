/* ikona.h - rysowanie wygladzonych ikon 2bpp (z firmware/ikony/gen_ikony.py, ikony.h) do bufora ekranu RGB565
 * (format panelu BGR jak BGR() w main.c). piktogramy zamiast napisow. */
#pragma once
#include <stdint.h>
uint16_t ikona_mieszaj(uint16_t tlo, uint16_t kol, int a);      /* a = 0..3 (alfa) */
/* ico = {szer, wys, 2, dane}: wiersze MSB-first, dopelnione do bajtu. Poza ekranem obcina. Zwraca szerokosc. */
int ikona_rysuj(uint16_t *fb, int W, int H, const uint8_t *ico, int x, int y, uint16_t kol);
/* Bateria (ico_BATERIA 28x16) z poziomem: obrys kolorem kol, wypelnienie wnetrza (x 3..22, y 3..12) kolorem wyp
 * proporcjonalnie do pct (0..100; < 0 = nieznany, samo puste wnetrze). */
void ikona_bateria(uint16_t *fb, int W, int H, int x, int y, int pct, uint16_t kol, uint16_t wyp);
/* Znak ladowania na srodku baterii narysowanej w (x, y): czarna obwodka, potem blyskawica kolorem kol. */
void ikona_ladowanie(uint16_t *fb, int W, int H, int x, int y, uint16_t kol);
