/* lista_podglad.c - podglad ekranu "Czujniki" (lista urzadzen) na PC. Rysuje TYM SAMYM kodem co licznik
 * (rox_diag/lista_rys.c), tymi samymi czcionkami i ikonami. Wynik: pliki PPM (argv[1] = przedrostek), zamiana na PNG: lista_podglad.py. */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "lista_rys.h"
#include "rox_fonts.h"
#include "rox_font.h"

#define W 128
#define H 160
extern const uint8_t rox_fonts_data[];
static uint16_t fb[W * H];

static void pasek(const char *t)
{
    memset(fb, 0, sizeof fb);
    if (!t) return;                                        /* ekrany czujnikow bez napisu u gory */
    for (int j = 0; j < W; j++) fb[17 * W + j] = (uint16_t)((5 << 11) | (10 << 5) | 5);
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data);
    rf_draw(fb, W, H, sm, (W - rf_width(sm, t)) / 2, 15, t, (uint16_t)((16 << 11) | (32 << 5) | 16));
}
static void zapisz(const char *pref, const char *nazwa)
{
    char p[300]; snprintf(p, sizeof p, "%s_%s.ppm", pref, nazwa);
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { uint16_t c = fb[i]; fputc((c & 31) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c >> 11) * 255 / 31, f); }
    fclose(f);
}
static void u(lcz_urz_t *x, int radio, int rodzaj, unsigned nr, const char *nazwa, uint8_t b0)
{
    memset(x, 0, sizeof *x); x->radio = (uint8_t)radio; x->rodzaj = (uint8_t)rodzaj; x->nr = (uint16_t)nr;
    for (int i = 0; i < 6; i++) x->addr[i] = (uint8_t)(b0 + i * 17);
    strncpy(x->nazwa, nazwa, LCZ_NAZWA - 1);
}

int main(int argc, char **argv)
{
    const char *pref = argc > 1 ? argv[1] : "lista";
    lcz_t l; lcz_stan_t st[LCZ_DOD_MAX];
    int gora = 0;
    lcz_domyslne(&l);
    memset(st, 0, sizeof st);
    st[0] = (lcz_stan_t){ true, 85 }; st[1] = (lcz_stan_t){ false, -1 }; st[2] = (lcz_stan_t){ true, 62 };
    st[3] = (lcz_stan_t){ true, 8 };  st[4] = (lcz_stan_t){ false, -1 };

    /* 1. 5 dodanych, kursor u gory, potem na Szukaj */
    pasek(0); gora = 0;
    lcz_rys_lista(fb, W, H, &l, 1, &gora, st, LCZ_SZ_NIE, 400); zapisz(pref, "1_dodane");
    pasek(0);
    lcz_rys_lista(fb, W, H, &l, 0, &gora, st, LCZ_SZ_NIE, 800); zapisz(pref, "1b_szukaj");
    pasek(0);
    lcz_rys_lista(fb, W, H, &l, 0, &gora, st, LCZ_SZ_TRWA, 800); zapisz(pref, "1c_szuka");

    /* 2. mniej dodanych + znalezione */
    lcz_t m; memset(&m, 0, sizeof m);
    lcz_urz_t *d = m.d; m.n_d = 3;
    u(&d[0], LCZ_BLE, LCZ_TETNO, 0, "HRM-Dual", 0x10); u(&d[1], LCZ_BLE, LCZ_PREDKOSC, 0, "SPD70W", 0x20); u(&d[2], LCZ_ANT, LCZ_MOC, 1003, "", 0);
    m.n_z = 3;
    u(&m.z[0], LCZ_BLE, LCZ_TETNO, 0, "Polar H10 4A", 0x30); u(&m.z[1], LCZ_ANT, LCZ_PREDKOSC, 4242, "", 0); u(&m.z[2], LCZ_BLE, LCZ_PILOT, 0, "Remote One", 0x40);
    lcz_stan_t s2[3] = { { true, 85 }, { true, -1 }, { false, 15 } };
    gora = 0;
    pasek(0); lcz_rys_lista(fb, W, H, &m, 1, &gora, s2, LCZ_SZ_TRWA, 1200); zapisz(pref, "2_dodane_i_znalezione");
    pasek(0); lcz_rys_lista(fb, W, H, &m, 6, &gora, s2, LCZ_SZ_KONIEC, 1600); zapisz(pref, "2b_kursor_na_ostatnim");
    gora = 0;
    pasek(0); lcz_rys_lista(fb, W, H, &m, 4, &gora, s2, LCZ_SZ_KONIEC, 0); zapisz(pref, "2c_kursor_na_dodanym");

    /* 3. szczegoly i pytanie o usuniecie */
    pasek(0); lcz_rys_szcz(fb, W, H, &m.d[0], &s2[0], false); zapisz(pref, "3_szczegoly_ble");
    pasek(0); lcz_rys_szcz(fb, W, H, &m.d[2], &s2[2], false); zapisz(pref, "3b_szczegoly_ant");
    pasek(0); lcz_rys_szcz(fb, W, H, &m.d[0], &s2[0], true); zapisz(pref, "3c_usunac");

    /* 3d. pytanie "Zastapic?" (znalezione tetno BLE zamiast dodanego HRM-Dual), plus dluga nazwa w wierszu */
    pasek(0); lcz_rys_zastap(fb, W, H, &m.z[0], &m.d[0]); zapisz(pref, "3d_zastapic");

    /* ekran Kolo */
    nav_t n; nav_init(&n, 0); n.kolo_mm[0] = 2105; n.kolo_mm[1] = 2288; n.kolo_mm[2] = 1925; kp_t kp; kp_start(&kp, 2105);
    static const char *const kn[] = { "kolo_1_sposoby", "kolo_4_mm", "kolo_2_rozmiar", "kolo_2b_rodzaj", "kolo_3_opona", "kolo_5_gps" };
    n.kolo_mm[3] = 2193; n.kolo_mm[4] = 2091; n.kolo_mm[5] = 1555; n.kolo_mm[6] = 2538; n.kolo_mm[7] = 1395; n.kolo_mm[8] = 1238;
    n.kolo_op = 2; n.kolo_cyf = 2; kp.st = KP_LICZE; kp.gps = 412000000;
    for (int i = 0; i < 6; i++) { n.kolo_ekr = (uint8_t)i; pasek(0); kolo_rys(fb, W, H, &n, 2105, &kp); zapisz(pref, kn[i]); }
    n.kolo_rozm = 6; n.kolo_rodz = 1; n.kolo_op = 1; n.kolo_ekr = NAV_KOLO_OPONA; pasek(0); kolo_rys(fb, W, H, &n, 2105, &kp); zapisz(pref, "kolo_3b_opona32");
    n.kolo_rozm = 0; n.kolo_ekr = NAV_KOLO_GPS;
    kp.st = KP_GOTOWE; kp.wynik = 2098; pasek(0); kolo_rys(fb, W, H, &n, 2105, &kp); zapisz(pref, "kolo_6_gps_wynik");

    /* menu glowne i jasnosc */
    nav_init(&n, 15); gora = 0;
    for (int i = 0; i < NAV_MENU_POZ; i++) { char nz[20]; snprintf(nz, sizeof nz, "menu_%d", i + 1); n.poz = (uint8_t)i; pasek(0); menu_rys(fb, W, H, &n, &gora, i == 4 ? 3 : 0, 0); zapisz(pref, nz); }
    pasek(0); jasnosc_rys(fb, W, H, 15, 62); zapisz(pref, "menu_jasnosc");
    pasek(0); zeruj_rys(fb, W, H); zapisz(pref, "menu_zeruj");
    n.dzw_gl = 3; n.dzw_ro = 6;
    static const char *const dn[] = { "menu_dzwieki_1", "menu_dzwieki_2_glosnosc", "menu_dzwieki_3_rodzaj" };
    for (int i = 0; i < 3; i++) { n.dzw_ekr = (uint8_t)i; pasek(0); dzwieki_rys(fb, W, H, &n); zapisz(pref, dn[i]); }

    /* 4. nic dodanego i nic znalezionego */
    lcz_t e; memset(&e, 0, sizeof e); gora = 0;
    pasek(0); lcz_rys_lista(fb, W, H, &e, 0, &gora, st, LCZ_SZ_KONIEC, 400); zapisz(pref, "4_pusto");
    return 0;
}
