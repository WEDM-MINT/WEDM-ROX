/* lista_czuj.c - patrz lista_czuj.h. */
#include "lista_czuj.h"
#include "moje_czujniki.h"
#include <stdio.h>
#include <string.h>

lcz_t g_lcz;

static void ustaw(lcz_urz_t *u, int radio, int rodzaj, uint16_t nr, const uint8_t *addr, const char *nazwa)
{
    memset(u, 0, sizeof *u);
    u->radio = (uint8_t)radio; u->rodzaj = (uint8_t)rodzaj; u->nr = nr;
    if (addr) memcpy(u->addr, addr, 6);
    if (nazwa) strncpy(u->nazwa, nazwa, LCZ_NAZWA - 1);
}

void lcz_nazwa_skroc(char *cel, const char *p)
{
    size_t n = strlen(p), kon = LCZ_NAZWA - 1;
    memset(cel, 0, LCZ_NAZWA);
    if (n <= kon) { memcpy(cel, p, n); return; }
    size_t s = kon;                                   /* poczatek slowa, ktore wypada na granicy */
    while (s > 0 && p[s - 1] != ' ') s--;
    size_t e = s; bool ser = true;                    /* numer seryjny = same cyfry szesnastkowe, co najmniej 4 */
    for (; p[e] && p[e] != ' '; e++)
        if (!((p[e] >= '0' && p[e] <= '9') || (p[e] >= 'A' && p[e] <= 'F') || (p[e] >= 'a' && p[e] <= 'f'))) ser = false;
    if (s > 0 && ser && e - s >= 4) kon = s;
    while (kon > 0 && p[kon - 1] == ' ') kon--;
    memcpy(cel, p, kon);
}

static bool jest(const uint8_t a[6]) { for (int i = 0; i < 6; i++) if (a[i]) return true; return false; }

void lcz_domyslne(lcz_t *l)
{
    static const uint8_t hr[6] = MOJ_TETNO_BLE, pw[6] = MOJ_MOC_BLE, sp[6] = MOJ_PREDKOSC_BLE;
    memset(l, 0, sizeof *l);
    /* zera w moje_czujniki.h = lista pusta: czujniki dodaje sie w menu licznika */
    if (MOJ_TETNO)    ustaw(&l->d[l->n_d++], LCZ_ANT, LCZ_TETNO, MOJ_TETNO, 0, 0);
    if (jest(hr))     ustaw(&l->d[l->n_d++], LCZ_BLE, LCZ_TETNO, 0, hr, 0);
    if (MOJ_PREDKOSC) ustaw(&l->d[l->n_d++], LCZ_ANT, LCZ_PREDKOSC, MOJ_PREDKOSC, 0, 0);
    if (jest(sp))     ustaw(&l->d[l->n_d++], LCZ_BLE, LCZ_PREDKOSC, 0, sp, 0);
    if (MOJ_MOC)      ustaw(&l->d[l->n_d++], LCZ_ANT, LCZ_MOC, MOJ_MOC, 0, 0);
    if (jest(pw))     ustaw(&l->d[l->n_d++], LCZ_BLE, LCZ_MOC, 0, pw, 0);
}

/* ANT+: urzadzenie to numer + typ (ten sam numer moze miec tetno i predkosc); BLE: adres. rodzaj BRAK = nie porownuj rodzaju */
static bool to_samo(const lcz_urz_t *u, int radio, int rodzaj, uint16_t nr, const uint8_t *addr)
{
    if (u->radio != radio) return false;
    return radio == LCZ_ANT ? u->nr == nr && (rodzaj == LCZ_RODZ_BRAK || u->rodzaj == rodzaj) : !memcmp(u->addr, addr, 6);
}

int lcz_szukaj_d(const lcz_t *l, int radio, int rodzaj, uint16_t nr, const uint8_t *addr)
{
    for (int i = 0; i < l->n_d; i++) if (to_samo(&l->d[i], radio, rodzaj, nr, addr)) return i;
    return -1;
}

void lcz_znaleziono(lcz_t *l, int radio, int rodzaj, uint16_t nr, const uint8_t *addr, const char *nazwa, uint32_t now)
{
    int i;
    for (i = 0; i < l->n_z; i++) if (to_samo(&l->z[i], radio, rodzaj, nr, addr)) break;
    if (i == l->n_z) {
        if (rodzaj == LCZ_RODZ_BRAK || lcz_szukaj_d(l, radio, rodzaj, nr, addr) >= 0) return;   /* juz dodane albo nic o nim nie wiemy */
        if (l->n_z < LCZ_ZN_MAX) l->n_z++;
        else {                                                  /* pelna: wypada najdawniej slyszane */
            i = 0;
            for (int k = 1; k < l->n_z; k++) if ((int32_t)(l->z_t[i] - l->z_t[k]) > 0) i = k;
        }
        ustaw(&l->z[i], radio, rodzaj, nr, addr, 0);
    } else if (rodzaj != LCZ_RODZ_BRAK) l->z[i].rodzaj = (uint8_t)rodzaj;
    if (nazwa && nazwa[0]) lcz_nazwa_skroc(l->z[i].nazwa, nazwa);
    l->z_t[i] = now ? now : 1;
}

void lcz_czysc(lcz_t *l, uint32_t now)
{
    for (int i = 0; i < l->n_z; ) {
        if (now - l->z_t[i] > LCZ_TTL_MS) {
            for (int k = i + 1; k < l->n_z; k++) { l->z[k - 1] = l->z[k]; l->z_t[k - 1] = l->z_t[k]; }
            l->n_z--;
        } else i++;
    }
}

void lcz_wyczysc_znalezione(lcz_t *l) { l->n_z = 0; }

int lcz_zastapi(const lcz_t *l, int i)
{
    if (i < 0 || i >= l->n_z) return -1;
    for (int k = 0; k < l->n_d; k++) if (l->d[k].radio == l->z[i].radio && l->d[k].rodzaj == l->z[i].rodzaj) return k;
    return -1;
}

int lcz_pozycji(const lcz_t *l) { return l->n_d + 1 + l->n_z; }

const lcz_urz_t *lcz_urz_poz(const lcz_t *l, int poz)
{
    return poz <= 0 || poz >= lcz_pozycji(l) ? 0 : poz <= l->n_z ? &l->z[poz - 1] : &l->d[poz - 1 - l->n_z];
}

int lcz_poz_urz(const lcz_t *l, const lcz_urz_t *u)
{
    for (int i = 0; i < lcz_pozycji(l); i++) {
        const lcz_urz_t *v = lcz_urz_poz(l, i);
        if (v && to_samo(v, u->radio, u->rodzaj, u->nr, u->addr)) return i;
    }
    return -1;
}

int lcz_dodaj(lcz_t *l, int i, int *gdzie)
{
    if (i < 0 || i >= l->n_z) return 0;
    lcz_urz_t u = l->z[i];
    int r = 1, k = lcz_zastapi(l, i);
    if (k >= 0) r = 2;                           /* zastepuje */
    else if (l->n_d < LCZ_DOD_MAX) k = l->n_d++;
    else return 0;
    l->d[k] = u;
    if (gdzie) *gdzie = k;
    for (int m = i + 1; m < l->n_z; m++) { l->z[m - 1] = l->z[m]; l->z_t[m - 1] = l->z_t[m]; }
    l->n_z--;
    return r;
}

bool lcz_usun(lcz_t *l, int i)
{
    if (i < 0 || i >= l->n_d) return false;
    for (int k = i + 1; k < l->n_d; k++) l->d[k - 1] = l->d[k];
    l->n_d--;
    return true;
}

uint16_t lcz_ant_nr(const lcz_t *l, int rodzaj)
{
    for (int i = 0; i < l->n_d; i++) if (l->d[i].radio == LCZ_ANT && l->d[i].rodzaj == rodzaj) return l->d[i].nr;
    return 0;
}

bool lcz_ble_adres(const lcz_t *l, int rodzaj, uint8_t addr[6])
{
    for (int i = 0; i < l->n_d; i++)
        if (l->d[i].radio == LCZ_BLE && l->d[i].rodzaj == rodzaj) { memcpy(addr, l->d[i].addr, 6); return true; }
    return false;
}

unsigned lcz_radia(const lcz_t *l, int rodzaj)
{
    unsigned m = 0;
    for (int i = 0; i < l->n_d; i++) if (l->d[i].rodzaj == rodzaj) m |= l->d[i].radio == LCZ_BLE ? 1u : 2u;
    return m;
}

void lcz_opis(const lcz_urz_t *u, char *b, int n)
{
    if (u->nazwa[0] && u->nazwa[0] != '?') {
        /* wpis sprzed v0.70 ma na koncu resztke ucietego numeru  - nie pokazujemy jej; zapisu listy nie ruszamy */
        size_t d = strlen(u->nazwa), s = d;
        if (d == LCZ_NAZWA - 1) {
            while (s > 0 && u->nazwa[s - 1] >= '0' && u->nazwa[s - 1] <= '9') s--;
            if (s > 1 && d - s >= 1 && d - s <= 3 && u->nazwa[s - 1] == ' ') d = s - 1;
        }
        snprintf(b, (size_t)n, "%.*s", (int)d, u->nazwa);
    }
    else if (u->radio == LCZ_ANT) snprintf(b, (size_t)n, "%u", u->nr);          /* radio widac osobno (ekran jest waski: ok. 8 znakow w wierszu) */
    else snprintf(b, (size_t)n, "%02X:%02X:%02X", u->addr[2], u->addr[1], u->addr[0]);
}

const char *lcz_rodzaj_nazwa(int r)
{
    static const char *const t[LCZ_RODZ_N] = { "t\xC4\x99tno", "pr\xC4\x99" "dko\xC5\x9B\xC4\x87", "moc", "pilot" };
    return r >= 0 && r < LCZ_RODZ_N ? t[r] : "?";
}

void lcz_przewin(int poz, int n, int widac, int *gora)
{
    if (*gora > n - widac) *gora = n - widac;
    if (*gora < 0) *gora = 0;
    if (*gora > poz) *gora = poz;
    if (poz >= *gora + widac) *gora = poz - widac + 1;
}

/* ----- zapis ----- */
static uint32_t crc(const uint32_t *w, int n)
{
    uint32_t c = 0x2468ACE1u;
    for (int i = 0; i < n; i++) { c ^= w[i]; c = (c << 7) | (c >> 25); c *= 0x9E3779B1u; }
    return c;
}

int lcz_spakuj(const lcz_t *l, uint32_t *w)
{
    int k = 0;
    w[k++] = LCZ_MAGIC; w[k++] = (uint32_t)l->n_d;
    for (int i = 0; i < l->n_d; i++) {
        const lcz_urz_t *u = &l->d[i];
        uint8_t b[24] = {0};
        b[0] = u->radio; b[1] = u->rodzaj; b[2] = (uint8_t)u->nr; b[3] = (uint8_t)(u->nr >> 8);
        memcpy(b + 4, u->addr, 6); memcpy(b + 10, u->nazwa, LCZ_NAZWA);
        memcpy(w + k, b, 24); k += 6;
    }
    w[k] = crc(w, k); k++;
    return k;
}

bool lcz_rozpakuj(lcz_t *l, const uint32_t *w)
{
    if (w[0] != LCZ_MAGIC || w[1] > LCZ_DOD_MAX) return false;
    int n = (int)w[1], k = 2 + 6 * n;
    if (w[k] != crc(w, k)) return false;
    lcz_t t;
    memset(&t, 0, sizeof t);
    for (int i = 0; i < n; i++) {
        uint8_t b[24];
        memcpy(b, w + 2 + 6 * i, 24);
        lcz_urz_t *u = &t.d[i];
        if ((b[0] != LCZ_BLE && b[0] != LCZ_ANT) || b[1] >= LCZ_RODZ_N) return false;
        u->radio = b[0]; u->rodzaj = b[1]; u->nr = (uint16_t)(b[2] | (b[3] << 8));
        memcpy(u->addr, b + 4, 6); memcpy(u->nazwa, b + 10, LCZ_NAZWA); u->nazwa[LCZ_NAZWA - 1] = 0;
    }
    t.n_d = n;
    *l = t;
    return true;
}

static bool wazny(const uint32_t *w) { return w[0] == LCZ_MAGIC && w[1] <= LCZ_DOD_MAX && w[2 + 6 * w[1]] == crc(w, (int)(2 + 6 * w[1])); }

int lcz_najnowszy(const uint32_t *s)
{
    int r = -1;
    for (int i = 0; i < LCZ_WPISOW; i++) if (wazny(s + i * LCZ_SLOT)) r = i;     /* bez przerwy na pustym: po zlym zapisie moze byc dziura */
    return r;
}

int lcz_wolny(const uint32_t *s)
{
    for (int i = 0; i < LCZ_WPISOW; i++) {
        bool pusty = true;
        for (int k = 0; k < LCZ_SLOT; k++) if (s[i * LCZ_SLOT + k] != 0xFFFFFFFFu) { pusty = false; break; }
        if (pusty) return i;
    }
    return -1;
}

bool lcz_zapisane(const lcz_t *l, const uint32_t *s)
{
    uint32_t w[LCZ_SLOT];
    int n = lcz_spakuj(l, w), i = lcz_najnowszy(s);
    return i >= 0 && !memcmp(s + i * LCZ_SLOT, w, (size_t)n * 4);
}
