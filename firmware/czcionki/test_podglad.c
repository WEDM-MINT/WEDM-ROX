/* test_podglad.c - program na PC: rysuje przykladowy ekran ROX 128x160 nowymi czcionkami
 * i starym wygladem (font8x16 + skala 3), zapisuje pliki .ppm (zamienia na PNG podglad.sh).
 * Kolory jak w main.c: panel BGR, BGR(r5,g6,b5) - w .ppm odtwarzamy to, co widac na panelu. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "rox_fonts.h"
#include "../rox_diag/font8x16.h"

#define W 128
#define H 160
#define BGR(r5, g6, b5) (uint16_t)(((b5) << 11) | ((g6) << 5) | (r5))
#define C_BLACK  BGR(0, 0, 0)
#define C_WHITE  BGR(31, 63, 31)
#define C_YELLOW BGR(31, 63, 0)
#define C_GREEN  BGR(0, 63, 0)
#define C_RED    BGR(31, 0, 0)
#define C_CYAN   BGR(0, 63, 31)
#define C_GRAY   BGR(16, 32, 16)

static uint16_t fb[H * W];
static int fails;

static void fill(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++)
        if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = c;
}

static void save(const char *name)
{
    FILE *f = fopen(name, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        uint16_t c = fb[i];   /* panel BGR: nizsze 5 bit = czerwony, wyzsze = niebieski */
        unsigned r = c & 31, g = (c >> 5) & 63, b = (c >> 11) & 31;
        fputc(r * 255 / 31, f); fputc(g * 255 / 63, f); fputc(b * 255 / 31, f);
    }
    fclose(f);
}

static void old_char(int x, int y, char ch, uint16_t fg, uint16_t bg, int s)
{
    const uint8_t *g = FONT8X16[ch - 32];
    for (int r = 0; r < 16 * s; r++) for (int col = 0; col < 8 * s; col++)
        if (y + r < H && x + col < W) fb[(y + r) * W + x + col] = (g[r / s] & (0x80 >> (col / s))) ? fg : bg;
}
static void old_row(int row, const char *s, uint16_t fg, uint16_t bg)
{
    for (int i = 0; i < 16; i++) old_char(i * 8, row * 16, i < (int)strlen(s) ? s[i] : ' ', fg, bg, 1);
}

static void battery(int x, int y, int pct, uint16_t c)
{
    fill(x, y, 22, 11, c); fill(x + 1, y + 1, 20, 9, C_BLACK); fill(x + 22, y + 3, 2, 5, c);
    int w = 18 * pct / 100; fill(x + 2, y + 2, w, 7, pct > 20 ? C_GREEN : C_RED);
}

static void ekran_stary(void)
{
    fill(0, 0, W, H, C_BLACK);
    old_row(0, " ROX WEDM v0.15", C_BLACK, C_YELLOW);
    const char *s = " 23.4";
    for (int i = 0; i < 5; i++) old_char(4 + i * 24, 16, s[i], C_WHITE, C_BLACK, 3);
    old_row(4, "km/h HR142 s09", C_GRAY, C_BLACK);
    old_row(5, "GPS FIX  1234", C_GREEN, C_BLACK);
    old_row(6, "UTC 06:31:58", C_WHITE, C_BLACK);
    old_row(7, "983.5hPa 31.2C", C_CYAN, C_BLACK);
    old_row(8, "L123   06:31:58", C_WHITE, C_BLACK);
    old_row(9, "B2900 U0 F0 J60", C_WHITE, C_BLACK);
}

/* nowy wyglad; big = czcionka duzej predkosci (60 lub 40 px) */
static void ekran_nowy(const uint8_t *big, int big60)
{
    const uint8_t *m = ROXF_MID20(rox_fonts_data), *sm = ROXF_SMALL13(rox_fonts_data);
    fill(0, 0, W, H, C_BLACK);
    /* pasek tytulu */
    fill(0, 0, W, 17, C_YELLOW);
    rf_draw(fb, W, H, sm, 4, 13, "ROX WEDM v0.15", C_BLACK);
    int bw = rf_width(big, "23.4");
    int bx = (W - bw) / 2;
    rf_draw(fb, W, H, big, bx, 22 + rf_size(big), "23.4", C_WHITE);
    /* y: linie bazowe wierszy (inne dla 60 i 40 px) */
    int y_kmh = big60 ? 97 : 86, y_hr = big60 ? 116 : 108, y_baro = big60 ? 132 : 126;
    if (big60) rf_draw(fb, W, H, sm, W - 4 - rf_width(sm, "km/h"), y_kmh, "km/h", C_GRAY);
    else rf_draw(fb, W, H, m, W - 4 - rf_width(m, "km/h"), y_kmh, "km/h", C_GRAY);
    int x = rf_draw(fb, W, H, sm, 4, y_hr, "HR ", C_GRAY);
    x = rf_draw(fb, W, H, sm, x, y_hr, "142", C_RED);
    rf_draw(fb, W, H, sm, W - 4 - rf_width(sm, "3,2 km"), y_hr, "3,2 km", C_WHITE);
    rf_draw(fb, W, H, sm, 4, y_baro, "983.5 hPa", C_CYAN);
    rf_draw(fb, W, H, sm, W - 4 - rf_width(sm, "31.2 C"), y_baro, "31.2 C", C_CYAN);
    rf_draw(fb, W, H, m, 4, H - 6, "06:31:58", C_WHITE);
    battery(W - 28, H - 17, 78, C_WHITE);
    printf("tytul %d px, HR-wiersz %d px\n", rf_width(sm, "ROX WEDM v0.15"), rf_width(sm, "HR 142  3,2 km"));
    int w = rf_width(big, "88.8");
    if (w > W) { printf("BLAD: 88.8 nie miesci sie (%d px)\n", w); fails++; }
    printf("czcionka %d px: \"88.8\" ma %d px szerokosci\n", rf_size(big), w);
}

/* arkusz znakow: polskie litery i reszta, dwa male rozmiary */
static void ekran_znaki(void)
{
    const uint8_t *m = ROXF_MID20(rox_fonts_data), *sm = ROXF_SMALL13(rox_fonts_data);
    fill(0, 0, W, H, C_BLACK);
    const char *l[] = { "0123456789 !,.:%/+-x\xC2\xB0", "ABCDEFGHIJKLMNOPQRS", "TUVWXYZ abcdefghijkl", "mnopqrstuvwxyz ()=?",
                        "\xC4\x85\xC4\x87\xC4\x99\xC5\x82\xC5\x84\xC3\xB3\xC5\x9B\xC5\xBA\xC5\xBC \xC4\x84\xC4\x86\xC4\x98\xC5\x81\xC5\x83\xC3\x93\xC5\x9A\xC5\xB9\xC5\xBB",
                        "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9Bl\xC4\x85 ja\xC5\xBA\xC5\x84" };
    int y = 14;
    for (int i = 0; i < 5; i++, y += 16) rf_draw(fb, W, H, sm, 2, y, l[i], C_WHITE);
    y += 6;
    rf_draw(fb, W, H, m, 2, y + 14, "0123456789", C_YELLOW); y += 24;
    rf_draw(fb, W, H, m, 2, y + 14, "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9B", C_WHITE); y += 24;
    rf_draw(fb, W, H, m, 2, y + 14, "\xC4\x84\xC4\x98\xC5\x81\xC5\x83\xC3\x93\xC5\x9A\xC5\xB9\xC5\xBB Hz", C_WHITE);
}

int main(void)
{
    ekran_stary(); save("podglad_stary.ppm");
    ekran_nowy(ROXF_BIG60(rox_fonts_data), 1); save("podglad_60.ppm");
    ekran_nowy(ROXF_BIG40(rox_fonts_data), 0); save("podglad_40.ppm");
    ekran_znaki(); save("podglad_znaki.ppm");
    printf(fails ? "NIE OK\n" : "OK\n");
    return fails != 0;
}
