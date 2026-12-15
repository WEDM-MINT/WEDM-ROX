/* Test wyboru roli BLE: miernik mocy pod adresem kadencji ma sie laczyc jako CPS, nie CSC. */
#include <stdio.h>
#include <string.h>
#include "../ble_rola.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static void role(rola_wej_t *w) { memset(w, 0, CZJ_N * sizeof *w); }

int main(void)
{
    rola_wej_t w[CZJ_N];

    /* lista: moc i kadencja pod tym samym adresem miernika (blec_moje), obie role otwarte - kadencja jest sprawdzana pierwsza */
    role(w);
    w[CZJ_KADENCJA] = (rola_wej_t){ true, true, true };
    w[CZJ_MOC] = (rola_wej_t){ true, true, true };
    OK(rola_wybierz(w, 0) == ROLA_CPS, "miernik mocy pod adresem kadencji i mocy = CPS (bylo CSC)");
    OK(rola_wybierz(w, ADV_SVC_CSC) == ROLA_CPS, "adres wazniejszy niz uslugi z reklamy");

    /* moc juz polaczona (rola zamknieta), kadencja jeszcze nie: ten sam adres nadal CPS */
    w[CZJ_MOC].otwarta = false;
    OK(rola_wybierz(w, 0) == ROLA_CPS, "rola mocy zajeta, kadencja z tego samego adresu = CPS");
    /* moc przez ANT+ (zamknieta dla BLE), kadencja BLE */
    OK(rola_wybierz(w, ADV_SVC_CPS) == ROLA_CPS, "kadencja BLE z miernika, ktorego moc idzie przez ANT+");

    /* inny adres reklamy: nic */
    role(w);
    w[CZJ_KADENCJA] = (rola_wej_t){ true, true, false };
    w[CZJ_MOC] = (rola_wej_t){ true, true, false };
    OK(rola_wybierz(w, ADV_SVC_CPS | ADV_SVC_CSC) == ROLA_NIC, "obcy adres przy zapamietanych = nic");

    /* kadencja zapamietana na OSOBNYM czujniku CSC , moc gdzie indziej: CSC */
    role(w);
    w[CZJ_KADENCJA] = (rola_wej_t){ true, true, true };
    w[CZJ_MOC] = (rola_wej_t){ true, true, false };
    OK(rola_wybierz(w, 0) == ROLA_CSC, "osobny czujnik kadencji = CSC");

    /* bez adresow (czujniki dowolne): wg uslug z reklamy */
    role(w);
    for (int s = 0; s < CZJ_N; s++) w[s].otwarta = true;
    OK(rola_wybierz(w, ADV_SVC_HR) == ROLA_HR, "tetno po usludze");
    OK(rola_wybierz(w, ADV_SVC_CPS) == ROLA_CPS, "moc po usludze");
    OK(rola_wybierz(w, ADV_SVC_CSC) == ROLA_CSC, "predkosc/kadencja po usludze CSC");
    OK(rola_wybierz(w, ADV_REMOTE) == ROLA_REMOTE, "pilot po nazwie");
    OK(rola_wybierz(w, 0) == ROLA_NIC, "reklama bez uslug = nic");

    /* pilot: brak wpisu na liscie = adres zerowy, nie pasuje do zadnego pilota */
    role(w);
    w[CZJ_PILOT] = (rola_wej_t){ true, true, false };
    OK(rola_wybierz(w, ADV_REMOTE) == ROLA_NIC, "pilot spoza listy sie nie laczy");
    w[CZJ_PILOT].adres_zgodny = true;
    OK(rola_wybierz(w, ADV_REMOTE) == ROLA_REMOTE, "pilot z listy sie laczy");

    /* rola zamknieta nie wybiera */
    role(w);
    w[CZJ_TETNO] = (rola_wej_t){ false, true, true };
    OK(rola_wybierz(w, ADV_SVC_HR) == ROLA_NIC, "rola zamknieta");

    printf("ble_rola: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
