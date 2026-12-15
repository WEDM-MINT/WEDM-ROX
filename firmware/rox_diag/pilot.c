/* pilot.c - patrz pilot.h
 *
 * Dlaczego tak:
 *  - Stan S: dlugie nacisniecie dziala raz, a do puszczenia (typ 3) kolejne "dlugi" sa ignorowane.
 *    Klik i puszczenie zeruja S. Dzieki temu zgubiona ramka "puszczony" nie zablokuje pilota na stale: pierwszy klik go odblokuje.
 *  - Dwuklik (typ 2) ignorowany.
 *  - Zdarzenia ida przez kolejke, nie od razu do nav: ramka przychodzi z petli zdarzen SoftDevice, a nawigacja i dzwiek
 *    maja jedno miejsce w main.c (ta sama sciezka co przyciski fizyczne).
 *  - Kolejka jest wspolna dla BLE i ANT+ Controls (ant_ctrl.c): ktore radio pierwsze przysle polecenie, to wygrywa;
 *    main.c nie wie, skad zdarzenie przyszlo. Pilot ANT zeruje tylko S przy nowym polaczeniu BLE, nie kolejke.
 *  - Zle ramki (za krotkie, liczba 0, nieznane wejscie) tylko sa liczone - pilot nie moze zepsuc licznika. */
#include <string.h>
#include "pilot.h"
#include "nav.h"

pilot_t g_pilot;

void pilot_init(pilot_t *p) { memset(p, 0, sizeof *p); }

const char *pilot_typ_name(int t)
{
    return t == PIL_T_KLIK ? "klik" : t == PIL_T_DLUGI ? "dlugi" : t == PIL_T_DWUKLIK ? "dwuklik" : t == PIL_T_DLUGI_KONIEC ? "puszczony" : "?";
}

bool pilot_push_key(pilot_t *p, int key, bool dlugi, int zrodlo)
{
    pilot_ev_t e = {.key = (int8_t)key, .dlugi = dlugi};
    uint8_t nw = (uint8_t)((p->qw + 1) % PIL_Q);
    p->zrodlo = (uint8_t)zrodlo;
    if (nw == p->qr) { p->utracone++; return false; }      /* kolejka pelna: main.c nie nadaza, nowsze gubimy */
    p->q[p->qw] = e;
    p->qw = nw;
    p->zdarzenia++;
    return true;
}

bool pilot_frame(pilot_t *p, const uint8_t *d, size_t n, pilot_ev_t *out)
{
    p->ramki++;
    if (!d || n < 3 || d[0] < 1 || d[1] > 2 || d[2] > PIL_T_DLUGI_KONIEC) { p->zle++; return false; }
    int id = d[1], typ = d[2];
    p->id = (uint8_t)id; p->typ = (uint8_t)typ;
    int key = -1;
    if (typ == PIL_T_KLIK) {
        p->S = 0;
        key = id == 0 ? NAV_K_PLUS : id == 1 ? NAV_K_MINUS : NAV_K_OK;
    } else if (typ == PIL_T_DLUGI) {
        if (p->S == 0) {
            p->S = 1;
            key = id == 1 ? NAV_K_PW : id == 2 ? NAV_K_BK : -1;    /* id0 dlugi = nic */
        }
    } else if (typ == PIL_T_DLUGI_KONIEC) {
        p->S = 0;
    }
    if (key < 0) return false;
    pilot_ev_t e = {.key = (int8_t)key, .dlugi = false};
    pilot_push_key(p, key, false, PIL_Z_BLE);
    if (out) *out = e;
    return true;
}

bool pilot_pop(pilot_t *p, pilot_ev_t *out)
{
    if (p->qr == p->qw) return false;
    *out = p->q[p->qr];
    p->qr = (uint8_t)((p->qr + 1) % PIL_Q);
    return true;
}
