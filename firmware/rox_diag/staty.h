/* staty.h - statystyki jazdy: czas, dystans, srednie, maksima, podjazdy, okrazenia.
 * Czysta logika bez sprzetu, testy na PC: testy/test_staty.c. main.c wola staty_krok() raz na sekunde.
 *
 * Dlaczego: krzyzowka potrzebuje funkcji (srednie, maksima,
 * czas jazdy, okrazenia) - bez nich poziomy bylyby prawie puste. Wzor: licznik ESP32 (main/ride.c).
 * Zachowanie: auto-pauza, srednie kadencji i mocy bez zer.
 * Dodatkowo auto-start po ruszeniu (START dlugo prawie niepotrzebny). */
#ifndef STATY_H
#define STATY_H
#include <stdint.h>
#include <stdbool.h>

enum { ST_STOP = 0, ST_JAZDA, ST_AUTOPAUZA, ST_PAUZA };

#include "strojenie.h"   /* progi w jednym miejscu */
#define ST_V_START10   (SJ(START_V10))   /* km/h x10: od tej predkosci jazda (auto-start, koniec auto-pauzy) */
#define ST_V_PAUZA10   (SJ(PAUZA_V10))   /* ponizej przez ST_PAUZA_MS -> auto-pauza */
#define ST_PAUZA_MS    ((uint32_t)SJ(PAUZA_MS))
#define ST_HIST_M      3    /* histereza sumy podjazdow i zjazdow, m (szum barometru) */

typedef struct {               /* odczyty z czujnikow; brak = -1 (alt: alt_ok = false) */
    int v10;                   /* km/h x10 */
    int hr, pwr, cad;
    int alt; bool alt_ok;      /* m */
} staty_wej_t;

typedef struct {
    uint32_t czas_ms;          /* czas jazdy (bez pauz) */
    uint32_t dyst_mm;
    uint32_t hr_sum, hr_n, pwr_sum, pwr_n, cad_sum, cad_n;
    uint16_t hr_max, pwr_max, cad_max, v_max10;
} staty_odc_t;                 /* odcinek: cala jazda albo okrazenie */

typedef struct {
    uint8_t stan;              /* ST_* */
    bool auto_start, auto_pauza;
    uint32_t czas_calk_ms;     /* od startu, z pauzami */
    uint32_t wolno_ms;         /* jak dlugo ponizej ST_V_PAUZA10 */
    staty_odc_t jazda, okr;
    uint16_t okr_nr;           /* 1 = pierwsze okrazenie */
    uint16_t hr_min;
    uint64_t praca_mj;         /* praca, mJ (W x ms) */
    bool alt_bylo; int alt_ref, alt_max, alt_min;
    uint32_t podj_m, zjazd_m;
    int16_t pwr_hist[30];      /* moc z ostatnich 30 s (co krok, -1 = brak) - srednie 3/10/30 s */
    uint8_t pwr_i;
} staty_t;

void staty_init(staty_t *s);
/* krok co ok. 1 s; dt_ms = czas od poprzedniego */
void staty_krok(staty_t *s, const staty_wej_t *w, uint32_t dt_ms);
void staty_start_pauza(staty_t *s);   /* STOP -> jazda; jazda/auto-pauza -> PAUZA; PAUZA -> jazda */
void staty_okrazenie(staty_t *s);     /* nowe okrazenie (tylko gdy trening trwa) */
void staty_koniec(staty_t *s);        /* koniec jazdy: zeruje wszystko (zapis jazdy) */

/* wartosci pochodne; -1 = brak */
int staty_v_sr10(const staty_odc_t *o);    /* km/h x10 */
int staty_sr(uint32_t sum, uint32_t n);
int staty_pwr_okno(const staty_t *s, int sek);   /* srednia mocy z ostatnich sek (1..30) krokow, -1 = brak */
#endif
