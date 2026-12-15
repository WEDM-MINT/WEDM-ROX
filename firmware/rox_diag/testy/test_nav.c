/* Testy nawigacji. */
#include <stdio.h>
#include <string.h>
#include "../nav.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

int main(void)
{
    nav_t n;
    nav_init(&n, 15);
    OK(n.ekran == NAV_E_STRONA && n.strona == NAV_S_JAZDA, "start");
    /* strony zawijaja w obie strony */
    nav_klawisz(&n, NAV_K_MINUS, false);
    OK(n.strona == NAV_STRON - 1, "minus z pierwszej -> ostatnia");
    nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.strona == NAV_S_JAZDA, "plus z ostatniej -> pierwsza");
    nav_klawisz(&n, NAV_K_PLUS, false); nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.strona == NAV_S_WYSOKOSC, "dwa plusy");
    /* OK i krotki STOP na stronie nic nie robia, dlugi STOP wraca na 1 */
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_NIC && n.strona == NAV_S_WYSOKOSC, "OK nic");
    nav_klawisz(&n, NAV_K_BK, true);
    OK(n.strona == NAV_S_JAZDA, "dlugi STOP -> strona 1");
    /* menu: MENU otwiera od pierwszej pozycji, bez zapetlania, MENU i STOP zamykaja */
    nav_klawisz(&n, NAV_K_PW, false);
    OK(n.ekran == NAV_E_MENU && n.poz == 0, "menu otwarte");
    nav_klawisz(&n, NAV_K_MINUS, false);
    OK(n.poz == 0, "menu stoi na pierwszej");
    for (int i = 0; i < 9; i++) nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.poz == NAV_MENU_POZ - 1, "menu stoi na ostatniej");
    nav_klawisz(&n, NAV_K_BK, false);
    OK(n.ekran == NAV_E_STRONA && n.strona == NAV_S_JAZDA, "STOP zamyka menu, strona bez zmian");
    /* akcje */
    OK(NAV_M_USPIJ == 0 && nav_menu_nazwa(0)[0] == 'U', "Uspij na gorze");
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_CZUJNIKI;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_OTWORZ && n.ekran == NAV_E_CZUJNIKI && n.cz_ekr == NAV_CZ_LISTA, "Czujniki -> lista");
    OK(nav_klawisz(&n, NAV_K_PW, false) == NAV_A_NIC && n.ekran == NAV_E_STRONA, "MENU zamyka liste");
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_ZERUJ;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_NIC && n.ekran == NAV_E_ZERUJ, "zeruj: najpierw pytanie");
    OK(nav_klawisz(&n, NAV_K_PLUS, false) == NAV_A_NIC && n.ekran == NAV_E_ZERUJ, "+ w pytaniu nic");
    OK(nav_klawisz(&n, NAV_K_BK, false) == NAV_A_NIC && n.ekran == NAV_E_MENU && n.poz == NAV_M_ZERUJ, "STOP = nie");
    nav_klawisz(&n, NAV_K_OK, false);
    OK(nav_klawisz(&n, NAV_K_PW, false) == NAV_A_NIC && n.ekran == NAV_E_STRONA, "MENU zamyka bez zerowania");
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_ZERUJ; nav_klawisz(&n, NAV_K_OK, false);
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_ZERUJ_MOC && n.ekran == NAV_E_STRONA, "START = tak");
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_DZWIEKI;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_DZW_OTWORZ && n.ekran == NAV_E_DZWIEKI && n.dzw_ekr == NAV_DZ_LISTA, "dzwieki: podmenu");
    n.dzw_gl = 0; n.dzw_ro = 0;
    nav_klawisz(&n, NAV_K_OK, false); OK(n.dzw_ekr == NAV_DZ_GLOS, "glosnosc");
    OK(nav_klawisz(&n, NAV_K_MINUS, false) == NAV_A_NIC && n.dzw_gl == 0, "ciszej niz 0 sie nie da");
    OK(nav_klawisz(&n, NAV_K_PLUS, false) == NAV_A_DZW_PROBA && n.dzw_gl == 1, "glosniej z probka");
    OK(nav_klawisz(&n, NAV_K_BK, false) == NAV_A_NIC && n.dzw_gl == 0 && n.dzw_ekr == NAV_DZ_LISTA, "STOP cofa glosnosc");
    nav_klawisz(&n, NAV_K_OK, false); for (int i = 0; i < 9; i++) nav_klawisz(&n, NAV_K_PLUS, false);
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_DZW_ZAPISZ && n.dzw_gl == NAV_DZ_GLOS_MAX && n.dzw_ekr == NAV_DZ_LISTA, "START zapisuje");
    nav_klawisz(&n, NAV_K_PLUS, false); nav_klawisz(&n, NAV_K_OK, false); OK(n.dzw_ekr == NAV_DZ_RODZ, "rodzaj pisku");
    for (int i = 0; i < 9; i++) nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.dzw_ro == NAV_DR_N - 1, "rodzaje bez zapetlania");
    nav_klawisz(&n, NAV_K_PW, false); OK(n.ekran == NAV_E_STRONA && n.dzw_ro == 0 && n.dzw_gl == NAV_DZ_GLOS_MAX, "MENU zamyka bez zapisu");
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_DZWIEKI; nav_klawisz(&n, NAV_K_OK, false); nav_klawisz(&n, NAV_K_BK, false);
    OK(n.ekran == NAV_E_MENU, "STOP z dzwiekow -> menu");
    n.poz = NAV_M_USPIJ;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_USPIJ, "uspij");
    /* jasnosc: +/- co 5, granice -40..50, STOP cofa, OK zatwierdza */
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_JASNOSC;
    nav_klawisz(&n, NAV_K_OK, false);
    OK(n.ekran == NAV_E_JASNOSC, "edycja jasnosci");
    OK(nav_klawisz(&n, NAV_K_PLUS, false) == NAV_A_JAS_ZMIANA && n.jas_przes == 20, "+5");
    OK(nav_klawisz(&n, NAV_K_BK, false) == NAV_A_JAS_ZMIANA && n.jas_przes == 15 && n.ekran == NAV_E_MENU, "STOP cofa");
    nav_klawisz(&n, NAV_K_OK, false);
    for (int i = 0; i < 30; i++) nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.jas_przes == NAV_JAS_MAX, "gorna granica");
    OK(nav_klawisz(&n, NAV_K_PLUS, false) == NAV_A_NIC, "za granica bez akcji");
    for (int i = 0; i < 30; i++) nav_klawisz(&n, NAV_K_MINUS, false);
    OK(n.jas_przes == NAV_JAS_MIN, "dolna granica");
    nav_klawisz(&n, NAV_K_OK, false);
    OK(n.ekran == NAV_E_MENU && n.jas_przes == NAV_JAS_MIN, "OK zatwierdza");
    nav_klawisz(&n, NAV_K_OK, false); nav_klawisz(&n, NAV_K_PLUS, false);
    OK(nav_klawisz(&n, NAV_K_PW, false) == NAV_A_NIC && n.ekran == NAV_E_STRONA && n.jas_przes == NAV_JAS_MIN + 5, "MENU zamyka z zapisem");
    OK(nav_strona_nazwa(NAV_S_GPS)[0] == 'G' && nav_menu_nazwa(NAV_M_ZERUJ)[0] == 'Z', "nazwy");
    /* lista czujnikow - "Szukaj", 2 znalezione, 3 dodane; "+"/"-" po liscie BEZ zawijania, START dodaje/otwiera, STOP cofa, MENU zamyka */
    nav_init(&n, 0);
    nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_CZUJNIKI;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_OTWORZ, "otwarcie listy");
    nav_cz_ustaw(&n, 3, 2);
    OK(n.cz_n == 6 && n.cz_nd == 3 && n.cz_poz == 0, "dlugosci listy");
    nav_klawisz(&n, NAV_K_MINUS, false);
    OK(n.cz_poz == 0, "minus na pierwszej: stoi");
    for (int i = 0; i < 5; i++) nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.cz_poz == 5, "plus dochodzi do ostatniej");
    nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.cz_poz == 5, "plus na ostatniej: stoi");
    n.cz_poz = 0;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_SZUKAJ && n.cz_ekr == NAV_CZ_LISTA && n.cz_poz == 0, "START na Szukaj = szukanie");
    n.cz_poz = 3;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_NIC && n.cz_ekr == NAV_CZ_SZCZEGOLY, "START na dodanym = szczegoly");
    nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.cz_poz == 3, "w szczegolach +/- nic nie robia");
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_NIC && n.cz_ekr == NAV_CZ_USUN, "START w szczegolach = pytanie o usuniecie");
    nav_klawisz(&n, NAV_K_BK, false);
    OK(n.cz_ekr == NAV_CZ_SZCZEGOLY, "STOP z pytania -> szczegoly");
    nav_klawisz(&n, NAV_K_BK, false);
    OK(n.cz_ekr == NAV_CZ_LISTA && n.ekran == NAV_E_CZUJNIKI, "STOP ze szczegolow -> lista");
    nav_klawisz(&n, NAV_K_OK, false); nav_klawisz(&n, NAV_K_OK, false);
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_USUN && n.cz_ekr == NAV_CZ_LISTA && n.cz_poz == 3, "trzeci START usuwa");
    nav_cz_ustaw(&n, 2, 2);
    n.cz_poz = 2;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_DODAJ && n.cz_ekr == NAV_CZ_LISTA, "START na znalezionym = dodaj");
    nav_cz_ustaw(&n, 3, 1);
    n.cz_poz = 4; nav_cz_ustaw(&n, 3, 0);
    OK(n.cz_poz == 3, "lista krotsza: kursor na ostatnim");
    nav_klawisz(&n, NAV_K_OK, false); OK(n.cz_ekr == NAV_CZ_SZCZEGOLY, "szczegoly ostatniego");
    nav_cz_ustaw(&n, 0, 0);
    OK(n.cz_ekr == NAV_CZ_LISTA && n.cz_poz == 0, "urzadzenie zniklo spod szczegolow: lista, kursor na Szukaj");
    nav_cz_ustaw(&n, 2, 1); n.cz_poz = 2; nav_klawisz(&n, NAV_K_OK, false); n.cz_poz = 1; nav_cz_ustaw(&n, 2, 1);
    OK(n.cz_ekr == NAV_CZ_LISTA, "szczegoly nigdy dla znalezionego");
    nav_init(&n, 0); nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_CZUJNIKI; nav_klawisz(&n, NAV_K_OK, false); nav_cz_ustaw(&n, 0, 0);
    OK(n.cz_n == 1 && nav_klawisz(&n, NAV_K_PLUS, false) == NAV_A_NIC && n.cz_poz == 0 && nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_SZUKAJ, "pusta lista: samo Szukaj");
    OK(nav_klawisz(&n, NAV_K_BK, false) == NAV_A_NIC && n.ekran == NAV_E_MENU, "STOP z listy wraca do menu");
    nav_klawisz(&n, NAV_K_OK, false);
    OK(nav_klawisz(&n, NAV_K_BK, true) == NAV_A_NIC && n.ekran == NAV_E_CZUJNIKI, "dlugie przyciski na liscie: nic");
    /* znalezione, ktore zastapiloby dodane: START -> pytanie, START -> dodaj, STOP -> bez zmian; wolne miejsce = jeden START */
    nav_init(&n, 0); nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_CZUJNIKI; nav_klawisz(&n, NAV_K_OK, false); nav_cz_ustaw(&n, 2, 2);
    n.cz_poz = 1; n.cz_zast = true;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_NIC && n.cz_ekr == NAV_CZ_ZASTAP, "START na zastepujacym = pytanie");
    nav_klawisz(&n, NAV_K_PLUS, false);
    OK(n.cz_poz == 1 && n.cz_ekr == NAV_CZ_ZASTAP, "w pytaniu +/- nic nie robia");
    OK(nav_klawisz(&n, NAV_K_BK, false) == NAV_A_NIC && n.cz_ekr == NAV_CZ_LISTA && n.ekran == NAV_E_CZUJNIKI && n.cz_poz == 1, "STOP: bez zmian, z powrotem na liscie");
    nav_klawisz(&n, NAV_K_OK, false);
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_DODAJ && n.cz_ekr == NAV_CZ_LISTA, "drugi START dodaje (zastepuje)");
    n.cz_zast = false; n.cz_poz = 2;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_CZ_DODAJ && n.cz_ekr == NAV_CZ_LISTA, "wolne miejsce: jeden START dodaje");
    n.cz_zast = true; n.cz_poz = 1; nav_klawisz(&n, NAV_K_OK, false);
    nav_cz_ustaw(&n, 2, 0);
    OK(n.cz_ekr == NAV_CZ_LISTA, "w pytaniu znalezione zniklo (kursor poza lista): z powrotem na liste");
    nav_cz_ustaw(&n, 2, 3); n.cz_poz = 1; n.cz_zast = true; nav_klawisz(&n, NAV_K_OK, false); nav_cz_ustaw(&n, 2, 3);
    OK(n.cz_ekr == NAV_CZ_ZASTAP, "w pytaniu lista sie wydluzyla: pytanie zostaje");
    OK(nav_klawisz(&n, NAV_K_PW, false) == NAV_A_NIC && n.ekran == NAV_E_STRONA && n.cz_ekr == NAV_CZ_LISTA, "MENU zamyka");
    /* Menu > Kolo zaraz po Czujnikach; wybor rozmiaru, korekta obwodu +/-5 mm, START zapisuje, STOP cofa bez zapisu */
    OK(NAV_M_KOLO == NAV_M_CZUJNIKI + 1 && !strcmp(nav_menu_nazwa(NAV_M_KOLO), "Ko\xC5\x82o") && !strcmp(nav_kolo_nazwa(1), "29\""), "pozycja Kolo po Czujnikach");
    nav_init(&n, 0); nav_klawisz(&n, NAV_K_PW, false); n.poz = NAV_M_KOLO;
    OK(nav_klawisz(&n, NAV_K_OK, false) == NAV_A_KOLO_OTWORZ && n.ekran == NAV_E_KOLO && n.kolo_ekr == NAV_KOLO_WYBOR, "START na Kolo -> ekran wyboru");
    #define KL(k) nav_klawisz(&n, k, false)
    #define KOLO_OD(r) do { n.kolo_zap[0] = n.kolo_mm[0] = 2105; n.kolo_zap[1] = n.kolo_mm[1] = 2288; n.kolo_zap[2] = n.kolo_mm[2] = 1925; n.kolo_rozm = n.kolo_zrozm = r; } while (0)
    KOLO_OD(0);
    /* kolo i opona */
    KL(NAV_K_MINUS); OK(n.kolo_spos == NAV_KS_OPONA, "sposoby: na poczatku stoi");
    OK(KL(NAV_K_OK) == NAV_A_NIC && n.kolo_ekr == NAV_KOLO_ROZMIAR, "START -> rozmiar kola");
    KL(NAV_K_MINUS); OK(n.kolo_rozm == 0, "rozmiar bez zapetlania");
    KL(NAV_K_PLUS); OK(n.kolo_rozm == 6, "pod 700C jest 32"); for (int i = 0; i < 9; i++) KL(NAV_K_PLUS);
    OK(n.kolo_rozm == 8, "ostatni rozmiar 16, dalej stoi");
    KL(NAV_K_BK); OK(n.kolo_ekr == NAV_KOLO_WYBOR && n.kolo_rozm == 0, "STOP: zapisany rozmiar wraca");
    KL(NAV_K_OK); KL(NAV_K_OK); OK(n.kolo_ekr == NAV_KOLO_RODZAJ && n.kolo_rodz == 0, "700C: pytanie szosa czy gravel");
    KL(NAV_K_OK); OK(n.kolo_ekr == NAV_KOLO_OPONA && n.kolo_op == 6, "opony: kursor na 24 (2105 mm)");
    KL(NAV_K_BK); OK(n.kolo_ekr == NAV_KOLO_RODZAJ, "STOP z opon -> rodzaj"); KL(NAV_K_BK); OK(n.kolo_ekr == NAV_KOLO_ROZMIAR, "STOP -> rozmiar");
    KL(NAV_K_OK); KL(NAV_K_OK); KL(NAV_K_PLUS); KL(NAV_K_PLUS); KL(NAV_K_PLUS);
    OK(KL(NAV_K_OK) == NAV_A_KOLO_ZAPISZ && n.ekran == NAV_E_MENU && n.kolo_mm[0] == 2130 && n.kolo_mm[1] == 2288, "700x28 zapisane, inne bez zmian");
    KL(NAV_K_OK); KOLO_OD(1); KL(NAV_K_OK); KL(NAV_K_OK); OK(n.kolo_ekr == NAV_KOLO_OPONA && n.kolo_op == 1, "29: od razu opony MTB, kursor na 2.1");
    KL(NAV_K_BK); OK(n.kolo_ekr == NAV_KOLO_ROZMIAR, "29: STOP z opon -> rozmiar"); KL(NAV_K_BK); KL(NAV_K_BK);
    /* wpisywanie mm */
    KL(NAV_K_OK); KOLO_OD(2); n.kolo_spos = NAV_KS_MM; KL(NAV_K_OK);
    OK(n.kolo_ekr == NAV_KOLO_KOREKTA && n.kolo_cyf == 0, "wpisywanie od tysiecy");
    KL(NAV_K_PLUS); OK(n.kolo_mm[2] == 2925, "1 -> 2"); KL(NAV_K_PLUS); OK(n.kolo_mm[2] == 1925, "2 -> 1 (tylko 1 i 2)"); KL(NAV_K_MINUS);
    KL(NAV_K_OK); KL(NAV_K_PLUS); OK(n.kolo_mm[2] == 2025, "setki: 9 -> 0 bez przeniesienia");
    KL(NAV_K_OK); KL(NAV_K_MINUS); OK(n.kolo_mm[2] == 2015, "dziesiatki");
    KL(NAV_K_BK); OK(n.kolo_cyf == 1 && n.kolo_mm[2] == 2015, "STOP: poprzednia cyfra"); KL(NAV_K_OK);
    KL(NAV_K_OK); for (int i = 0; i < 6; i++) KL(NAV_K_MINUS);
    OK(n.kolo_mm[2] == 2019, "jednosci: 0 -> 9 bez pozyczki");
    OK(nav_klawisz(&n, NAV_K_OK, true) == NAV_A_NIC && n.kolo_ekr == NAV_KOLO_KOREKTA, "dlugie przyciski: nic");
    OK(KL(NAV_K_OK) == NAV_A_KOLO_ZAPISZ && n.kolo_rozm == 2 && n.kolo_mm[2] == 2019 && n.ekran == NAV_E_MENU, "START na ostatniej cyfrze zapisuje");
    KL(NAV_K_OK); KOLO_OD(0); KL(NAV_K_OK); KL(NAV_K_PLUS); KL(NAV_K_BK);
    OK(n.kolo_ekr == NAV_KOLO_WYBOR && n.kolo_mm[0] == 2105, "STOP na pierwszej cyfrze: bez zapisu");
    /* pomiar z GPS */
    KL(NAV_K_PLUS); KL(NAV_K_PLUS); OK(n.kolo_spos == NAV_KS_GPS, "ostatni sposob, dalej stoi");
    OK(KL(NAV_K_OK) == NAV_A_KOLO_GPS && n.kolo_ekr == NAV_KOLO_GPS, "start pomiaru");
    OK(KL(NAV_K_OK) == NAV_A_NIC && KL(NAV_K_PLUS) == NAV_A_NIC && n.kolo_ekr == NAV_KOLO_GPS, "w trakcie START i + nic nie robia");
    n.kolo_wyn = 500; OK(KL(NAV_K_OK) == NAV_A_NIC, "bzdurnego wyniku nie zapisze");
    KL(NAV_K_BK); OK(n.kolo_ekr == NAV_KOLO_WYBOR && n.kolo_mm[0] == 2105, "STOP przerywa bez zapisu");
    KL(NAV_K_OK); OK(n.kolo_wyn == 0, "nowy pomiar od zera"); n.kolo_wyn = 2098;
    OK(KL(NAV_K_OK) == NAV_A_KOLO_ZAPISZ && n.kolo_mm[0] == 2098, "wynik z GPS zapisany");
    KL(NAV_K_OK); KL(NAV_K_BK); OK(n.ekran == NAV_E_MENU, "STOP na ekranie Kolo -> menu");
    KL(NAV_K_OK); OK(KL(NAV_K_PW) == NAV_A_NIC && n.ekran == NAV_E_STRONA && n.kolo_ekr == NAV_KOLO_WYBOR, "MENU zamyka");
    printf("nav: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
