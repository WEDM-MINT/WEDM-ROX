/* ant_cad.h - kadencja z czujnika ANT+ (typ 122) i polowa kadencyjna czujnika
 * predkosc+kadencja (typ 121). Czysta logika bez rejestrow, testowana na PC
 * (testy.sh). */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t t, n;          /* ostatni czas zdarzenia (1/1024 s) i licznik obrotow korby */
    bool have;              /* jest probka bazowa */
    uint8_t cnt;            /* wiadomosci od ostatniego liczenia */
    uint8_t every;          /* liczenie co N wiadomosci: 4 = czujnik 122 (ok. 1 s), 1 = czujnik 121 */
    bool gap_check;         /* czujnik 121: przerwa >= 4 s w czasie zdarzen = nowa baza, bez liczenia */
    uint16_t rpm;           /* kadencja po filtrze, obr/min; 0 = stoi */
    uint32_t total;         /* obroty korby od wlaczenia */
    /* filtr odrzucajacy skoki */
    uint8_t f_rej, f_zero;
    int32_t f_prev;         /* poprzednia przyjeta wartosc, CAD_NONE = brak */
} cad_t;

#define CAD_NONE (-1000)
#define CAD_MAX_RPM 254u

/* every: 4 dla typu 122, 1 dla typu 121. Wolac tez po utracie czujnika (kasuje baze). */
void cad_init(cad_t *c, uint8_t every, bool gap_check);
/* t, n: czas zdarzenia i licznik obrotow korby z jednej wiadomosci (122: bajty 4-7, 121: bajty 0-3) */
void cad_update(cad_t *c, uint16_t t, uint16_t n);
