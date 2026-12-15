/* ant_ctrl.c - patrz ant_ctrl.h
 *
 * Dlaczego tak (zrodla: symulator SYMULATOR_CZUJNIKOW klasa Pilot + openant controls_device.py; * oficjalnego D00001307 nie czytalismy):
 *  - Powtorzenie acknowledged: pilot, ktory nie dostal potwierdzenia, wysyla ta sama strone ponownie z tym samym numerem
 *    sekwencji. Odrzucamy tylko gdy zgadza sie caly "odcisk" (serial, producent, numer, polecenie) i minelo mniej niz 2 s -
 *    pilot po restarcie albo inny pilot zaczynajacy numeracje od zera nie zostanie zablokowany na stale.
 *  - Polecenia bez odpowiednika (reset 34, dlugosc 35, zarezerwowane) dostaja w stronie 0x47 status "nieobslugiwane" (4),
 *    zeby pilot to pokazal; nie wolno ich mapowac na przyciski - reset w Garminie kasuje aktywnosc, a u nas nic nie ma resetowac.
 *  - Okrazenie (36) otwiera/zamyka menu: licznik nie ma okrazen, a Controls nie ma polecenia "menu", wiec bez tego pilot ANT
 *    nie wejdzie do menu (BLE ma na to dlugi id1). Zmiana to jedna linia w actl_klawisz.
 *  - Strony wspolne 0x50/0x51 co 65 wiadomosci jak w profilach ANT+; pozostale wiadomosci to strona 0x02 (dostepnosc).
 *  - Pola zarezerwowane 0x00 jak w openant (sprawdzony z prawdziwymi urzadzeniami wg FortiusANT issue 121). */
#include <string.h>
#include "ant_ctrl.h"
#include "nav.h"

void actl_init(actl_t *a, uint16_t dev)
{
    memset(a, 0, sizeof *a);
    a->dev = dev ? dev : 1;
}

int actl_klawisz(uint16_t cmd, bool *dlugi)
{
    *dlugi = false;
    switch (cmd) {
    case 0:  return NAV_K_MINUS;                  /* menu w gore */
    case 1:  return NAV_K_PLUS;                   /* menu w dol */
    case 2:  return NAV_K_OK;                     /* wybierz */
    case 3:  return NAV_K_BK;                     /* wstecz */
    case 4:  *dlugi = true; return NAV_K_BK;      /* home = dlugi STOP = strona 1 */
    case 32: return NAV_K_OK;                     /* start */
    case 33: return NAV_K_BK;                     /* stop */
    case 36: return NAV_K_PW;                     /* okrazenie = menu (patrz naglowek pliku) */
    default: return -1;
    }
}

const char *actl_cmd_name(uint16_t c)
{
    switch (c) {
    case 0: return "menu_gora"; case 1: return "menu_dol"; case 2: return "wybierz"; case 3: return "wstecz"; case 4: return "home";
    case 32: return "start"; case 33: return "stop"; case 34: return "reset"; case 35: return "dlugosc"; case 36: return "okrazenie";
    default: return "?";
    }
}

static void zadaj_47(actl_t *a) { a->kolej_47 = 4; }

bool actl_rx(actl_t *a, pilot_t *p, const uint8_t d[8], uint32_t now)
{
    a->ramki++;
    if (!d) { a->zle++; return false; }
    if (d[0] == 0x46) {                                   /* Request Data Page: pilot prosi o strone (bajt 6) */
        if (d[6] == 0x47) zadaj_47(a);
        else if (d[6] == 0x50 || d[6] == 0x51) { a->kolej_wsp = d[6]; a->kolej_wsp_n = 2; }
        return false;
    }
    if (d[0] != 0x49) { a->nieobsl++; return false; }     /* audio/wideo (0x10, 0x11) itd. - licznik tego nie ma */
    uint16_t serial = (uint16_t)(d[1] | (d[2] << 8)), prod = (uint16_t)(d[3] | (d[4] << 8));
    uint8_t sek = d[5];
    uint16_t cmd = (uint16_t)(d[6] | (d[7] << 8));
    a->t_last = now;
    if (a->have && serial == a->serial && prod == a->prod && sek == a->sek && cmd == a->cmd && now - a->t_acc < ACTL_DUP_MS) {
        a->powt++;
        zadaj_47(a);                                      /* pilot ponawia, bo nie widzial statusu - powtorz go */
        return false;
    }
    a->have = true; a->serial = serial; a->prod = prod; a->sek = sek; a->cmd = cmd; a->t_acc = now;
    bool dlugi;
    int key = actl_klawisz(cmd, &dlugi);
    a->st = key < 0 ? ACTL_ST_NOTSUP : ACTL_ST_PASS;
    zadaj_47(a);
    if (key < 0) { a->nieobsl++; return false; }   /* reset/dlugosc tez licza sie jako nieobsluzone (test z symulatorem) */
    pilot_push_key(p, key, dlugi, PIL_Z_ANT);
    a->zdarzenia++;
    return true;
}

void actl_tx(actl_t *a, uint8_t o[8])
{
    uint16_t n = a->licznik;
    a->licznik = (uint16_t)((n + 1) % 65);
    memset(o, 0, 8);
    if (a->kolej_47) {                                    /* status ostatniej komendy (4 razy, jak wymaga profil dla stron na zadanie) */
        a->kolej_47--;
        o[0] = 0x47; o[1] = 0x49; o[2] = a->sek; o[3] = a->st;
        o[4] = (uint8_t)(a->cmd & 0xFF); o[5] = (uint8_t)(a->cmd >> 8); o[6] = 0xFF; o[7] = 0xFF;
        return;
    }
    uint8_t wsp = 0;
    if (a->kolej_wsp_n) { a->kolej_wsp_n--; wsp = a->kolej_wsp; }
    else if (n == 63) wsp = 0x50;
    else if (n == 64) wsp = 0x51;
    if (wsp == 0x50) {                                    /* producent: 255 = rozwojowy, model 1, sprzet 1 */
        o[0] = 0x50; o[1] = 0xFF; o[2] = 0xFF; o[3] = 1; o[4] = 0xFF; o[5] = 0x00; o[6] = 1; o[7] = 0;
    } else if (wsp == 0x51) {                             /* wersja oprogramowania 1, numer seryjny nieznany */
        o[0] = 0x51; o[1] = 0xFF; o[2] = 0xFF; o[3] = 1; o[4] = o[5] = o[6] = o[7] = 0xFF;
    } else {
        o[0] = 0x02; o[7] = 0x10;                         /* dostepnosc: bez powiadomien, mozliwosc Generic Control */
    }
}

bool actl_zywy(const actl_t *a, uint32_t now) { return a->have && now - a->t_last < ACTL_ZYWY_MS; }
