/* pilot.h - pilot BLE zgodny z Remote One: ramka powiadomienia -> przycisk licznika.
 * Czysta logika bez sprzetu (testy na PC: testy/test_pilot.c).
 *
 * Ramka (usluga 00000000-2a34-2161-42d0-26db90fd0846, charakterystyka uuid16 = 3, NOTIFY):
 *   [liczba zdarzen >= 1][id wejscia 0/1/2][typ] (+4 B przy longPress); licznik bierze tylko pierwsze zdarzenie.
 * Mapa: id0 klik = nastepna strona, id1 klik = poprzednia, id1 dlugi = MENU (jak krotki PW),
 * id2 klik = START/OK, id2 dlugi = STOP/BACK, id0 dlugi = nic. Zdarzenie wychodzi jako przycisk nav.h (NAV_K_*),
 * wiec main.c obsluguje je ta sama sciezka co przyciski fizyczne (dzwiek, nawigacja, natychmiastowe przerysowanie). */
#ifndef PILOT_H
#define PILOT_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Skad przyszlo ostatnie zdarzenie (pilot ma dwie drogi, BLE i ANT+ Controls, jedna kolejka) */
enum { PIL_Z_NIC = 0, PIL_Z_BLE, PIL_Z_ANT };
enum { PIL_T_KLIK = 0, PIL_T_DLUGI = 1, PIL_T_DWUKLIK = 2, PIL_T_DLUGI_KONIEC = 3 };

typedef struct { int8_t key; bool dlugi; } pilot_ev_t;     /* key = NAV_K_*, dlugi: argument nav_klawisz() (zawsze false dla pilota) */

#define PIL_Q 8
typedef struct {
    uint8_t S;                     /* stan: 1 = trwa dlugie nacisniecie, nastepny "dlugi" ignorowany */
    uint8_t id, typ;               /* ostatnia przyjeta ramka (do statusu) */
    uint32_t ramki, zle, zdarzenia, utracone;
    pilot_ev_t q[PIL_Q];
    uint8_t qr, qw;                /* kolejka zdarzen dla main.c */
    uint8_t zrodlo;                /* PIL_Z_*: radio ostatniego zdarzenia */
} pilot_t;

extern pilot_t g_pilot;            /* jedna kolejka dla BLE (ble_cen.c) i ANT+ (radio.c + ant_ctrl.c); main.c bierze z niej przez radio_pilot_pop */

void pilot_init(pilot_t *p);
/* Przetwarza jedna ramke; true = powstalo zdarzenie (wpisane tez do kolejki, wynik w *out gdy out != NULL). */
bool pilot_frame(pilot_t *p, const uint8_t *d, size_t n, pilot_ev_t *out);
/* Wspolne wejscie obu radiow: wstawia zdarzenie do kolejki (zawsze udane przy wolnym miejscu; false = kolejka pelna, utracone++). */
bool pilot_push_key(pilot_t *p, int key, bool dlugi, int zrodlo);
bool pilot_pop(pilot_t *p, pilot_ev_t *out);              /* nastepne zdarzenie z kolejki */
const char *pilot_typ_name(int typ);
#endif
