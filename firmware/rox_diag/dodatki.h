/* dodatki.h - wspolny szkielet dodatkowych funkcji. Kazda ma dac sie wlaczyc albo usunac osobno, dlatego:
 *  - logika siedzi w 4 grupach-modulach (dod_moc, dod_teren, dod_asyst, dod_ekran), bez sprzetu, z testami na PC;
 *  - main.c raz na 1 s wola dod_krok() i nic wiecej o nich nie wie; funkcje.c i fun_wyglad.c pytaja dod_fun()/dod_wartosc();
 *  - alarmy i przypomnienia maja wylacznik w strojenie.h (nastawy SJ_LISTA_* w naglowkach sj_*.h).
 * Dane dodatkow sa w RAM; przy wylaczeniu i restarcie w trakcie jazdy ida do flash (dod_zapis) i wracaja razem z treningiem. Po naglym
 * zaniku zasilania albo wgraniu innej wersji licza sie od wznowienia (sam trening wraca zawsze). */
#ifndef DODATKI_H
#define DODATKI_H
#include <stdint.h>
#include <stdbool.h>
#include "staty.h"
#include "funkcje.h"

typedef struct {                /* stan licznika co 1 s; brak danej = -1 albo flaga false */
    uint32_t now_ms, dt_ms;
    const staty_t *st;          /* juz po kroku tej sekundy */
    int v10, hr, pwr, cad;      /* km/h x10 (pelna dokladnosc), bpm, W, obr/min */
    int alt_cm; bool alt_ok;    /* z barometru, cm (surowe, szum ok. 20 cm) */
    int pa;                     /* cisnienie, Pa; -1 = brak */
    int temp10; bool temp_ok;   /* 0,1 C; czujnik w obudowie - pokazuje za duzo, gdy licznik grzeje sie od ladowania */
    int bat_pct, bat_mv; bool usb;
    int fix, sat, v10_gps;      /* v10_gps = -1 bez fixu */
    int32_t lat, lon;           /* stopnie x1e7, wazne przy fix > 0 */
    int rok, mies, dz, godz, min, sek; bool zegar_ok;   /* czas polski; rok pelny (2026) */
    int utc_min;                /* minuty doby UTC */
    int kolo_mm;
    bool kolo_czuj;             /* predkosc z czujnika kola (nie z GPS) */
    uint32_t bez_ruchu_s;       /* jak dlugo licznik lezy bez ruchu i przyciskow (akcelerometr) */
} dod_wej_t;

typedef struct { uint16_t id; const char *nazwa, *jedn; const uint8_t *ikona; const char *dopisek; uint32_t rgb; } dod_fun_t;

/* Dane modulu, ktore maja przezyc wylaczenie w trakcie jazdy (po przerwie w kawiarni licznik sam sie
 * wylacza, trening wracal, a TSS, kalorie, strefy i podjazdy liczyly sie od zera). Kopia bajt w bajt, wazna tylko dla tej samej wersji. */
typedef struct { void *p; uint16_t n; } dod_pam_t;
#define DOD_PAM(x) { &(x), sizeof(x) }

/* Grupa = modul. Wszystkie wskazniki poza nazwa moga byc NULL. */
typedef struct {
    const char *nazwa;
    void (*zeruj)(void);                                  /* nowy trening (przejscie STOP -> jazda) i start licznika */
    void (*krok)(const dod_wej_t *w);                     /* co 1 s, takze w STOP i pauzie (patrz w->st->stan) */
    const dod_fun_t *fun; int n_fun;                      /* pola i ekrany do krzyzowki */
    bool (*wartosc)(uint16_t id, const fun_dane_t *d, char *b, int n);   /* false = brak danych ("--" wpisuje szkielet) */
    bool (*rysuj)(uint16_t id);                           /* ekran 1000..1999 przez rys.h; false = nie moj */
    bool (*nakladka)(void);                               /* caly ekran ponad krzyzowka (np. podjazd); true = narysowane */
    bool (*klawisz)(int klaw, int sposob);                /* przycisk, gdy nakladka widoczna; true = zjedzony */
    int (*tekst)(char *b, int n, int argc, char **argv);  /* polecenie konsoli "dod NAZWA ..." */
    const dod_pam_t *pam; int n_pam;
} dod_grupa_t;
extern const dod_grupa_t dod_moc, dod_teren, dod_asyst, dod_ekran, dod_rower;

/* Numery: pola podstawowe maja numery ponizej 2000; dodatkowe pola od 2000, ekrany 1000..1999.
 * moc: pola 2100-2199, ekrany 1100-1199; teren 2200/1200; asyst 2300/1300; ekran 2400/1400. */
void dod_start(void);
void dod_krok(const dod_wej_t *w);
const dod_fun_t *dod_fun(uint16_t id);
const dod_fun_t *dod_nta(int i);
bool dod_wartosc(uint16_t id, const fun_dane_t *d, char *b, int n);
bool dod_rysuj(uint16_t id);
bool dod_nakladka(void);
bool dod_klawisz(int klaw, int sposob);
int  dod_tekst(char *b, int n, int argc, char **argv);
int  dod_wys_cm(int pa);                                  /* wysokosc z cisnienia (atmosfera wzorcowa), cm */

/* Alarm/przypomnienie: napis do 27 znakow (polskie litery licza sie podwojnie) na 5 s i dzwiek. Kolejka 4, bez powtorzen.
 * Pusty napis = sam dzwiek, nic nie zaslania ekranu. */
enum { DOD_CICHO = 0, DOD_INFO, DOD_UWAGA };              /* INFO: 1 ton (tylko przy wlaczonych dzwiekach), UWAGA: 3 tony zawsze */
void dod_alarm(const char *txt, int dzwiek);
bool dod_alarm_pop(char *txt, int n, int *dzwiek);
bool dod_alarm_sam_dzwiek(int *dzwiek);                   /* alarm bez napisu (interwal) nie czeka, az zejdzie inny napis */
void dod_alarm_wyczysc(void);                             /* uspienie: nieaktualne alarmy nie wyskakuja po obudzeniu */

/* Zapis danych dodatkow: obraz w slowach; wersja = skrot daty budowy (inny program ma inny uklad danych). */
#define DOD_ZAPIS_STRONA 0xD4000u
#define DOD_ZAPIS_SLOW 2048                               /* 2 strony 0xD4000..0xD5FFF, koniec banku programu o tyle skrocony */
int  dod_zapis(uint32_t *b, int max, uint32_t wersja, const staty_t *st);            /* ile slow; 0 = nie miesci sie */
bool dod_odczyt(const uint32_t *b, int max, uint32_t wersja, const staty_t *st);     /* true = dane tej samej jazdy wrocily */

/* Testy na liczniku bez jazdy: "dod sym v=250 p=200 hr=140 k=90 alt=12000 t=50" (alt cm, t 0,1 C) podmienia odczyty,
 * "dod sym proba" = odczyty prawdziwe (np. symulator radiowy), ale trening udawany. W obu trybach prawdziwy trening jest odlozony
 * na bok i wraca po "dod sym stop", a do flash nic sie nie zapisuje.
 * "dod przewin 600" liczy 600 s od razu, "dod sym stop" konczy. Sam wygasa po 60 min, nie zapisuje sie. */
typedef struct { bool wl, proba; int v10, hr, pwr, cad, alt_cm, temp10, wzn_cm_s; } dod_sym_t;
extern dod_sym_t dod_sym;
#endif
