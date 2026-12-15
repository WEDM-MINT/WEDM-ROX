/* ant_spd.h - dekoder strony ANT+ predkosci (typ 123). Czysta logika, bez
 * rejestrow: testowana na PC (testy.sh). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t t, n;          /* ostatni czas obrotu (1/1024 s) i licznik obrotow */
    bool have;              /* jest poprzednia probka do porownania */
    uint32_t t_move;        /* ms ostatniego nowego obrotu */
    uint32_t total;         /* obroty od wlaczenia */
    uint16_t kmh10;         /* predkosc km/h x10 */
    uint32_t per_ms;        /* czas ostatniego obrotu w ms */
    bool moving;            /* byl obrot w ostatnich 3 s - pierwszy obrot po postoju */
    uint16_t hv[8];         /* ostatnie predkosci z obrotow (km/h x10) ... */
    uint32_t ht[8];         /* i chwile odbioru (ms) - do sredniej z ostatniej sekundy */
    uint8_t hi;             /* nastepne miejsce w hv/ht */
} spd_t;

#define SPD_MAX_KMH10 1500u /* powyzej 150 km/h probka odrzucona (zaklocenie) */
/* co ile ms spada pokazywana predkosc, gdy nie ma obrotow (0 = przy kazdym odczycie) */
extern uint32_t spd_krok_spadku_ms;
/* pokazywana predkosc = srednia z obrotow z ostatnich spd_okno_sr_ms (0 = tylko ostatni obrot) */
extern uint32_t spd_okno_sr_ms;
#define SPD_MAX_PRZERWA_MS 63000u /* czas ANT+/CSC 16 bit po 1/1024 s zawija sie po 64 s; 1 s zapasu na opoznienie stron */

void spd_update(spd_t *s, const uint8_t d[8], uint32_t now_ms, uint32_t wheel_mm);
/* Predkosc do pokazania: ostatnia policzona trzymana przez okres + 800 ms (dwie zgubione strony),
 * potem najwyzej "obwod / (czas - 800 ms)", malejaco do 0,1 km/h. 0 dopiero, gdy czujnik
 * zglosi postoj (strona 5 albo nowy czas bez obrotu) albo po 60 s bez obrotu. */
uint16_t spd_shown(const spd_t *s, uint32_t now_ms, uint32_t wheel_mm);
/* Predkosc na ekran: krok `krok` (0,1 km/h; 5 = co 0,5 km/h) z progiem.
 * Wyswietlana liczba zmienia sie dopiero, gdy pomiar odejdzie od niej o pol kroku + `prog`, zeby przy rownej
 * jezdzie nie skakalo 24,5/25,0. Dlaczego: czas obrotu ANT+/CSC ma krok 1/1024 s = 0,1 km/h dopiero przy ok. 28 km/h
 * (50 km/h: 0,3; 100 km/h: 1,3), a pomiar SPD70W rozni sie miedzy obrotami o ok. 0,5 km/h.
 * Tylko ekran - dystans, srednia, maks. i FIT licza z pelnej dokladnosci. 0 (stoi) i brak (-1) od razu.
 * *pok = stan (ostatnio pokazana, -1 na start). krok < 2 = bez zaokraglania. */
int spd_ekran(int *pok, int v10, int krok, int prog);
/* Postoj z GPS: dla czujnikow, ktore nie zglaszaja postoju. Gdy GPS (fix) pokazuje mniej
 * niz gps_prog przez gps_ms, a predkosc z czujnika spadla juz ponizej czujnik_max (brak obrotow) -> 0.
 * gps10 = -1 bez fixu. Zwraca predkosc do uzycia. */
typedef struct { uint32_t t_wolno; bool wolno; } spd_gps_t;
int spd_gps_stoi(spd_gps_t *g, int v10, int gps10, uint32_t now_ms, int gps_prog, uint32_t gps_ms, int czujnik_max);
