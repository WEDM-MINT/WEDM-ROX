/* spd_wlasny.h - odbior WLASNEGO protokolu BLE czujnika predkosci SPD70W (charakterystyka 0xFF70 w usludze CSC 0x1816).
 *  Opis ramek: CZUJNIK_SPD70 gałąź z28-predkosc (CZUJNIK_SPD70).
 * Dlaczego: czujnik liczy predkosc sam i podaje ja gotowa (okres obrotu w 1/1024 s), wiec licznik tylko ja
 * pokazuje - bez wlasnej sredniej, bez spadku i bez progow postoju. Standardowe CSC 0x2A5B
 * zostaje dla telefonu i dla czujnikow, ktore 0xFF70 nie maja.
 * Czysta logika bez sprzetu, testy: testy/test_spd_wlasny.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define SPDW_UUID        0xFF70u
#define SPDW_CISZA_MS    5000u     /* brak wiadomosci dluzej = brak danych (zerwane polaczenie), nie postoj */

typedef struct {
    bool jest;                     /* odebrano wiadomosc 1 */
    bool jedzie, start;            /* bit 4 i bit 5 bajtu 0 (start = jeszcze przed 1. pelnym obrotem) */
    uint16_t okres;                /* okres obrotu w 1/1024 s, 0 = stoi */
    uint32_t obroty;               /* laczna liczba obrotow z wiadomosci 1 */
    uint16_t t_zdarz;              /* czas ostatniego zdarzenia (obrot, start, stop) */
    uint8_t nr;                    /* numer kolejny ostatniej wiadomosci 1 */
    uint32_t t_rx;                 /* ms odbioru ostatniej wiadomosci 1 */
    uint32_t w1, w1_zg, w1_zle;    /* wiadomosci 1: odebrane, zgubione (luka w numerach), odrzucone (zla dlugosc/rodzaj) */
    bool jest_p;                   /* byla paczka obrotow */
    uint32_t p_ost;                /* numer ostatniego obrotu z ostatniej paczki */
    uint16_t p_t, p_odstep;        /* jego czas i ostatni odstep (0xFFFF = nieznany) */
    uint32_t p_n, p_obr, p_zg, p_zle, p_powt, p_restart;   /* paczki: odebrane, obroty odebrane, obroty zgubione, odrzucone, powtorzone, wznowienia numeracji */
} spdw_t;

enum { SPDW_ZLA = 0, SPDW_PREDKOSC = 1, SPDW_PACZKA = 2 };

void spdw_init(spdw_t *s);
/* Jedna wiadomosc z powiadomienia 0xFF70. Zwraca SPDW_*: ZLA = odrzucona (za krotka, zly rodzaj, n poza 1-7). */
int spdw_wiad(spdw_t *s, const uint8_t *d, uint16_t len, uint32_t now_ms);
/* km/h x10 do pokazania: -1 = brak danych (nic nie odebrano albo cisza > 5 s), 0 = stoi (flaga "jedzie" = 0 albo okres 0) */
int spdw_speed10(const spdw_t *s, uint32_t now_ms, uint32_t wheel_mm);
bool spdw_zywy(const spdw_t *s, uint32_t now_ms);
/* Wybor charakterystyki po odkryciu uslugi: 0 = nic, 1 = standardowa 0x2A5B, 2 = wlasna 0xFF70 (ma pierwszenstwo) */
int spdw_wybierz(bool jest_2a5b, bool jest_ff70);
int spdw_status(const spdw_t *s, uint32_t now_ms, char *b, int n);   /* tekst do "ble stan" */
