/* Testy listy urzadzen: domyslne, znalezione/dodane, zastepowanie, wygasanie, rzedy i przewijanie, zapis we flash. */
#include <stdio.h>
#include <string.h>
#include "../lista_czuj.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static const uint8_t A1[6] = {1, 2, 3, 4, 5, 6}, A2[6] = {9, 8, 7, 6, 5, 4}, A3[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};

int main(void)
{
    lcz_t l;
    lcz_domyslne(&l);
    OK(l.n_d == 5, "domyslne: 5 urzadzen z czujniki_testowe.h");
    OK(lcz_ant_nr(&l, LCZ_TETNO) == 1001 && lcz_ant_nr(&l, LCZ_MOC) == 1003, "numery ANT+ tetna i mocy");
    OK(lcz_ant_nr(&l, LCZ_PREDKOSC) == 0, "predkosc bez ANT+");
    uint8_t a[6];
    OK(lcz_ble_adres(&l, LCZ_PREDKOSC, a) && a[0] == 0x21 && a[5] == 0xC3, "adres BLE predkosci");
    OK(!lcz_ble_adres(&l, LCZ_PILOT, a), "pilot: brak adresu");
    OK(lcz_radia(&l, LCZ_TETNO) == 3 && lcz_radia(&l, LCZ_PREDKOSC) == 1 && lcz_radia(&l, LCZ_PILOT) == 0, "radia rodzajow");

    /* znalezione */
    lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, A1, "", 100);
    OK(l.n_z == 1 && l.z[0].rodzaj == LCZ_TETNO, "znalezione BLE");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_RODZ_BRAK, 0, A1, "Polar H10", 120);
    OK(l.n_z == 1 && !strcmp(l.z[0].nazwa, "Polar H10") && l.z_t[0] == 120, "odpowiedz skanera dopisuje nazwe");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_RODZ_BRAK, 0, A2, "x", 120);
    OK(l.n_z == 1, "nieznane urzadzenie bez rodzaju nie wchodzi na liste");
    lcz_znaleziono(&l, LCZ_ANT, LCZ_PREDKOSC, 4242, 0, 0, 130);
    OK(l.n_z == 2, "znalezione ANT+");
    uint8_t moj[6]; lcz_ble_adres(&l, LCZ_MOC, moj);
    lcz_znaleziono(&l, LCZ_BLE, LCZ_MOC, 0, moj, "MOC-1", 140);
    lcz_znaleziono(&l, LCZ_ANT, LCZ_TETNO, 1001, 0, 0, 140);
    OK(l.n_z == 2, "juz dodane nie sa znalezione");
    char t[32]; lcz_opis(&l.z[1], t, sizeof t);
    OK(!strcmp(t, "4242"), "opis ANT+ bez nazwy");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PREDKOSC, 0, A3, "", 150); lcz_opis(&l.z[2], t, sizeof t);
    OK(!strcmp(t, "33:22:11"), "opis BLE bez nazwy = koniec adresu");

    /* wygasanie */
    lcz_czysc(&l, 120 + LCZ_TTL_MS + 1);
    OK(l.n_z == 2 && l.z[0].radio == LCZ_ANT && l.z[1].radio == LCZ_BLE, "A1 (120) wygasl, ANT (130) i A3 (150) zostaly");
    lcz_czysc(&l, 150 + LCZ_TTL_MS + 1);
    OK(l.n_z == 0, "reszta tez");

    /* pelna lista znalezionych: wypada najdawniej slyszane */
    for (int i = 0; i < LCZ_ZN_MAX; i++) { uint8_t ad[6] = {(uint8_t)i, 0, 0, 0, 0, 0xC0}; lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, ad, "", 1000 + (uint32_t)i); }
    OK(l.n_z == LCZ_ZN_MAX, "pelna");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, A2, "nowy", 2000);
    OK(l.n_z == LCZ_ZN_MAX && lcz_szukaj_d(&l, LCZ_BLE, LCZ_RODZ_BRAK, 0, A2) < 0, "nowy zastapil najstarszy");
    int i2 = -1; for (int i = 0; i < l.n_z; i++) if (!strcmp(l.z[i].nazwa, "nowy")) i2 = i;
    OK(i2 == 0 && l.z[0].addr[0] == 9, "wypadl indeks 0 (najstarszy)");
    lcz_wyczysc_znalezione(&l);

    /* dodawanie: nowy rodzaj, zastepowanie, zly indeks */
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PILOT, 0, A1, "Remote One", 5000);
    OK(lcz_dodaj(&l, 0, 0) == 1 && l.n_d == 6 && l.n_z == 0 && lcz_ble_adres(&l, LCZ_PILOT, a) && a[0] == 1, "dodany pilot");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PREDKOSC, 0, A2, "Inny czujnik", 5000);
    OK(lcz_dodaj(&l, 0, 0) == 2 && l.n_d == 6, "druga predkosc BLE zastepuje pierwsza");
    OK(lcz_ble_adres(&l, LCZ_PREDKOSC, a) && a[0] == 9, "nowy adres predkosci");
    OK(lcz_dodaj(&l, 0, 0) == 0 && lcz_dodaj(&l, -1, 0) == 0, "zly indeks");
    lcz_znaleziono(&l, LCZ_ANT, LCZ_PREDKOSC, 4242, 0, 0, 5000);
    OK(lcz_dodaj(&l, 0, 0) == 1 && lcz_ant_nr(&l, LCZ_PREDKOSC) == 4242 && l.n_d == 7 && lcz_radia(&l, LCZ_PREDKOSC) == 3, "predkosc ANT+ obok BLE");
    OK(lcz_szukaj_d(&l, LCZ_ANT, LCZ_PREDKOSC, 4242, 0) >= 0 && lcz_szukaj_d(&l, LCZ_ANT, LCZ_PREDKOSC, 1, 0) < 0, "szukanie dodanych");

    /* usuwanie */
    int p = lcz_szukaj_d(&l, LCZ_ANT, LCZ_PREDKOSC, 4242, 0);
    OK(lcz_usun(&l, p) && l.n_d == 6 && lcz_ant_nr(&l, LCZ_PREDKOSC) == 0, "usuniete ANT+ predkosci");
    OK(!lcz_usun(&l, 6) && !lcz_usun(&l, -1), "zly indeks usuwania");

    /* 76: pozycje = "Szukaj" + znalezione + 6 dodanych */
    OK(lcz_pozycji(&l) == 7 && lcz_urz_poz(&l, 6) == &l.d[5] && lcz_urz_poz(&l, 0) == 0, "Szukaj i dodane");
    lcz_znaleziono(&l, LCZ_ANT, LCZ_MOC, 777, 0, 0, 6000); lcz_znaleziono(&l, LCZ_ANT, LCZ_TETNO, 778, 0, 0, 6000);
    OK(lcz_pozycji(&l) == 9 && lcz_urz_poz(&l, 1) == &l.z[0] && lcz_urz_poz(&l, 2) == &l.z[1] && lcz_urz_poz(&l, 3) == &l.d[0] && lcz_urz_poz(&l, 8) == &l.d[5] && lcz_urz_poz(&l, 9) == 0, "znalezione pod Szukaj");

    /* przewijanie: 5 wierszy na ekranie, najmniejszy potrzebny ruch */
    int gora = 0;
    lcz_przewin(4, 9, 5, &gora); OK(gora == 0, "piaty wiersz sie miesci");
    lcz_przewin(5, 9, 5, &gora); OK(gora == 1, "szosty: o jeden w dol");
    lcz_przewin(8, 9, 5, &gora); OK(gora == 4, "ostatni");
    lcz_przewin(4, 9, 5, &gora); OK(gora == 4, "kursor w oknie: okno stoi");
    lcz_przewin(0, 9, 5, &gora); OK(gora == 0, "powrot na gore");
    gora = 4; lcz_przewin(2, 7, 5, &gora); OK(gora == 2, "lista sie skrocila: bez pustych wierszy na dole");
    gora = 3; lcz_przewin(0, 1, 5, &gora); OK(gora == 0, "krotka lista zawsze od gory");

    /* zapis */
    uint32_t w[LCZ_SLOT]; lcz_t r;
    int n = lcz_spakuj(&l, w);
    OK(n == 2 + 6 * l.n_d + 1 && n <= LCZ_SLOT, "dlugosc wpisu");
    memset(&r, 0, sizeof r);
    OK(lcz_rozpakuj(&r, w) && r.n_d == l.n_d && !memcmp(r.d, l.d, sizeof(lcz_urz_t) * (size_t)l.n_d), "zapis i odczyt");
    uint32_t zly[LCZ_SLOT]; memcpy(zly, w, sizeof zly); zly[3] ^= 1;
    OK(!lcz_rozpakuj(&r, zly), "zly crc");
    memcpy(zly, w, sizeof zly); zly[0] = 0;
    OK(!lcz_rozpakuj(&r, zly), "zly magic");
    lcz_t pusta; memset(&pusta, 0, sizeof pusta);
    n = lcz_spakuj(&pusta, w);
    OK(n == 3 && lcz_rozpakuj(&r, w) && r.n_d == 0, "pusta lista tez jest waznym zapisem (wszystko usuniete)");
    /* nieznany radio/rodzaj w zapisie = odrzucony caly wpis */
    lcz_domyslne(&l); n = lcz_spakuj(&l, w);
    uint8_t *bw = (uint8_t *)&w[2]; bw[0] = 9;
    w[2 + 6 * l.n_d] = 0;    /* crc nieaktualny - ale tez ma byc odrzucony */
    OK(!lcz_rozpakuj(&r, w), "zle dane");

    /* strona flash: wpisy dopisywane, najnowszy dobry, wolny */
    static uint32_t st[1024];
    memset(st, 0xFF, sizeof st);
    OK(lcz_najnowszy(st) == -1 && lcz_wolny(st) == 0, "pusta strona");
    lcz_domyslne(&l); n = lcz_spakuj(&l, w); memcpy(st, w, (size_t)n * 4);
    lcz_usun(&l, 0); n = lcz_spakuj(&l, w); memcpy(st + LCZ_SLOT, w, (size_t)n * 4);
    OK(lcz_najnowszy(st) == 1 && lcz_wolny(st) == 2, "dwa wpisy");
    st[LCZ_SLOT * 2] = 0x12345678u;                         /* zepsuty (czesciowy) zapis */
    OK(lcz_najnowszy(st) == 1 && lcz_wolny(st) == 3, "czesciowy zapis nie jest wolny ani wazny");
    lcz_t o; OK(lcz_rozpakuj(&o, st + LCZ_SLOT * lcz_najnowszy(st)) && o.n_d == 4, "odczyt najnowszego");
    for (int i = 0; i < LCZ_WPISOW; i++) memcpy(st + i * LCZ_SLOT, w, (size_t)n * 4);
    OK(lcz_wolny(st) == -1, "pelna strona");
    OK(LCZ_WPISOW >= 19 && LCZ_WPISOW * LCZ_SLOT <= 1024, "pojemnosc strony");

    /* miejsce z pustym poczatkiem, a smieciami dalej (urwany zapis) NIE jest wolne - kazde slowo wpisu sie liczy */
    for (int k = 1; k < LCZ_SLOT; k++) {
        memset(st, 0xFF, sizeof st);
        memcpy(st, w, (size_t)n * 4);                       /* wpis 0 dobry */
        st[LCZ_SLOT + k] = 0x1u;                            /* wpis 1: tylko jedno slowo, reszta pusta */
        if (lcz_wolny(st) != 2) { OK(0, "wpis ze smieciem w slowie k uznany za wolny"); break; }
    }
    memset(st, 0xFF, sizeof st); st[LCZ_SLOT - 1] = 0x7u;   /* smiec tylko w ostatnim slowie miejsca 0 */
    OK(lcz_wolny(st) == 1, "smiec w ostatnim slowie miejsca");
    memset(st, 0xFF, sizeof st); st[LCZ_WPISOW * LCZ_SLOT - 1] = 0u;
    OK(lcz_wolny(st) == 0, "pierwsze miejsce puste, smiec dopiero w ostatnim - pierwsze wolne");
    OK(lcz_najnowszy(st) == -1, "smiec nie jest wpisem");

    /* zapis sie udal, gdy najnowszy dobry wpis == lista; po nieudanym (urwany) zapisie - nie */
    lcz_domyslne(&l); n = lcz_spakuj(&l, w);
    memset(st, 0xFF, sizeof st);
    OK(!lcz_zapisane(&l, st), "pusta strona: nie zapisane");
    memcpy(st, w, (size_t)n * 4);
    OK(lcz_zapisane(&l, st), "zapisane");
    lcz_usun(&l, 0);
    OK(!lcz_zapisane(&l, st), "lista zmieniona po zapisie: nie zapisane");
    n = lcz_spakuj(&l, w); memcpy(st + LCZ_SLOT, w, (size_t)(n - 2) * 4);   /* urwany: brak 2 ostatnich slow (w tym CRC) */
    OK(!lcz_zapisane(&l, st) && lcz_wolny(st) == 2, "urwany zapis: nie zapisane, miejsce zuzyte - ponowienie pojdzie dalej");
    memcpy(st + 2 * LCZ_SLOT, w, (size_t)n * 4);
    OK(lcz_zapisane(&l, st) && lcz_najnowszy(st) == 2, "ponowienie w nastepne wolne miejsce");

    /* zastapienie i kursor po urzadzeniu */
    lcz_domyslne(&l);
    lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, A1, "Polar", 100);        /* ten sam rodzaj i radio co dodane tetno BLE */
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PILOT, 0, A2, "Remote One", 100);   /* pilota nie ma na liscie: wolne miejsce */
    lcz_znaleziono(&l, LCZ_ANT, LCZ_PREDKOSC, 777, 0, 0, 100);          /* predkosc ANT+: nie ma (tylko BLE) */
    OK(lcz_zastapi(&l, 0) == 1 && l.d[1].radio == LCZ_BLE && l.d[1].rodzaj == LCZ_TETNO, "tetno BLE zastapi dodane tetno BLE");
    OK(lcz_zastapi(&l, 1) == -1 && lcz_zastapi(&l, 2) == -1, "wolne miejsce = bez pytania");
    OK(lcz_zastapi(&l, 3) == -1 && lcz_zastapi(&l, -1) == -1, "zly indeks");
    int dod = l.n_d;
    OK(lcz_dodaj(&l, 0, NULL) == 2 && l.n_d == dod, "dodanie zastepujacego: liczba bez zmian");
    OK(lcz_dodaj(&l, 0, NULL) == 1 && l.n_d == dod + 1, "dodanie na wolne miejsce: jeden START");

    lcz_domyslne(&l);
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PILOT, 0, A1, "P1", 100);
    lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, A2, "H", 100);
    lcz_znaleziono(&l, LCZ_ANT, LCZ_TETNO, 9000, 0, 0, 100);
    lcz_znaleziono(&l, LCZ_ANT, LCZ_PREDKOSC, 9000, 0, 0, 100);        /* ten sam numer ANT+, inny rodzaj */
    int pz = 3;                                                         /* kursor na ANT+ tetno 9000 */
    lcz_urz_t kurs = *lcz_urz_poz(&l, pz);
    OK(kurs.radio == LCZ_ANT && kurs.rodzaj == LCZ_TETNO && kurs.nr == 9000, "urzadzenie pod kursorem");
    OK(lcz_urz_poz(&l, -1) == 0 && lcz_urz_poz(&l, l.n_d + l.n_z + 1) == 0, "poza lista");
    OK(lcz_poz_urz(&l, &kurs) == pz, "pozycja urzadzenia");
    lcz_czysc(&l, 100 + LCZ_TTL_MS + 1);                                /* wszystko znalezione wygaslo... */
    OK(lcz_poz_urz(&l, &kurs) == -1, "urzadzenia juz nie ma");
    lcz_znaleziono(&l, LCZ_BLE, LCZ_PILOT, 0, A1, "P1", 200000);
    lcz_znaleziono(&l, LCZ_BLE, LCZ_TETNO, 0, A2, "H", 200000);
    lcz_znaleziono(&l, LCZ_ANT, LCZ_TETNO, 9000, 0, 0, 200000);
    kurs = *lcz_urz_poz(&l, 3);
    lcz_czysc(&l, 200000 + 1);
    l.n_z = 3;
    for (int i = 0; i + 1 < l.n_z; i++) { l.z[i] = l.z[i + 1]; l.z_t[i] = l.z_t[i + 1]; }   /* pierwszy wiersz znalezionych znika */
    l.n_z--;
    OK(lcz_poz_urz(&l, &kurs) == 2, "wiersze sie przesunely, kursor idzie za urzadzeniem");

    /* nazwy dluzsze niz miejsce */
    { char c[LCZ_NAZWA];
      lcz_nazwa_skroc(c, "Polar H10 1234ABCD"); OK(!strcmp(c, "Polar H10"), "ucieta seria znika");
      lcz_nazwa_skroc(c, "SPD70W"); OK(!strcmp(c, "SPD70W"), "krotka bez zmian");
      lcz_nazwa_skroc(c, "Wahoo TICKR 12AB"); OK(!strcmp(c, "Wahoo TICKR"), "bez spacji na koncu");
      lcz_nazwa_skroc(c, "Garmin HRM-Dual"); OK(!strcmp(c, "Garmin HRM-"), "zwykle slowo uciete");
      lcz_nazwa_skroc(c, "123456789012345"); OK(!strcmp(c, "12345678901"), "sam numer zostaje");
      lcz_urz_t u = { LCZ_BLE, LCZ_TETNO, 0, {0}, "Polar H10 6" }; char o[24];
      lcz_opis(&u, o, sizeof o); OK(!strcmp(o, "Polar H10") && !strcmp(u.nazwa, "Polar H10 6"), "stary wpis: resztka numeru niewidoczna, wpis bez zmian");
      strcpy(u.nazwa, "SPD70W"); lcz_opis(&u, o, sizeof o); OK(!strcmp(o, "SPD70W"), "opis bez zmian"); }
    printf("lista_czuj: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
