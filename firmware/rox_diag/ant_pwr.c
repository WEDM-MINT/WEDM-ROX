/* ant_pwr.c - patrz ant_pwr.h
 *
 * Strona 0x10:
 *  - moc = (moc skumulowana teraz - poprzednio) / (licznik zdarzen teraz - poprzednio), tzn. srednia
 *    ze zdarzen, nie bajty 6-7; moc >= 2000 W odrzucona;
 *  - to samo zdarzenie 1-2 razy: trzymamy poprzednia moc, za 3. razem moc i kadencja = 0;
 *  - kadencja = bajt 3 (0xFF = brak), udzial prawej nogi = bajt 2 gdy bit 7 ustawiony.
 * Strony 0x11/0x12: P = 128*pi * d(moment) / d(okres), okres w 1/2048 s, moment w 1/32 Nm;
 * po 12 powtorzeniach tego samego zdarzenia moc = 0. */
#include "ant_pwr.h"

void pwr_init(pwr_t *p)
{
    *p = (pwr_t){0};
    p->inst_w = 0xFFFF;
    p->right_pct = -1;
    p->lte = p->rte = p->lps = p->rps = PWR_NONE;
}

static void zero_out(pwr_t *p)
{
    p->watts = 0; p->cad = 0; p->right_pct = -1;
}

static void page10(pwr_t *p, const uint8_t d[8])
{
    uint8_t ev = d[1];
    uint16_t acc = (uint16_t)(d[4] | (d[5] << 8));
    p->inst_w = (uint16_t)(d[6] | (d[7] << 8));
    if (!p->have10) {
        p->have10 = true; p->ev10 = ev; p->acc10 = acc; p->rep10 = 0;
        return;
    }
    uint8_t dev = (uint8_t)(ev - p->ev10);
    uint16_t dacc = (uint16_t)(acc - p->acc10);
    uint16_t avg;
    if (dev == 0) {
        avg = p->avg10;
        p->rep10++;
        if (p->rep10 > 2) { zero_out(p); p->avg10 = avg; p->ev10 = ev; p->acc10 = acc; return; }
    } else {
        avg = (uint16_t)(dacc / dev);
        p->rep10 = 0;
    }
    p->avg10 = avg;
    p->ev10 = ev; p->acc10 = acc;
    if (avg < PWR_MAX_W) p->watts = avg;                    /* >= 2000 W: zostaje poprzednia */
    p->cad = d[3] == 0xFF ? 0 : d[3];
    if (p->cad > 254) p->cad = 254;
    if (d[2] != 0xFF && (d[2] & 0x80)) {
        uint8_t r = d[2] & 0x7F;
        p->right_pct = (int8_t)(r > 100 ? 100 : r);
    } else p->right_pct = -1;
}

static void page_torque(pwr_t *p, const uint8_t d[8])
{
    uint8_t ev = d[1];
    uint16_t per = (uint16_t)(d[4] | (d[5] << 8)), acc = (uint16_t)(d[6] | (d[7] << 8));
    if (!p->haveT || p->pageT != d[0]) {
        p->haveT = true; p->pageT = d[0]; p->evT = ev; p->perT = per; p->accT = acc; p->repT = 0;
        return;
    }
    uint8_t dev = (uint8_t)(ev - p->evT);
    uint16_t dper = (uint16_t)(per - p->perT), dacc = (uint16_t)(acc - p->accT);
    if (dev == 0 || dper == 0) {
        if (++p->repT > 12) { p->repT = 12; zero_out(p); }
        return;
    }
    p->repT = 0;
    p->evT = ev; p->perT = per; p->accT = acc;
    /* 128*pi = 402.1239; w liczbach calkowitych: 402124 / 1000 */
    uint32_t w = (uint32_t)(((uint64_t)dacc * 402124u + (uint64_t)dper * 500u) / ((uint64_t)dper * 1000u));
    if (w < PWR_MAX_W) p->watts = (uint16_t)w;
    if (d[3] != 0xFF) p->cad = d[3];
    else {                                                  /* z okresu: 60 * zdarzenia * 2048 / okres */
        uint32_t c = (uint32_t)((uint64_t)dev * 122880u / dper);
        p->cad = c > 254 ? 254 : (uint16_t)c;
    }
    if (p->cad > 254) p->cad = 254;
}

void pwr_update(pwr_t *p, const uint8_t d[8])
{
    switch (d[0] & 0x7F) {
    case 0x10: page10(p, d); p->pages++; break;
    case 0x11:
    case 0x12: page_torque(p, d); p->pages++; break;
    case 0x13:                                              /* bajty 2-5 w polowkach procenta */
        p->lte = d[2] == 0xFF ? PWR_NONE : (uint8_t)(d[2] / 2);
        p->rte = d[3] == 0xFF ? PWR_NONE : (uint8_t)(d[3] / 2);
        p->lps = d[4] == 0xFF ? PWR_NONE : (uint8_t)(d[4] / 2);
        p->rps = d[5] == 0xFF ? PWR_NONE : (uint8_t)(d[5] / 2);
        p->pages++;
        break;
    default: break;                                         /* 0x01 kalibracja, 0x20, strony wspolne: pomijamy */
    }
}
