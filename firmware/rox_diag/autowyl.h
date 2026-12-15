/* autowyl.h - samoczynne wylaczenie nieuzywanego licznika. Czysta logika, testy: testy/test_autowyl.c.
 * Nieuzywany, ale pozostawiony wlaczony licznik ma sie sam wylaczyc po kilku minutach.
 * Ustalenia:
 *  - liczy sie tylko trening zatrzymany (ST_STOP). Pauza NIE: jazda jest tylko w RAM, wylaczenie w pauzie by ja skasowalo;
 *  - aktywnosc = ruch z akcelerometru, kazdy przycisk (takze pilot), polecenie z konsoli (praca z PC przez BLE);
 *  - z kablem USB nie wylacza (ladowanie, praca przy biurku); bez dzialajacego akcelerometru tez nie (nie wiadomo, czy lezy);
 *  - ostatnie 30 s: komunikat z odliczaniem, dowolny przycisk albo ruch odwoluje.
 *  USPIENIE zamiast wylaczenia:
 *  - trening w pauzie (reczna albo auto) i 5 min bez ruchu -> uspienie: trening zostaje w RAM, po podniesieniu jedzie sie dalej;
 *  - trening zatrzymany, ale kabel USB (biurko, ladowanie) -> uspienie zamiast wylaczenia (konsola USB i nadzor ladowania dzialaja);
 *  - uspienie = ekran i podswietlenie wylaczone, GPS bez zasilania; radio i procesor dzialaja (main.c uspij/obudz).
 *  - budzi: ruch (podniesienie), przycisk (pierwsze nacisniecie tylko budzi), polecenie konsoli, wlozenie/wyjecie kabla,
 *    jazda (predkosc z czujnika, np. trenazer), alarm wypadku. */
#ifndef AUTOWYL_H
#define AUTOWYL_H
#include <stdint.h>
#include <stdbool.h>

#include "strojenie.h"
#define AW_DOMYSLNIE_MS ((uint32_t)SJ(AUTOWYL_S) * 1000u)   /* strojenie, fabr. 5 min */
#define AW_PRZYC_MS ((uint32_t)SJ(PRZYC_S) * 1000u)   /* przyciemnienie na minute przed */
#define AW_OSTRZ_MS     30000u               /* nieuzywane */
/* samowylaczenie tylko gdy licznik nie jest poruszany ... czas liczony od ostatniego
 * ruchu i 5 min w pelnym spoczynku - rower zaparkowany, mozna uspic, a po kolejnych 5 min wylaczyc. Przyciskanie to
 * uzywanie, liczymy od nowa. Teraz, niezaleznie od stanu treningu (STOP, pauza) i kabla:
 *  - kazdy drobny ruch (czuly prog, np. pauza na przejezdzie kolejowym) albo przycisk zeruje odliczanie;
 *  - SJ(AUTOWYL_S) pelnego spoczynku -> uspienie; dalsze SJ(WYLACZ_S) spoczynku -> wylaczenie
 *    (trening zapisany we flash i wraca jako pauza; z kablem "wylaczony przy kablu");
 *  - budzi z uspienia tylko mocniejszy ruch (podniesienie), przycisk, konsola, jazda;
 *  - bez ostrzezenia - uspienie jest odwracalne, a ekran i tak gasnie plynnie po przyciemnieniu.
 * Opis wyzej jest historyczny. */

enum { AW_NIC = 0, AW_OSTRZEZ, AW_WYLACZ, AW_USPIJ };
enum { AW_TR_STOP = 0, AW_TR_PAUZA, AW_TR_JAZDA };   /* stan treningu (z staty.stan) */

typedef struct {
    uint32_t czas_ms;      /* po tylu ms bezczynnosci wylacza; 0 = funkcja wylaczona */
    uint32_t t_akt;        /* ostatnia aktywnosc */
    uint32_t wyl_ms;       /* po uspieniu jeszcze tyle spoczynku do wylaczenia; 0 = nie wylacza */
} aw_t;

typedef struct {
    uint8_t trening;       /* AW_TR_*; ST_AUTOPAUZA i ST_PAUZA = AW_TR_PAUZA */
    bool usb;              /* kabel USB (VBUS) */
    bool akc_ok;           /* akcelerometr dziala */
    bool ruch;             /* akc_ruch() - ruch w ostatnich 3 s (czuly: zeruje odliczanie) */
    bool budz;             /* akc_budz() - podniesienie (budzi z uspienia) */
} aw_wej_t;

void aw_init(aw_t *a, uint32_t now);
void aw_aktywnosc(aw_t *a, uint32_t now);                    /* przycisk, pilot, polecenie konsoli */
int aw_krok(aw_t *a, const aw_wej_t *w, uint32_t now);       /* AW_*; wolac co ok. 1 s (AW_USPIJ powtarza, dopoki bez ruchu) */
bool aw_przyciemnij(const aw_t *a, uint32_t now);   /* ostatnia minuta przed uspieniem/wylaczeniem */
bool aw_budz(const aw_wej_t *w);                             /* uspiony licznik ma sie obudzic (ruch, jazda) */
uint32_t aw_zostalo_s(const aw_t *a, uint32_t now);          /* sekundy do wylaczenia (do komunikatu) */
#endif
