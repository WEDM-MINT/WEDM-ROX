/* Testy wygladu funkcji. */
#include <stdio.h>
#include <string.h>
#include "../fun_wyglad.h"
#include "../funkcje.h"
#include "../ikony.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

int main(void)
{
    /* kazda zwykla funkcja (nie wlasny ekran) ma ikone; male pola to inne, znane funkcje */
    for (int i = 0; fun_nty(i); i++) {
        uint16_t id = fun_nty(i)->id;
        if (fun_ekran(id)) continue;
        fun_wyglad_t w = fun_wyglad(id);
        OK(w.ikona != 0, "funkcja bez ikony");
        if (!w.ikona) printf("  id %u\n", id);
        OK(strlen(w.dopisek) <= 8, "dopisek krotki");
        uint16_t a, b; fun_male(id, &a, &b);
        OK(a != id && b != id && a != b, "male pola rozne od glownej");
        OK(fun_opis(a) && fun_opis(b), "male pola znane");
        OK(fun_wyglad(a).ikona != w.ikona || w.ikona == ico_MOUNT, "male pole nie powtarza grupy");
    }
    OK(!strcmp(fun_wyglad(108).dopisek, "3 s") && fun_wyglad(108).ikona == ico_BOLT, "moc 3 s");
    OK(!strcmp(fun_wyglad(126).dopisek, "") && fun_wyglad(13).dopisek[0] == 0, "tetno i wysokosc bez napisu");
    uint16_t a, b; fun_male(13, &a, &b); OK(a == 10 && b == 17, "wysokosc: temperatura, podjazdy");
    fun_male(108, &a, &b); OK(a == 126 && b == 135, "moc: tetno, kadencja");
    OK(fun_wyglad(9999).ikona == 0, "nieznana bez ikony");
    /* wariant 3: kolor wiersza */
    {
        uint16_t pr[] = { FUN_EKRAN_JAZDA, 1, 2, 3, 4 };
        uint32_t c = fun_kolor_wiersza(pr, 5);
        OK(c == fun_wyglad(1).rgb, "wiersz Predkosc = kolor predkosci, nie szary ekranu Jazda");
        uint16_t sz[] = { FUN_EKRAN_JAZDA };
        uint32_t g = fun_kolor_wiersza(sz, 1);
        OK(((g >> 16) & 255) == (g & 255), "sam szary -> szary");
    }
    printf("fun_wyglad: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
