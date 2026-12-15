/* Testy polecen krzyzowki z telefonu i zapisu. */
#include <stdio.h>
#include <string.h>
#include "../krz_tekst.h"
#include "../krz_zapis.h"
#include "../funkcje.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static krz_t k; static krz_tekst_t t; static char o[4096]; static bool z;
static int pol(const char *l) { return krz_tekst(&k, &t, l, o, sizeof o, &z); }
static bool ost_ok(void)    /* ostatnia linia zaczyna sie od OK */
{
    int n = (int)strlen(o); if (n < 2) return false;
    int i = n - 2; while (i > 0 && o[i - 1] != '\n') i--;
    return !strncmp(o + i, "OK", 2);
}

int main(void)
{
    krz_domyslne(&k); t.zestaw = 'A';
    /* funkcje: kazda linia id;nazwa;jednostka, na koncu OK N */
    pol("funkcje");
    OK(strstr(o, "1;Pr") == o && strstr(o, "\n1001;Jazda;\n") && ost_ok(), "lista funkcji");
    /* krz: wypisuje biezacy uklad w formacie polecen */
    pol("krz");
    OK(strstr(o, "start 0\nzestaw A\npoziom 0 1001,1,2,3,4 Pr") == o && ost_ok(), "wypis ukladu");
    /* bez "krz nowy" nie wolno dopisywac */
    pol("krz poziom 0 1,2 X"); OK(!ost_ok() && strstr(o, "najpierw"), "poziom bez nowy");
    krz_t przed = k;
    pol("krz nowy"); OK(ost_ok() && !z, "nowy");
    OK(!memcmp(&przed, &k, sizeof k), "nowy nie zmienia biezacego");
    pol("krz poziom 1 1,2,3 Moja jazda"); OK(ost_ok(), "poziom z nazwa ze spacja");
    pol("krz poziom 0 105,9999 Moc"); OK(!ost_ok() && strstr(o, "nieznana funkcja 9999"), "nieznane ID");
    pol("krz poziom 3 126,127 Tetno"); OK(!ost_ok(), "WYB poza poziomem");
    pol("krz poziom 0 126 Bardzo dluga nazwa"); OK(!ost_ok(), "za dluga nazwa");
    pol("krz poziom 0 1,2,3,4,5,6,8,10,13,17,18 X"); OK(!ost_ok(), "11 funkcji");
    pol("krz poziom 0 126,127 T\xC4\x99tno"); OK(ost_ok(), "UTF-8 w nazwie");
    pol("krz start 5"); OK(ost_ok(), "start przyjety");
    pol("krz zapisz"); OK(!ost_ok() && strstr(o, "start poza"), "start poza ukladem odrzucony");
    OK(!memcmp(&przed, &k, sizeof k), "bledny zapis nie zmienia biezacego");
    pol("krz start 1");
    pol("krz zapisz"); OK(ost_ok() && z, "zapis");
    OK(k.np == 2 && k.start == 1 && k.akt == 1 && k.wyb[0] == 1 && krz_funkcja(&k) == 126, "nowy uklad");
    OK(!strcmp(k.p[0].nazwa, "Moja jazda"), "nazwa");
    OK(k.mapa[KRZ_K_OK][KRZ_KROTKO] == KRZ_A_POZ_NAST, "przyciski zostaly");   /* START = poziom */
    pol("krz zapisz"); OK(!ost_ok(), "drugi zapis bez nowy");
    /* zestaw bez ukladu roboczego = od razu */
    pol("krz zestaw B"); OK(ost_ok() && z && t.zestaw == 'B', "zestaw B");
    pol("krz zestaw D"); OK(!ost_ok(), "zestaw D");
    pol("krz"); OK(strstr(o, "start 1\nzestaw B\npoziom 1 1,2,3 Moja jazda\npoziom 0 126,127 T"), "wypis po zmianie");
    /* zapis do flash i odczyt */
    uint32_t buf[KRZ_ZAP_SLOW];
    k.wyb[0] = 2; k.akt = 0;
    krz_spakuj(&k, t.zestaw, buf);
    krz_t r; char zr;
    OK(krz_rozpakuj(buf, &r, &zr) && zr == 'B' && r.np == 2 && r.wyb[0] == 2 && r.akt == 1, "odczyt");
    {   /* FTP i tetno maks. za ukladem; stary zapis (0xFF) = brak; uklad nadal czytelny */
        uint16_t f; uint8_t h;
        OK(!krz_dodatki_czytaj(buf, &f, &h), "bez dodatkow = domyslne");
        krz_dodatki_wpisz(buf, 250, 185);
        OK(krz_dodatki_czytaj(buf, &f, &h) && f == 250 && h == 185, "dodatki odczyt");
        OK(krz_rozpakuj(buf, &r, &zr), "uklad po dopisaniu dodatkow");
        ((uint8_t *)buf)[12 + sizeof(krz_t) + 1] ^= 4;
        OK(!krz_dodatki_czytaj(buf, &f, &h), "uszkodzone dodatki odrzucone");
        krz_dodatki_wpisz(buf, 250, 50); OK(!krz_dodatki_czytaj(buf, &f, &h), "tetno maks. poza zakresem odrzucone");
        krz_spakuj(&k, t.zestaw, buf);
        /* widok Baterie - stary zapis (0xFF) = siatka, lista zapisana nie psuje ukladu ani dodatkow */
        OK(krz_opcja_baterie_czytaj(buf) == KRZ_BAT_SIATKA, "baterie domyslnie siatka");
        krz_dodatki_wpisz(buf, 250, 185);
        krz_opcja_baterie_wpisz(buf, KRZ_BAT_LISTA);
        OK(krz_opcja_baterie_czytaj(buf) == KRZ_BAT_LISTA, "baterie lista");
        OK(krz_rozpakuj(buf, &r, &zr) && krz_dodatki_czytaj(buf, &f, &h) && f == 250, "uklad i dodatki po opcji");
        krz_opcja_baterie_wpisz(buf, KRZ_BAT_SIATKA);
        OK(krz_opcja_baterie_czytaj(buf) == KRZ_BAT_SIATKA && ((uint8_t *)buf)[12 + sizeof(krz_t) + 5] == 0xFF, "siatka = 0xFF");
        krz_spakuj(&k, t.zestaw, buf);
    }
    ((uint8_t *)buf)[40] ^= 1; OK(!krz_rozpakuj(buf, &r, &zr), "zle CRC");
    uint32_t pusty[KRZ_ZAP_SLOW]; memset(pusty, 0xFF, sizeof pusty);
    OK(!krz_rozpakuj(pusty, &r, &zr), "skasowany flash");
    krz_t zly = k; zly.p[1].f[0] = 9999; krz_spakuj(&zly, 'A', buf);
    OK(!krz_rozpakuj(buf, &r, &zr), "nieznana funkcja w zapisie");
    OK(krz_crc32("123456789", 9) == 0xCBF43926u, "CRC-32 wzorcowe");
    /* strona: kolejne zapisy w kolejnych miejscach, odczyt bierze ostatni poprawny */
    static uint32_t str[KRZ_STRONA_SLOW];
    memset(str, 0xFF, sizeof str);
    OK(KRZ_MIEJSC >= 6, "kilka miejsc na stronie");
    OK(krz_strona_czytaj(str, &r, &zr) == -1 && krz_strona_wolne(str) == 0, "pusta strona");
    krz_t a = k; a.wyb[0] = 0;
    for (int i = 0; i < KRZ_MIEJSC; i++) {
        a.wyb[0] = (uint8_t)(i % 2);
        int w = krz_strona_wolne(str);
        OK(w == i, "kolejne wolne miejsce");
        krz_spakuj(&a, 'A', str + w * KRZ_ZAP_SLOW);
        OK(krz_strona_czytaj(str, &r, &zr) == i && r.wyb[0] == i % 2, "odczyt ostatniego");
    }
    OK(krz_strona_wolne(str) == -1, "strona pelna");
    /* przerwany zapis w ostatnim miejscu: odczyt bierze poprzedni */
    memset(str + (KRZ_MIEJSC - 1) * KRZ_ZAP_SLOW + 5, 0xFF, 40);
    OK(krz_strona_czytaj(str, &r, &zr) == KRZ_MIEJSC - 2, "uszkodzony zapis pominiety");
    /* uszkodzone miejsce w srodku: nowe idzie za nim, nie w nie */
    memset(str, 0xFF, sizeof str);
    str[0] = 0x1234;
    OK(krz_strona_wolne(str) == 1, "za uszkodzonym");
    pol("krz domyslne"); OK(ost_ok() && z && krz_funkcja(&k) == FUN_EKRAN_JAZDA, "domyslne");
    pol("krz cos"); OK(!ost_ok(), "nieznane podpolecenie");
    printf("krz_tekst: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
