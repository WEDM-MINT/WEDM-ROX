/* wskaznik_kolory.c - podglad wariantow kolorow wskaznika krzyzowki na PC.
 * Ten sam kod co licznik: wsk_licz (wskaznik.c), kolory ikon z fun_wyglad.c, ta sama arytmetyka jasnosci co
 * main.c wskaznik_krz() (kolor 5-6-5). Wariant 3: caly wiersz w jednym kolorze (fun_kolor_wiersza).
 * Uzycie: wskaznik_kolory WARIANT AKT WYB WYJ.ppm -> pasek 128x18 */
#include <stdio.h>
#include <stdlib.h>
#include "krzyz.h"
#include "wskaznik.h"
#include "fun_wyglad.h"

static unsigned char img[18][128][3];
static void px565(int x, int y, int w, int h, int r5, int g6, int b5)
{
    for (int j = y; j < y + h && j < 18; j++) for (int i = x; i < x + w && i < 128; i++) {
        img[j][i][0] = (unsigned char)(r5 * 255 / 31); img[j][i][1] = (unsigned char)(g6 * 255 / 63); img[j][i][2] = (unsigned char)(b5 * 255 / 31);
    }
}
int main(int argc, char **argv)
{
    if (argc < 5) return 1;
    int war = atoi(argv[1]);
    krz_t k; krz_domyslne(&k);
    k.akt = (uint8_t)atoi(argv[2]); k.wyb[k.akt] = (uint8_t)atoi(argv[3]);
    k.wyb[2] = k.akt == 2 ? k.wyb[2] : 1;
    static wsk_prost_t r[WSK_MAX];
    int n = wsk_licz(&k, 16, 112, 64, 1, r, WSK_MAX);
    static const int szary[3] = { 14, 9, 5 }, szary_wyb[3] = { 31, 19, 9 }, proc[3] = { 100, 60, 30 };
    for (int i = 0; i < n; i++) {
        const wsk_prost_t *p = &r[i];
        uint32_t rgb = fun_wyglad(p->fun).rgb;
        if (war == 3) rgb = fun_kolor_wiersza(k.p[p->wiersz].f, k.p[p->wiersz].n);   /* jak main.c */
        int r5 = (int)((rgb >> 19) & 31), g6 = (int)((rgb >> 10) & 63), b5 = (int)((rgb >> 3) & 31);
        int g = p->wyb ? szary_wyb[p->odl] : szary[p->odl], pr;
        if (war == 1 && p->wyb) pr = proc[p->odl];
        else if (war == 2) pr = p->wyb ? proc[p->odl] : proc[p->odl] / 3;
        else if (war == 3) { if (p->wyb && p->odl == 0) { px565(p->x, p->y, p->w, p->h, 31, 63, 31); continue; } pr = p->wyb ? proc[p->odl] : proc[p->odl] * 2 / 3; }
        else { px565(p->x, p->y, p->w, p->h, g, g * 2, g); continue; }
        px565(p->x, p->y, p->w, p->h, r5 * pr / 100, g6 * pr / 100, b5 * pr / 100);
    }
    px565(0, 17, 128, 1, 4, 8, 4);
    FILE *o = fopen(argv[4], "wb"); if (!o) return 1;
    fprintf(o, "P6 128 18 255\n"); fwrite(img, 1, sizeof img, o); fclose(o);
    return 0;
}
