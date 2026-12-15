/* lista_rys.c - patrz lista_rys.h. Wiersze z ikona jak ui_draw_menu w main.c; wybrany = kolorowa ikona. */
#include "lista_rys.h"
#include <stdio.h>
#include <string.h>
#include "rox_fonts.h"
#include "rox_font.h"
#include "ikona.h"
#include "ikony.h"
#include "nav.h"

extern const uint8_t rox_fonts_data[];
#define BGR(r5, g6, b5) (uint16_t)(((b5) << 11) | ((g6) << 5) | (r5))
#define RGB8(r, g, b) BGR((r) >> 3, (g) >> 2, (b) >> 3)
#define K_CZARNY BGR(0, 0, 0)
#define K_BIALY  BGR(31, 63, 31)
#define K_SZARY  BGR(16, 32, 16)
/* : jeden wyglad wszystkich list, bez kolorowego tla wiersza. Kolory wiersza tylko stad. */
#define K_JASNY  BGR(21, 42, 21)
#define K_NAPIS(zazn) ((zazn) ? K_BIALY : K_JASNY)
#define K_CIEMNY BGR(5, 10, 5)
#define K_ZIEL   BGR(0, 63, 0)
#define K_ZOLTY  BGR(31, 63, 0)
#define K_CZERW  BGR(31, 0, 0)
#define K_CYJAN  BGR(0, 63, 31)
#define K_KOLO   RGB8(60, 170, 255)
#define K_DZW    RGB8(40, 220, 210)
#define SM ROXF_SMALL13(rox_fonts_data)
#define MD ROXF_MID20(rox_fonts_data)

typedef struct { uint16_t *fb; int W, H; } ekr_t;

static void wypelnij(const ekr_t *e, int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < e->W && j >= 0 && j < e->H) e->fb[j * e->W + i] = c;
}
static int tekst(const ekr_t *e, const uint8_t *f, int x, int base, const char *t, uint16_t c) { return rf_draw(e->fb, e->W, e->H, f, x, base, t, c); }
static void tekst_p(const ekr_t *e, const uint8_t *f, int xr, int base, const char *t, uint16_t c) { tekst(e, f, xr - rf_width(f, t), base, t, c); }
static void kolo(const ekr_t *e, int cx, int cy, int r, uint16_t c, bool pelne)    /* znaczek polaczenia */
{
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) {
        int d = i * i + j * j;
        if (pelne ? d <= r * r + 1 : (d <= r * r + 1 && d >= (r - 1) * (r - 1))) wypelnij(e, cx + i, cy + j, 1, 1, c);
    }
}
/* przycina napis do szerokosci (z kropka na koncu) */
static void przytnij(const uint8_t *f, char *s, int szer)
{
    while (s[0] && rf_width(f, s) > szer) {
        int k = (int)strlen(s) - 1;
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;      /* nie tnij w srodku znaku UTF-8 */
        s[k] = 0;
    }
}

static const uint8_t *ikona_rodzaju(int r) { return r == LCZ_TETNO ? ico_HEART : r == LCZ_PREDKOSC ? ico_SPEED : r == LCZ_MOC ? ico_BOLT : ico_BTN; }
static uint16_t kolor_rodzaju(int r)
{
    return r == LCZ_TETNO ? RGB8(255, 70, 70) : r == LCZ_PREDKOSC ? RGB8(60, 170, 255) : r == LCZ_MOC ? RGB8(255, 210, 0) : RGB8(180, 110, 255);
}
static uint16_t kolor_baterii(int p) { return p <= 10 ? K_CZERW : p <= 20 ? K_ZOLTY : K_ZIEL; }
static const char *radio_nazwa(int radio) { return radio == LCZ_ANT ? "ANT+" : "BLE"; }

/* :
 * START jest z prawej u gory ekranu, STOP z lewej; strzalka pokazuje przycisk */
static void przy_przycisku(const ekr_t *e, const char *t, bool start)
{
    for (int i = 0; i < 5; i++) wypelnij(e, start ? e->W - 6 + i : 5 - i, 4 + i, 1, 9 - 2 * i, K_BIALY);
    if (start) tekst_p(e, SM, e->W - 10, 13, t, K_BIALY); else tekst(e, SM, 10, 13, t, K_BIALY);
}
/* : kazdy ekran menu konczy sie tym paskiem - z lewej co robi STOP, z prawej co robi START (0 = nic) */
#define WROC "wr\xC3\xB3\xC4\x87"
static void opisy(const ekr_t *e, const char *stop, const char *start)
{
    wypelnij(e, 0, 0, e->W, 18, K_CZARNY);
    if (stop) przy_przycisku(e, stop, false);
    if (start) przy_przycisku(e, start, true);
}

/* : wybrany wiersz poznaje sie tylko po kolorze ikony. Kropke maja dodane, znalezione nie. */
static void wiersz_urz(const ekr_t *e, const lcz_urz_t *u, int y, bool zazn, const lcz_stan_t *st)
{
    const uint8_t *ik = ikona_rodzaju(u->rodzaj);
    ikona_rysuj(e->fb, e->W, e->H, ik, 2 + (30 - ik[0]) / 2, y + (28 - ik[1]) / 2, zazn ? kolor_rodzaju(u->rodzaj) : K_SZARY);
    char s[24];
    lcz_opis(u, s, sizeof s);
    przytnij(SM, s, st ? 74 : 88);                         /* nazwa konczy sie przed kropka (x 114) */
    tekst(e, SM, 36, y + 14, s, K_NAPIS(zazn));             /* podstawy y+14 i y+27 mieszcza sie w wierszu 28 px */
    tekst(e, SM, 36, y + 27, radio_nazwa(u->radio), K_SZARY);
    if (!st) return;
    kolo(e, 118, y + 9, 4, st->pol ? K_ZIEL : K_SZARY, true);
    if (st->bat >= 0 && st->pol) { snprintf(s, sizeof s, "%d%%", st->bat); tekst_p(e, SM, 123, y + 27, s, kolor_baterii(st->bat)); }
}

static void wiersz_ikona(const ekr_t *e, int y, const uint8_t *ik, uint16_t k, const char *t, const char *wart, bool zazn)
{
    ikona_rysuj(e->fb, e->W, e->H, ik, 2 + (30 - ik[0]) / 2, y + (28 - ik[1]) / 2, zazn ? k : K_SZARY);
    tekst(e, SM, 36, y + 19, t, K_NAPIS(zazn));
    if (wart && wart[0]) tekst_p(e, SM, e->W - 5, y + 19, wart, zazn ? k : K_SZARY);
}

void menu_rys(uint16_t *fb, int W, int H, const nav_t *n, int *gora, int glos, int rozm)
{
    static const uint8_t *const ik[NAV_MENU_POZ] = { ico_USPIENIE, ico_WIFI, ico_WHEEL, ico_BOLT, ico_ZAROWKA, ico_GLOSNIK };
    static const uint16_t k[NAV_MENU_POZ] = { RGB8(255, 140, 30), RGB8(180, 110, 255), K_KOLO, RGB8(255, 210, 0), RGB8(255, 210, 0), K_DZW };
    ekr_t e = { fb, W, H };
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    lcz_przewin(n->poz, NAV_MENU_POZ, LCZ_WIDAC, gora);
    for (int i = *gora; i < NAV_MENU_POZ && i < *gora + LCZ_WIDAC; i++) {
        char s[12] = "";
        if (i == NAV_M_KOLO) snprintf(s, sizeof s, "%s", nav_kolo_nazwa(rozm));
        if (i == NAV_M_DZWIEKI) { if (glos) snprintf(s, sizeof s, "%d", glos); else snprintf(s, sizeof s, "wy\xC5\x82."); }
        wiersz_ikona(&e, LCZ_OKNO_Y0 + (i - *gora) * LCZ_WYS_URZ, ik[i], k[i], nav_menu_nazwa(i), s, i == n->poz);
    }
    static const char *const cz[NAV_MENU_POZ] = { "u\xC5\x9Bpij", "otw\xC3\xB3rz", "zmie\xC5\x84", "zeruj", "zmie\xC5\x84", "zmie\xC5\x84" };
    opisy(&e, "wyjd\xC5\xBA", cz[n->poz]);
}

void jasnosc_rys(uint16_t *fb, int W, int H, int przes, int teraz)
{
    ekr_t e = { fb, W, H };
    char s[16];
    const uint16_t k = RGB8(255, 210, 0);
    const int w = W - 16, zak = NAV_JAS_MAX - NAV_JAS_MIN;
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    ikona_rysuj(fb, W, H, ico_ZAROWKA, (W - ico_ZAROWKA[0]) / 2, 28, k);
    snprintf(s, sizeof s, "%+d%%", przes);
    tekst(&e, MD, (W - rf_width(MD, s)) / 2, 88, s, K_BIALY);
    wypelnij(&e, 8, 106, w, 6, K_CIEMNY);                  /* suwak -40..+50, kreska = 0 */
    wypelnij(&e, 8 + w * (0 - NAV_JAS_MIN) / zak, 103, 1, 12, K_SZARY);
    wypelnij(&e, 8 + w * (przes - NAV_JAS_MIN) / zak - 3, 102, 7, 14, k);
    snprintf(s, sizeof s, "teraz %d%%", teraz);
    tekst(&e, SM, (W - rf_width(SM, s)) / 2, 140, s, K_JASNY);
    opisy(&e, "cofnij", "zapisz");
}

static void wiersz_szukaj(const ekr_t *e, int y, bool zazn, int szuk, bool pusto, uint32_t now)
{
    uint16_t k = zazn ? K_CYJAN : K_SZARY;
    for (int j = -9; j <= 9; j++) for (int i = -9; i <= 9; i++) {        /* lupa: pierscien i raczka (nie ma jej wsrod ikon) */
        int d = i * i + j * j;
        if (d <= 82 && d >= 40) wypelnij(e, 14 + i, y + 11 + j, 1, 1, k);
    }
    for (int i = 0; i < 7; i++) wypelnij(e, 19 + i, y + 16 + i, 4, 3, k);
    const char *pod = szuk == LCZ_SZ_TRWA ? "obud\xC5\xBA czujnik" : szuk == LCZ_SZ_KONIEC && pusto ? "nic nowego" : 0;
    tekst(e, SM, 36, pod ? y + 14 : y + 19, szuk == LCZ_SZ_TRWA ? "Szukam" : "Szukaj", K_NAPIS(zazn));
    if (pod) tekst(e, SM, 36, y + 27, pod, K_SZARY);
    if (szuk == LCZ_SZ_TRWA)                               /* widac, ze szuka: trzy kwadraciki, jasny wedruje co 0,3 s */
        for (int i = 0; i < 3; i++) wypelnij(e, 99 + i * 8, y + 7, 5, 5, i == (int)(now / 300u % 3u) ? K_ZOLTY : K_SZARY);
}

void lcz_rys_lista(uint16_t *fb, int W, int H, const lcz_t *l, int poz, int *gora, const lcz_stan_t *st, int szuk, uint32_t now)
{
    ekr_t e = { fb, W, H };
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    int n = lcz_pozycji(l);
    lcz_przewin(poz, n, LCZ_WIDAC, gora);
    for (int w = *gora; w < n && w < *gora + LCZ_WIDAC; w++) {
        int y = LCZ_OKNO_Y0 + (w - *gora) * LCZ_WYS_URZ;
        if (w == 0) wiersz_szukaj(&e, y, w == poz, szuk, !l->n_z, now);
        else wiersz_urz(&e, lcz_urz_poz(l, w), y, w == poz, w > l->n_z ? &st[w - 1 - l->n_z] : 0);
    }
    opisy(&e, WROC, poz == 0 ? "szukaj" : poz <= l->n_z ? "dodaj" : "opcje");
}

void lcz_rys_szcz(uint16_t *fb, int W, int H, const lcz_urz_t *u, const lcz_stan_t *st, bool usun)
{
    ekr_t e = { fb, W, H };
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    uint16_t k = kolor_rodzaju(u->rodzaj);
    const uint8_t *ik = ikona_rodzaju(u->rodzaj);
    ikona_rysuj(fb, W, H, ik, 4 + (30 - ik[0]) / 2, 26 + (28 - ik[1]) / 2, k);
    char s[40];
    lcz_opis(u, s, sizeof s);
    const uint8_t *fn = rf_width(MD, s) <= W - 40 ? MD : SM;   /* dluga nazwa malym pismem */
    przytnij(fn, s, W - 40);
    tekst(&e, fn, 38, fn == MD ? 46 : 44, s, K_BIALY);
    int y = 72;
    snprintf(s, sizeof s, "Radio: %s", radio_nazwa(u->radio)); tekst(&e, SM, 4, y, s, K_BIALY); y += 17;
    snprintf(s, sizeof s, "Rodzaj: %s", lcz_rodzaj_nazwa(u->rodzaj)); tekst(&e, SM, 4, y, s, K_BIALY); y += 17;
    if (u->radio == LCZ_ANT) snprintf(s, sizeof s, "Numer: %u", u->nr);
    else snprintf(s, sizeof s, "%02X:%02X:%02X:%02X:%02X:%02X", u->addr[5], u->addr[4], u->addr[3], u->addr[2], u->addr[1], u->addr[0]);
    tekst(&e, SM, 4, y, s, K_BIALY); y += 17;
    if (usun) {                                            /* pytanie zajmuje miejsce bateri i stanu */
        wypelnij(&e, 0, 108, W, 39, K_CZERW);
        tekst(&e, SM, 4, 132, "Usun\xC4\x85\xC4\x87?", K_BIALY);
        opisy(&e, "nie", "tak");
        return;
    }
    if (st->bat >= 0) snprintf(s, sizeof s, "Bateria: %d%%", st->bat); else snprintf(s, sizeof s, "Bateria: nieznana");
    tekst(&e, SM, 4, y, s, st->bat >= 0 ? kolor_baterii(st->bat) : K_SZARY); y += 17;
    if (st->pol) { kolo(&e, 8, y - 4, 4, K_ZIEL, true); tekst(&e, SM, 18, y, "po\xC5\x82\xC4\x85" "czony", K_ZIEL); }
    else { kolo(&e, 8, y - 4, 4, K_SZARY, true); tekst(&e, SM, 18, y, "niepo\xC5\x82\xC4\x85" "czony", K_SZARY); }
    opisy(&e, WROC, "usu\xC5\x84");
}

/* w stylu "Usunac?": u gory nowe urzadzenie (ikona, nazwa), potem co zastapi, czerwone pole z pytaniem */
void lcz_rys_zastap(uint16_t *fb, int W, int H, const lcz_urz_t *nowe, const lcz_urz_t *stare)
{
    ekr_t e = { fb, W, H };
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    uint16_t k = kolor_rodzaju(nowe->rodzaj);
    const uint8_t *ik = ikona_rodzaju(nowe->rodzaj);
    ikona_rysuj(fb, W, H, ik, 4 + (30 - ik[0]) / 2, 26 + (28 - ik[1]) / 2, k);
    char s[40];
    lcz_opis(nowe, s, sizeof s);
    przytnij(SM, s, W - 40);
    tekst(&e, SM, 38, 44, s, K_BIALY);
    snprintf(s, sizeof s, "%s, %s", lcz_rodzaj_nazwa(nowe->rodzaj), radio_nazwa(nowe->radio));
    przytnij(SM, s, W - 8);
    tekst(&e, SM, 4, 72, s, K_SZARY);
    tekst(&e, SM, 4, 89, "zamiast:", K_SZARY);
    lcz_opis(stare, s, sizeof s);
    przytnij(SM, s, W - 8);
    tekst(&e, SM, 4, 106, s, K_BIALY);
    wypelnij(&e, 0, 112, W, 35, K_CZERW);
    tekst(&e, SM, 4, 134, "Zast\xC4\x85pi\xC4\x87?", K_BIALY);
    opisy(&e, "nie", "tak");
}

/* ekran Kolo. Napisy czynnosci przy przyciskach jak w czujnikach. */
static void kolo_wiersz(const ekr_t *e, int y, const char *l, const char *p, bool zazn)
{
    wypelnij(e, 2, y + 4, 4, 20, zazn ? K_KOLO : K_CIEMNY);    /* listy wymiarow nie maja ikon - ich role gra znacznik z lewej */
    tekst(e, MD, 12, y + 23, l, K_NAPIS(zazn));
    if (p) tekst_p(e, MD, e->W - 5, y + 23, p, zazn ? K_KOLO : K_SZARY);
}
static void linijka(const ekr_t *e, int x, int y, uint16_t k)   /* "Wpisz mm" - nie ma jej wsrod ikon */
{
    wypelnij(e, x, y, 28, 13, k); wypelnij(e, x + 2, y + 2, 24, 9, K_CZARNY);
    for (int i = 0; i < 5; i++) wypelnij(e, x + 5 + i * 4, y + 2, 2, i & 1 ? 3 : 6, k);
}
static void na_srodku(const ekr_t *e, const uint8_t *f, int y, const char *t, uint16_t k) { tekst(e, f, (e->W - rf_width(f, t)) / 2, y, t, k); }
void zeruj_rys(uint16_t *fb, int W, int H)
{
    ekr_t e = { fb, W, H };
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    ikona_rysuj(fb, W, H, ico_BOLT, (W - ico_BOLT[0]) / 2, 28, RGB8(255, 210, 0));
    na_srodku(&e, SM, 78, "Miernik mocy", K_BIALY);
    na_srodku(&e, SM, 97, "korba ma sta\xC4\x87", K_JASNY);
    wypelnij(&e, 0, 108, W, 39, K_CZERW);
    na_srodku(&e, SM, 132, "Wyzerowa\xC4\x87?", K_BIALY);
    opisy(&e, "nie", "tak");
}
void dzwieki_rys(uint16_t *fb, int W, int H, const nav_t *n)
{
    ekr_t e = { fb, W, H };
    char s[12];
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    if (n->dzw_gl) snprintf(s, sizeof s, "%d", n->dzw_gl); else snprintf(s, sizeof s, "wy\xC5\x82.");
    if (n->dzw_ekr == NAV_DZ_LISTA) {
        for (int i = 0; i < 2; i++) {                      /* wartosc pod nazwa - obok sie nie miesci */
            int y = LCZ_OKNO_Y0 + 6 + i * 36; bool z = i == n->dzw_poz;
            const uint8_t *ik = i ? ico_DZWONEK : ico_GLOSNIK;
            ikona_rysuj(fb, W, H, ik, 2 + (30 - ik[0]) / 2, y + (30 - ik[1]) / 2, z ? K_DZW : K_SZARY);
            tekst(&e, SM, 38, y + 13, i ? "Przyciski" : "G\xC5\x82o\xC5\x9Bno\xC5\x9B\xC4\x87", K_NAPIS(z));
            tekst(&e, SM, 38, y + 29, i ? nav_dzw_nazwa(n->dzw_ro) : s, z ? K_DZW : K_SZARY);
        }
        opisy(&e, WROC, "zmie\xC5\x84");
    } else if (n->dzw_ekr == NAV_DZ_GLOS) {
        ikona_rysuj(fb, W, H, ico_GLOSNIK, (W - ico_GLOSNIK[0]) / 2, 30, n->dzw_gl ? K_DZW : K_SZARY);
        na_srodku(&e, MD, 88, s, K_BIALY);
        for (int i = 0; i < NAV_DZ_GLOS_MAX; i++) {        /* slupki jak zasieg: ile poziomow wlaczonych */
            int h = 8 + i * 7;
            wypelnij(&e, 20 + i * 18, 144 - h, 14, h, i < n->dzw_gl ? K_DZW : K_CIEMNY);
        }
        opisy(&e, "cofnij", "zapisz");
    } else {
        int gora = n->dzw_ro > 2 ? n->dzw_ro - 2 : 0;
        lcz_przewin(n->dzw_ro, NAV_DR_N, LCZ_WIDAC, &gora);
        for (int i = gora; i < NAV_DR_N && i < gora + LCZ_WIDAC; i++) kolo_wiersz(&e, LCZ_OKNO_Y0 + (i - gora) * 28, nav_dzw_nazwa(i), 0, i == n->dzw_ro);
        opisy(&e, "cofnij", "zapisz");
    }
}
void kolo_rys(uint16_t *fb, int W, int H, const nav_t *n, int zap, const kp_t *kp)
{
    ekr_t e = { fb, W, H };
    char s[24], t[16];
    int r = n->kolo_rozm, mm = n->kolo_mm[r];
    wypelnij(&e, 0, 18, W, H - 18, K_CZARNY);
    if (n->kolo_ekr == NAV_KOLO_WYBOR) {
        static const char *const sp[NAV_KS_N] = { "Ko\xC5\x82o i opona", "Wpisz mm", "Pomiar GPS" };
        snprintf(s, sizeof s, "%s  %d", nav_kolo_nazwa(r), zap);                  /* co jest ustawione teraz */
        na_srodku(&e, MD, 48, s, K_JASNY);
        for (int i = 0; i < NAV_KS_N; i++) {
            int y = 64 + i * 32; bool z = i == n->kolo_spos;
            if (i == NAV_KS_MM) { linijka(&e, 3, y + 7, z ? K_KOLO : K_SZARY); tekst(&e, SM, 36, y + 19, sp[i], K_NAPIS(z)); }
            else wiersz_ikona(&e, y, i == NAV_KS_OPONA ? ico_WHEEL : ico_GPS, K_KOLO, sp[i], 0, z);
        }
        opisy(&e, WROC, "wybierz");
    } else if (n->kolo_ekr == NAV_KOLO_ROZMIAR) {
        int poz = kolo_miejsce(r), gora = poz > 2 ? poz - 2 : 0;
        lcz_przewin(poz, NAV_KOLO_N, LCZ_WIDAC, &gora);
        for (int i = gora; i < gora + LCZ_WIDAC; i++) {
            int k = kolo_na_liscie(i);
            snprintf(t, sizeof t, "%u", n->kolo_mm[k]);
            kolo_wiersz(&e, LCZ_OKNO_Y0 + (i - gora) * 28, nav_kolo_nazwa(k), t, k == r);
        }
        opisy(&e, WROC, "opona");
    } else if (n->kolo_ekr == NAV_KOLO_RODZAJ) {
        for (int i = 0; i < kolo_rodzajow(r); i++) kolo_wiersz(&e, LCZ_OKNO_Y0 + i * 28, kolo_rodzaj_nazwa(kolo_rodzaj(r, i)), 0, i == n->kolo_rodz);
        opisy(&e, WROC, "opona");
    } else if (n->kolo_ekr == NAV_KOLO_OPONA) {
        int rodz = kolo_rodzaj(r, n->kolo_rodz), ile = kolo_opon(r, rodz), gora = n->kolo_op > 2 ? n->kolo_op - 2 : 0;   /* kursor w srodku okna, na koncach listy przy brzegu */
        lcz_przewin(n->kolo_op, ile, LCZ_WIDAC, &gora);
        for (int i = gora; i < ile && i < gora + LCZ_WIDAC; i++) {
            snprintf(t, sizeof t, "%d", kolo_opona_mm(r, rodz, i));
            kolo_wiersz(&e, LCZ_OKNO_Y0 + (i - gora) * 28, kolo_opona_nazwa(r, rodz, i), t, i == n->kolo_op);
        }
        opisy(&e, WROC, "zapisz");
    } else if (n->kolo_ekr == NAV_KOLO_KOREKTA) {
        snprintf(s, sizeof s, "%04d", mm);
        for (int i = 0; i < 4; i++) {                                              /* wpisywana cyfra biala, z kolorowa kreska */
            char c[2] = { s[i], 0 }; int x = 20 + i * 24; bool z = i == n->kolo_cyf;
            tekst(&e, MD, x + (18 - rf_width(MD, c)) / 2, 88, c, K_NAPIS(z));
            wypelnij(&e, x, 94, 18, 3, z ? K_KOLO : K_CIEMNY);
        }
        na_srodku(&e, SM, 120, "mm", K_SZARY);
        opisy(&e, WROC, n->kolo_cyf < 3 ? "dalej" : "zapisz");
    } else {
        if (kp->st == KP_GOTOWE) {
            bool dobry = kp->wynik >= NAV_KOLO_MIN && kp->wynik <= NAV_KOLO_MAX;
            snprintf(s, sizeof s, "%d mm", kp->wynik);
            na_srodku(&e, MD, 80, s, dobry ? K_ZIEL : K_CZERW);
            snprintf(s, sizeof s, "by\xC5\x82o %d", zap);
            na_srodku(&e, SM, 110, s, K_SZARY);
            opisy(&e, dobry ? "nie" : WROC, dobry ? "zapisz" : 0);
            return;
        }
        static const char *const op[] = { "Szukam GPS", "Brak czujnika", "Jed\xC5\xBA ponad 10", "Mierz\xC4\x99" };
        na_srodku(&e, SM, 48, op[kp->st], kp->st == KP_LICZE ? K_ZIEL : K_ZOLTY);
        int m = kp_metry(kp);
        snprintf(s, sizeof s, "%d m", m);
        na_srodku(&e, MD, 88, s, K_BIALY);
        wypelnij(&e, 8, 102, W - 16, 6, K_CIEMNY);
        wypelnij(&e, 8, 102, (W - 16) * (m > 1000 ? 1000 : m) / 1000, 6, K_ZIEL);
        na_srodku(&e, SM, 130, "z 1000 m", K_SZARY);
        opisy(&e, "przerwij", 0);
    }
}
