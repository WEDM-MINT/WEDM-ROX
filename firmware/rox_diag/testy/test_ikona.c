/* Testy rysowania ikon. */
#include <stdio.h>
#include <string.h>
#include "../ikona.h"
#include "../ikony.h"
static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)
int main(void)
{
    OK(ikona_mieszaj(0, 0xFFFF, 0) == 0 && ikona_mieszaj(0, 0xFFFF, 3) == 0xFFFF, "alfa 0 i 3");
    uint16_t m = ikona_mieszaj(0, 0xFFFF, 2);
    OK((m >> 11) == 20 && ((m >> 5) & 63) == 42, "alfa 2/3");
    static const uint8_t t[] = {5, 2, 2, 0xC0, 0x00, 0x00, 0x03};   /* (0,0)=3, (4,1)=3 w drugim bajcie wiersza */
    uint16_t fb[4 * 3]; memset(fb, 0, sizeof fb);
    OK(ikona_rysuj(fb, 4, 3, t, 0, 0, 0x1234) == 5, "szerokosc");
    OK(fb[0] == 0x1234 && fb[1] == 0, "piksel pelny");
    memset(fb, 0, sizeof fb);
    ikona_rysuj(fb, 4, 3, t, -1, 2, 0x1234);                      /* wychodzi poza ekran - bez zapisu poza bufor */
    int n = 0; for (int i = 0; i < 12; i++) n += fb[i] != 0;
    OK(n == 0, "obcinanie");
    OK(ico_HEART[0] == 28 && ico_HEART[1] == 25 && ico_HEART[2] == 2, "naglowek ikony serca");
    OK(ico_TRASA[0] == 28 && ico_KOMPAS[0] == 28 && ico_SKOK[0] == 28, "trasa, kompas, skok");
    {   /* bateria z poziomem */
        static uint16_t e[20 * 40]; memset(e, 0, sizeof e);
        ikona_bateria(e, 40, 20, 0, 0, 50, 0xFFFF, 0x07E0);
        OK(e[5 * 40 + 3] == 0x07E0 && e[5 * 40 + 12] == 0x07E0 && e[5 * 40 + 13] == 0, "50% = 10 kolumn");
        memset(e, 0, sizeof e); ikona_bateria(e, 40, 20, 0, 0, 1, 0xFFFF, 0x07E0);
        OK(e[5 * 40 + 3] == 0x07E0 && e[5 * 40 + 4] == 0, "1% widoczny jako 1 kolumna");
        memset(e, 0, sizeof e); ikona_bateria(e, 40, 20, 0, 0, -1, 0xFFFF, 0x07E0);
        OK(e[5 * 40 + 3] == 0, "nieznany = puste");
        memset(e, 0, sizeof e); ikona_bateria(e, 40, 20, 0, 0, 100, 0xFFFF, 0x07E0); ikona_ladowanie(e, 40, 20, 0, 0, 0xFFFF);
        int bi = 0, cz = 0; for (int j = 3; j <= 12; j++) for (int i = 3; i < 23; i++) { bi += e[j * 40 + i] == 0xFFFF; cz += e[j * 40 + i] == 0; }
        OK(bi > 10 && cz > 5, "blyskawica z czarna obwodka na pelnej baterii");
        OK(ico_KALORIE[0] == 22 && ico_EBIKE[0] == 32 && ico_STATUS[0] == 26 && ico_POBIERANIE[0] == 26 && ico_JASNOSC[0] == 28, "ikony dla aplikacji");
        OK(ico_SWIATLO[0] == 30 && ico_ZAROWKA[0] == 20 && ico_DZWONEK[0] == 24 && ico_GLOSNIK[0] == 30, "swiatlo, zarowka, dzwonek, glosnik");
        OK(ico_CISNIENIE[0] == 28 && ico_PRZERZUTKA[0] == 28 && ico_USPIENIE[0] == 28 && ico_ZAPIS[0] == 26 && ico_MIKROKONTROLER[0] == 28, "ikony systemowe");
        OK(ico_TERMOMETR[0] == 20 && ico_BATERIA[0] == 28 && ico_BATERIA[1] == 16, "termometr i bateria");
    }
    printf("ikona: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
