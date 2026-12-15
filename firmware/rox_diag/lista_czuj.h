/* lista_czuj.h - lista urzadzen (czujnikow): "Dodane" (zapisane, przezywaja wylaczenie i aktualizacje)
 * i "Znalezione" (z trwajacego skanu BLE / ANT+).
 * Czysta logika bez sprzetu: lista, dodawanie/usuwanie, rzedy do przewijania, zapis we flash (format), testy:
 * testy/test_lista_czuj.c. Rysowanie: lista_rys.c, przyciski: nav.c, radio: radio.c / ble_cen.c.
 *
 * Zasady:
 *  - jedno dodane urzadzenie na (rodzaj, radio): dodanie drugiego tego samego rodzaju i radia ZASTEPUJE pierwsze
 *    (kazda rola ma jeden adres/numer - tak dziala ble_cen.c i kanaly ANT+ w radio.c); najpierw pytanie "Zastapic?";
 *  - rodzaje: tetno, predkosc (BLE CSC / ANT+ typ 123), moc (daje tez kadencje), pilot (tylko BLE);
 *    czujnik kadencji BLE zglasza te sama usluge co czujnik predkosci (CSC), wiec na liscie jest jako predkosc;
 *  - pierwsze uruchomienie (brak zapisu we flash) = czujniki z moje_czujniki.h; zera = lista pusta. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { LCZ_BLE = 1, LCZ_ANT = 2 };
enum { LCZ_TETNO = 0, LCZ_PREDKOSC, LCZ_MOC, LCZ_PILOT, LCZ_RODZ_N, LCZ_RODZ_BRAK = 0xFF };

#define LCZ_DOD_MAX 8              /* 4 rodzaje x 2 radia */
#define LCZ_ZN_MAX  8
#define LCZ_NAZWA   12
#define LCZ_TTL_MS  30000u         /* znalezione, ktorego nikt nie nadal tak dlugo, znika z listy */

typedef struct { uint8_t radio, rodzaj; uint16_t nr; uint8_t addr[6]; char nazwa[LCZ_NAZWA]; } lcz_urz_t;   /* nr = numer ANT+, addr = adres BLE (najmlodszy bajt pierwszy) */

typedef struct {
    lcz_urz_t d[LCZ_DOD_MAX]; int n_d;
    lcz_urz_t z[LCZ_ZN_MAX]; uint32_t z_t[LCZ_ZN_MAX]; int n_z;
} lcz_t;

extern lcz_t g_lcz;                /* jedna lista dla radio.c, ble_cen.c, main.c */

void lcz_domyslne(lcz_t *l);       /* czujniki startowe z moje_czujniki.h */
int  lcz_szukaj_d(const lcz_t *l, int radio, int rodzaj, uint16_t nr, const uint8_t *addr);   /* indeks na liscie dodanych, -1 brak */
/* Urzadzenie slyszane w skanie. rodzaj = LCZ_RODZ_BRAK: tylko uzupelnia nazwe juz znanego (odpowiedz skanera bez uslug). */
void lcz_znaleziono(lcz_t *l, int radio, int rodzaj, uint16_t nr, const uint8_t *addr, const char *nazwa, uint32_t now);
void lcz_czysc(lcz_t *l, uint32_t now);       /* usuwa nieslyszane od LCZ_TTL_MS */
void lcz_wyczysc_znalezione(lcz_t *l);
/* Dodaje znalezione o indeksie i: 1 = dodane, 2 = dodane i zastapilo inne tego samego rodzaju i radia, 0 = zly indeks */
int  lcz_dodaj(lcz_t *l, int i, int *gdzie);   /* *gdzie (moze byc NULL) = indeks na liscie dodanych */
bool lcz_usun(lcz_t *l, int i);               /* z listy dodanych */
/* ktore dodane urzadzenie zastapi znalezione i (ten sam rodzaj i radio); -1 = wolne miejsce, dodanie bez pytania */
int  lcz_zastapi(const lcz_t *l, int i);
/* kursor trzymany po urzadzeniu, nie po numerze wiersza (znalezione znikaja po LCZ_TTL_MS i wiersze sie przesuwaja).
 * poz = kolejno "Szukaj" (brak urzadzenia), znalezione, dodane (jak kursor w nav.h). lcz_poz_urz: -1 = tego urzadzenia juz nie ma na liscie. */
const lcz_urz_t *lcz_urz_poz(const lcz_t *l, int poz);
int  lcz_poz_urz(const lcz_t *l, const lcz_urz_t *u);
/* Rola: numer ANT+ (0 = brak) / adres BLE dla rodzaju. Dla radio.c i ble_cen.c. */
uint16_t lcz_ant_nr(const lcz_t *l, int rodzaj);
bool lcz_ble_adres(const lcz_t *l, int rodzaj, uint8_t addr[6]);
/* Ktore radia ma rodzaj na liscie: bit 0 = BLE, bit 1 = ANT+ (do wyboru trybu czujnika) */
unsigned lcz_radia(const lcz_t *l, int rodzaj);
/* Tekst do listy: nazwa albo numer ANT+ / koniec adresu BLE */
void lcz_opis(const lcz_urz_t *u, char *b, int n);
/* nazwa z reklamy BLE do LCZ_NAZWA znakow; ucietego numeru seryjnego nie zostawia ("Polar H10 1234ABCD" -> "Polar H10", nie "Polar H10 6") */
void lcz_nazwa_skroc(char *cel, const char *pelna);
const char *lcz_rodzaj_nazwa(int rodzaj);

/* ----- pozycje listy (kolejnosc, "opcja szukaj ma byc na samej gorze"): 0 = "Szukaj",
 * 1..n_z = znalezione (zaraz pod nim, zeby bylo je widac bez przewijania), potem dodane. Bez naglowkow: kazda pozycja to jeden
 * wiersz tej samej wysokosci, wiec kursor = numer wiersza. ----- */
#define LCZ_WYS_URZ    28          /* = wysokosc najwiekszych ikon (28 px), jak wiersz menu */
int  lcz_pozycji(const lcz_t *l);
void lcz_przewin(int poz, int n, int widac, int *gora);   /* najmniejsze przewiniecie, przy ktorym kursor jest w oknie */

/* ----- zapis we flash: [magic][n][n x 6 slow][crc], wpisy dopisywane co LCZ_SLOT slow ----- */
#define LCZ_STRONA 0xD8000u        /* wolna strona: miedzy APP_LIMIT 0xD6000 a nastawami 0xD9000 */
#define LCZ_MAGIC  0x435A4C31u     /* "1LZC" */
#define LCZ_SLOT   52              /* 2 + 8 x 6 + 1 = 51 slow, slot 52 */
#define LCZ_WPISOW (1024 / LCZ_SLOT)
int  lcz_spakuj(const lcz_t *l, uint32_t *w);           /* zwraca liczbe slow */
bool lcz_rozpakuj(lcz_t *l, const uint32_t *w);         /* zly magic/crc/dane -> false, bez zmiany */
int  lcz_najnowszy(const uint32_t *strona);             /* indeks ostatniego dobrego wpisu, -1 brak */
int  lcz_wolny(const uint32_t *strona);
bool lcz_zapisane(const lcz_t *l, const uint32_t *strona);   /* najnowszy dobry wpis == biezaca lista (zapis sie udal) */                 /* pierwszy pusty wpis, -1 pelna */
