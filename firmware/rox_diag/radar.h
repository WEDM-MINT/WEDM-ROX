/* radar.h - dekoder celow radaru rowerowego (samochody z tylu). Czysta logika, bez rejestrow
 * i bez SoftDevice: testowana na PC (testy/test_radar.c).
 *
 * Dwa transporty daja ta sama liste celow:
 *  - ANT+ Bike Radar (typ 40): strony 0x30 (cele 0-3) i 0x31 (cele 4-7), strona 0x01 (stan).
 *    Uklad bitow zgodny z publicznymi opisami.
 *  - BLE Garmin Varia (starszy format "1 + 3 x N"): PRZYPUSZCZENIE z forow, nie specyfikacja. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define RADAR_MAX 8
#define RADAR_STALE_MS 2000u        /* cele starsze niz tyle znikaja (radar nadaje ok. 8 razy na sekunde) */
#define RADAR_BLE_FAST_KMH 30u      /* HIPOTEZA: BLE nie podaje poziomu zagrozenia, od tej predkosci "szybko" */

/* poziom zagrozenia (ANT+): 0 brak, 1 pojazd zbliza sie, 2 zbliza sie szybko, 3 nieznany */
enum { RADAR_NONE = 0, RADAR_APPROACH = 1, RADAR_FAST = 2, RADAR_THREAT_UNKNOWN = 3 };
/* strona (ANT+): 0 brak/za rowerem, 1 prawa, 2 lewa, 3 nieznana */
enum { RADAR_SIDE_BEHIND = 0, RADAR_SIDE_RIGHT = 1, RADAR_SIDE_LEFT = 2, RADAR_SIDE_UNKNOWN = 3 };

typedef struct {
    uint8_t threat;         /* RADAR_NONE... */
    uint8_t side;
    uint8_t id;             /* numer celu z BLE (ANT+ go nie podaje, wtedy numer pozycji) */
    uint16_t dist_m;        /* odleglosc w metrach */
    uint16_t speed_kmh;     /* predkosc zblizania, km/h (ANT+: krok 3,04 m/s = ok. 11 km/h) */
} radar_target_t;

typedef struct {
    bool active;                        /* po starcie "tak", zmienia strona 0x01 */
    bool ble;                           /* ostatnie dane przyszly z BLE */
    radar_target_t t[RADAR_MAX];        /* ostatnio odebrane, w kolejnosci z radaru */
    uint32_t t_half[2];                 /* ms odbioru strony 0x30 / 0x31 (lub pakietu BLE w [0]) */
    bool have_half[2];
    uint8_t pg1[8];                     /* ostatnia strona 0x01 (do diagnostyki na sprzecie) */
    uint32_t n30, n31, n01, n_other, n_ble, n_ble_bad;
    uint8_t last_level, last_count;     /* do radar_alert */
} radar_t;

/* Widok do pokazania: tylko cele z poziomem != 0, od najblizszego. */
typedef struct {
    bool active;
    uint8_t n;
    uint8_t max_level;                  /* 0, 1 lub 2 (poziom 3 "nieznany" nie liczy sie) */
    uint16_t nearest_m;                 /* 0 gdy brak celow */
    radar_target_t t[RADAR_MAX];
} radar_view_t;

enum { RADAR_ALERT_NONE = 0, RADAR_ALERT_NEW = 1, RADAR_ALERT_LEVEL = 2 };

void radar_init(radar_t *r);
/* Strona ANT+ (8 bajtow). Zwraca true, gdy to strona radaru (0x01, 0x30, 0x31). */
bool radar_ant_rx(radar_t *r, const uint8_t d[8], uint32_t now_ms);
/* Pakiet BLE Garmin Varia w starszym formacie: bajt 0 licznik, potem po 3 bajty: id, odleglosc m, predkosc km/h.
 * Zwraca false dla pakietu o zlej dlugosci ((len - 1) niepodzielne przez 3 albo ponad 8 celow). */
bool radar_ble_rx(radar_t *r, const uint8_t *d, unsigned len, uint32_t now_ms);
void radar_view(const radar_t *r, uint32_t now_ms, radar_view_t *v);
/* Czy zagrozenie wymaga sygnalu: RADAR_ALERT_LEVEL gdy najwyzszy poziom wzrosl,
 * RADAR_ALERT_NEW gdy przybylo samochodow. Wolac co obieg petli z aktualnym widokiem. */
int radar_alert(radar_t *r, const radar_view_t *v);
/* Linia tekstowa do konsoli (bez "radar=" stanu transportu). Zwraca liczbe znakow. */
int radar_text(const radar_t *r, uint32_t now_ms, char *b, int n);

/* --- Ekran (wariant A) --- */
#define RADAR_STRIP_W 19u           /* pas przy LEWEJ krawedzi, cala wysokosc; reszta ekranu przesuwa sie o tyle w prawo */
#define RADAR_SIM_MS 10000u         /* "radar test": tyle trwa symulacja */
#define RADAR_C_GREEN  ((uint16_t)(0u << 11 | 52u << 5 | 4u))     /* brak aut: zielony (RGB565 panelu BGR: r w nizszych bitach) */
#define RADAR_C_ORANGE ((uint16_t)(0u << 11 | 38u << 5 | 31u))    /* zbliza sie */
#define RADAR_C_RED    ((uint16_t)(0u << 11 | 0u << 5 | 31u))     /* zbliza sie szybko */
#define RADAR_C_WHITE  ((uint16_t)0xFFFFu)
#define RADAR_C_BLACK  ((uint16_t)0u)

/* Polozenie auta (gorna krawedz bitmapy 19x19) wg odleglosci: y = 21 + 0,706 x m,
 * obciete tak, by auto zawsze miescilo sie na ekranie o wysokosci fb_h. */
int radar_car_y(unsigned dist_m, int fb_h);
/* Poziom koloru pasa: 0 brak aut (zielony), 1 zbliza sie (pomaranczowy), 2 szybko (czerwony). Poziom 3 "nieznany" = 1. */
uint8_t radar_strip_level(const radar_view_t *v);
/* Rysuje pas w x = 0..18 ekranu fb (RGB565, wiersz = stride pikseli, wysokosc fb_h). */
void radar_draw(uint16_t *fb, int stride, int fb_h, const radar_view_t *v);
/* Symulacja: n aut (<= 8) startuje z odleglosci d0[i] m i zbliza sie 4 m/s; elapsed_ms od startu; wypelnia r jak odbior ANT+. */
void radar_sim_fill(radar_t *r, unsigned n, const uint16_t *d0, uint32_t elapsed_ms, uint32_t now_ms);
