/* Testy stref i wykresu. */
#include <stdio.h>
#include "../strefy.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

int main(void)
{
    strefy_ust.ftp = 200; strefy_ust.hr_max = 200;
    OK(strefa_nr(STR_MOC, 0) == 0 && strefa_nr(STR_MOC, 100) == 0, "moc ponizej 55% = Z1");
    OK(strefa_nr(STR_MOC, 110) == 1, "55% = Z2");
    OK(strefa_nr(STR_MOC, 200) == 3, "100% FTP = Z4");
    OK(strefa_nr(STR_MOC, 236) == 4, "118% = Z5");
    OK(strefa_nr(STR_MOC, 1000) == 6, "500% = Z7 (ostatnia)");
    OK(strefa_nr(STR_HR, 164) == 3, "82% = Z4");
    OK(strefa_nr(STR_HR, 250) == 4, "ponad max = Z5");
    OK(strefy_proc(STR_MOC, 236) == 118, "procent FTP");
    strefy_ust.ftp = 0; OK(strefa_nr(STR_MOC, 300) == 0, "FTP 0 nie dzieli przez zero");
    static wykres_t w;
    int p, h;
    OK(!wykres_probka(&w, 0, &p, &h), "pusty");
    for (int i = 0; i < 310; i++) wykres_dodaj(&w, i, 100 + i % 50);
    OK(w.ile == WYK_N, "pelny");
    OK(wykres_probka(&w, 0, &p, &h) && p == 309, "najnowsza");
    OK(wykres_probka(&w, 299, &p, &h) && p == 10, "najstarsza");
    OK(!wykres_probka(&w, 300, &p, &h), "za stara");
    wykres_dodaj(&w, -5, -1); OK(wykres_probka(&w, 0, &p, &h) && p == -1 && h == 0, "brak danych");
    printf("strefy: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
