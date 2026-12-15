/* Testy krzyzowki i funkcji. */
#include <stdio.h>
#include <string.h>
#include "../krzyz.h"
#include "../funkcje.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

int main(void)
{
    krz_t k;
    krz_domyslne(&k);
    OK(k.np >= 8 && k.akt == 0 && krz_funkcja(&k) == FUN_EKRAN_JAZDA, "start = ekran Jazda");
    /* kazda funkcja z ukladu domyslnego ma opis */
    for (int p = 0; p < k.np; p++)
        for (int f = 0; f < k.p[p].n; f++) OK(fun_opis(k.p[p].f[f]) != 0, "opis funkcji");
    /* zestaw A: START poziom, + funkcja */
    OK(krz_przycisk(&k, KRZ_K_OK, KRZ_KROTKO, false) == KRZ_A_POZ_NAST && k.akt == 1, "START = poziom nizej");
    OK(krz_przycisk(&k, KRZ_K_BK, KRZ_KROTKO, false) == KRZ_A_POZ_POPRZ && k.akt == 0, "STOP = poziom wyzej");
    OK(krz_granica(&k, KRZ_A_POZ_POPRZ), "pierwszy wiersz = brzeg");
    krz_przycisk(&k, KRZ_K_BK, KRZ_KROTKO, false);
    OK(k.akt == 0, "wiersze bez zapetlenia (STOP na pierwszym zostaje)");
    k.akt = k.np - 1;
    OK(krz_granica(&k, KRZ_A_POZ_NAST) && !krz_granica(&k, KRZ_A_POZ_POPRZ), "ostatni wiersz = brzeg w dol");
    krz_przycisk(&k, KRZ_K_OK, KRZ_KROTKO, false);
    OK(k.akt == k.np - 1, "START na ostatnim zostaje");
    k.akt = 0;
    /* PAMIEC: wybor w poziomie Moc zostaje po wizycie na innym poziomie */
    k.akt = 2;
    krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    OK(krz_funkcja(&k) == 109, "Moc: trzecia funkcja = moc 10 s");
    krz_przycisk(&k, KRZ_K_OK, KRZ_KROTKO, false);
    krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    OK(krz_funkcja(&k) == 127, "Tetno: druga funkcja");
    krz_przycisk(&k, KRZ_K_OK, KRZ_KROTKO, false);
    krz_przycisk(&k, KRZ_K_BK, KRZ_KROTKO, false);
    krz_przycisk(&k, KRZ_K_BK, KRZ_KROTKO, false);
    OK(k.akt == 2 && krz_funkcja(&k) == 109, "powrot na Moc -> ta sama funkcja");
    OK(krz_funkcja_poz(&k, 3) == 127, "Tetno pamieta swoje");
    /* krotko wstecz, funkcje NIE zawijaja */
    krz_przycisk(&k, KRZ_K_MINUS, KRZ_KROTKO, false);
    krz_przycisk(&k, KRZ_K_MINUS, KRZ_KROTKO, false);
    OK(krz_funkcja(&k) == k.p[2].f[0] && krz_granica(&k, KRZ_A_FUN_POPRZ), "na pierwszej funkcji = brzeg");
    krz_przycisk(&k, KRZ_K_MINUS, KRZ_KROTKO, false);
    OK(krz_funkcja(&k) == k.p[2].f[0], "- na pierwszej funkcji zostaje");
    k.zawijaj = true;   /* stary zapis z flash/telefonu - nadal bez zapetlenia */
    k.wyb[2] = (uint8_t)(k.p[2].n - 1);
    OK(krz_granica(&k, KRZ_A_FUN_NAST), "ostatnia funkcja = brzeg");
    krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    OK(krz_funkcja(&k) == k.p[2].f[k.p[2].n - 1], "+ na ostatniej zostaje mimo starej flagi");
    OK(!krz_granica(&k, KRZ_A_TRENING), "granica tylko dla nawigacji");
    /* dlugie: trening i okrazenie do wykonania przez main.c, bez zmiany widoku */
    int akt = k.akt;
    OK(krz_przycisk(&k, KRZ_K_OK, KRZ_DLUGO, false) == KRZ_A_TRENING && k.akt == akt, "START dlugo = trening");
    OK(krz_przycisk(&k, KRZ_K_BK, KRZ_DLUGO, false) == KRZ_A_OKRAZENIE, "STOP dlugo = okrazenie");
    OK(krz_przycisk(&k, KRZ_K_BK, KRZ_BDLUGO, false) == KRZ_A_KONIEC, "STOP 3 s = koniec");
    OK(krz_ma_bdlugo(&k, KRZ_K_BK) && !krz_ma_bdlugo(&k, KRZ_K_OK), "bardzo dlugo tylko STOP i MENU");
    /* zoom bez mapy = poziom startowy */
    OK(krz_przycisk(&k, KRZ_K_PLUS, KRZ_DLUGO, false) == KRZ_A_POZ_START && k.akt == 0, "dlugi + bez zoomu -> start");
    k.akt = 3;
    OK(krz_przycisk(&k, KRZ_K_PLUS, KRZ_DLUGO, true) == KRZ_A_ZOOM_P && k.akt == 3, "dlugi + z zoomem");
    /* zestaw B */
    krz_zestaw(&k, 'B');
    OK(krz_przycisk(&k, KRZ_K_OK, KRZ_KROTKO, false) == KRZ_A_TRENING, "B: START krotko = trening");
    /* zestaw C: + po wszystkich funkcjach po kolei, przez granice poziomow */
    krz_domyslne(&k);
    krz_zestaw(&k, 'C');
    for (int i = 0; i < k.p[0].n; i++) krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    OK(k.akt == 1 && k.wyb[1] == 0, "C: za koncem poziomu nastepny poziom");
    krz_przycisk(&k, KRZ_K_MINUS, KRZ_KROTKO, false);
    OK(k.akt == 0 && k.wyb[0] == k.p[0].n - 1, "C: wstecz na koniec poprzedniego");
    k.akt = 0; k.wyb[0] = 0;
    OK(krz_granica(&k, KRZ_A_FUN_POPRZ), "C: poczatek krzyzowki = brzeg");
    k.akt = (uint8_t)(k.np - 1); k.wyb[k.akt] = (uint8_t)(k.p[k.akt].n - 1);
    krz_przycisk(&k, KRZ_K_PLUS, KRZ_KROTKO, false);
    OK(k.akt == k.np - 1 && krz_granica(&k, KRZ_A_FUN_NAST), "C: koniec krzyzowki bez zapetlenia");
    /* bez zawijania */
    krz_domyslne(&k);
    k.zawijaj = false;
    krz_przycisk(&k, KRZ_K_MINUS, KRZ_KROTKO, false);
    OK(k.akt == 0, "bez zawijania zostaje na pierwszym");

    /* przejscie do funkcji (menu szybkie: po szukaniu czujnikow ekran Czujniki) */
    OK(krz_idz(&k, FUN_EKRAN_CZUJNIKI) && krz_funkcja(&k) == FUN_EKRAN_CZUJNIKI, "idz do Czujniki");
    OK(!krz_idz(&k, 9999), "idz do nieznanej");

    /* funkcje: format wartosci */
    char b[16];
    staty_t s; staty_init(&s);
    fun_dane_t d = { .st = &s, .v10 = 285, .hr = 0, .pwr = -1, .cad = 88, .alt = 312, .alt_ok = true,
                     .hpa10 = 9823, .temp10 = -35, .temp_ok = true, .bat = 77, .sat_u = 7, .sat_v = 12,
                     .godz = 9, .min = 5, .zegar_ok = true };
    OK(fun_wartosc(1, &d, b, sizeof b) && !strcmp(b, "28.5"), "predkosc 28.5 (bez malej cyfry)");
    OK(!fun_wartosc(126, &d, b, sizeof b) && !strcmp(b, "--"), "tetno 0 = brak");
    OK(!fun_wartosc(105, &d, b, sizeof b), "moc brak");
    OK(!fun_wartosc(2, &d, b, sizeof b), "srednia przed treningiem = brak");
    OK(fun_wartosc(10, &d, b, sizeof b) && !strcmp(b, "-3.5"), "temperatura ujemna");
    OK(fun_wartosc(163, &d, b, sizeof b) && !strcmp(b, "982.3"), "cisnienie");
    OK(fun_wartosc(34, &d, b, sizeof b) && !strcmp(b, "7/12"), "satelity");
    OK(fun_wartosc(8, &d, b, sizeof b) && !strcmp(b, "09:05"), "godzina");
    staty_start_pauza(&s);
    s.jazda.czas_ms = 3725000; s.jazda.dyst_mm = 12345678;
    OK(fun_wartosc(5, &d, b, sizeof b) && !strcmp(b, "1:02:05"), "czas h:mm:ss");
    s.jazda.czas_ms = 125000;
    OK(fun_wartosc(5, &d, b, sizeof b) && !strcmp(b, "2:05"), "czas m:ss");
    OK(fun_wartosc(4, &d, b, sizeof b) && !strcmp(b, "12.3"), "dystans 12.3");
    s.jazda.dyst_mm = 123456789;
    OK(fun_wartosc(4, &d, b, sizeof b) && !strcmp(b, "123"), "dystans od 100 km bez ulamka");
    OK(fun_wartosc(57, &d, b, sizeof b) && !strcmp(b, "1"), "okrazenie 1");
    OK(!fun_wartosc(9999, &d, b, sizeof b), "nieznana funkcja");
    d.prawa = 52; OK(fun_wartosc(99, &d, b, sizeof b) && !strcmp(b, "48/52"), "balans lewa/prawa");
    d.prawa = -1; OK(!fun_wartosc(99, &d, b, sizeof b), "balans: miernik nie podaje");
    printf("krzyz: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
