/* Testy pilota ANT+ Controls: strona 0x49 -> przycisk nav, powtorzenia acknowledged, strony mastera. */
#include <stdio.h>
#include <string.h>
#include "../ant_ctrl.h"
#include "../nav.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static void cmd49(uint8_t d[8], uint16_t serial, uint16_t prod, uint8_t sek, uint16_t cmd)
{
    d[0] = 0x49; d[1] = (uint8_t)serial; d[2] = (uint8_t)(serial >> 8); d[3] = (uint8_t)prod; d[4] = (uint8_t)(prod >> 8);
    d[5] = sek; d[6] = (uint8_t)cmd; d[7] = (uint8_t)(cmd >> 8);
}

static int wyslij(actl_t *a, pilot_t *p, uint8_t sek, uint16_t cmd, uint32_t t, pilot_ev_t *e)
{
    uint8_t d[8];
    cmd49(d, 0x1234, 0x0001, sek, cmd);
    bool r = actl_rx(a, p, d, t);
    if (r) { if (!pilot_pop(p, e)) return -2; return 1; }
    return 0;
}

int main(void)
{
    actl_t a; pilot_t p; pilot_ev_t e;
    pilot_init(&p); actl_init(&a, 0xABCD);
    /* mapa polecen */
    static const struct { uint16_t cmd; int key; int dlugi; } mapa[] = {
        {0, NAV_K_MINUS, 0}, {1, NAV_K_PLUS, 0}, {2, NAV_K_OK, 0}, {3, NAV_K_BK, 0}, {4, NAV_K_BK, 1},
        {32, NAV_K_OK, 0}, {33, NAV_K_BK, 0}, {36, NAV_K_PW, 0}};
    uint8_t sek = 0;
    for (unsigned i = 0; i < sizeof mapa / sizeof *mapa; i++) {
        sek++;
        OK(wyslij(&a, &p, sek, mapa[i].cmd, 10000u + i * 5000u, &e) == 1 && e.key == mapa[i].key && e.dlugi == (bool)mapa[i].dlugi, "mapa polecen");
    }
    OK(p.zrodlo == PIL_Z_ANT, "zrodlo = ant");
    OK(a.st == ACTL_ST_PASS, "status pass");
    /* polecenia bez odpowiednika: brak zdarzenia, status nieobslugiwane */
    sek++; OK(wyslij(&a, &p, sek, 34, 100000, &e) == 0 && a.st == ACTL_ST_NOTSUP, "reset 34 -> nic, nieobslugiwane");
    sek++; OK(wyslij(&a, &p, sek, 35, 110000, &e) == 0, "dlugosc 35 -> nic");
    sek++; OK(wyslij(&a, &p, sek, 0xFFFF, 120000, &e) == 0, "brak polecenia 0xFFFF");
    sek++; OK(wyslij(&a, &p, sek, 40000, 130000, &e) == 0, "polecenie niestandardowe");
    /* powtorzenie acknowledged: ten sam numer, krotko po pierwszym -> odrzucone */
    sek++;
    OK(wyslij(&a, &p, sek, 1, 200000, &e) == 1 && e.key == NAV_K_PLUS, "pierwsze");
    OK(wyslij(&a, &p, sek, 1, 200250, &e) == 0 && wyslij(&a, &p, sek, 1, 200500, &e) == 0, "powtorzenia odrzucone");
    OK(a.powt == 2, "powtorzenia policzone");
    OK(p.qr == p.qw, "kolejka pusta po powtorzeniach");
    /* nowy numer = nowe polecenie, nawet to samo */
    sek++; OK(wyslij(&a, &p, sek, 1, 200700, &e) == 1, "nowy numer przechodzi");
    /* ten sam numer dawno pozniej (pilot po restarcie) przechodzi */
    OK(wyslij(&a, &p, sek, 1, 210000, &e) == 1, "ten sam numer po 2 s przechodzi");
    /* inny pilot z tym samym numerem */
    uint8_t d[8]; cmd49(d, 0x9999, 1, sek, 1);
    OK(actl_rx(&a, &p, d, 210100) && pilot_pop(&p, &e), "inny pilot (serial) z tym samym numerem przechodzi");
    OK(a.serial == 0x9999, "serial ostatniego pilota");
    /* zle ramki */
    uint32_t zle0 = a.zle, ns0 = a.nieobsl;
    d[0] = 0x10; OK(!actl_rx(&a, &p, d, 220000) && a.nieobsl == ns0 + 1, "inna strona (0x10) tylko liczona");
    OK(!actl_rx(&a, &p, NULL, 220000) && a.zle == zle0 + 1, "NULL");
    /* kolejka wspolna z BLE */
    pilot_init(&p); actl_init(&a, 5);
    uint8_t b[3] = {1, 0, PIL_T_KLIK};
    pilot_frame(&p, b, 3, NULL);
    wyslij(&a, &p, 1, 2, 5000, &e);                         /* wyslij() zdejmuje zdarzenie ANT z kolejki... */
    OK(p.zdarzenia == 2, "oba radia zasilaja jedna kolejke");
    /* zywy */
    OK(actl_zywy(&a, 5000 + 1000) && !actl_zywy(&a, 5000 + ACTL_ZYWY_MS + 1), "pilot zywy tylko przez ACTL_ZYWY_MS");
    actl_t z; actl_init(&z, 1);
    OK(!actl_zywy(&z, 0), "nowy nie jest zywy");
    /* strony mastera */
    actl_init(&a, 1); pilot_init(&p);
    uint8_t o[8];
    actl_tx(&a, o);
    OK(o[0] == 0x02 && o[7] == 0x10 && o[1] == 0, "strona 0x02: Generic Control");
    int n02 = 1, n50 = 0, n51 = 0;
    for (int i = 1; i < 130; i++) {
        actl_tx(&a, o);
        if (o[0] == 0x02) n02++; else if (o[0] == 0x50) { n50++; OK(o[4] == 0xFF && o[5] == 0, "producent 255"); } else if (o[0] == 0x51) n51++; else OK(0, "obca strona");
    }
    OK(n50 == 2 && n51 == 2 && n02 == 126, "strony wspolne co 65 wiadomosci");
    /* status polecenia: 4 razy, potem wraca 0x02 */
    cmd49(d, 0x1234, 1, 77, 33);
    actl_rx(&a, &p, d, 1000);
    int s47 = 0;
    for (int i = 0; i < 6; i++) {
        actl_tx(&a, o);
        if (o[0] == 0x47) { s47++; OK(o[1] == 0x49 && o[2] == 77 && o[3] == ACTL_ST_PASS && o[4] == 33 && o[5] == 0 && o[6] == 0xFF, "tresc 0x47"); }
        else OK(s47 == 4, "0x02 dopiero po 4x 0x47");
    }
    OK(s47 == 4, "0x47 cztery razy");
    /* request 0x46 o status */
    d[0] = 0x46; d[6] = 0x47;
    actl_rx(&a, &p, d, 2000);
    actl_tx(&a, o);
    OK(o[0] == 0x47, "0x46 -> 0x47");
    d[6] = 0x50; actl_init(&a, 1); actl_rx(&a, &p, d, 2000); actl_tx(&a, o);
    OK(o[0] == 0x50, "0x46 -> 0x50");
    OK(actl_cmd_name(36)[0] == 'o', "nazwa polecenia");
    printf("ant_ctrl: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
