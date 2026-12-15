/* Testy zapisu trwajacego treningu. */
#include <stdio.h>
#include <string.h>
#include "../tren_zap.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)
static uint32_t obszar[TZ_STRON * 1024];

static void zapisz(const staty_t *s, uint32_t nr)
{
    uint32_t b[TZ_SLOW];
    int w = tz_wolne(obszar);
    if (w < 0) return;
    tz_spakuj(s, nr, b);
    memcpy(obszar + tz_adres(w), b, sizeof b);
}

int main(void)
{
    memset(obszar, 0xFF, sizeof obszar);
    staty_t s, r; staty_init(&s);
    uint32_t nr;
    OK(TZ_NA_STR >= 10, "co najmniej 10 zapisow na strone");
    OK(tz_najnowszy(obszar, &r, &nr) < 0 && tz_wolne(obszar) == 0 && tz_pusty(obszar, 0), "pusty obszar");
    s.stan = ST_PAUZA; s.jazda.dyst_mm = 12345678; s.czas_calk_ms = 3600000; s.okr_nr = 3;
    zapisz(&s, 1);
    OK(tz_najnowszy(obszar, &r, &nr) == 0 && nr == 1 && r.jazda.dyst_mm == 12345678 && r.stan == ST_PAUZA && r.okr_nr == 3, "zapis i odczyt");
    s.jazda.dyst_mm = 20000000; zapisz(&s, 2);
    OK(tz_najnowszy(obszar, &r, &nr) == 1 && r.jazda.dyst_mm == 20000000, "najnowszy wygrywa");
    /* uszkodzony najnowszy (zanik zasilania w trakcie zapisu) -> poprzedni */
    s.jazda.dyst_mm = 30000000; zapisz(&s, 3);
    obszar[tz_adres(2) + 5] ^= 1;
    OK(tz_najnowszy(obszar, &r, &nr) == 1 && nr == 2, "zly CRC -> poprzedni zapis");
    /* niedokonczony zapis (czesc slow 0xFF) zajmuje miejsce - nastepny idzie dalej */
    OK(tz_wolne(obszar) == 3, "wolne za ostatnim zajetym");
    /* przejscie przez granice strony: miejsca nie przekraczaja strony */
    memset(obszar, 0xFF, sizeof obszar);
    for (uint32_t i = 1; i <= (uint32_t)TZ_NA_STR + 2; i++) { s.okr_nr = (uint16_t)i; zapisz(&s, i); }
    OK(tz_adres(TZ_NA_STR) == 1024, "druga strona od poczatku");
    OK(tz_najnowszy(obszar, &r, &nr) == TZ_NA_STR + 1 && r.okr_nr == TZ_NA_STR + 2, "najnowszy na drugiej stronie");
    OK(!tz_pusty(obszar, 1) && tz_pusty(obszar, 2), "pusta strona 3");
    /* pelny obszar */
    memset(obszar, 0xFF, sizeof obszar);
    for (uint32_t i = 1; i <= (uint32_t)TZ_MIEJSC; i++) zapisz(&s, i);
    OK(tz_wolne(obszar) < 0, "pelny obszar");
    OK(tz_najnowszy(obszar, &r, &nr) == TZ_MIEJSC - 1 && nr == (uint32_t)TZ_MIEJSC, "pelny: najnowszy ostatni");
    printf("tren_zap: %s (%d bledow, %d zapisow po %d slow)\n", bl ? "BLAD" : "OK", bl, TZ_MIEJSC, TZ_SLOW);
    return bl != 0;
}
