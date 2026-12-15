/* nav.c - logika stron i menu. Opis: nav.h. */
#include "nav.h"
#include "kolo.h"

void nav_init(nav_t *n, int jas_przes)
{
    n->ekran = NAV_E_STRONA;
    n->strona = NAV_S_JAZDA;
    n->poz = 0;
    n->jas_przes = (int8_t)jas_przes;
    n->jas_start = (int8_t)jas_przes;
    n->cz_ekr = NAV_CZ_LISTA; n->cz_poz = n->cz_n = n->cz_nd = n->cz_nz = 0; n->cz_gora = 0; n->cz_zast = false;
    n->kolo_ekr = NAV_KOLO_WYBOR; n->kolo_rozm = n->kolo_zrozm = 0; n->kolo_rodz = n->kolo_spos = n->kolo_op = n->kolo_cyf = 0; n->kolo_wyn = 0;
    n->dzw_ekr = NAV_DZ_LISTA; n->dzw_poz = n->dzw_gl = n->dzw_ro = n->dzw_gl0 = n->dzw_ro0 = 0;
}

void nav_cz_ustaw(nav_t *n, int nd, int nz)
{
    n->cz_nd = (uint8_t)nd; n->cz_nz = (uint8_t)nz; n->cz_n = (uint8_t)(nd + 1 + nz);       /* 1 = pozycja "Szukaj" */
    if (n->cz_poz >= n->cz_n) n->cz_poz = n->cz_n ? (uint8_t)(n->cz_n - 1) : 0;
    /* urzadzenie zniknelo spod kursora; pytanie o zastapienie dotyczy znalezionego (wiersze 1..cz_nz), reszta ekranow dodanego */
    if (n->cz_ekr == NAV_CZ_ZASTAP ? !n->cz_poz || n->cz_poz > n->cz_nz : n->cz_ekr != NAV_CZ_LISTA && n->cz_poz <= n->cz_nz) n->cz_ekr = NAV_CZ_LISTA;
}

static int jas_ogr(int v) { return v < NAV_JAS_MIN ? NAV_JAS_MIN : v > NAV_JAS_MAX ? NAV_JAS_MAX : v; }

static uint8_t krok_listy(int poz, int d, int n) { poz += d; return (uint8_t)(poz < 0 ? 0 : poz >= n ? n - 1 : poz); }   /* bez zapetlania */
static void otworz_opony(nav_t *n)
{
    n->kolo_op = (uint8_t)kolo_opona_szukaj(n->kolo_rozm, kolo_rodzaj(n->kolo_rozm, n->kolo_rodz), n->kolo_mm[n->kolo_rozm], 0);
    n->kolo_ekr = NAV_KOLO_OPONA;
}
int nav_klawisz(nav_t *n, int k, bool dlugi)
{
    switch (n->ekran) {
    case NAV_E_STRONA:
        if (dlugi) {
            if (k == NAV_K_BK) n->strona = NAV_S_JAZDA;       /* dlugi STOP: "do domu" */
            return NAV_A_NIC;
        }
        /* zawijanie */
        if (k == NAV_K_PLUS) n->strona = (uint8_t)((n->strona + 1) % NAV_STRON);
        else if (k == NAV_K_MINUS) n->strona = (uint8_t)((n->strona + NAV_STRON - 1) % NAV_STRON);
        else if (k == NAV_K_PW) { n->ekran = NAV_E_MENU; n->poz = 0; }
        return NAV_A_NIC;
    case NAV_E_MENU:
        if (dlugi) return NAV_A_NIC;
        if (k == NAV_K_PLUS) n->poz = krok_listy(n->poz, 1, NAV_MENU_POZ);            /* bez zapetlania, jak czujniki i kolo */
        else if (k == NAV_K_MINUS) n->poz = krok_listy(n->poz, -1, NAV_MENU_POZ);
        else if (k == NAV_K_PW || k == NAV_K_BK) n->ekran = NAV_E_STRONA;
        else if (k == NAV_K_OK) {
            switch (n->poz) {
            case NAV_M_CZUJNIKI: n->ekran = NAV_E_CZUJNIKI; n->cz_ekr = NAV_CZ_LISTA; n->cz_poz = 0; n->cz_gora = 0; return NAV_A_CZ_OTWORZ;
            case NAV_M_KOLO: n->ekran = NAV_E_KOLO; n->kolo_ekr = NAV_KOLO_WYBOR; return NAV_A_KOLO_OTWORZ;
            case NAV_M_ZERUJ:  n->ekran = NAV_E_ZERUJ; return NAV_A_NIC;      /* najpierw pytanie */
            case NAV_M_JASNOSC: n->ekran = NAV_E_JASNOSC; n->jas_start = n->jas_przes; return NAV_A_NIC;
            case NAV_M_DZWIEKI: n->ekran = NAV_E_DZWIEKI; n->dzw_ekr = NAV_DZ_LISTA; n->dzw_poz = 0; return NAV_A_DZW_OTWORZ;
            case NAV_M_USPIJ:  n->ekran = NAV_E_STRONA; return NAV_A_USPIJ;
            }
        }
        return NAV_A_NIC;
    case NAV_E_CZUJNIKI:
        /* przyciski jak wszedzie - "+"/"-" po liscie, START wchodzi dalej / zatwierdza, STOP cofa o jeden ekran,
         * MENU zamyka. Usuwanie: START na dodanym -> szczegoly, START -> "Usunac?", START -> usuniete (STOP cofa na kazdym kroku).
         * Znalezione, ktore zastapiloby dodane: START -> "Zastapic?", START -> zastapione, STOP -> bez zmian. */
        if (dlugi) return NAV_A_NIC;
        if (k == NAV_K_PLUS || k == NAV_K_MINUS) {

            if (n->cz_ekr == NAV_CZ_LISTA) {
                if (k == NAV_K_PLUS) { if (n->cz_poz + 1 < n->cz_n) n->cz_poz++; }
                else if (n->cz_poz) n->cz_poz--;
            }
        } else if (k == NAV_K_PW) { n->ekran = NAV_E_STRONA; n->cz_ekr = NAV_CZ_LISTA; }
        else if (k == NAV_K_BK) { if (n->cz_ekr == NAV_CZ_ZASTAP) n->cz_ekr = NAV_CZ_LISTA; else if (n->cz_ekr) n->cz_ekr--; else n->ekran = NAV_E_MENU; }
        else if (k == NAV_K_OK) {
            if (n->cz_ekr == NAV_CZ_LISTA) {
                if (!n->cz_n) return NAV_A_NIC;
                if (!n->cz_poz) return NAV_A_CZ_SZUKAJ;
                else if (n->cz_poz > n->cz_nz) n->cz_ekr = NAV_CZ_SZCZEGOLY;
                else if (n->cz_zast) n->cz_ekr = NAV_CZ_ZASTAP;       /* najpierw "Zastapic?" (START tak, STOP nie) */
                else return NAV_A_CZ_DODAJ;
            } else if (n->cz_ekr == NAV_CZ_ZASTAP) { n->cz_ekr = NAV_CZ_LISTA; return NAV_A_CZ_DODAJ; }
            else if (n->cz_ekr == NAV_CZ_SZCZEGOLY) n->cz_ekr = NAV_CZ_USUN;
            else { n->cz_ekr = NAV_CZ_LISTA; return NAV_A_CZ_USUN; }
        }
        return NAV_A_NIC;
    case NAV_E_KOLO: {
        /* trzy sposoby: kolo + opona, obwod w mm cyfra po cyfrze, pomiar z GPS. Listy bez
         * zapetlania (jak czujniki); STOP cofa o krok bez zapisu, MENU zamyka bez zapisu. */
        static const uint16_t waga[4] = { 1000, 100, 10, 1 };
        if (dlugi) return NAV_A_NIC;
        uint16_t *mm = &n->kolo_mm[n->kolo_rozm];
        if (k == NAV_K_PLUS || k == NAV_K_MINUS) {
            int d = k == NAV_K_PLUS ? 1 : -1;
            if (n->kolo_ekr == NAV_KOLO_WYBOR) n->kolo_spos = krok_listy(n->kolo_spos, d, NAV_KS_N);
            else if (n->kolo_ekr == NAV_KOLO_ROZMIAR) n->kolo_rozm = (uint8_t)kolo_na_liscie(krok_listy(kolo_miejsce(n->kolo_rozm), d, NAV_KOLO_N));
            else if (n->kolo_ekr == NAV_KOLO_RODZAJ) n->kolo_rodz = krok_listy(n->kolo_rodz, d, kolo_rodzajow(n->kolo_rozm));
            else if (n->kolo_ekr == NAV_KOLO_OPONA) n->kolo_op = krok_listy(n->kolo_op, d, kolo_opon(n->kolo_rozm, kolo_rodzaj(n->kolo_rozm, n->kolo_rodz)));
            else if (n->kolo_ekr == NAV_KOLO_KOREKTA) {
                int w = waga[n->kolo_cyf], c = *mm / w % 10;
                int nc = n->kolo_cyf ? (c + d + 10) % 10 : c == 1 ? 2 : 1;           /* tysiace: tylko 1 i 2 */
                *mm = (uint16_t)(*mm + (nc - c) * w);
            }
        } else if (k == NAV_K_PW) { n->ekran = NAV_E_STRONA; n->kolo_ekr = NAV_KOLO_WYBOR; }
        else if (k == NAV_K_BK) {
            if (n->kolo_ekr == NAV_KOLO_WYBOR) n->ekran = NAV_E_MENU;
            else if (n->kolo_ekr == NAV_KOLO_OPONA) n->kolo_ekr = kolo_rodzajow(n->kolo_rozm) > 1 ? NAV_KOLO_RODZAJ : NAV_KOLO_ROZMIAR;
            else if (n->kolo_ekr == NAV_KOLO_RODZAJ) n->kolo_ekr = NAV_KOLO_ROZMIAR;
            else if (n->kolo_ekr == NAV_KOLO_KOREKTA && n->kolo_cyf) n->kolo_cyf--;
            else {
                for (int i = 0; i < NAV_KOLO_N; i++) n->kolo_mm[i] = n->kolo_zap[i];
                n->kolo_rozm = n->kolo_zrozm; n->kolo_ekr = NAV_KOLO_WYBOR;
            }
        } else if (k == NAV_K_OK) {
            bool zapis = false;
            if (n->kolo_ekr == NAV_KOLO_WYBOR) {
                n->kolo_cyf = 0; n->kolo_wyn = 0;
                n->kolo_ekr = n->kolo_spos == NAV_KS_OPONA ? NAV_KOLO_ROZMIAR : n->kolo_spos == NAV_KS_MM ? NAV_KOLO_KOREKTA : NAV_KOLO_GPS;
                if (n->kolo_ekr == NAV_KOLO_GPS) return NAV_A_KOLO_GPS;
            } else if (n->kolo_ekr == NAV_KOLO_ROZMIAR) {
                n->kolo_rodz = 0;                  /* kursor na rodzaju, w ktorym jest opona najblizsza obecnemu obwodowi */
                for (int i = 0, nd = 1 << 30; i < kolo_rodzajow(n->kolo_rozm); i++) {
                    int d; kolo_opona_szukaj(n->kolo_rozm, kolo_rodzaj(n->kolo_rozm, i), *mm, &d);
                    if (d < nd) { nd = d; n->kolo_rodz = (uint8_t)i; }
                }
                if (kolo_rodzajow(n->kolo_rozm) > 1) n->kolo_ekr = NAV_KOLO_RODZAJ; else otworz_opony(n);
            } else if (n->kolo_ekr == NAV_KOLO_RODZAJ) otworz_opony(n);
            else if (n->kolo_ekr == NAV_KOLO_OPONA) { *mm = (uint16_t)kolo_opona_mm(n->kolo_rozm, kolo_rodzaj(n->kolo_rozm, n->kolo_rodz), n->kolo_op); zapis = true; }
            else if (n->kolo_ekr == NAV_KOLO_KOREKTA) { if (n->kolo_cyf < 3) n->kolo_cyf++; else zapis = true; }
            else if (n->kolo_wyn >= NAV_KOLO_MIN && n->kolo_wyn <= NAV_KOLO_MAX) { *mm = n->kolo_wyn; zapis = true; }
            if (zapis) { n->kolo_ekr = NAV_KOLO_WYBOR; n->ekran = NAV_E_MENU; return NAV_A_KOLO_ZAPISZ; }
        }
        return NAV_A_NIC; }
    case NAV_E_ZERUJ:          /* dodatkowe TAK/NIE chroni przed przypadkowym zerowaniem; +/- nic nie robia */
        if (dlugi) return NAV_A_NIC;
        if (k == NAV_K_OK) { n->ekran = NAV_E_STRONA; n->strona = NAV_S_CZUJNIKI; return NAV_A_ZERUJ_MOC; }
        if (k == NAV_K_BK) n->ekran = NAV_E_MENU; else if (k == NAV_K_PW) n->ekran = NAV_E_STRONA;
        return NAV_A_NIC;
    case NAV_E_DZWIEKI: {
        if (dlugi) return NAV_A_NIC;
        if (k == NAV_K_PLUS || k == NAV_K_MINUS) {
            int d = k == NAV_K_PLUS ? 1 : -1;
            if (n->dzw_ekr == NAV_DZ_LISTA) { n->dzw_poz = krok_listy(n->dzw_poz, d, 2); return NAV_A_NIC; }
            uint8_t *w = n->dzw_ekr == NAV_DZ_GLOS ? &n->dzw_gl : &n->dzw_ro, st = *w;
            *w = krok_listy(*w, d, n->dzw_ekr == NAV_DZ_GLOS ? NAV_DZ_GLOS_MAX + 1 : NAV_DR_N);
            return *w != st ? NAV_A_DZW_PROBA : NAV_A_NIC;
        }
        if (k == NAV_K_OK) {
            if (n->dzw_ekr == NAV_DZ_LISTA) { n->dzw_gl0 = n->dzw_gl; n->dzw_ro0 = n->dzw_ro; n->dzw_ekr = n->dzw_poz ? NAV_DZ_RODZ : NAV_DZ_GLOS; return NAV_A_NIC; }
            n->dzw_ekr = NAV_DZ_LISTA; return NAV_A_DZW_ZAPISZ;
        }
        if (n->dzw_ekr != NAV_DZ_LISTA) { n->dzw_gl = n->dzw_gl0; n->dzw_ro = n->dzw_ro0; n->dzw_ekr = NAV_DZ_LISTA; if (k == NAV_K_PW) n->ekran = NAV_E_STRONA; }
        else n->ekran = k == NAV_K_PW ? NAV_E_STRONA : NAV_E_MENU;
        return NAV_A_NIC; }
    case NAV_E_JASNOSC:
        if (dlugi) return NAV_A_NIC;
        if (k == NAV_K_PLUS || k == NAV_K_MINUS) {
            int v = jas_ogr(n->jas_przes + (k == NAV_K_PLUS ? NAV_JAS_KROK : -NAV_JAS_KROK));
            if (v == n->jas_przes) return NAV_A_NIC;
            n->jas_przes = (int8_t)v;
            return NAV_A_JAS_ZMIANA;                           /* od razu widac na ekranie */
        }
        if (k == NAV_K_OK) { n->ekran = NAV_E_MENU; return NAV_A_NIC; }
        if (k == NAV_K_BK || k == NAV_K_PW) {                  /* STOP odrzuca zmiane, MENU zamyka z zapisem */
            bool cofnij = k == NAV_K_BK && n->jas_przes != n->jas_start;
            if (k == NAV_K_BK) n->jas_przes = n->jas_start;
            n->ekran = k == NAV_K_BK ? NAV_E_MENU : NAV_E_STRONA;
            return cofnij ? NAV_A_JAS_ZMIANA : NAV_A_NIC;
        }
        return NAV_A_NIC;
    }
    return NAV_A_NIC;
}

const char *nav_strona_nazwa(int s)
{
    static const char *const t[NAV_STRON] = { "Jazda", "Czujniki", "Wysoko\xC5\x9B\xC4\x87", "GPS" };
    return s >= 0 && s < NAV_STRON ? t[s] : "?";
}

const char *nav_kolo_nazwa(int r)
{
    static const char *const t[NAV_KOLO_N] = { "700C", "29\"", "24\"", "27.5\"", "26\"", "20\"", "32\"", "18\"", "16\"" };
    return r >= 0 && r < NAV_KOLO_N ? t[r] : "?";
}

const char *nav_dzw_nazwa(int r)
{
    static const char *const t[NAV_DR_N] = { "Pik", "Klik", "Niski", "Podw\xC3\xB3jny", "W g\xC3\xB3r\xC4\x99", "W d\xC3\xB3\xC5\x82", "R\xC3\xB3\xC5\xBCne" };
    return r >= 0 && r < NAV_DR_N ? t[r] : "?";
}

const char *nav_menu_nazwa(int poz)
{
    static const char *const t[NAV_MENU_POZ] = { "U\xC5\x9Bpij", "Czujniki", "Ko\xC5\x82o", "Zeruj moc", "Jasno\xC5\x9B\xC4\x87",
                                                 "D\xC5\xBAwi\xC4\x99ki" };
    return poz >= 0 && poz < NAV_MENU_POZ ? t[poz] : "?";
}
