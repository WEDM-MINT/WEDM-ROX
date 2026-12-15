/* tren_zap.h - zapis trwajacego treningu w pamieci nieulotnej. Czysta logika, testy: testy/test_tren_zap.c.
 * Po co: bateria moze rozladowac sie w czasie uspienia - trening ma to przetrwac.
 * Trening (staty_t: czasy, dystans, srednie, maksima, okrazenia, podjazdy) jest w RAM. Licznik zapisuje go co 2 min
 * jazdy, przed uspieniem i przed wylaczeniem; po kazdym starcie z zapisanym, niezakonczonym treningiem wraca do niego
 * jako PAUZA (START = jedzie dalej, STOP 3 s = koniec).
 * Gdy dojdzie zapis trasy na dysku 16 MB, ten sam mechanizm wskaze, ktory plik dokonczyc.
 * Miejsce: TZ_STRON stron flash od TZ_OD (pod strona ukladu 0xE3000, nad koncem programu APP_LIMIT 0xD6000).
 * Zapis = kolejne wolne miejsce (bez kasowania, bo przy wlaczonym radiu kasowanie strony nie wychodzi);
 * odczyt = miejsce z najwiekszym numerem kolejnym i dobrym CRC; kasowanie calego obszaru tylko bez radia (start). */
#ifndef TREN_ZAP_H
#define TREN_ZAP_H
#include <stdint.h>
#include <stdbool.h>
#include "staty.h"

#define TZ_OD      0xDA000u
#define TZ_STRON   9                                  /* 0xDA000..0xE2FFF */
#define TZ_ZNACZNIK 0x4E455254u                       /* "TREN" */
#define TZ_SLOW    ((int)((12 + sizeof(staty_t) + 3) / 4))
#define TZ_NA_STR  (1024 / TZ_SLOW)                   /* miejsc na strone 4 kB */
#define TZ_MIEJSC  (TZ_NA_STR * TZ_STRON)

int  tz_spakuj(const staty_t *s, uint32_t nr, uint32_t *buf);          /* zwraca TZ_SLOW */
bool tz_rozpakuj(const uint32_t *buf, staty_t *s, uint32_t *nr);
/* adres (w slowach od poczatku obszaru) miejsca i */
int  tz_adres(int i);
/* obszar = TZ_STRON*1024 slow. Najnowszy poprawny zapis: indeks miejsca albo -1 */
int  tz_najnowszy(const uint32_t *obszar, staty_t *s, uint32_t *nr);
/* pierwsze wolne miejsce za ostatnim zajetym, -1 = obszar pelny */
int  tz_wolne(const uint32_t *obszar);
bool tz_pusty(const uint32_t *obszar, int strona);                     /* strona cala 0xFF */
#endif
