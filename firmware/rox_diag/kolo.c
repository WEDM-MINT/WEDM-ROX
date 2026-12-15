/* kolo.c - opis w kolo.h */
#include "kolo.h"

typedef struct { const char *n; uint16_t w; } opona_t;       /* w = szerokosc w 0,1 mm */
#define C(t, cale100) { t "\"", (cale100 * 254 + 50) / 100 }   /* cale x100 -> 0,1 mm */
static const opona_t szosa[] = { {"18",180}, {"19",190}, {"20",200}, {"21",210}, {"22",220}, {"23",230}, {"24",240}, {"25",250}, {"26",260}, {"28",280}, {"30",300}, {"32",320}, {"34",340} };
static const opona_t grav[] = { {"35",350}, {"38",380}, {"40",400}, {"42",420}, {"45",450}, {"47",470}, {"50",500} };
static const opona_t grav275[] = { {"42",420}, {"47",470}, {"50",500}, {"54",540} };
static const opona_t mtb29[] = { C("2.0",200), C("2.1",210), C("2.2",220), C("2.25",225), C("2.3",230), C("2.35",235), C("2.4",240), C("2.5",250), C("2.6",260) };
static const opona_t mtb275[] = { C("2.1",210), C("2.2",220), C("2.25",225), C("2.3",230), C("2.35",235), C("2.4",240), C("2.5",250), C("2.6",260), C("2.8",280), C("3.0",300) };
static const opona_t mtb26[] = { C("1.5",150), C("1.75",175), C("1.95",195), C("2.0",200), C("2.1",210), C("2.2",220), C("2.25",225), C("2.35",235), C("2.4",240), C("2.5",250) };
static const opona_t mtb24[] = { C("1.5",150), C("1.75",175), C("1.95",195), C("2.0",200), C("2.1",210), C("2.2",220), C("2.35",235), C("2.4",240) };
static const opona_t mtb20[] = { C("1.5",150), C("1.75",175), C("1.95",195), C("2.0",200), C("2.1",210), C("2.25",225), C("2.4",240) };
static const opona_t grav32[] = { {"50",500}, C("2.2",220), C("2.4",240) };       /* opony w sprzedazy 2026: G-One RX 50, Cannonball 2.2, Silca RCG 2.4 (bikepacking.com) */
static const opona_t mtb32[] = { C("2.25",225), C("2.4",240) };
static const opona_t male[] = { C("1.5",150), C("1.75",175), C("1.95",195), C("2.0",200), C("2.1",210), C("2.25",225), C("2.4",240) };   /* 18" i 16" */
#define L(t) { t, (uint8_t)(sizeof t / sizeof t[0]) }
static const struct { uint16_t obrecz; struct { const opona_t *o; uint8_t n; } t[KO_N]; } kola[KOLO_ILE] = {      /* obrecz (ETRTO) w 0,1 mm */
    { 6220, { L(szosa), L(grav), {0, 0} } }, { 6220, { {0, 0}, {0, 0}, L(mtb29) } }, { 5070, { {0, 0}, {0, 0}, L(mtb24) } },
    { 5840, { {0, 0}, L(grav275), L(mtb275) } }, { 5590, { {0, 0}, {0, 0}, L(mtb26) } }, { 4060, { {0, 0}, {0, 0}, L(mtb20) } },
    { 6860, { {0, 0}, L(grav32), L(mtb32) } }, { 3550, { {0, 0}, {0, 0}, L(male) } }, { 3050, { {0, 0}, {0, 0}, L(male) } } };
static const uint8_t kolej[KOLO_ILE] = { 0, 6, 1, 3, 4, 2, 5, 7, 8 };     /* 700C, 32, 29, 27.5, 26, 24, 20, 18, 16 */

int kolo_na_liscie(int m) { return m < 0 || m >= KOLO_ILE ? 0 : kolej[m]; }
int kolo_miejsce(int r) { for (int i = 0; i < KOLO_ILE; i++) if (kolej[i] == r) return i; return 0; }
const char *kolo_rodzaj_nazwa(int t) { static const char *const n[KO_N] = { "Szosa", "Gravel", "MTB" }; return t < 0 || t >= KO_N ? "?" : n[t]; }
int kolo_opon(int r, int t) { return r < 0 || r >= KOLO_ILE || t < 0 || t >= KO_N ? 0 : kola[r].t[t].n; }
int kolo_rodzajow(int r) { int n = 0; for (int t = 0; t < KO_N; t++) n += kolo_opon(r, t) > 0; return n; }
int kolo_rodzaj(int r, int i)
{
    for (int t = 0; t < KO_N; t++) if (kolo_opon(r, t) && i-- == 0) return t;
    return KO_MTB;
}
static const opona_t *op(int r, int t, int i) { return i < 0 || i >= kolo_opon(r, t) ? 0 : &kola[r].t[t].o[i]; }
const char *kolo_opona_nazwa(int r, int t, int i) { const opona_t *o = op(r, t, i); return o ? o->n : "?"; }
int kolo_opona_mm(int r, int t, int i)
{
    const opona_t *o = op(r, t, i);
    return o ? (int)((kola[r].obrecz + 2u * o->w) * 31416u / 10000u + 5u) / 10 : 0;
}
int kolo_opona_szukaj(int r, int t, int mm, int *roz)
{
    int naj = 0, nd = 1 << 30;
    for (int i = 0; i < kolo_opon(r, t); i++) {
        int d = kolo_opona_mm(r, t, i) - mm;
        if (d < 0) d = -d;
        if (d <= nd) { nd = d; naj = i; }       /* remis: szersza - fabryczne 2105 mm to 25, nie 23 */
    }
    if (roz) *roz = nd;
    return naj;
}

void kp_start(kp_t *p, int mm) { *p = (kp_t){ .st = KP_GPS, .mm = mm }; }
int kp_metry(const kp_t *p) { return (int)(p->gps / 1000000u); }
void kp_krok(kp_t *p, uint32_t now, bool fix, int sat, int v_gps, int v_kolo)
{
    if (p->st == KP_GOTOWE) return;
    uint32_t dt = now - p->t;
    int skok = v_kolo - p->v_pop;
    bool ciag = p->byl && dt > 0 && dt <= 2500u && p->v_pop >= 0;
    p->byl = true; p->t = now; p->v_pop = v_kolo;
    p->st = !fix || sat < KP_SAT_MIN ? KP_GPS : v_kolo < 0 ? KP_CZUJNIK : v_gps < KP_V_MIN || v_kolo < KP_V_MIN ? KP_WOLNO : KP_LICZE;
    if (p->st != KP_LICZE || !ciag || skok > KP_SKOK || skok < -KP_SKOK) return;
    p->gps += (uint64_t)(uint32_t)v_gps * dt;
    p->whl += (uint64_t)(uint32_t)v_kolo * dt;
    if (p->gps < (uint64_t)KP_CEL_MM * 1000u) return;
    p->wynik = (int)(((uint64_t)(uint32_t)p->mm * p->gps + p->whl / 2) / p->whl);
    p->st = KP_GOTOWE;
}
