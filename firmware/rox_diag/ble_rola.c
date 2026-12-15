/* ble_rola.c - patrz ble_rola.h. */
#include "ble_rola.h"

static unsigned svc(int s) { return s == CZJ_TETNO ? ADV_SVC_HR : s == CZJ_MOC ? ADV_SVC_CPS : s == CZJ_PILOT ? ADV_REMOTE : ADV_SVC_CSC; }
static int typ(int s) { return s == CZJ_TETNO ? ROLA_HR : s == CZJ_MOC ? ROLA_CPS : s == CZJ_PILOT ? ROLA_REMOTE : ROLA_CSC; }

int rola_wybierz(const rola_wej_t *w, unsigned mask)
{
    for (int s = 0; s < CZJ_N; s++) {
        if (!w[s].otwarta) continue;
        if (w[s].ma_adres ? !w[s].adres_zgodny : !(mask & svc(s))) continue;
        /* kadencja pod adresem miernika mocy = miernik mocy: CPS (nawet gdy sama rola mocy jest juz zajeta albo na ANT+) */
        if (s == CZJ_KADENCJA && w[CZJ_MOC].ma_adres && w[CZJ_MOC].adres_zgodny) return ROLA_CPS;
        return typ(s);
    }
    return ROLA_NIC;
}
