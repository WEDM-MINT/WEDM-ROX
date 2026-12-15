/* jasnosc.h - automatyczna jasnosc podswietlenia z LTR-390:
 * - czujnik: GAIN 6x, 18 bit, 200 ms; F = surowe/10
 * - filtr: F += (x - F)/2 przy kazdym pomiarze
 * - krzywa: % = 100*(0,0003F + 0,0254) dla F < 2000, 100*(0,00005F + 0,4907) wyzej,
 *   + przesuniecie z ustawien (-40..+50), obciecie 3..100; przy F = 2000 krzywa ma
 *   uskok 62 -> 59 %, celowo
 * - dochodzenie do celu krokiem 1 % co 10 ms (jasnosc >= 26 %) albo 30 ms (ponizej). */
#ifndef JASNOSC_H
#define JASNOSC_H
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int32_t f;          /* przefiltrowane surowe/10 */
    bool have;
    int cel;            /* % z krzywej */
    int jas;            /* % ustawione */
    int przes;          /* przesuniecie z ustawien, % */
    uint32_t t_krok;
} jas_t;

int  jas_krzywa(int32_t f, int przes);           /* F -> % (3..100) */
void jas_pomiar(jas_t *s, uint32_t surowe);      /* nowy pomiar czujnika (co ok. 1 s) */
bool jas_krok(jas_t *s, uint32_t now_ms);        /* wolac czesto; true gdy jasnosc zmieniona (s->jas) */
#endif
