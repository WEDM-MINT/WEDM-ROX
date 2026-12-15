/* Testy strojenia. */
#include <stdio.h>
#include <string.h>
#include "../strojenie.h"
static int bl;
#define OK(w, ...) do { if (!(w)) { bl++; printf("BLAD %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
int main(void)
{
    sj_domyslne();
    OK(SJ(AUTOWYL_S) == 300 && SJ(WYP_MG) == 12000, "domyslne");
    for (int i = 0; i < SJ_N; i++) OK(sj_def[i].nazwa && sj_def[i].dom >= sj_def[i].min && sj_def[i].dom <= sj_def[i].max, "wiersz %d", i);
    for (int i = 0; i < SJ_N; i++) for (int k = i + 1; k < SJ_N; k++) OK(strcmp(sj_def[i].nazwa, sj_def[k].nazwa), "dubel %d %d", i, k);
    OK(sj_szukaj("budz") == SJ_BUDZ_MG && sj_szukaj("nie_ma") == -1, "szukaj");
    OK(sj_ustaw(SJ_BUDZ_MG, 400) && SJ(BUDZ_MG) == 400, "ustaw");
    OK(!sj_ustaw(SJ_BUDZ_MG, 99999) && SJ(BUDZ_MG) == 400, "poza zakresem bez zmiany");
    static uint32_t strona[1024]; memset(strona, 0xFF, sizeof strona);
    OK(sj_najnowszy(strona) == -1 && sj_wolny(strona) == 0, "pusta strona");
    sj_spakuj(strona);
    sj_ustaw(SJ_BUDZ_MG, 500); sj_spakuj(strona + SJ_SLOT);
    sj_domyslne();
    OK(sj_najnowszy(strona) == 1 && sj_wolny(strona) == 2, "dwa wpisy");
    OK(sj_rozpakuj(strona + sj_najnowszy(strona) * SJ_SLOT) && SJ(BUDZ_MG) == 500, "odczyt najnowszego");
    strona[SJ_SLOT + 3] ^= 1; sj_domyslne();
    OK(sj_najnowszy(strona) == 0, "uszkodzony wpis pominiety");
    OK(!sj_rozpakuj(strona + SJ_SLOT) && SJ(BUDZ_MG) == 250, "zly crc nie zmienia");
    /* starszy wpis z mniejsza liczba nastaw czyta sie dalej, reszta fabryczna */
    memset(strona, 0xFF, sizeof strona); sj_domyslne();
    sj_ustaw(SJ_BUDZ_MG, 700); sj_ustaw(SJ_WYLACZ_S, 900); sj_spakuj(strona);
    strona[1] = SJ_BUDZ_MG + 1;                    /* udajemy wersje, ktora konczyla sie na "budz" */
    strona[2 + SJ_BUDZ_MG + 1] = sj_crc_test(strona, 2 + SJ_BUDZ_MG + 1);
    sj_domyslne();
    OK(sj_najnowszy(strona) == 0 && sj_rozpakuj(strona) && SJ(BUDZ_MG) == 700 && SJ(WYLACZ_S) == 300, "stary wpis + fabryczne");
    /* dziura po zlym zapisie nie ukrywa dalszych wpisow */
    memset(strona, 0xFF, sizeof strona); sj_domyslne(); sj_ustaw(SJ_BUDZ_MG, 600);
    sj_spakuj(strona + 2 * SJ_SLOT);
    OK(sj_najnowszy(strona) == 2, "wpis za dziura znaleziony");
    /* granice zakresu */
    OK(sj_ustaw(SJ_BUDZ_MG, sj_def[SJ_BUDZ_MG].max) && sj_ustaw(SJ_BUDZ_MG, sj_def[SJ_BUDZ_MG].min), "granice ustaw");
    OK(!sj_ustaw(SJ_BUDZ_MG, sj_def[SJ_BUDZ_MG].max + 1) && !sj_ustaw(SJ_BUDZ_MG, sj_def[SJ_BUDZ_MG].min - 1), "poza granica");
    sj_ustaw(SJ_BUDZ_MG, sj_def[SJ_BUDZ_MG].max); sj_spakuj(strona); sj_domyslne();
    OK(sj_rozpakuj(strona) && SJ(BUDZ_MG) == sj_def[SJ_BUDZ_MG].max, "max przezywa zapis");
    char b[2000]; int n = sj_lista(b, sizeof b);
    OK(n > 0 && strstr(b, "budz") && strstr(b, "fabr."), "lista");
    /* nastawy kola; zapis z v0.52 (23 nastawy, bez kola) czyta sie dalej, nic z niego nie ginie, kolo dostaje fabryczne */
    sj_domyslne();
    OK(SJ(KOLO_ROZM) == 0 && sj_w[SJ_KOLO_700] == 2105 && sj_w[SJ_KOLO_29] == 2288 && sj_w[SJ_KOLO_24] == 1925 && KOLO_MM() == 2105, "kolo: fabryczne 700C 2105, 29\" 2288, 24\" 1925");
    OK(SJ_KOLO_ROZM == 23 && SJ_KOLO_700 == SJ_KOLO_ROZM + 1 && SJ_KOLO_29 == SJ_KOLO_700 + 1 && SJ_KOLO_24 == SJ_KOLO_29 + 1, "nowe nastawy na koncu listy, po kolei (stare zapisy czytelne)");
    OK(sj_szukaj("kolo") == SJ_KOLO_ROZM && sj_szukaj("kolo_29") == SJ_KOLO_29, "kolo: nazwy do rox stroj");
    memset(strona, 0xFF, sizeof strona); sj_domyslne();
    for (int i = 0; i < SJ_N; i++) sj_w[i] = sj_def[i].min + (sj_def[i].max - sj_def[i].min) / 3;     /* rozpoznawalne, rozne wartosci */
    sj_spakuj(strona);
    strona[1] = SJ_KOLO_ROZM;                                      /* udajemy v0.52: tyle nastaw, ile bylo przed kolem */
    strona[2 + SJ_KOLO_ROZM] = sj_crc_test(strona, 2 + SJ_KOLO_ROZM);
    int32_t przed[SJ_N]; memcpy(przed, sj_w, sizeof przed);
    sj_domyslne();
    OK(sj_najnowszy(strona) == 0 && sj_rozpakuj(strona), "zapis v0.52 wazny");
    for (int i = 0; i < SJ_KOLO_ROZM; i++) OK(sj_w[i] == przed[i], "nastawa %d z zapisu v0.52 zachowana", i);
    OK(SJ(KOLO_ROZM) == 0 && KOLO_MM() == 2105 && sj_w[SJ_KOLO_29] == 2288 && sj_w[SJ_KOLO_24] == 1925, "kolo po zapisie v0.52 = fabryczne");
    sj_domyslne(); sj_ustaw(SJ_KOLO_ROZM, 1); sj_ustaw(SJ_KOLO_29, 2301); sj_ustaw(SJ_KOLO_24, 1910);
    memset(strona, 0xFF, sizeof strona); sj_spakuj(strona); sj_domyslne();
    OK(sj_rozpakuj(strona) && SJ(KOLO_ROZM) == 1 && KOLO_MM() == 2301 && sj_w[SJ_KOLO_24] == 1910 && sj_w[SJ_KOLO_700] == 2105, "kolo: zapis i odczyt");
    strona[2 + SJ_KOLO_ROZM] = 9;                                  /* zly rozmiar kola w zapisie (poza 0..8) -> fabryczny, nie wyjscie poza tablice */
    strona[SJ_SLOW - 1] = sj_crc_test(strona, SJ_SLOW - 1);
    OK(sj_rozpakuj(strona) && SJ(KOLO_ROZM) == 0 && KOLO_MM() == 2105, "zly rozmiar kola w zapisie -> 700C");
    sj_domyslne();
    char bl2[8192]; n = sj_lista(bl2, sizeof bl2);
    OK(n > 0 && n < 8191, "rox stroj miesci sie w buforze konsoli 8192 (jest %d)", n);
    /* numer nastawy = miejsce w zapisie we flash; nowe tylko na koncu (nie zmieniac tych liczb) */
    OK(SJ_AUTOWYL_S == 0 && SJ_KOLO_24 == 26 && sj_szukaj("moc_waga") == 27 && sj_szukaj("podj_wynik") == 33 && sj_szukaj("asy_wl") == 38
        && sj_szukaj("cel_km") == 46 && sj_szukaj("serwis_km") == 51 && SJ_KOLO_275 == 52 && SJ_KOLO_32 == 55 && SJ_KOLO_16 == 57 && SJ_DZW_GLOS == 58 && SJ_DZW_RODZ == 59, "kolejnosc nastaw w zapisie zamrozona");
    printf("strojenie: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl ? 1 : 0;
}
