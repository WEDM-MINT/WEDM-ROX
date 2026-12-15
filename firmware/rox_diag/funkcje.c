/* funkcje.c - opis i wartosci funkcji krzyzowki. Opis: funkcje.h. */
#include "funkcje.h"
#include "dodatki.h"
#include <stdio.h>

/* nazwy z polskimi literami (czcionka SMALL13 je ma) */
static const fun_opis_t OPISY[] = {
    {   1, "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87", "km/h" },
    {   2, "\xC5\x9Ar. pr\xC4\x99" "dko\xC5\x9B\xC4\x87", "km/h" },
    {   3, "Maks. pr\xC4\x99" "dko\xC5\x9B\xC4\x87", "km/h" },
    {   4, "Dystans", "km" },
    {   5, "Czas jazdy", "" },
    {   6, "Czas ca\xC5\x82kowity", "" },
    {   8, "Godzina", "" },
    {  10, "Temperatura", "\xC2\xB0" "C" },
    {  13, "Wysoko\xC5\x9B\xC4\x87", "m" },
    {  17, "Podjazdy", "m" },
    {  18, "Wys. maks.", "m" },
    {  26, "Zjazdy", "m" },
    {  34, "GPS", "sat." },
    {  35, "Bateria", "%" },
    {  57, "Okr\xC4\x85\xC5\xBC" "enie", "nr" },
    {  58, "Czas okr.", "" },
    {  59, "Dystans okr.", "km" },
    {  60, "\xC5\x9Ar. pr\xC4\x99" "dk. okr.", "km/h" },
    {  99, "Balans L/P", "%" },
    { 105, "Moc", "W" },
    { 107, "\xC5\x9Ar. moc", "W" },
    { 108, "Moc 3 s", "W" },
    { 109, "Moc 10 s", "W" },
    { 110, "Moc 30 s", "W" },
    { 112, "Maks. moc", "W" },
    { 113, "Praca", "kJ" },
    { 126, "T\xC4\x99tno", "bpm" },
    { 127, "\xC5\x9Ar. t\xC4\x99tno", "bpm" },
    { 128, "Maks. t\xC4\x99tno", "bpm" },
    { 129, "Min. t\xC4\x99tno", "bpm" },
    { 135, "Kadencja", "obr/min" },
    { 136, "\xC5\x9Ar. kadencja", "obr/min" },
    { 137, "Maks. kadencja", "obr/min" },
    { 163, "Ci\xC5\x9Bnienie", "hPa" },
    { 183, "Wys. min.", "m" },
    { FUN_EKRAN_JAZDA, "Jazda", "" },
    { FUN_EKRAN_CZUJNIKI, "Czujniki", "" },
    { FUN_EKRAN_WYSOKOSC, "Wysoko\xC5\x9B\xC4\x87 i baro", "" },
    { FUN_EKRAN_GPS, "GPS", "" },
    { FUN_EKRAN_TRENING, "Trening (strefy)", "" },   /* moc i tetno ze strefami + wykres 5 min */
};

const fun_opis_t *fun_opis(uint16_t id)
{
    for (unsigned i = 0; i < sizeof OPISY / sizeof OPISY[0]; i++)
        if (OPISY[i].id == id) return &OPISY[i];
    static fun_opis_t o[4]; static uint8_t k;         /* opis z dodatkow; 4 ostatnie wyniki pozostaja wazne */
    const dod_fun_t *f = dod_fun(id);
    if (!f) return 0;
    k = (uint8_t)((k + 1) % 4);
    o[k] = (fun_opis_t){ f->id, f->nazwa, f->jedn };
    return &o[k];
}

const fun_opis_t *fun_nty(int i)    /* lista dla polecenia "funkcje" */
{
    const int n = (int)(sizeof OPISY / sizeof OPISY[0]);
    if (i < n) return i >= 0 ? &OPISY[i] : 0;
    const dod_fun_t *f = dod_nta(i - n);
    return f ? fun_opis(f->id) : 0;
}

bool fun_ekran(uint16_t id) { return id >= 1000 && id < 2000; }

static bool brak(char *b, int n) { snprintf(b, (size_t)n, "--"); return false; }
static bool liczba(char *b, int n, int v) { if (v < 0) return brak(b, n); snprintf(b, (size_t)n, "%d", v); return true; }
static bool x10(char *b, int n, int v) { if (v < 0) return brak(b, n); snprintf(b, (size_t)n, "%d.%d", v / 10, v % 10); return true; }

/* czas: do godziny m:ss, potem h:mm:ss */
static bool czas(char *b, int n, uint32_t ms)
{
    uint32_t s = ms / 1000;
    if (s < 3600) snprintf(b, (size_t)n, "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
    else snprintf(b, (size_t)n, "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
    return true;
}

/* dystans w tym samym ukladzie duzych cyfr co reszta wiersza - do 99.9 km z dziesiatymi, od 100 km bez
 * ulamka. Ucinane, nie zaokraglane (licznik nie pokazuje drogi, ktorej jeszcze nie ma). Dokladny dystans jest w FIT i podsumowaniu. */
static bool dyst(char *b, int n, uint32_t mm)
{
    uint32_t m = mm / 1000;
    if (m < 100000) snprintf(b, (size_t)n, "%lu.%lu", (unsigned long)(m / 1000), (unsigned long)(m % 1000 / 100));
    else snprintf(b, (size_t)n, "%lu", (unsigned long)(m / 1000));
    return true;
}

bool fun_wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    const staty_t *s = d->st;
    bool trwa = s && s->stan != ST_STOP;     /* statystyki tylko w trakcie treningu */
    switch (id) {
    case 1:   return x10(b, n, d->v10);
    case 2:   return trwa ? x10(b, n, staty_v_sr10(&s->jazda)) : brak(b, n);
    case 3:   return trwa ? x10(b, n, s->jazda.v_max10) : brak(b, n);
    case 4:   return trwa ? dyst(b, n, s->jazda.dyst_mm) : brak(b, n);
    case 5:   return trwa ? czas(b, n, s->jazda.czas_ms) : brak(b, n);
    case 6:   return trwa ? czas(b, n, s->czas_calk_ms) : brak(b, n);
    case 8:   if (!d->zegar_ok) return brak(b, n);
              snprintf(b, (size_t)n, "%02d:%02d", d->godz, d->min); return true;
    case 10:  if (!d->temp_ok) return brak(b, n);
              snprintf(b, (size_t)n, "%s%d.%d", d->temp10 < 0 ? "-" : "", (d->temp10 < 0 ? -d->temp10 : d->temp10) / 10,
                       (d->temp10 < 0 ? -d->temp10 : d->temp10) % 10); return true;
    case 13:  return d->alt_ok ? (snprintf(b, (size_t)n, "%d", d->alt), true) : brak(b, n);
    case 17:  return trwa && s->alt_bylo ? liczba(b, n, (int)s->podj_m) : brak(b, n);
    case 18:  return trwa && s->alt_bylo ? (snprintf(b, (size_t)n, "%d", s->alt_max), true) : brak(b, n);
    case 26:  return trwa && s->alt_bylo ? liczba(b, n, (int)s->zjazd_m) : brak(b, n);
    case 183: return trwa && s->alt_bylo ? (snprintf(b, (size_t)n, "%d", s->alt_min), true) : brak(b, n);
    case 34:  if (d->sat_v < 0) return brak(b, n);
              snprintf(b, (size_t)n, "%d/%d", d->sat_u, d->sat_v); return true;
    case 35:  return liczba(b, n, d->bat);
    case 57:  return trwa ? liczba(b, n, s->okr_nr) : brak(b, n);
    case 58:  return trwa ? czas(b, n, s->okr.czas_ms) : brak(b, n);
    case 59:  return trwa ? dyst(b, n, s->okr.dyst_mm) : brak(b, n);
    case 60:  return trwa ? x10(b, n, staty_v_sr10(&s->okr)) : brak(b, n);
    case 99:  if (d->prawa < 0 || d->prawa > 100) return brak(b, n);
              snprintf(b, (size_t)n, "%d/%d", 100 - d->prawa, d->prawa); return true;      /* lewa/prawa noga, % */
    case 105: return liczba(b, n, d->pwr);
    case 107: return trwa ? liczba(b, n, staty_sr(s->jazda.pwr_sum, s->jazda.pwr_n)) : brak(b, n);
    case 108: return s ? liczba(b, n, staty_pwr_okno(s, 3)) : brak(b, n);
    case 109: return s ? liczba(b, n, staty_pwr_okno(s, 10)) : brak(b, n);
    case 110: return s ? liczba(b, n, staty_pwr_okno(s, 30)) : brak(b, n);
    case 112: return trwa && s->jazda.pwr_max ? liczba(b, n, s->jazda.pwr_max) : brak(b, n);
    case 113: return trwa ? liczba(b, n, (int)(s->praca_mj / 1000000)) : brak(b, n);
    case 126: return d->hr > 0 ? liczba(b, n, d->hr) : brak(b, n);
    case 127: return trwa ? liczba(b, n, staty_sr(s->jazda.hr_sum, s->jazda.hr_n)) : brak(b, n);
    case 128: return trwa && s->jazda.hr_max ? liczba(b, n, s->jazda.hr_max) : brak(b, n);
    case 129: return trwa && s->hr_min ? liczba(b, n, s->hr_min) : brak(b, n);
    case 135: return liczba(b, n, d->cad);
    case 136: return trwa ? liczba(b, n, staty_sr(s->jazda.cad_sum, s->jazda.cad_n)) : brak(b, n);
    case 137: return trwa && s->jazda.cad_max ? liczba(b, n, s->jazda.cad_max) : brak(b, n);
    case 163: return d->hpa10 > 0 ? x10(b, n, d->hpa10) : brak(b, n);
    }
    return dod_wartosc(id, d, b, n);
}
