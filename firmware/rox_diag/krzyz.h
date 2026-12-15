/* krzyz.h - menu "krzyzowka". Czysta logika, testy na PC: testy/test_krzyz.c.
 *
 * Poziomy = kategorie funkcji (predkosc, moc,
 * tetno...), w kazdym poziomie lista funkcji. Kazdy poziom PAMIETA ostatnio wybrana funkcje, wiec po przejsciu
 * na inny poziom i powrocie trafia sie w ten sam wybor.
 * Sterowanie domyslne: zestaw A.
 * Uklad poziomow i przypisanie przyciskow bedzie ustawiane z aplikacji telefonu - dlatego
 * wszystko jest w danych (krz_t), a nie w kodzie. Zestawy B i C sa gotowe do wyboru (krz_zestaw). */
#ifndef KRZYZ_H
#define KRZYZ_H
#include <stdint.h>
#include <stdbool.h>

#define KRZ_MAXP 12      /* poziomow */
#define KRZ_MAXF 10      /* funkcji w poziomie */

/* przyciski - te same numery co NAV_K_* w nav.h */
enum { KRZ_K_PW = 0, KRZ_K_OK, KRZ_K_BK, KRZ_K_PLUS, KRZ_K_MINUS, KRZ_KLAW };
/* sposob nacisniecia */
enum { KRZ_KROTKO = 0, KRZ_DLUGO, KRZ_BDLUGO, KRZ_SPOS };

/* akcje */
enum {
    KRZ_A_NIC = 0,
    KRZ_A_POZ_NAST, KRZ_A_POZ_POPRZ, KRZ_A_FUN_NAST, KRZ_A_FUN_POPRZ, KRZ_A_POZ_START,  /* wykonuje krzyz.c */
    KRZ_A_TRENING, KRZ_A_OKRAZENIE, KRZ_A_KONIEC,                                      /* wykonuje main.c (staty.c) */
    KRZ_A_ZOOM_P, KRZ_A_ZOOM_M,
    KRZ_A_MENU_SZYBKIE, KRZ_A_MENU_GLOWNE, KRZ_A_WYLACZ,
    KRZ_AKCJI
};

typedef struct {
    char nazwa[14];
    uint8_t n;
    uint16_t f[KRZ_MAXF];  /* numery funkcji (funkcje.h) */
} krz_poziom_t;

typedef struct {
    uint8_t np;
    krz_poziom_t p[KRZ_MAXP];
    uint8_t akt;              /* aktywny poziom */
    uint8_t wyb[KRZ_MAXP];    /* PAMIEC: wybrana funkcja w kazdym poziomie */
    uint8_t start;            /* poziom startowy */
    bool zawijaj;             /* nieuzywane (bez zapetlania), zostaje dla zgodnosci zapisu */
    bool ciagle;              /* zestaw C: funkcja za koncem poziomu = pierwsza funkcja nastepnego poziomu */
    uint8_t mapa[KRZ_KLAW][KRZ_SPOS];   /* przycisk x sposob -> KRZ_A_* */
} krz_t;

void krz_domyslne(krz_t *k);                 /* poziomy i funkcje na start + zestaw A */
void krz_zestaw(krz_t *k, char z);           /* 'A' domyslny, 'B' funkcje dlugim +/-, 'C' proste strony */
bool krz_ma_bdlugo(const krz_t *k, int klaw);  /* czy przycisk ma akcje "bardzo dlugo" (wtedy "dlugo" na puszczenie) */
/* przycisk -> akcja. Akcje nawigacji wykonuje od razu i je zwraca (main.c gra dzwiek i pokazuje
 * podglad); pozostale zwraca do wykonania. zoom_jest = biezaca funkcja ma zoom (mapa, wykres); gdy nie,
 * zoom dziala jak powrot na poziom startowy. */
int krz_przycisk(krz_t *k, int klaw, int sposob, bool zoom_jest);
bool krz_granica(const krz_t *k, int akcja);  /* akcja nawigacji nic nie zmieni (brzeg) - main.c piszczy */
int krz_wykonaj(krz_t *k, int akcja);         /* nawigacja bez przycisku (np. z konsoli); zwraca akcje */
uint16_t krz_funkcja(const krz_t *k);
bool krz_idz(krz_t *k, uint16_t id);          /* pokaz funkcje id (pierwsze wystapienie); false = nie ma jej w ukladzie */         /* biezaca funkcja */
uint16_t krz_funkcja_poz(const krz_t *k, int poz);   /* zapamietana funkcja poziomu poz */
#endif
