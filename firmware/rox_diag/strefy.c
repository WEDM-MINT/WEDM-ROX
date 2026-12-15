/* strefy.c - patrz strefy.h. */
#include "strefy.h"

strefy_ust_t strefy_ust = { 200, 190 };

/* kolory jak w liczniku ESP32: szary, niebieski, zielony, zolty, pomaranczowy, czerwony, fioletowy */
#define SZ 0xA0A0A0u
#define NI 0x3CAAFFu
#define ZI 0x3CDC5Au
#define ZO 0xFFD200u
#define PO 0xFF8C1Eu
#define CZ 0xE63232u
#define FI 0xB46EFFu
static const strefy_t D[STR_ZESTAWOW] = {
    { 7, { 0, 55, 76, 91, 106, 121, 151, 170 }, { SZ, NI, ZI, ZO, PO, CZ, FI } },   /* moc, % FTP (Coggan) */
    { 5, { 50, 60, 70, 80, 90, 100 }, { SZ, NI, ZI, PO, CZ } },                      /* tetno, % max */
};

const strefy_t *strefy(int z) { return &D[z == STR_HR ? STR_HR : STR_MOC]; }

unsigned strefy_proc(int z, int wart)
{
    unsigned ref = z == STR_HR ? strefy_ust.hr_max : strefy_ust.ftp;
    return wart > 0 && ref ? (unsigned)wart * 100u / ref : 0;
}

int strefa_nr(int z, int wart)
{
    const strefy_t *s = strefy(z);
    unsigned p = strefy_proc(z, wart);
    int i = 0;
    while (i < s->n - 1 && p >= s->b[i + 1]) i++;
    return i;
}

uint32_t strefa_rgb(int z, int wart) { return strefy(z)->rgb[strefa_nr(z, wart)]; }

void wykres_dodaj(wykres_t *w, int pwr, int hr)
{
    w->pwr[w->glowa] = (int16_t)(pwr < 0 ? -1 : pwr > 3000 ? 3000 : pwr);
    w->hr[w->glowa] = (uint8_t)(hr < 0 ? 0 : hr > 255 ? 255 : hr);
    w->glowa = (uint16_t)((w->glowa + 1) % WYK_N);
    if (w->ile < WYK_N) w->ile++;
}

bool wykres_probka(const wykres_t *w, int wiek, int *pwr, int *hr)
{
    if (wiek < 0 || wiek >= w->ile) return false;
    int i = (w->glowa + WYK_N - 1 - wiek) % WYK_N;
    *pwr = w->pwr[i]; *hr = w->hr[i];
    return true;
}
