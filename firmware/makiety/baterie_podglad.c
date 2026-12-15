/* baterie_podglad.c - makieta ekranu "Baterie" (poziom naladowania baterii
 * licznika znika z paska, a w menu jest jeden ekran z bateriami wszystkich polaczonych elementow).
 * Rysuje tymi samymi czcionkami i ikonami co licznik. Wynik: 3 pliki PPM (argv[1] = przedrostek):
 * A1/A2 = lista (strona 1 i 2), B = siatka 2x4. Tylko do oceny wygladu. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "rox_fonts.h"
#include "rox_font.h"
#include "ikona.h"
#include "ikony.h"

#define W 128
#define H 160
#define BGR(r, g, b) (uint16_t)(((b) << 11) | ((g) << 5) | (r))
#define RGB8(r, g, b) BGR((r) >> 3, (g) >> 2, (b) >> 3)
extern const uint8_t rox_fonts_data[];
static uint16_t fb[W * H];
static const uint16_t BIA = RGB8(255, 255, 255), SZA = RGB8(120, 120, 120), CIE = RGB8(40, 40, 40),
    ZOL = RGB8(255, 210, 0), CZE = RGB8(230, 50, 50), ZIE = RGB8(60, 220, 90), NIE = RGB8(60, 170, 255),
    TUR = RGB8(40, 220, 210), FIO = RGB8(180, 110, 255);
#define SM ROXF_SMALL13(rox_fonts_data)
#define MD ROXF_MID20(rox_fonts_data)

static void fill(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = c;
}
static void txt(const uint8_t *f, int x, int y, const char *s, uint16_t c) { rf_draw(fb, W, H, f, x, y, s, c); }
static void txtr(const uint8_t *f, int xr, int y, const char *s, uint16_t c) { txt(f, xr - rf_width(f, s), y, s, c); }
static void ico(const uint8_t *i, int cx, int cy, uint16_t c) { ikona_rysuj(fb, W, H, i, cx - i[0] / 2, cy - i[1] / 2, c); }
static void zapisz(const char *plik)
{
    FILE *f = fopen(plik, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        uint16_t c = fb[i];
        fputc((c & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c >> 11) * 255 / 31, f);
    }
    fclose(f);
}

/* pct < 0 = czujnik podaje tylko slowo (ANT+ status baterii), wtedy slowo i przyblizony pasek */
typedef struct { const uint8_t *ik; uint16_t k; const char *nazwa; int pct; const char *slowo; bool laduje; } el_t;
static const el_t el[] = {
    { ico_MIKROKONTROLER, BIA, "Licznik", 90, 0, true },
    { ico_PRZERZUTKA, FIO, "Przerzutka", 8, 0, false },
    { ico_BTN, BIA, "Pilot", 15, 0, false },
    { ico_RADAR, CZE, "Radar", 40, 0, false },
    { ico_BOLT, ZOL, "Moc", 68, 0, false },
    { ico_WHEEL, NIE, "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87", -75, "ok", false },
    { ico_HEART, CZE, "T\xC4\x99tno", 85, 0, false },
    { ico_EBIKE, BIA, "E-bike", 100, 0, false },
};
#define N_EL (int)(sizeof el / sizeof el[0])

static uint16_t kol_pct(int p) { return p <= 10 ? CZE : p <= 20 ? ZOL : ZIE; }

static void pasek(const char *tytul)
{
    fill(0, 0, W, 18, 0);
    for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) {      /* kropka zapisu calkiem z lewej */
        int dx = 2 * i - 8, dy = 2 * j - 8;
        if (dx * dx + dy * dy <= 72) fb[(5 + j) * W + 3 + i] = CZE;
    }
    txt(SM, 17, 14, tytul, SZA);
    txtr(SM, W - 3, 14, "07:35", BIA);
    fill(0, 17, W, 1, CIE);
}

static void pasek_baterii(int x, int y, int w, int h, int p)
{
    fill(x, y, w, h, CIE);
    fill(x, y, (w * p + 99) / 100, h, kol_pct(p));
}

static void lista(int str, const char *plik)            /* wariant A: 5 wierszy po 28 px */
{
    memset(fb, 0, sizeof fb);
    pasek("Baterie");
    for (int r = 0; r < 5; r++) {
        int n = str * 5 + r; if (n >= N_EL) break;
        const el_t *e = &el[n]; int y = 19 + r * 28;
        int p = e->pct < 0 ? -e->pct : e->pct;
        ico(e->ik, 17, y + 14, e->k);
        /* bez nazw - ikona mowi, co to (pola z ikona bez opisow) */
        pasek_baterii(35, y + 11, 46, 6, p);
        if (e->laduje) ikona_rysuj(fb, W, H, ico_LADOWANIE, 35, y - 1, BIA);
        char s[12];
        if (e->slowo) txtr(MD, W - 3, y + 22, e->slowo, kol_pct(p));
        else { snprintf(s, sizeof s, "%d", p); txtr(MD, W - 12, y + 22, s, kol_pct(p)); txtr(SM, W - 3, y + 22, "%", kol_pct(p)); }
    }
    int n_str = (N_EL + 4) / 5;
    for (int i = 0; i < n_str; i++) fill(W / 2 - n_str * 5 + i * 10, 156, 6, 3, i == str ? BIA : SZA);
    zapisz(plik);
}

static void siatka(const char *plik)                    /* wariant B: 2 kolumny x 4 wiersze, wszystko naraz */
{
    memset(fb, 0, sizeof fb);
    pasek("Baterie");
    for (int n = 0; n < N_EL && n < 8; n++) {
        const el_t *e = &el[n];
        int x = (n % 2) * 64, y = 19 + (n / 2) * 35;
        int p = e->pct < 0 ? -e->pct : e->pct;
        ico(e->ik, x + 16, y + 14, e->k);
        char s[12];
        if (e->slowo) txtr(MD, x + 62, y + 22, e->slowo, kol_pct(p));
        else { snprintf(s, sizeof s, "%d", p); txtr(MD, x + 62, y + 22, s, kol_pct(p)); }
        if (e->laduje) ikona_rysuj(fb, W, H, ico_LADOWANIE, x + 28, y + 1, BIA);
        pasek_baterii(x + 3, y + 29, 58, 3, p);
    }
    fill(63, 20, 1, 138, CIE);
    zapisz(plik);
}

int main(int argc, char **argv)
{
    char p[256];
    const char *pre = argc > 1 ? argv[1] : "bat";
    snprintf(p, sizeof p, "%s_A1.ppm", pre); lista(0, p);
    snprintf(p, sizeof p, "%s_A2.ppm", pre); lista(1, p);
    snprintf(p, sizeof p, "%s_B.ppm", pre); siatka(p);
    return 0;
}
