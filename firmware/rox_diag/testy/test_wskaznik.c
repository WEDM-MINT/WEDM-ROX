/* Testy wskaznika krzyzowki. */
#include <stdio.h>
#include "../wskaznik.h"
static int bl;
#define OK(w, ...) do { if (!(w)) { printf("BLAD %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); bl++; } } while (0)

static int szukaj(const wsk_prost_t *r, int n, int odl, bool wyb) { for (int i = 0; i < n; i++) if (r[i].odl == odl && r[i].wyb == wyb) return i; return -1; }

int main(void)
{
    krz_t k; krz_domyslne(&k);
    wsk_prost_t r[WSK_MAX];
    /* 7 wierszy */
    k.np = 7; for (int i = 0; i < 7; i++) { k.p[i].n = (uint8_t)(2 + i % 3); for (int f = 0; f < k.p[i].n; f++) k.p[i].f[f] = (uint16_t)(i * 10 + f + 1); k.wyb[i] = 0; }
    k.akt = 2; k.wyb[2] = 1;
    int n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    int s = szukaj(r, n, 0, true);
    OK(s >= 0 && r[s].x == 62 && r[s].h == 3, "wybrana w srodkowym wierszu na srodku (x %d)", s >= 0 ? r[s].x : -1);
    OK(r[s].fun == k.p[2].f[1], "numer funkcji wybranej");
    for (int i = 0; i < n; i++) if (r[i].wyb) OK(r[i].x == 62, "kazdy wiersz ma wybor na srodku (x %d)", r[i].x);
    int ile[3] = {0}; for (int i = 0; i < n; i++) if (r[i].wyb) ile[r[i].odl]++;
    OK(ile[0] == 1 && ile[1] == 2 && ile[2] == 2, "5 wierszy: 1+2+2 (%d %d %d)", ile[0], ile[1], ile[2]);
    /* pierwsza funkcja: nic z lewej (bez zawijania) */
    k.wyb[2] = 0; n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    for (int i = 0; i < n; i++) if (r[i].odl == 0) OK(r[i].x >= 62, "brzeg wiersza: nic z lewej (x %d)", r[i].x);
    /* wiersze bez zapetlenia - akt = 0 -> dwa gorne paski puste, wiersz 0 na srodku, pod nim 1 i 2 */
    k.akt = 0; n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    int w, g = -1, sr = -1; for (int i = 0; i < n; i++) { if (r[i].y == 1) g = i; if (r[i].wyb && r[i].odl == 0) sr = i; }
    OK(g < 0, "pierwszy wiersz: nad nim pusto");
    OK(sr >= 0 && r[sr].fun == k.p[0].f[k.wyb[0]], "srodek = wiersz 0");
    w = 0; for (int i = 0; i < n; i++) if (r[i].wyb) w++;
    OK(w == 3, "pierwszy wiersz: widac 3 wiersze (%d)", w);
    k.akt = 6; n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    w = 0; for (int i = 0; i < n; i++) if (r[i].y > 7) w++;
    OK(w == 0, "ostatni wiersz: pod nim pusto (%d)", w);
    /* okno waskie: prostokaty tylko w oknie */
    k.p[0].n = 10; for (int f = 0; f < 10; f++) k.p[0].f[f] = (uint16_t)(100 + f); k.wyb[0] = 5;
    n = wsk_licz(&k, 40, 88, 64, 1, r, WSK_MAX);
    for (int i = 0; i < n; i++) OK(r[i].x >= 40 && r[i].x + r[i].w <= 88, "w oknie (x %d)", r[i].x);
    /* 3 wiersze: kazdy raz, bez powtorek */
    k.np = 3; k.akt = 1; n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    w = 0; for (int i = 0; i < n; i++) if (r[i].wyb) w++;
    OK(w == 3, "3 wiersze pokazane raz (%d)", w);
    /* 1 wiersz */
    k.np = 1; k.akt = 0; n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    w = 0; for (int i = 0; i < n; i++) if (r[i].wyb) w++;
    OK(w == 1, "1 wiersz (%d)", w);
    /* limit tablicy */
    k.np = 7; OK(wsk_licz(&k, 0, 128, 64, 1, r, 3) == 3, "limit max");
    printf("wskaznik: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
