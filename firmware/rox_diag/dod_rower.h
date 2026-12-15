/* dod_rower.h - przebieg kazdego roweru osobno i przypomnienie o serwisie.
 * Po co: jeden licznik bywa przekladany miedzy rowerami, a przebieg ma byc osobny. Rower = wybrany rozmiar kola, wiec nie trzeba nowego menu.
 * Zapis: 2 strony flash 0xD6000 i 0xD7000 (wolne miedzy bankiem programu a lista czujnikow), wpis 32 slowa, 32 na strone
 * (7 kol; wpisy 16-slowne z v0.54-v0.57 sa dalej czytane, zeby przebieg nie zginal).
 * Strona pelna -> pisze na druga; stara kasowana przy starcie bez radia, wiec zawsze jest jedna wazna kopia. */
#ifndef DOD_ROWER_H
#define DOD_ROWER_H
#include <stdint.h>
#include <stdbool.h>
#define PRZ_N 9               /* = KOLO_N */
#define PRZ_STRONA 0xD6000u
#define PRZ_SLOT 32
#define PRZ_NA_STR 32
#define PRZ_SLOT1 16          /* wpis do v0.57: 3 kola */
#define PRZ_MIEJSC (2 * PRZ_NA_STR)
typedef struct { uint32_t m[PRZ_N], s[PRZ_N], serw_m[PRZ_N]; } prz_t;     /* metry, sekundy jazdy, przebieg przy ostatnim smarowaniu */
extern prz_t prz;
extern bool prz_brudny;                                   /* main.c: do zapisu */
bool prz_niezapisane(void);                               /* przy wylaczaniu: jest cos do zapisania (zeruje licznik) */
void prz_spakuj(const prz_t *p, uint32_t nr, uint32_t b[PRZ_SLOT]);
int  prz_najnowszy(const uint32_t *obszar, prz_t *p, uint32_t *nr);   /* miejsce albo -1 */
int  prz_wolne(const uint32_t *obszar);                   /* pierwsze wolne za najnowszym; -1 = brak */
int  prz_do_kasowania(const uint32_t *obszar);            /* strona (0/1) bez najnowszego wpisu, niepusta; -1 = nic */
#endif
