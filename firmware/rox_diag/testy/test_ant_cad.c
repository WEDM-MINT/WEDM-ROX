/* Test dekodera kadencji ANT+ na PC. */
#include <stdio.h>
#include <string.h>
#include "../ant_cad.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

/* czujnik obracajacy sie ze stala kadencja: zwraca czas i licznik ostatniego zdarzenia w chwili ms */
static void czujnik(double rpm, uint32_t ms, uint16_t t0, uint16_t n0, uint16_t *t, uint16_t *n)
{
    double okres = 60000.0 / rpm;                       /* ms na obrot */
    uint32_t obrotow = (uint32_t)(ms / okres);
    *n = (uint16_t)(n0 + obrotow);
    *t = (uint16_t)(t0 + (uint32_t)(obrotow * okres * 1024.0 / 1000.0));
}

int main(void)
{
    cad_t c; uint16_t t, n;
    /* 90 obr/min, czujnik 122: wiadomosc co 247 ms, liczenie co 4 wiadomosci */
    cad_init(&c, 4, false);
    for (int i = 0; i < 20; i++) { czujnik(90, (uint32_t)(i * 247), 100, 7, &t, &n); cad_update(&c, t, n); }
    SPR(c.rpm >= 88 && c.rpm <= 92, "90 rpm czujnik 122");
    SPR(c.total >= 5 && c.total <= 8, "suma obrotow: ok. 6 w 4 oknach");

    /* zawiniecie licznikow 16 bit, 60 obr/min */
    cad_init(&c, 4, false);
    for (int i = 0; i < 20; i++) { czujnik(60, (uint32_t)(i * 247), 65000, 65530, &t, &n); cad_update(&c, t, n); }
    SPR(c.rpm >= 58 && c.rpm <= 62, "zawiniecie licznikow");

    /* postoj: te same wartosci - 3 okna trzyma stara wartosc, czwarte daje 0 */
    cad_init(&c, 4, false);
    for (int i = 0; i < 17; i++) { czujnik(90, (uint32_t)(i * 247), 100, 7, &t, &n); cad_update(&c, t, n); }   /* baza + 4 okna */
    uint16_t t_st = t, n_st = n, przed = c.rpm;
    int zerowe_po = -1;
    for (int i = 1; i <= 24; i++) {
        cad_update(&c, t_st, n_st);
        if (c.rpm == 0 && zerowe_po < 0) zerowe_po = i;
    }
    SPR(przed >= 88, "przed postojem kadencja");
    SPR(zerowe_po == 16, "po 4 oknach (16 wiadomosci) bez zdarzen kadencja = 0");

    /* filtr skokow: czujnik 121 (co wiadomosc): 80 rpm = 1 obrot w 768/1024 s, potem "200" */
    cad_init(&c, 1, false);
    uint16_t tt = 0, nn = 0;
    cad_update(&c, tt, nn);
    for (int i = 0; i < 3; i++) { tt = (uint16_t)(tt + 768); nn++; cad_update(&c, tt, nn); }
    SPR(c.rpm == 80, "80 rpm");
    tt = (uint16_t)(tt + 307); nn++; cad_update(&c, tt, nn);
    SPR(c.rpm == 80, "skok na 200 odrzucony (1)");
    tt = (uint16_t)(tt + 307); nn++; cad_update(&c, tt, nn);
    SPR(c.rpm == 80, "skok na 200 odrzucony (2)");
    tt = (uint16_t)(tt + 307); nn++; cad_update(&c, tt, nn);
    SPR(c.rpm == 80, "skok na 200 odrzucony (3), uznany dopiero w pamieci filtra");
    tt = (uint16_t)(tt + 307); nn++; cad_update(&c, tt, nn);
    SPR(c.rpm == 200, "po trzecim odrzuceniu kolejny odczyt przechodzi");

    /* sufit 254: dn=5 w 100 ticks */
    cad_init(&c, 1, false);
    cad_update(&c, 0, 0);
    cad_update(&c, 100, 5);                    /* pierwsze zero filtra nie ma - przechodzi, ale sufit */
    SPR(c.rpm <= 254, "sufit 254");

    /* czujnik 121: przerwa >= 4 s w czasie zdarzen tylko przestawia baze */
    cad_init(&c, 1, true);
    cad_update(&c, 0, 0);
    cad_update(&c, 768, 1);
    cad_update(&c, 1536, 2);
    uint16_t przed2 = c.rpm;
    cad_update(&c, (uint16_t)(1536 + 5000), 3);     /* 5 s przerwy */
    SPR(c.rpm == przed2, "przerwa 5 s: bez liczenia");
    cad_update(&c, (uint16_t)(1536 + 5000 + 768), 4);
    SPR(c.rpm == 80, "po przerwie liczy dalej od nowej bazy");

    /* pierwsza wiadomosc to tylko baza */
    cad_init(&c, 4, false);
    cad_update(&c, 1000, 50);
    SPR(c.rpm == 0 && c.have, "pierwsza wiadomosc: baza");

    /* skok licznika >= 50 obrotow nie wchodzi do sumy */
    cad_init(&c, 1, false);
    cad_update(&c, 0, 0);
    cad_update(&c, 768, 100);
    SPR(c.total == 0, "skok 100 obrotow nie wchodzi do sumy");

    printf("%s (%d bledow)\n", bledy ? "TESTY: BLAD" : "TESTY: OK", bledy);
    return bledy != 0;
}
