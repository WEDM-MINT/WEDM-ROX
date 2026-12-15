/* lista_rys.h - rysowanie ekranu listy czujnikow do bufora RGB565 w formacie panelu (BGR jak w main.c).
 * Osobno od main.c, bo nie dotyka sprzetu: ten sam kod rysuje na liczniku i w podgladzie na PC (firmware/makiety/lista_podglad.c),
 * wiec PNG pokazuje dokladnie to, co zobaczy uzytkownik. Pasek u gory (do y = 18) ma juz tylko ekran Kolo; rysuje go main.c (pasek_tytulu). */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "nav.h"
#include "kolo.h"
#include "lista_czuj.h"

typedef struct { bool pol; int8_t bat; } lcz_stan_t;     /* pol = polaczony (zielony znaczek), bat = % albo -1 (nieznana) */

/* bez napisu "Czujniki" i bez linii podpowiedzi na dole - 5 wierszy (bylo 4). Napis czynnosci stoi przy przycisku,
 * ktory ja wykonuje: START = prawy gorny rog, STOP = lewy gorny */
#define LCZ_OKNO_Y0 18
#define LCZ_WIDAC   5
enum { LCZ_SZ_NIE = 0, LCZ_SZ_TRWA, LCZ_SZ_KONIEC };     /* szukanie: jeszcze nie, trwa, skonczone */

/* Lista: poz = kursor ("Szukaj", znalezione, dodane), *gora = pierwszy widoczny wiersz, st[i] = stan i-tego dodanego, szuk = LCZ_SZ_* */
void lcz_rys_lista(uint16_t *fb, int W, int H, const lcz_t *l, int poz, int *gora, const lcz_stan_t *st, int szuk, uint32_t now);
/* Szczegoly dodanego urzadzenia; usun = pytanie "Usunac?" */
void lcz_rys_szcz(uint16_t *fb, int W, int H, const lcz_urz_t *u, const lcz_stan_t *st, bool usun);
/* pytanie "Zastapic?" - nowe (znalezione) w miejsce starego (dodanego tego samego rodzaju i radia) */
void lcz_rys_zastap(uint16_t *fb, int W, int H, const lcz_urz_t *nowe, const lcz_urz_t *stare);

/* ekran Menu > Kolo; co rysowac mowi n->kolo_ekr, zap = zapisany obwod, kp = pomiar z GPS */
void kolo_rys(uint16_t *fb, int W, int H, const nav_t *n, int zap, const kp_t *kp);

/* menu glowne i jasnosc tym samym kodem co listy, zeby wszystkie ekrany mialy jeden wyglad i byly w podgladzie na PC */
void menu_rys(uint16_t *fb, int W, int H, const nav_t *n, int *gora, int glos, int rozm);      /* glos = glosnosc, 0 = wylaczone */
/* Dzwieki (lista, glosnosc, rodzaj pisku) i pytanie przed zerowaniem miernika mocy */
void dzwieki_rys(uint16_t *fb, int W, int H, const nav_t *n);
void zeruj_rys(uint16_t *fb, int W, int H);
void jasnosc_rys(uint16_t *fb, int W, int H, int przes, int teraz);
