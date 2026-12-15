/* akcel.h - logika akcelerometru (bez sprzetu, testowana na PC: testy/test_akcel.c).
 *  akcelerometr LIS3DH/LIS2DH12 @0x19 (WHO_AM_I 0x33), zakres +-8 g.
 * Funkcje: pochylenie, wykrywanie ruchu, wykrywanie wypadku.
 *  wypadek:
 * uzbrojenie przy predkosci >= 2,2 km/h, uderzenie = filtr (|a| - f)/2 >= 12 g, potem od 4. do 10. s po uderzeniu
 * liczymy sekundy z predkoscia < 2,2 km/h; >= 3 takie sekundy = alarm, mniej = jedzie dalej (dziura). Roznica:
 * nieznana predkosc po uderzeniu liczy sie jako "wolno". */
#ifndef AKCEL_H
#define AKCEL_H
#include <stdint.h>
#include <stdbool.h>

enum { AKC_SPOKOJ = 0, AKC_UDERZENIE = 1, AKC_ALARM = 2 };

typedef struct {
    int16_t x, y, z;            /* ostatni pomiar, mg */
    int16_t px, py, pz;         /* poprzedni pomiar */
    int32_t a;                  /* modul wektora, mg */
    int32_t a_max;              /* najwiekszy modul od zerowania */
    int16_t rx, ry, rz;         /* wektor odniesienia (polozenie "zero") */
    bool ref;                   /* jest odniesienie */
    bool have;                  /* byl choc jeden pomiar */
    uint32_t t_ruch;            /* ostatnia chwila ruchu, ms */
    uint32_t t_uderz;           /* chwila uderzenia, ms */
    uint8_t stan;               /* AKC_* */
    uint16_t prog_ruch;         /* mg zmiany miedzy probkami = ruch (domyslnie 60) */
    uint16_t prog_uderz;        /* mg modulu = uderzenie (domyslnie 12000) */
    int32_t filt;               /* filtr modulu: f += (|a| - f) / 2, mg */
    uint8_t sek;                /* ostatnia policzona sekunda po uderzeniu */
    uint8_t wolne;              /* sekundy 4..10 z predkoscia < prog_stoi */
    int32_t szczyt;             /* najwiekszy filtr w tym zdarzeniu, mg */
    struct { uint32_t t; uint16_t szczyt; int16_t v10; uint8_t wolne, wynik; } dz[6];   /* dziennik: wynik 0 trwa, 1 dziura, 2 alarm */
    uint8_t dz_n;
    /* budzenie dopiero po podniesieniu
     * albo przechyleniu - polozenie odchylone od spoczynku o prog_budz mg przez budz_probek probek z rzedu (stukniecie
     * daje krotki pik i wraca, nie budzi). Spoczynek b* idzie za polozeniem powoli (ok. 1,3 s). */
    int32_t bx, by, bz;         /* spoczynek x64 */
    uint16_t prog_budz;         /* mg (domyslnie 250, ok. 15 st. przechylenia) */
    uint8_t budz_probek;        /* probek z rzedu (domyslnie 15 = 0,3 s przy 50 Hz) */
    uint8_t budz_lic;
    uint32_t t_budz;            /* chwila wykrycia podniesienia */               /* liczba wpisow (kolejne nadpisuja najstarszy) */
    /* uderzenie liczy sie tylko w jezdzie - odlozenie licznika na stol dawalo 4,6 g i alarm */
    int16_t v10;                /* biezaca predkosc w 0,1 km/h, -1 = nieznana (akc_predkosc) */
    uint32_t t_jazda;           /* ostatnia chwila z predkoscia >= prog_jazda, ms (0 = nigdy) */
    uint16_t prog_jazda;        /* 0,1 km/h: od tej predkosci rower "jedzie" (domyslnie 22 = 2,2 km/h) */
    uint16_t prog_stoi;         /* 0,1 km/h: ponizej rower "stoi" po uderzeniu (domyslnie 22) */
} akc_t;

void akc_init(akc_t *s);
void akc_update(akc_t *s, int16_t x, int16_t y, int16_t z, uint32_t now_ms);
bool akc_ruch(const akc_t *s, uint32_t now_ms);          /* ruch w ostatnich 3 s (czuly - trzyma licznik wlaczony) */
bool akc_budz(const akc_t *s, uint32_t now_ms);          /* podniesienie/przechylenie w ostatnich 2 s (budzi) */
int  akc_pochylenie10(const akc_t *s);                   /* kat od polozenia "zero" w 0,1 stopnia (bez odniesienia: od pionu osi z) */
void akc_zeruj(akc_t *s);                                /* biezace polozenie = zero, kasuje a_max */
void akc_kasuj_alarm(akc_t *s);
int  akc_dziennik(const akc_t *s, char *b, int n, uint32_t now_ms);   /* ostatnie uderzenia */
void akc_predkosc(akc_t *s, int v10, uint32_t now_ms);   /* predkosc z czujnika/GPS, -1 = brak */
int  akc_atan2_10(int32_t y, int32_t x);                 /* atan2 w 0,1 stopnia, -1800..1800 */
uint32_t akc_isqrt(uint64_t v);
#endif
