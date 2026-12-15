/* dod_podglad.c - podglad ekranow dodatkow na PC: ten sam kod rysowania co licznik, te same czcionki.
 * Udawana jazda 40 min (plasko, podjazd, zjazd), na koncu kazdy ekran 1100..1999 do pliku PPM; nakladki zapisywane przy pierwszym
 * pojawieniu. Uzycie: dod_podglad.py KATALOG [grupa]. */
#include <stdio.h>
#include <string.h>
#include "dodatki.h"
#include "rys.h"
#include "ikona.h"
#include "rox_fonts.h"
#include "rox_font.h"
#define W 128
#define H 160
extern const uint8_t rox_fonts_data[];
static uint16_t fb[W * H];
static uint16_t kol(uint32_t c) { return (uint16_t)(((c & 255) >> 3) << 11 | ((c >> 8 & 255) >> 2) << 5 | (c >> 16 & 255) >> 3); }
static const uint8_t *f(int k) { return k == RYS_80 ? ROXF_BIG80(rox_fonts_data) : k == RYS_40 ? ROXF_BIG40(rox_fonts_data) : k == RYS_20 ? ROXF_MID20(rox_fonts_data) : ROXF_SMALL13(rox_fonts_data); }
void rys_prost(int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = kol(c); }
int rys_szer(int k, const char *t) { return rf_width(f(k), t); }
void rys_tekst(int k, int x, int y, const char *t, uint32_t c) { rf_draw(fb, W, H, f(k), x, y, t, kol(c)); }
void rys_prawo(int k, int x, int y, const char *t, uint32_t c) { rys_tekst(k, x - rys_szer(k, t), y, t, c); }
void rys_srodek(int k, int y, const char *t, uint32_t c) { rys_tekst(k, (W - rys_szer(k, t)) / 2, y, t, c); }
void rys_ikona(const uint8_t *ik, int cx, int cy, uint32_t c) { ikona_rysuj(fb, W, H, ik, cx - ik[0] / 2, cy - ik[1] / 2, kol(c)); }
static void czysc(void) { memset(fb, 0, sizeof fb); rys_prost(0, 17, W, 1, RYS_CIE); }
static void zapisz(const char *pref, const char *n)
{
    char p[300]; snprintf(p, sizeof p, "%s_%s.ppm", pref, n);
    FILE *o = fopen(p, "wb"); if (!o) return;
    fprintf(o, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { uint16_t c = fb[i]; fputc((c & 31) * 255 / 31, o); fputc((c >> 5 & 63) * 255 / 63, o); fputc((c >> 11) * 255 / 31, o); }
    fclose(o);
}
int main(int argc, char **argv)
{
    const char *pref = argc > 1 ? argv[1] : "p"; char n[40], t[28]; int dz;
    staty_t st; staty_init(&st); dod_start();
    int alt = 20000, nakl = 0;
    for (int s = 0; s < 2400; s++) {
        int faza = s < 900 ? 0 : s < 1800 ? 1 : 2;      /* 15 min plasko, 15 min podjazd 6 %, zjazd */
        int v = faza == 0 ? 285 : faza == 1 ? 142 : 455, p = faza == 0 ? 190 + s % 60 : faza == 1 ? 265 + s % 40 : 0;
        alt += faza == 1 ? 24 : faza == 2 ? -55 : 0;
        staty_wej_t w = { .v10 = v, .hr = faza == 1 ? 164 : 138 + s % 7, .pwr = p, .cad = p ? 86 : 0, .alt = alt / 100, .alt_ok = true };
        staty_krok(&st, &w, 1000);
        dod_wej_t d = { .now_ms = (uint32_t)s * 1000, .dt_ms = 1000, .st = &st, .v10 = v, .hr = w.hr, .pwr = p, .cad = w.cad, .alt_cm = alt, .alt_ok = true,
            .pa = 98200 - s / 20, .temp10 = 124, .temp_ok = true, .bat_pct = 74 - s / 600, .bat_mv = 3910, .fix = 1, .sat = 11, .v10_gps = v,
            .lat = 522300000, .lon = 210100000, .rok = 2026, .mies = 7, .dz = 14, .godz = 17, .min = s / 60, .sek = s % 60, .zegar_ok = true,
            .utc_min = 900 + s / 60, .kolo_mm = 2105, .kolo_czuj = true };
        dod_krok(&d);
        while (dod_alarm_pop(t, sizeof t, &dz)) printf("%02d:%02d alarm[%d]: %s\n", s / 60, s % 60, dz, t);
        if (s % 150 == 149) { czysc(); if (dod_nakladka()) { snprintf(n, sizeof n, "nakladka%02d", ++nakl); zapisz(pref, n); } }
    }
    fun_dane_t fd = { .st = &st, .v10 = 455, .hr = 140, .pwr = 0, .cad = 0, .alt = alt / 100, .alt_ok = true, .hpa10 = 9820, .temp10 = 124, .temp_ok = true, .bat = 70, .godz = 17, .min = 40, .zegar_ok = true };
    const dod_fun_t *q;
    for (int k = 0; (q = dod_nta(k)) != 0; k++) {
        if (fun_ekran(q->id)) { czysc(); if (dod_rysuj(q->id)) { snprintf(n, sizeof n, "ekran%u", q->id); zapisz(pref, n); } printf("ekran %u %s\n", q->id, q->nazwa); }
        else { char b[24]; dod_wartosc(q->id, &fd, b, sizeof b); printf("pole %u %s = %s %s\n", q->id, q->nazwa, b, q->jedn ? q->jedn : ""); }
    }
    return 0;
}
