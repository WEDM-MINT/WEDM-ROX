/* staty.c - statystyki jazdy. Opis: staty.h. */
#include "staty.h"
#include <string.h>

static void odc_zeruj(staty_odc_t *o) { memset(o, 0, sizeof *o); }

void staty_init(staty_t *s)
{
    memset(s, 0, sizeof *s);
    s->stan = ST_STOP;
    s->auto_start = true;
    s->auto_pauza = true;
    for (int i = 0; i < 30; i++) s->pwr_hist[i] = -1;
}

static void odc_krok(staty_odc_t *o, const staty_wej_t *w, uint32_t dt)
{
    o->czas_ms += dt;
    if (w->v10 > 0) {
        o->dyst_mm += (uint32_t)((uint64_t)w->v10 * dt / 36);   /* km/h x10 -> m/s = v10/36; mm = v10/36 x ms */
        if (w->v10 > o->v_max10) o->v_max10 = (uint16_t)w->v10;
    }
    /* srednie tetna, mocy i kadencji bez zer */
    if (w->hr > 0) { o->hr_sum += (uint32_t)w->hr; o->hr_n++; if (w->hr > o->hr_max) o->hr_max = (uint16_t)w->hr; }
    if (w->pwr > 0) { o->pwr_sum += (uint32_t)w->pwr; o->pwr_n++; if (w->pwr > o->pwr_max) o->pwr_max = (uint16_t)w->pwr; }
    if (w->cad > 0) { o->cad_sum += (uint32_t)w->cad; o->cad_n++; if (w->cad > o->cad_max) o->cad_max = (uint16_t)w->cad; }
}

void staty_krok(staty_t *s, const staty_wej_t *w, uint32_t dt)
{
    /* okno mocy liczy sie zawsze (moc 3 s ma byc widac takze przed startem treningu) */
    s->pwr_hist[s->pwr_i] = (int16_t)(w->pwr >= 0 ? w->pwr : -1);
    s->pwr_i = (uint8_t)((s->pwr_i + 1) % 30);
    /* wysokosc: min, maks. i sumy podjazdow/zjazdow licza sie zawsze, gdy trening nie jest zakonczony */
    if (s->stan != ST_STOP && w->alt_ok) {
        if (!s->alt_bylo) { s->alt_bylo = true; s->alt_ref = s->alt_max = s->alt_min = w->alt; }
        if (w->alt > s->alt_max) s->alt_max = w->alt;
        if (w->alt < s->alt_min) s->alt_min = w->alt;
        if (w->alt - s->alt_ref >= ST_HIST_M) { s->podj_m += (uint32_t)(w->alt - s->alt_ref); s->alt_ref = w->alt; }
        else if (s->alt_ref - w->alt >= ST_HIST_M) { s->zjazd_m += (uint32_t)(s->alt_ref - w->alt); s->alt_ref = w->alt; }
    }
    bool znam_v = w->v10 >= 0;
    switch (s->stan) {
    case ST_STOP:
        if (s->auto_start && znam_v && w->v10 >= ST_V_START10) { s->stan = ST_JAZDA; s->okr_nr = 1; }
        else return;
        break;
    case ST_AUTOPAUZA:
        s->czas_calk_ms += dt;
        if (znam_v && w->v10 >= ST_V_START10) { s->stan = ST_JAZDA; s->wolno_ms = 0; break; }
        return;
    case ST_PAUZA:
        s->czas_calk_ms += dt;
        return;
    default:
        break;
    }
    /* ST_JAZDA */
    s->czas_calk_ms += dt;
    if (s->auto_pauza && znam_v && w->v10 < ST_V_PAUZA10) {
        s->wolno_ms += dt;
        if (s->wolno_ms >= ST_PAUZA_MS) { s->stan = ST_AUTOPAUZA; return; }
    } else s->wolno_ms = 0;
    odc_krok(&s->jazda, w, dt);
    odc_krok(&s->okr, w, dt);
    if (w->hr > 0 && (!s->hr_min || w->hr < s->hr_min)) s->hr_min = (uint16_t)w->hr;
    if (w->pwr > 0) s->praca_mj += (uint64_t)w->pwr * dt;
}

void staty_start_pauza(staty_t *s)
{
    switch (s->stan) {
    case ST_STOP: s->stan = ST_JAZDA; s->okr_nr = 1; s->wolno_ms = 0; break;
    case ST_PAUZA: s->stan = ST_JAZDA; s->wolno_ms = 0; break;
    default: s->stan = ST_PAUZA; break;
    }
}

void staty_okrazenie(staty_t *s)
{
    if (s->stan == ST_STOP) return;
    odc_zeruj(&s->okr);
    s->okr_nr++;
}

void staty_koniec(staty_t *s)
{
    bool as = s->auto_start, ap = s->auto_pauza;
    staty_init(s);
    s->auto_start = as; s->auto_pauza = ap;
}

int staty_v_sr10(const staty_odc_t *o)
{
    if (!o->czas_ms) return -1;
    return (int)((uint64_t)o->dyst_mm * 36 / o->czas_ms);   /* mm/ms = m/s; x3,6 = km/h; x10 */
}

int staty_sr(uint32_t sum, uint32_t n) { return n ? (int)((sum + n / 2) / n) : -1; }

int staty_pwr_okno(const staty_t *s, int sek)
{
    if (sek < 1) sek = 1;
    if (sek > 30) sek = 30;
    int32_t sum = 0, n = 0;
    for (int k = 1; k <= sek; k++) {
        int v = s->pwr_hist[(s->pwr_i + 30 - k) % 30];
        if (v >= 0) { sum += v; n++; }
    }
    return n ? (int)((sum + n / 2) / n) : -1;
}
