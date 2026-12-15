/* autowyl.c - opis w autowyl.h. */
#include "autowyl.h"

void aw_init(aw_t *a, uint32_t now) { a->czas_ms = AW_DOMYSLNIE_MS; a->wyl_ms = (uint32_t)SJ(WYLACZ_S) * 1000u; a->t_akt = now; }

void aw_aktywnosc(aw_t *a, uint32_t now) { a->t_akt = now; }

int aw_krok(aw_t *a, const aw_wej_t *w, uint32_t now)
{
    /* odliczanie od ostatniego ruchu/przycisku; jazda i brak akcelerometru (nie wiadomo, czy lezy) wstrzymuja */
    if (!a->czas_ms || w->trening == AW_TR_JAZDA || !w->akc_ok || w->ruch || w->budz) { a->t_akt = now; return AW_NIC; }
    uint32_t bez = now - a->t_akt;
    if (a->wyl_ms && bez >= a->czas_ms + a->wyl_ms) return AW_WYLACZ;
    return bez >= a->czas_ms ? AW_USPIJ : AW_NIC;
}

uint32_t aw_zostalo_s(const aw_t *a, uint32_t now)
{
    uint32_t bez = now - a->t_akt;
    return bez >= a->czas_ms ? 0 : (a->czas_ms - bez + 999) / 1000;
}

/* ostatnia minuta przed uspieniem/wylaczeniem = ekran przyciemniony */
bool aw_przyciemnij(const aw_t *a, uint32_t now)
{
    if (!a->czas_ms) return false;
    uint32_t przed = a->czas_ms > AW_PRZYC_MS ? AW_PRZYC_MS : a->czas_ms / 2;
    return now - a->t_akt >= a->czas_ms - przed;
}

bool aw_budz(const aw_wej_t *w) { return w->budz || w->trening == AW_TR_JAZDA; }
