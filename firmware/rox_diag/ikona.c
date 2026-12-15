/* ikona.c - patrz ikona.h. Czysta logika, testy: testy/test_ikona.c. */
#include "ikona.h"

uint16_t ikona_mieszaj(uint16_t t, uint16_t k, int a)
{
    if (a <= 0) return t;
    if (a >= 3) return k;
    /* 5-6-5 skladowe osobno; uklad bitow (RGB czy BGR) nie ma znaczenia, bo mieszamy kazde pole tak samo */
    int r = ((t >> 11) * (3 - a) + (k >> 11) * a) / 3;
    int g = (((t >> 5) & 63) * (3 - a) + ((k >> 5) & 63) * a) / 3;
    int b = ((t & 31) * (3 - a) + (k & 31) * a) / 3;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

int ikona_rysuj(uint16_t *fb, int W, int H, const uint8_t *ico, int x, int y, uint16_t kol)
{
    int w = ico[0], h = ico[1], bw = (w + 3) / 4;
    const uint8_t *d = ico + 3;
    for (int j = 0; j < h; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= H) continue;
        for (int i = 0; i < w; i++) {
            int xx = x + i;
            if (xx < 0 || xx >= W) continue;
            int a = (d[j * bw + i / 4] >> (6 - 2 * (i % 4))) & 3;
            if (a) fb[yy * W + xx] = ikona_mieszaj(fb[yy * W + xx], kol, a);
        }
    }
    return w;
}

#include "ikony.h"
void ikona_bateria(uint16_t *fb, int W, int H, int x, int y, int pct, uint16_t kol, uint16_t wyp)
{
    ikona_rysuj(fb, W, H, ico_BATERIA, x, y, kol);
    if (pct <= 0) return;
    if (pct > 100) pct = 100;
    int w = (20 * pct + 99) / 100;                 /* 1..20 kolumn, kazdy niezerowy poziom widoczny */
    for (int j = y + 3; j <= y + 12; j++)
        for (int i = x + 3; i < x + 3 + w; i++)
            if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = wyp;
}

void ikona_ladowanie(uint16_t *fb, int W, int H, int x, int y, uint16_t kol)
{
    int bx = x + 3 + (20 - ico_LADOWANIE[0]) / 2, by = y + 2;   /* srodek wnetrza baterii 28x16 */
    ikona_rysuj(fb, W, H, ico_LADOWANIE_OBRYS, bx, by, 0);
    ikona_rysuj(fb, W, H, ico_LADOWANIE, bx, by, kol);
}
