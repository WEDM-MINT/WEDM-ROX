/* krz_tekst.h - polecenia konsoli krzyzowki: uklad z aplikacji telefonu.
 * Czysta logika, testy na PC: testy/test_krz_tekst.c. Format wspolny z aplikacja ROX RIDE.
 * Tekst, zeby dzialalo tak samo z USB (rox) i z BLE (komenda 0x30).
 *
 *   funkcje                         -> "id;nazwa;jednostka" po jednej linii, potem "OK N"
 *   krz                             -> biezacy uklad: "start N", "zestaw X", linie "poziom WYB ID,ID NAZWA", "OK"
 *   krz nowy                        -> pusty uklad roboczy (ekran licznika bez zmian)
 *   krz poziom WYB ID,ID,ID NAZWA   -> dopisuje poziom do ukladu roboczego (WYB = indeks funkcji w slupku, od 0)
 *   krz start N                     -> poziom startowy w ukladzie roboczym
 *   krz zestaw A|B|C                -> przypisanie przyciskow (roboczy, a bez roboczego od razu biezacy + zapis)
 *   krz zapisz                      -> sprawdza roboczy i dopiero wtedy podmienia biezacy (+ zapis we flash)
 *   krz domyslne                    -> uklad fabryczny (+ zapis)
 * Odpowiedz: ostatnia linia "OK ..." albo "BLAD powod" - aplikacja pokazuje ja uzytkownikowi. */
#ifndef KRZ_TEKST_H
#define KRZ_TEKST_H
#include "krzyz.h"

typedef struct {
    krz_t rob;          /* uklad roboczy (bufor z aplikacji) */
    bool jest;          /* "krz nowy" zaczal bufor */
    char zestaw;        /* zestaw przyciskow biezacego ukladu (do wypisania) */
} krz_tekst_t;

/* NULL = uklad da sie narysowac; inaczej powod (pusty poziom, nieznana funkcja...). Tez przy odczycie z flash. */
const char *krz_blad(const krz_t *k);

/* linia = cale polecenie (np. "krz poziom 0 1,2,3 Predkosc"). Zwraca dlugosc tekstu w out.
 * *zapisz = true, gdy biezacy uklad sie zmienil i trzeba go zapisac w pamieci. */
int krz_tekst(krz_t *akt, krz_tekst_t *t, const char *linia, char *out, int n, bool *zapisz);
#endif
