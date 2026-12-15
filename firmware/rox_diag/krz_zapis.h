/* krz_zapis.h - uklad krzyzowki w pamieci nieulotnej. Czysta logika, testy na PC.
 * Po co: uklad z telefonu i wybor w kazdym poziomie
 * maja przetrwac wylaczenie. Zapis: naglowek (znacznik, rozmiar, CRC-32) + krz_t + zestaw.
 * Zly znacznik, inny rozmiar (nowa wersja programu zmienila krz_t), zle CRC albo uklad, ktorego nie da sie
 * narysowac (krz_blad) -> odczyt odrzucony, licznik startuje z ukladem domyslnym. */
#ifndef KRZ_ZAPIS_H
#define KRZ_ZAPIS_H
#include "krzyz.h"

#define KRZ_ZAP_SLOW ((12 + sizeof(krz_t) + 4 + 3) / 4)   /* rozmiar zapisu w slowach 32-bit */

/* zwraca liczbe slow do zapisu (bufor musi miec KRZ_ZAP_SLOW slow) */
int krz_spakuj(const krz_t *k, char zestaw, uint32_t *buf);
/* true = poprawny zapis; k i *zestaw ustawione, aktywny poziom = startowy */
bool krz_rozpakuj(const uint32_t *buf, krz_t *k, char *zestaw);
uint32_t krz_crc32(const void *d, int n);

/* Strona flash 4 kB = kilka miejsc na zapis po KRZ_ZAP_SLOW slow. Dlaczego: przy wlaczonym
 * radiu SoftDevice nie znajduje 85 ms na kasowanie strony (ANT slucha bez przerwy) - zapis slow dziala. Kazdy nowy
 * zapis idzie wiec do nastepnego wolnego miejsca, odczyt bierze ostatni poprawny; kasowanie tylko gdy strona pelna
 * (przy wlaczaniu przed radiem, przy wylaczaniu po radiu). */
/* Dodatki za ukladem: FTP i tetno maks. (strefy na ekranie Trening) w wolnych bajtach na koncu
 * zapisu - poza CRC, z wlasnym bajtem kontrolnym. Dlaczego tak: nowe pole w krz_t zmieniloby rozmiar zapisu i licznik
 * odrzucilby uklad zapisany z telefonu. Stary zapis ma tam 0xFF -> krz_dodatki_czytaj zwraca false (wartosci domyslne). */
void krz_dodatki_wpisz(uint32_t *buf, uint16_t ftp, uint8_t hr_max);
bool krz_dodatki_czytaj(const uint32_t *buf, uint16_t *ftp, uint8_t *hr_max);
/* widok ekranu Baterie w ostatnim wolnym bajcie zapisu: 0xFF (stary zapis / domyslnie) = siatka,
 * 'L' = lista przewijana (opcja z aplikacji telefonu). */
enum { KRZ_BAT_SIATKA = 0, KRZ_BAT_LISTA = 1 };
void krz_opcja_baterie_wpisz(uint32_t *buf, int widok);
int  krz_opcja_baterie_czytaj(const uint32_t *buf);

#define KRZ_STRONA_SLOW 1024
#define KRZ_MIEJSC (KRZ_STRONA_SLOW / (int)KRZ_ZAP_SLOW)
int krz_strona_czytaj(const uint32_t *str, krz_t *k, char *zestaw);   /* miejsce ostatniego poprawnego zapisu, -1 brak */
int krz_strona_wolne(const uint32_t *str);                            /* pierwsze wolne miejsce za ostatnim zajetym, -1 pelna */
#endif
