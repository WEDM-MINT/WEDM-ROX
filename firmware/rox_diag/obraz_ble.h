/* obraz_ble.h - odbior obrazu programu (kabel i BLE) do banku we flash (bank).
 * Czysta logika, testy na PC: testy/test_obraz_ble.c.
 * Po co bank: caly obraz czekal w RAM na sprawdzenie CRC, wiec bufor 140 KB zabieral prawie cala pamiec i ograniczal
 * wielkosc programu. Teraz bajty ida przez maly pierscien do wolnej czesci flash, a stary program jest kasowany
 * dopiero, gdy CRC banku sie zgadza (flash_and_reset w konsola.c).
 * BLE: polecenie "bwgraj DLUGOSC CRC", zapisy 0x31 [przesuniecie u32 LE][dane] do 6c1f0002 po kolei, na koniec "bwgraj koniec".
 * Kawalek spoza kolejnosci albo bez miejsca w pierscieniu jest odrzucany (PC wysyla od miejsca z "bwgraj stan"). */
#ifndef OBRAZ_BLE_H
#define OBRAZ_BLE_H
#include <stdint.h>
#include <stdbool.h>

#define OBRAZ_BLOK 1024u            /* zapis do flash po 1 kB (tyle bierze pamiec.c), zawsze w jednej stronie */
#define OBRAZ_STRONA 4096u

typedef struct {
    uint8_t *pier; uint32_t pier_n; /* pierscien w RAM, wyrownany do 4, dlugosc = wielokrotnosc OBRAZ_BLOK */
    uint32_t max;                   /* najdluzszy obraz (wielkosc banku) */
    uint32_t len, crc, got;         /* oczekiwana dlugosc i CRC-32, przyjete bajty */
    uint32_t zap;                   /* bajty zapisane juz we flash */
    uint32_t zle;                   /* kawalki odrzucone (zla kolejnosc, za dlugie, brak miejsca) */
    bool aktywny;
} obraz_t;

bool obraz_start(obraz_t *o, uint32_t len, uint32_t crc);              /* false = dlugosc poza bankiem */
uint32_t obraz_bajty(obraz_t *o, const uint8_t *d, uint32_t n);        /* kabel: ile bajtow przyjal */
uint32_t obraz_wolne(const obraz_t *o);                                /* miejsce w pierscieniu (i do konca obrazu) */
bool obraz_kawalek(obraz_t *o, const uint8_t *d, uint32_t n);          /* BLE: d = [przesuniecie u32 LE][dane] */
/* Nastepny blok do zapisania: liczba bajtow (wielokrotnosc 4, koniec obrazu dopelniony 0xFF) albo 0. Miejsce = bank + o->zap. */
uint32_t obraz_blok(obraz_t *o, const uint8_t **d);
void obraz_zapisane(obraz_t *o, uint32_t n);
/* 0 = komplet i CRC banku zgodne; 1 = niepelny; 2 = zle CRC; 3 = przyjety, ale zapis do flash jeszcze trwa */
int obraz_koniec(obraz_t *o, const uint8_t *bank, uint32_t (*crc32)(const uint8_t *, uint32_t));
/* Pierwszy czysty (same 0xFF) ciag stron na obraz dlugosci len; -1 = nie ma, trzeba kasowac. Wynik: przesuniecie w banku. */
int32_t obraz_miejsce(const uint8_t *bank, uint32_t bank_n, uint32_t len);
bool obraz_strona_czysta(const uint8_t *s);
#endif
