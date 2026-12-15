/* ant_pwr.h - miernik mocy ANT+ (typ 11): strony 0x10, 0x11, 0x12, 0x13. Czysta logika
 * bez rejestrow, testowana na PC. Strona 0x10; 0x11/0x12 - wg
 * specyfikacji ANT+. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define PWR_NONE 0xFFu      /* pole "brak" w kadencji, skutecznosci, gladkosci */

typedef struct {
    /* strona 0x10 (moc standardowa) */
    bool have10;
    uint8_t ev10, rep10;
    uint16_t acc10;
    uint16_t avg10;         /* srednia moc ze zdarzen = delta mocy skumulowanej / delta zdarzen */
    /* strony 0x11 / 0x12 (moment kola / korby) */
    bool haveT;
    uint8_t pageT, evT, repT;
    uint16_t perT, accT;
    /* wyniki */
    uint16_t watts;         /* moc W; 0 = brak pedalowania */
    uint16_t inst_w;        /* moc chwilowa z bajtow 6-7 strony 0x10 (0xFFFF = brak) */
    uint16_t cad;           /* kadencja z miernika, obr/min; 0 = brak */
    int8_t right_pct;       /* udzial prawej nogi 0-100, -1 = miernik nie podaje */
    uint8_t lte, rte, lps, rps;   /* skutecznosc i gladkosc L/P w % (strona 0x13), PWR_NONE = brak */
    uint32_t pages;         /* licznik odebranych stron mocy */
} pwr_t;

#define PWR_MAX_W 2000u     /* odczyt >= 2000 W odrzucony (zostaje poprzedni) */

void pwr_init(pwr_t *p);
/* d: 8 bajtow strony; wolac dla kazdej wiadomosci kanalu mocy */
void pwr_update(pwr_t *p, const uint8_t d[8]);
