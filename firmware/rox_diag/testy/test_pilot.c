/* Testy pilota Remote One: ramka -> przycisk nav. */
#include <stdio.h>
#include "../pilot.h"
#include "../nav.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static int ramka(pilot_t *p, int id, int typ, pilot_ev_t *e)
{
    uint8_t d[7] = {1, (uint8_t)id, (uint8_t)typ, 0, 0, 0, 0};
    return pilot_frame(p, d, typ == PIL_T_DLUGI ? 7 : 3, e);       /* longPress niesie jeszcze 4 B */
}

int main(void)
{
    pilot_t p; pilot_ev_t e;
    pilot_init(&p);
    /* mapa klikow */
    OK(ramka(&p, 0, PIL_T_KLIK, &e) && e.key == NAV_K_PLUS, "id0 klik = nastepna strona");
    OK(ramka(&p, 1, PIL_T_KLIK, &e) && e.key == NAV_K_MINUS, "id1 klik = poprzednia");
    OK(ramka(&p, 2, PIL_T_KLIK, &e) && e.key == NAV_K_OK, "id2 klik = OK");
    /* dlugie */
    OK(ramka(&p, 1, PIL_T_DLUGI, &e) && e.key == NAV_K_PW && !e.dlugi, "id1 dlugi = MENU jak krotki PW");
    OK(p.S == 1, "S ustawione");
    OK(!ramka(&p, 2, PIL_T_DLUGI, &e), "drugi dlugi przy S=1 ignorowany");
    OK(!ramka(&p, 1, PIL_T_DLUGI_KONIEC, &e) && p.S == 0, "puszczony zeruje S, bez zdarzenia");
    OK(ramka(&p, 2, PIL_T_DLUGI, &e) && e.key == NAV_K_BK && !e.dlugi, "id2 dlugi = STOP/BACK (krotki BK)");
    OK(ramka(&p, 2, PIL_T_KLIK, &e) && e.key == NAV_K_OK && p.S == 0, "klik zeruje S (zgubione puszczenie nie blokuje)");
    OK(ramka(&p, 0, PIL_T_DLUGI, &e) == 0 && p.S == 1, "id0 dlugi = nic, ale S ustawione");
    ramka(&p, 0, PIL_T_DLUGI_KONIEC, &e);
    /* dwuklik i smieci */
    OK(!ramka(&p, 0, PIL_T_DWUKLIK, &e), "dwuklik ignorowany");
    uint32_t zle0 = p.zle;
    const uint8_t krotka[] = {1, 0};
    const uint8_t zero[] = {0, 0, 0};
    const uint8_t id3[] = {1, 3, 0};
    const uint8_t typ9[] = {1, 0, 9};
    OK(!pilot_frame(&p, krotka, sizeof krotka, &e) && !pilot_frame(&p, zero, sizeof zero, &e) &&
       !pilot_frame(&p, id3, sizeof id3, &e) && !pilot_frame(&p, typ9, sizeof typ9, &e) && !pilot_frame(&p, NULL, 0, &e), "zle ramki");
    OK(p.zle == zle0 + 5, "zle ramki policzone");
    /* tylko pierwsze zdarzenie z ramki z kilkoma */
    const uint8_t dwa[] = {2, 0, 0, 1, 0};
    OK(pilot_frame(&p, dwa, sizeof dwa, &e) && e.key == NAV_K_PLUS, "pierwsze zdarzenie z kilku");
    /* kolejka: kolejnosc, przepelnienie */
    pilot_init(&p);
    ramka(&p, 0, PIL_T_KLIK, NULL); ramka(&p, 1, PIL_T_KLIK, NULL); ramka(&p, 2, PIL_T_KLIK, NULL);
    OK(pilot_pop(&p, &e) && e.key == NAV_K_PLUS && pilot_pop(&p, &e) && e.key == NAV_K_MINUS && pilot_pop(&p, &e) && e.key == NAV_K_OK, "kolejnosc FIFO");
    OK(!pilot_pop(&p, &e), "kolejka pusta");
    for (int i = 0; i < 12; i++) ramka(&p, 0, PIL_T_KLIK, NULL);
    OK(p.utracone == 12 - (PIL_Q - 1), "przepelnienie liczone");
    int n = 0; while (pilot_pop(&p, &e)) n++;
    OK(n == PIL_Q - 1, "w kolejce tyle co miesci");
    OK(pilot_typ_name(PIL_T_KLIK)[0] == 'k', "nazwa typu");
    printf("pilot: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
