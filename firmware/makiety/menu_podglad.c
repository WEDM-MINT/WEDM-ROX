/* menu_podglad.c - klikany podglad menu ROX WEDM na PC.
 * Po co: wybor ukladu menu (lista / kafelki / karuzela), obejrzanego "na sucho", zanim cokolwiek
 * trafi do main.c. Rysuje tymi samymi czcionkami (czcionki/rox_font.c) i ikonami (rox_diag/ikona.c) co licznik.
 * Dziala jako proces: czyta z stdin po jednym poleceniu w linii, po kazdym zapisuje klatke do pliku PPM (argv[1])
 * i wypisuje "ok". Polecenia: + - o (OK/START) b (BACK/STOP) m (MENU) q (menu szybkie) 1 2 3 (styl A/B/C).
 * Okno: makiety/podglad_menu.py. Logika menu jest tu tylko do oceny wygladu - do licznika pojdzie po wyborze. */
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
static const char *plik;

static const uint16_t BIA = RGB8(255, 255, 255), CZA = 0, SZA = RGB8(120, 120, 120), CIE = RGB8(40, 40, 40),
    ZOL = RGB8(255, 210, 0), CZE = RGB8(230, 50, 50), ZIE = RGB8(60, 220, 90), NIE = RGB8(60, 170, 255),
    FIO = RGB8(180, 110, 255), TUR = RGB8(40, 220, 210), POM = RGB8(255, 140, 30);

#define SM ROXF_SMALL13(rox_fonts_data)
#define MD ROXF_MID20(rox_fonts_data)
#define B40 ROXF_BIG40(rox_fonts_data)
#define B60 ROXF_BIG60(rox_fonts_data)

static void fill(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) if (i >= 0 && i < W && j >= 0 && j < H) fb[j * W + i] = c;
}
static void txt(const uint8_t *f, int x, int y, const char *s, uint16_t c) { rf_draw(fb, W, H, f, x, y, s, c); }
static void txtc(const uint8_t *f, int y, const char *s, uint16_t c) { txt(f, (W - rf_width(f, s)) / 2, y, s, c); }
static void txtr(const uint8_t *f, int xr, int y, const char *s, uint16_t c) { txt(f, xr - rf_width(f, s), y, s, c); }
static void ico(const uint8_t *i, int cx, int cy, uint16_t c) { ikona_rysuj(fb, W, H, i, cx - i[0] / 2, cy - i[1] / 2, c); }
static void zapisz(void)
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

/* ------------------------------------------------------------------ stan */
typedef struct { const uint8_t *ik; const char *t; uint16_t k; int akcja; } poz_t;
enum { A_NIC, A_TRENING, A_POD_NAW, A_POD_CZ, A_POD_UST, A_SYNC, A_STAN, A_USPIJ, A_WARTOSC, A_TOAST,
       A_OKR, A_PAUZA, A_KONIEC, A_JASN };
typedef struct { const char *tytul; const poz_t *p; int n; int kursor; } menu_t;

static const poz_t m_glowne[] = {
    { ico_REC, "Trening", CZE, A_TRENING }, { ico_TRASA, "Nawigacja", NIE, A_POD_NAW },
    { ico_HEART, "Czujniki", CZE, A_POD_CZ }, { ico_SYNCHRONIZACJA, "Synchronizuj", FIO, A_SYNC },
    { ico_USTAWIENIA, "Ustawienia", SZA, A_POD_UST }, { ico_STATUS, "Stan licznika", ZIE, A_STAN },
    { ico_USPIENIE, "U\xC5\x9Bpij", ZOL, A_USPIJ },
};
static const poz_t m_naw[] = {
    { ico_TRASA, "Do domu", NIE, A_TOAST }, { ico_TRASA, "P\xC4\x99tla Wis\xC5\x82""a", NIE, A_TOAST },
    { ico_POBIERANIE, "Pobierz z tel.", TUR, A_TOAST }, { ico_KOMPAS, "Kompas", NIE, A_TOAST },
};
static const poz_t m_cz[] = {
    { ico_HEART, "T\xC4\x99tno", CZE, A_TOAST }, { ico_BOLT, "Moc", ZOL, A_TOAST },
    { ico_WHEEL, "Pr\xC4\x99""dko\xC5\x9B\xC4\x87", NIE, A_TOAST }, { ico_CRANK, "Kadencja", TUR, A_TOAST },
    { ico_RADAR, "Radar", POM, A_TOAST }, { ico_BTN, "Pilot", FIO, A_TOAST }, { ico_WIFI, "Szukaj nowych", SZA, A_TOAST },
};
static const poz_t m_ust[] = {
    { ico_ZAROWKA, "Jasno\xC5\x9B\xC4\x87", ZOL, A_WARTOSC }, { ico_GLOSNIK, "D\xC5\xBAwi\xC4\x99ki", SZA, A_WARTOSC },
    { ico_ROAD, "Jedn.", ZIE, A_WARTOSC }, { ico_WHEEL, "Ko\xC5\x82o", NIE, A_WARTOSC },
    { ico_LAP, "Auto okr.", BIA, A_WARTOSC }, { ico_WIFI, "Radio", FIO, A_WARTOSC },
};
static const poz_t m_szybkie[] = {
    { ico_LAP, "Okr\xC4\x85\xC5\xBC""enie", BIA, A_OKR }, { ico_REC_RING, "Pauza", ZOL, A_PAUZA },
    { ico_ZAROWKA, "Jasno\xC5\x9B\xC4\x87", ZOL, A_JASN }, { ico_ZAPIS, "Zako\xC5\x84""cz", CZE, A_KONIEC },
};
static menu_t mg = { "Menu", m_glowne, 7, 0 }, mn = { "Nawigacja", m_naw, 4, 0 }, mc = { "Czujniki", m_cz, 7, 0 },
              mu = { "Ustawienia", m_ust, 6, 0 }, msz = { "Szybkie", m_szybkie, 4, 0 };

/* wartosci ustawien (zmienia OK) */
static const char *const w_jas[] = { "auto", "30%", "60%", "100%" }, *const w_dzw[] = { "wy\xC5\x82.", "w\xC5\x82." },
    *const w_jed[] = { "km/h", "mph" }, *const w_obw[] = { "2105", "2096", "2155" }, *const w_okr[] = { "wy\xC5\x82.", "5 km", "10 km" },
    *const w_rad[] = { "auto", "ANT+", "BLE" };
static const char *const *w_lista[] = { w_jas, w_dzw, w_jed, w_obw, w_okr, w_rad };
static const int w_n[] = { 4, 2, 2, 3, 3, 3 };
static int w_ind[6];

enum { E_JAZDA, E_MENU, E_STAN, E_SEN };
static int ekran = E_JAZDA, styl = 0;          /* styl 0 = A lista, 1 = B kafelki, 2 = C karuzela */
static menu_t *stos[4]; static int glebia;       /* stos menu: [0] = glowne */
static bool szybkie, trening, pauza;
static int strona_jazdy, okrazenie;
static char toast[40]; static int toast_kl;

static void pasek(void)
{
    fill(0, 0, W, 15, CZA);
    txt(SM, 3, 12, "12:45", BIA);
    if (trening) {                               /* kropka zapisu (ikona REC 24 px nie miesci sie w pasku 14 px) */
        uint16_t k = pauza ? ZOL : CZE;
        for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) { int dx = 2 * i - 8, dy = 2 * j - 8; if (dx * dx + dy * dy <= 72) fb[(3 + j) * W + 48 + i] = k; }
        /* bez napisu "zapis"/"pauza" - sama kropka; pauza = kropka zolta */
    }
    ikona_bateria(fb, W, H, W - 29, -1, 80, BIA, ZIE);
    fill(0, 14, W, 1, CIE);
}

/* ------------------------------------------------------------------ menu: 3 style */
static void menu_lista(const menu_t *m)
{
    txt(SM, 4, 29, m->tytul, SZA);
    int str = m->kursor / 4, n_str = (m->n + 3) / 4;
    for (int r = 0; r < 4; r++) {
        int n = str * 4 + r; if (n >= m->n) break;
        const poz_t *p = &m->p[n]; int y = 34 + r * 30;
        bool wyb = n == m->kursor;
        if (wyb) fill(0, y, W, 30, p->k);
        ikona_rysuj(fb, W, H, p->ik, 4 + (28 - p->ik[0]) / 2, y + 1 + (28 - p->ik[1]) / 2, wyb ? CZA : p->k);
        txt(SM, 36, y + 20, p->t, wyb ? CZA : BIA);
        if (p->akcja == A_WARTOSC) {
            int i = (int)(p - m_ust);
            txtr(SM, W - 3, y + 20, w_lista[i][w_ind[i]], wyb ? CZA : ZOL);
        } else if (p->akcja >= A_POD_NAW && p->akcja <= A_POD_UST) txtr(SM, W - 3, y + 20, ">", wyb ? CZA : SZA);
    }
    for (int i = 0; i < n_str && n_str > 1; i++) fill(W / 2 - n_str * 5 + i * 10, 155, 6, 3, i == str ? BIA : SZA);
}
static void menu_kafelki(const menu_t *m)
{
    int str = m->kursor / 6;
    for (int k = 0; k < 6; k++) {
        int n = str * 6 + k; if (n >= m->n) break;
        int c = k % 2, r = k / 2, x = 2 + c * 63, y = 17 + r * 44;
        const poz_t *p = &m->p[n]; bool wyb = n == m->kursor;
        fill(x, y, 61, 42, wyb ? p->k : CIE);
        ico(p->ik, x + 30, y + 21, wyb ? CZA : p->k);
    }
    fill(0, 149, W, 11, CZA);
    txtc(SM, 158, m->p[m->kursor].t, BIA);
}
static void menu_karuzela(const menu_t *m)
{
    const poz_t *p = &m->p[m->kursor], *pp = &m->p[(m->kursor + m->n - 1) % m->n], *pn = &m->p[(m->kursor + 1) % m->n];
    ico(pp->ik, 64, 32, SZA);
    fill(10, 50, 108, 66, p->k);
    ico(p->ik, 64, 72, CZA);
    txtc(SM, 110, p->t, CZA);
    if (p->akcja == A_WARTOSC) { int i = (int)(p - m_ust); txtc(SM, 128, w_lista[i][w_ind[i]], ZOL); }
    ico(pn->ik, 64, 140, SZA);
    for (int i = 0; i < m->n; i++) fill(W - 5, 24 + i * (120 / m->n), 3, 120 / m->n - 3, i == m->kursor ? BIA : CIE);
}

/* ------------------------------------------------------------------ ekrany jazdy */
/* kazdy ekran
 * jazdy z jednym duzym polem korzysta z tego samego szablonu - ikona i nazwa, duza liczba, jednostka i dwa male pola
 * zawsze w tych samych miejscach, wiec przy przelaczaniu +/- zmieniaja sie tylko wartosci. */
typedef struct { const uint8_t *i; const char *v; uint16_t k; } male_t;
enum { J_NAGL_Y = 30, J_DUZA_BASE = 106, J_JEDN_Y = 122, J_LINIA_Y = 128, J_MALE_IK_Y = 144, J_MALE_BASE = 154 };
static void szablon_duze(const uint8_t *ik, uint16_t k, const char *nazwa, const char *v, const char *jedn, male_t m1, male_t m2)
{
    ico(ik, 14, J_NAGL_Y, k); txt(SM, 30, J_NAGL_Y + 5, nazwa, SZA);
    txt(B60, W - 6 - rf_width(B60, v), J_DUZA_BASE, v, BIA);   /* do prawej: cyfry jednosci zawsze w tym samym miejscu */
    (void)jedn;   /* pole z ikona bez jednostki */
    fill(0, J_LINIA_Y, W, 1, CIE);
    ico(m1.i, 13, J_MALE_IK_Y, m1.k); txtr(MD, 60, J_MALE_BASE, m1.v, BIA);
    ico(m2.i, 77, J_MALE_IK_Y, m2.k); txtr(MD, W - 4, J_MALE_BASE, m2.v, BIA);
}
/* ekran z dwoma duzymi polami.
 * Oba pola z tego samego wzoru: ikona w lewym gornym rogu pola, liczba do prawej, jednostka pod nia. */
static void pole_duze(int y0, const uint8_t *ik, uint16_t k, const char *v, const char *jedn)
{
    ico(ik, 14, y0 + 14, k);
    const uint8_t *f = rf_width(B60, v) <= W - 36 ? B60 : B40;     /* liczba obok ikony; "28.4" w 60 px sie nie miesci */
    txt(f, W - 4 - rf_width(f, v), y0 + (f == B60 ? 64 : 54), v, BIA);
    (void)jedn;
}
static void jazda(void)
{
    if (strona_jazdy == 0)
        szablon_duze(ico_BOLT, ZOL, "3 s", "245", "W", (male_t){ ico_HEART, "142", CZE }, (male_t){ ico_CRANK, "88", TUR });
    else if (strona_jazdy == 1) {
        pole_duze(15, ico_HEART, CZE, "142", "bpm");
        fill(0, 85, W, 1, CIE);
        pole_duze(86, ico_SPEED, NIE, "28.4", "km/h");
    } else if (strona_jazdy == 2) {
        struct { const uint8_t *i; const char *v, *j; uint16_t k; } f[] = {
            { ico_SPEED, "28.4", "km/h", NIE }, { ico_BOLT, "245", "W", ZOL }, { ico_HEART, "142", "", CZE }, { ico_ROAD, "42.7", "km", ZIE } };
        for (int n = 0; n < 4; n++) {
            int y = 16 + n * 36; if (n) fill(0, y - 1, W, 1, CIE);
            ico(f[n].i, 16, y + 17, f[n].k); txtr(MD, W - 6, y + 27, f[n].v, BIA);
        }
    } else
        szablon_duze(ico_MOUNT, BIA, "",   /* bez napisu - ikona mowi, ze to wysokosc */
             "281", "m", (male_t){ ico_SLOPE, "4%", POM }, (male_t){ ico_TERMOMETR, "8", CZE });
    for (int i = 0; i < 4; i++) fill(48 + i * 9, 158, 6, 2, i == strona_jazdy ? BIA : SZA);
    if (trening && pauza) { fill(30, 40, 68, 18, ZOL); txtc(SM, 53, "Pauza", CZA); }
}
static void stan_licznika(void)
{
    txt(SM, 4, 29, "Stan licznika", SZA);
    struct { const uint8_t *i; const char *t; uint16_t k; } w[] = {
        { ico_GPS, "GPS: 8 satelit", NIE }, { ico_WIFI, "3 czujniki", FIO }, { ico_CISNIENIE, "982 hPa", BIA },
        { ico_MIKROKONTROLER, "ROX WEDM v0.36", ZIE } };
    for (int n = 0; n < 4; n++) {
        int y = 36 + n * 29;
        ikona_rysuj(fb, W, H, w[n].i, 4 + (28 - w[n].i[0]) / 2, y + (28 - w[n].i[1]) / 2, w[n].k);
        txt(SM, 38, y + 19, w[n].t, BIA);
    }
}
static void sen(void)
{
    fill(0, 0, W, H, CZA);
    ico(ico_USPIENIE, 64, 60, BIA);
    txtc(MD, 110, "Usypiam...", BIA);
    txtc(SM, 140, "dowolny przycisk", SZA);
}

static void rysuj(void)
{
    fill(0, 0, W, H, CZA);
    if (ekran == E_SEN) { sen(); zapisz(); return; }
    pasek();
    if (szybkie) menu_karuzela(&msz);           /* menu szybkie w jezdzie zawsze karuzela */
    else if (ekran == E_JAZDA) jazda();
    else if (ekran == E_STAN) stan_licznika();
    else {
        const menu_t *m = stos[glebia];
        if (styl == 0) menu_lista(m); else if (styl == 1) menu_kafelki(m); else menu_karuzela(m);
    }
    if (toast_kl > 0) {
        int w = rf_width(SM, toast) + 12;
        fill((W - w) / 2, 66, w, 24, BIA); fill((W - w) / 2 + 1, 67, w - 2, 22, CZA);
        txt(SM, (W - w) / 2 + 6, 83, toast, BIA);
        toast_kl--;
    }
    zapisz();
}
static void pokaz(const char *t) { snprintf(toast, sizeof toast, "%s", t); toast_kl = 1; }

static void ok_w_menu(menu_t *m)
{
    const poz_t *p = &m->p[m->kursor];
    switch (p->akcja) {
    case A_TRENING: trening = true; pauza = false; okrazenie = 0; ekran = E_JAZDA; glebia = 0; pokaz("Trening start"); break;
    case A_POD_NAW: stos[++glebia] = &mn; break;
    case A_POD_CZ: stos[++glebia] = &mc; break;
    case A_POD_UST: stos[++glebia] = &mu; break;
    case A_SYNC: pokaz("Synchronizuj\xC4\x99..."); break;
    case A_STAN: ekran = E_STAN; break;
    case A_USPIJ: ekran = E_SEN; break;
    case A_WARTOSC: { int i = (int)(p - m_ust); w_ind[i] = (w_ind[i] + 1) % w_n[i]; break; }
    case A_TOAST: pokaz(p->t); break;
    default: break;
    }
}
static void ok_szybkie(void)
{
    switch (msz.p[msz.kursor].akcja) {
    case A_OKR: { char t[24]; snprintf(t, sizeof t, "Okr\xC4\x85\xC5\xBC""enie %d", ++okrazenie); pokaz(t); break; }
    case A_PAUZA: pauza = !pauza; pokaz(pauza ? "Pauza" : "Dalej"); break;
    case A_JASN: w_ind[0] = (w_ind[0] + 1) % 4; { char t[24]; snprintf(t, sizeof t, "Jasno\xC5\x9B\xC4\x87 %s", w_jas[w_ind[0]]); pokaz(t); } break;
    case A_KONIEC: trening = false; pauza = false; pokaz("Zapisano"); break;
    }
    szybkie = false;
}

static void klawisz(char k)
{
    if (k >= '1' && k <= '3') { styl = k - '1'; return; }
    if (ekran == E_SEN) { ekran = E_JAZDA; return; }      /* dowolny przycisk budzi */
    if (szybkie) {
        if (k == '+') msz.kursor = (msz.kursor + msz.n - 1) % msz.n;
        else if (k == '-') msz.kursor = (msz.kursor + 1) % msz.n;
        else if (k == 'o') ok_szybkie();
        else if (k == 'b' || k == 'q') szybkie = false;
        return;
    }
    if (k == 'q') { if (trening) { szybkie = true; msz.kursor = 0; } else pokaz("Najpierw trening"); return; }
    switch (ekran) {
    case E_JAZDA:
        if (k == '+') strona_jazdy = (strona_jazdy + 3) % 4;
        else if (k == '-') strona_jazdy = (strona_jazdy + 1) % 4;
        else if (k == 'm') { ekran = E_MENU; glebia = 0; stos[0] = &mg; }
        else if (k == 'o' && !trening) { trening = true; pokaz("Trening start"); }
        else if (k == 'b' && trening) { szybkie = true; msz.kursor = 3; }   /* STOP w jezdzie -> szybkie na "Zakoncz" */
        break;
    case E_STAN:
        if (k == 'b' || k == 'm') ekran = E_MENU;
        break;
    case E_MENU: {
        menu_t *m = stos[glebia];
        if (k == '+') m->kursor = (m->kursor + m->n - 1) % m->n;   /* + = w gore listy */
        else if (k == '-') m->kursor = (m->kursor + 1) % m->n;
        else if (k == 'o') ok_w_menu(m);
        else if (k == 'b') { if (glebia) glebia--; else ekran = E_JAZDA; }
        else if (k == 'm') ekran = E_JAZDA;
        break; }
    }
}

int main(int argc, char **argv)
{
    plik = argc > 1 ? argv[1] : "menu.ppm";
    stos[0] = &mg;
    rysuj();
    puts("ok"); fflush(stdout);
    char lin[16];
    while (fgets(lin, sizeof lin, stdin)) {
        klawisz(lin[0]);
        rysuj();
        puts("ok"); fflush(stdout);
    }
    return 0;
}
