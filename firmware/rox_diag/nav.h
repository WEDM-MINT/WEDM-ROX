/* nav.h - nawigacja ROX WEDM: strony jazdy przewijane "+" / "-", menu szybkie pod MENU (POWER),
 * edycja jasnosci. Czysta logika bez sprzetu (testy na PC: testy/test_nav.c), main.c tylko rysuje
 * i wykonuje zwrocone akcje.
 *
 * Przyciski: "+" nastepna strona / pozycja, "-" poprzednia (zawijaja),
 * MENU krotko otwiera i zamyka menu, START (OK) wchodzi / zatwierdza, STOP (BK) wraca.
 * Dlugi STOP na stronach = powrot na strone 1 (wlasny dodatek). Dlugi MENU 3 s = wylaczenie (main.c). */
#ifndef NAV_H
#define NAV_H
#include <stdint.h>
#include <stdbool.h>

enum { NAV_S_JAZDA = 0, NAV_S_CZUJNIKI, NAV_S_WYSOKOSC, NAV_S_GPS, NAV_STRON };
enum { NAV_E_STRONA = 0, NAV_E_MENU, NAV_E_JASNOSC, NAV_E_CZUJNIKI, NAV_E_KOLO, NAV_E_DZWIEKI, NAV_E_ZERUJ };          /* co jest na ekranie */
enum { NAV_M_USPIJ = 0, NAV_M_CZUJNIKI, NAV_M_KOLO, NAV_M_ZERUJ, NAV_M_JASNOSC, NAV_M_DZWIEKI, NAV_MENU_POZ };   /* "Uspij" na gorze */
enum { NAV_K_PW = 0, NAV_K_OK, NAV_K_BK, NAV_K_PLUS, NAV_K_MINUS };   /* przyciski */

/* akcje dla main.c (wykonuje je sprzet) */
enum {
    NAV_A_NIC = 0,
    NAV_A_CZ_OTWORZ,       /* otwarto liste czujnikow (bez skanu) */
    NAV_A_CZ_SZUKAJ,       /* START na pozycji "Szukaj" */
    NAV_A_CZ_DODAJ,        /* START na znalezionym (przy zastepowaniu: po potwierdzeniu): dodaj urzadzenie nr (cz_poz - 1) z listy znalezionych */
    NAV_A_CZ_USUN,         /* potwierdzone usuniecie dodanego urzadzenia nr (cz_poz - 1 - cz_nz) */
    NAV_A_KOLO_OTWORZ,     /* otwarto ekran Kolo - main.c wpisuje do kolo_rozm / kolo_zap / kolo_mm biezace nastawy */
    NAV_A_KOLO_ZAPISZ,     /* zapisz rozmiar kolo_rozm i obwod kolo_mm[kolo_rozm] */
    NAV_A_KOLO_GPS,        /* start pomiaru obwodu z GPS; main.c wpisuje wynik do kolo_wyn */
    NAV_A_ZERUJ_MOC,       /* zerowanie miernika mocy (po pytaniu tak/nie) */
    NAV_A_DZW_OTWORZ,      /* otwarto Dzwieki - main.c wpisuje dzw_gl i dzw_ro z nastaw */
    NAV_A_DZW_PROBA,       /* zagraj probke dzw_gl / dzw_ro (jeszcze bez zapisu) */
    NAV_A_DZW_ZAPISZ,      /* zapisz dzw_gl i dzw_ro */
    NAV_A_USPIJ,           /* wylaczenie (budzi MENU) */
    NAV_A_JAS_ZMIANA       /* zmienil sie nav.jas_przes - przelicz jasnosc */
};

#define NAV_JAS_MIN  (-40)  /* zakres przesuniecia auto-jasnosci */
#define NAV_JAS_MAX  50
#define NAV_JAS_KROK 5

typedef struct {
    uint8_t ekran;         /* NAV_E_* */
    uint8_t strona;        /* NAV_S_* */
    uint8_t poz;           /* zaznaczona pozycja menu */
    int8_t jas_przes;      /* przesuniecie auto-jasnosci, % */
    int8_t jas_start;      /* wartosc sprzed edycji (STOP przywraca) */
    /* lista czujnikow. Kursor liczy po kolei "Szukaj" (0), znalezione (1..cz_nz), potem cz_nd dodanych; cz_n = wszystkie pozycje; main.c podaje dlugosci przez nav_cz_ustaw */
    uint8_t cz_ekr;        /* NAV_CZ_LISTA / NAV_CZ_SZCZEGOLY / NAV_CZ_USUN */
    uint8_t cz_poz, cz_n, cz_nd, cz_nz;
    bool cz_zast;          /* dodanie znalezionego pod kursorem zastapiloby dodane (main.c ustawia przed klawiszem) -> najpierw pytanie */
    int16_t cz_gora;       /* pierwszy widoczny rzad listy (przewijanie, ustawia rysowanie) */
    /* wybor wielkosci kola. kolo_ekr: wybor rozmiaru / korekta obwodu (mm); kolo_zap = zapisane (STOP w korekcie przywraca) */
    uint8_t kolo_ekr, kolo_rozm;
    uint16_t kolo_mm[9], kolo_zap[9];
    /* trzy sposoby (kolo_spos), opona, wpisywana cyfra 0..3, wynik z GPS (0 = jeszcze mierzy), zapisany rozmiar */
    uint8_t kolo_spos, kolo_op, kolo_cyf, kolo_zrozm, kolo_rodz;      /* kolo_rodz = ktory z rodzajow opon tego kola */
    uint16_t kolo_wyn;
    /* Dzwieki. dzw_gl = glosnosc 0..5 (0 = wylaczone), dzw_ro = rodzaj pisku; *0 = wartosci sprzed edycji (STOP przywraca) */
    uint8_t dzw_ekr, dzw_poz, dzw_gl, dzw_ro, dzw_gl0, dzw_ro0;
} nav_t;
enum { NAV_DZ_LISTA = 0, NAV_DZ_GLOS, NAV_DZ_RODZ };
#define NAV_DZ_GLOS_MAX 5
enum { NAV_DR_PIK = 0, NAV_DR_KLIK, NAV_DR_NISKI, NAV_DR_PODWOJNY, NAV_DR_GORA, NAV_DR_DOL, NAV_DR_ROZNE, NAV_DR_N };   /* numer zapisany w nastawie dzw_rodz - nie zmieniac */
const char *nav_dzw_nazwa(int r);
enum { NAV_KOLO_WYBOR = 0, NAV_KOLO_KOREKTA, NAV_KOLO_ROZMIAR, NAV_KOLO_RODZAJ, NAV_KOLO_OPONA, NAV_KOLO_GPS };
enum { NAV_KS_OPONA = 0, NAV_KS_MM, NAV_KS_GPS, NAV_KS_N };     /* sposoby na ekranie Kolo */
#define NAV_KOLO_N      9     /* = KOLO_N w strojenie.h, KOLO_ILE w kolo.h */
#define NAV_KOLO_MIN    1000  /* = KOLO_MIN w strojenie.h */
#define NAV_KOLO_MAX    2999  /* = KOLO_MAX w strojenie.h */
const char *nav_kolo_nazwa(int r);
enum { NAV_CZ_LISTA = 0, NAV_CZ_SZCZEGOLY, NAV_CZ_USUN, NAV_CZ_ZASTAP };   /* ZASTAP: pytanie "Zastapic?" */
void nav_cz_ustaw(nav_t *n, int nd, int nz);      /* zmienila sie liczba dodanych/znalezionych: przytnij kursor */

void nav_init(nav_t *n, int jas_przes);
/* krotkie nacisniecie (dlugi = true: przytrzymanie, wysylane raz po progu w main.c) -> NAV_A_* */
int nav_klawisz(nav_t *n, int k, bool dlugi);
const char *nav_strona_nazwa(int s);
const char *nav_menu_nazwa(int poz);
#endif
