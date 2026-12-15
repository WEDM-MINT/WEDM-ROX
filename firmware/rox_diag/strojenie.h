/* strojenie.h - WSZYSTKIE nastawy "dostrajajace" zachowanie licznika w jednym miejscu.
 * Zasada: nowa nastawa (prog, czas, czulosc) trafia TU jako wiersz tabeli w strojenie.c, a modul
 * czyta ja przez SJ(nazwa). Zmiana bez nowej paczki: `rox stroj NAZWA WARTOSC` (zapis we flash, przezywa wylaczenie);
 * lista z opisami i zakresami: `rox stroj`; powrot do fabrycznych: `rox stroj domyslne`.
 * Celowo POZA tabela: progi bezpieczenstwa ladowania (temperatura, napiecia - ladowanie.h), bo zla wartosc moze
 * uszkodzic ogniwo; tych nie zmienia sie z konsoli. Logika bez sprzetu - testy: testy/test_strojenie.c. */
#ifndef STROJENIE_H
#define STROJENIE_H
#include <stdint.h>
#include <stdbool.h>

/* obwod kola. Rozmiar wybiera sie w menu (Menu > Kolo): 0 = 700C, 1 = 29", 2 = 24"; kazdy rozmiar ma wlasny obwod
 * w mm (korekta pamietana osobno). Wartosci wyjsciowe: 700C 2105 mm (jak dotad), 29" 2288 mm, 24" 1925 mm - szerokosci opony nie znamy,
 * po to jest korekta. KOLO_MM() to JEDYNE zrodlo obwodu dla wszystkich obliczen (radio.c, ble_cen.c); zmiana dziala od razu. */
#define KOLO_MIN 1000
#define KOLO_MAX 2999  /* wpisywanie cyfra po cyfrze - kazdy uklad cyfr 1000..2999 jest dobry */

/* JEDYNA lista nastaw: X(ID, nazwa, jednostka, opis, min, max, fabryczna). Nowa nastawa = wiersz NA KONCU
 * OSTATNIEJ grupy (sj_rower.h albo nowa grupa po niej), nie tutaj - patrz SJ_WSZYSTKIE. Z tej listy powstaje enum, tabela opisow i wartosci startowe. */
#define SJ_LISTA(X) \
    X(AUTOWYL_S, "uspij",    "s",        "spoczynek (bez ruchu i przyciskow) do uspienia (0 = nigdy)", 0, 3600, 300) \
    X(PRZYC_S, "przyc",    "s",        "przyciemnienie ekranu przed uspieniem/wylaczeniem",       0, 600,    60) \
    X(PRZYC_PROC, "przyc_jas","%",        "jasnosc przyciemnionego ekranu",                          0, 100,    5) \
    X(PLYNNIE_MS, "plynnie",  "ms",       "czas rozjasniania/gaszenia ekranu",                       0, 2000,   300) \
    X(BUDZ_MG, "budz",     "mg",       "budzenie: odchylenie (wiecej = trudniej)",   50, 2000,  250) \
    X(BUDZ_MS, "budz_czas","ms",       "budzenie: jak dlugo odchylenie musi trwac",               20, 3000,  300) \
    X(RUCH_MG, "ruch",     "mg",       "ruch trzymajacy licznik wlaczony (szum ok. 70)",10, 1000, 150) \
    X(WYP_MG, "wyp",      "mg",       "wypadek: uderzenie po filtrze",          2000, 15000, 12000) \
    X(WYP_V10, "wyp_v",    "0,1 km/h", "wypadek: uzbrojenie od i 'stoi' ponizej",   5, 300,    22) \
    X(WYP_WOLNE, "wyp_wolne","s",        "wypadek: wolne sekundy w 4.-10. s do alarmu",1, 7,      3) \
    X(PAUZA_V10, "pauza_v",  "0,1 km/h", "auto-pauza ponizej tej predkosci",   5, 100,    10) \
    X(START_V10, "start_v",  "0,1 km/h", "auto-start i koniec pauzy od tej predkosci",              5, 150,    30) \
    X(PAUZA_MS, "pauza_czas","ms",      "auto-pauza: jak dlugo wolno",                             500, 30000, 3000) \
    X(TRZAPIS_S, "tr_zapis", "s",        "zapis treningu w toku co tyle", 30, 1800, 120) \
    X(WYLACZ_S, "wylacz",   "s",        "dalszy spoczynek do wylaczenia (0 = nigdy)", 0, 7200, 300) \
    X(V_KROK, "v_krok",   "0,1 km/h", "krok predkosci na ekranie (1 = co 0,1)",           1, 50,     5) \
    X(V_PROG, "v_prog",   "0,1 km/h", "predkosc na ekranie: zmiana po odejsciu o pol kroku + tyle", 0, 50,     3) \
    X(GPS_STOJ_V10, "gps_stoj", "0,1 km/h", "postoj z GPS: GPS ponizej tej predkosci",      0, 50,     10) \
    X(GPS_STOJ_MS, "gps_stoj_czas","ms",  "postoj z GPS: jak dlugo GPS wolno",                       500, 30000, 3000) \
    X(GPS_STOJ_CZ, "gps_stoj_cz","0,1 km/h","postoj z GPS tylko gdy czujnik (bez obrotow) ponizej",   5, 100,    30) \
    X(V_MIN, "v_min",    "0,1 km/h", "predkosc z czujnika ponizej tej = postoj (0); mniej tylko gdy czujnik sam zglasza postoj", 0, 50,     25) \
    X(V_SPADEK, "v_spadek", "ms",       "bez obrotow spadek skokami co tyle (0 = plynnie)", 0, 3000, 500) \
    X(V_SREDNIA, "v_srednia","ms",      "srednia z obrotow z tylu ms (0 = ostatni obrot)",         0, 3000, 0) /* fabrycznie 0 - srednia opozniala wzrost po pchnieciu */ \
    X(KOLO_ROZM, "kolo",     "",         "kolo: 0=700C 1=29\" 2=24\" 3=27,5\" 4=26\" 5=20\" 6=32\" 7=18\" 8=16\"", 0, 8,      0) \
    X(KOLO_700, "kolo_700", "mm",       "obwod 700C",                                              KOLO_MIN, KOLO_MAX, 2105) \
    X(KOLO_29, "kolo_29",  "mm",       "obwod 29\"",                                              KOLO_MIN, KOLO_MAX, 2288) \
    X(KOLO_24, "kolo_24",  "mm",       "obwod 24\"",                                              KOLO_MIN, KOLO_MAX, 1925)

#include "sj_moc.h"
#include "sj_teren.h"
#include "sj_asyst.h"
#include "sj_ekran.h"
#include "sj_rower.h"
#include "sj_kolo.h"
#include "sj_dzwiek.h"
#define SJ_WSZYSTKIE(X) SJ_LISTA(X) SJ_LISTA_MOC(X) SJ_LISTA_TEREN(X) SJ_LISTA_ASYST(X) SJ_LISTA_EKRAN(X) SJ_LISTA_ROWER(X) SJ_LISTA_KOLO(X) SJ_LISTA_DZWIEK(X)
/* Zapis we flash jest wedlug NUMERU nastawy: kolejnosc grup jest juz zamrozona, a nowa nastawa idzie na sam koniec (nowa grupa po DZWIEK),
 * nie do srodka. dolozenie grupy TEREN przed ASYST przesunelo zapisane wartosci na liczniku (podj_wynik = 0). Pilnuje test_strojenie. */
#define SJ_ENUM(id, ...) SJ_##id,
enum { SJ_WSZYSTKIE(SJ_ENUM) SJ_N };

typedef struct { const char *nazwa, *jedn, *opis; int32_t min, max, dom; } sj_def_t;
extern const sj_def_t sj_def[SJ_N];
extern int32_t sj_w[SJ_N];
#define SJ(id) (sj_w[SJ_##id])
#define KOLO_N 9                                  /* rozmiary kol; numeru nie zmieniac - jest w zapisie nastaw i przebiegow */
#define SJ_KOLO_NR(r) ((r) < 3 ? SJ_KOLO_700 + (r) : SJ_KOLO_275 + (r) - 3)
#define KOLO_MM() ((uint32_t)sj_w[SJ_KOLO_NR(sj_w[SJ_KOLO_ROZM])])   /* obwod aktualnie wybranego kola, mm */

void sj_domyslne(void);
int  sj_szukaj(const char *nazwa);                /* -1 = brak */
bool sj_ustaw(int id, int32_t v);                 /* poza zakresem -> false, bez zmiany */
int  sj_lista(char *b, int n);
uint32_t sj_crc_test(const uint32_t *w, int n);                    /* tekst do konsoli */

/* zapis: strona 0xD9000 (miedzy koncem programu APP_LIMIT 0xD6000 a zapisem treningu 0xDA000), wpisy dopisywane
 * kolejno (kasowanie strony tylko bez radia). Wpis: magic, liczba, SJ_N wartosci, crc. */
#define SJ_STRONA 0xD9000u
#define SJ_MAGIC  0x4A4F5253u                     /* "SROJ" */
#define SJ_SLOW   (SJ_N + 3)                      /* slowa jednego wpisu */
#define SJ_SLOT   64                              /* staly odstep wpisow - dodanie nastawy nie przesuwa starych */
#define SJ_WPISOW (1024 / SJ_SLOT)
_Static_assert(SJ_SLOW <= SJ_SLOT, "za duzo nastaw na jeden wpis");
void sj_spakuj(uint32_t *w);                      /* SJ_SLOW slow */
bool sj_rozpakuj(const uint32_t *w);              /* zly crc/magic -> false, bez zmiany */
int  sj_najnowszy(const uint32_t *strona);        /* indeks ostatniego dobrego wpisu, -1 = brak */
int  sj_wolny(const uint32_t *strona);            /* pierwszy pusty wpis, -1 = pelna */
#endif
