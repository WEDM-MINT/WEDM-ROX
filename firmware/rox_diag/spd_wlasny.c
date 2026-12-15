/* spd_wlasny.c - patrz spd_wlasny.h. */
#include "spd_wlasny.h"
#include "ant_spd.h"
#include <stdio.h>
#include <string.h>

#define PACZ_MAX_N     7u      /* najwyzej 7 obrotow w paczce (20 B = dane powiadomienia przy MTU 23) */
#define PACZ_MAX_LUKA  1000u   /* wieksza luka numerow = czujnik wystartowal od nowa, nie "zgubione" */

void spdw_init(spdw_t *s) { memset(s, 0, sizeof *s); s->p_odstep = 0xFFFFu; }

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static int wiad1(spdw_t *s, const uint8_t *d, uint32_t now)
{
    if (s->jest) {
        uint8_t dn = (uint8_t)(d[1] - s->nr);
        /* 1 = kolejna; 2..127 = luka (zgubione dn-1); 0 = powtorka; 128..255 = cofniecie numeru (restart czujnika), nie liczymy */
        if (dn >= 2 && dn < 128) s->w1_zg += (uint32_t)dn - 1u;
        if (dn == 0) { s->t_rx = now; return SPDW_PREDKOSC; }
    }
    s->jedzie = (d[0] & 0x10u) != 0;
    s->start = (d[0] & 0x20u) != 0;
    s->nr = d[1];
    s->okres = le16(d + 2);
    s->obroty = le32(d + 4);
    s->t_zdarz = le16(d + 8);
    s->t_rx = now;
    s->jest = true;
    s->w1++;
    return SPDW_PREDKOSC;
}

static int wiad2(spdw_t *s, const uint8_t *d, uint16_t len)
{
    unsigned n = d[1];
    if (n < 1u || n > PACZ_MAX_N || len < 8u + 2u * (n - 1u)) return SPDW_ZLA;
    uint32_t ost = le32(d + 2);
    uint32_t nowe = ost - s->p_ost;                  /* obroty od poprzedniej paczki (modulo 2^32 - numer moze zawinac) */
    uint32_t wzi = n;                                /* ile obrotow z tej paczki liczymy jako odebrane */
    if (s->jest_p) {
        if (nowe == 0) { s->p_powt++; return SPDW_PACZKA; }
        if (nowe >= 0x80000000u || nowe > PACZ_MAX_LUKA + n) { s->p_restart++; }   /* numeracja cofnieta albo skok: od nowa, bez "zgubionych" */
        else if (nowe > n) s->p_zg += nowe - n;      /* luka: czasy tych obrotow zginely (dystans i tak idzie z wiadomosci 1) */
        else wzi = nowe;                             /* nakladanie: tylko nowe obroty */
    }
    s->p_obr += wzi;
    s->p_n++;
    s->p_ost = ost;
    s->p_t = le16(d + 6);
    s->p_odstep = n >= 2u ? le16(d + 8 + 2 * (n - 2u)) : 0xFFFFu;
    s->jest_p = true;
    return SPDW_PACZKA;
}

int spdw_wiad(spdw_t *s, const uint8_t *d, uint16_t len, uint32_t now_ms)
{
    int r = SPDW_ZLA;
    if (len >= 2u) {
        uint8_t rodzaj = d[0] & 0x0Fu;
        /* dluzsza wiadomosc niz w opisie jest dozwolona (przyszle rozszerzenia) - liczy sie tylko poczatek */
        if (rodzaj == 1u && len >= 10u) r = wiad1(s, d, now_ms);
        else if (rodzaj == 2u) r = wiad2(s, d, len);
    }
    if (r == SPDW_ZLA) { if (len >= 1u && (d[0] & 0x0Fu) == 2u) s->p_zle++; else s->w1_zle++; }
    return r;
}

bool spdw_zywy(const spdw_t *s, uint32_t now_ms) { return s->jest && now_ms - s->t_rx <= SPDW_CISZA_MS; }

int spdw_speed10(const spdw_t *s, uint32_t now_ms, uint32_t wheel_mm)
{
    if (!spdw_zywy(s, now_ms)) return -1;
    if (!s->jedzie || s->okres == 0u) return 0;
    /* km/h = obwod_mm * 3,6864 / okres (okres w 1/1024 s); x10 z zaokragleniem */
    uint32_t v = (wheel_mm * 36864u + (uint32_t)s->okres * 500u) / ((uint32_t)s->okres * 1000u);
    return v > SPD_MAX_KMH10 ? -1 : (int)v;          /* ponad 150 km/h to zaklocenie - jak w ant_spd.c */
}

int spdw_wybierz(bool jest_2a5b, bool jest_ff70) { return jest_ff70 ? 2 : jest_2a5b ? 1 : 0; }

int spdw_status(const spdw_t *s, uint32_t now_ms, char *b, int n)
{
    if (!s->jest) return snprintf(b, (size_t)n, " wlasny=brak wiadomosci zle=%lu", (unsigned long)s->w1_zle);
    int k = snprintf(b, (size_t)n, " wlasny=%s%s okres=%u obroty=%lu w1=%lu zg=%lu zle=%lu cisza=%lums",
                     s->jedzie ? "jedzie" : "stoi", s->start ? "+start" : "", s->okres, (unsigned long)s->obroty, (unsigned long)s->w1,
                     (unsigned long)s->w1_zg, (unsigned long)s->w1_zle, (unsigned long)(now_ms - s->t_rx));
    if (k < n && s->jest_p)
        k += snprintf(b + k, (size_t)(n - k), " pacz=%lu obr_odebr=%lu obr_zgub=%lu powt=%lu wzn=%lu zle_p=%lu odstep=%u opozn=%u",
                      (unsigned long)s->p_n, (unsigned long)s->p_obr, (unsigned long)s->p_zg, (unsigned long)s->p_powt,
                      (unsigned long)s->p_restart, (unsigned long)s->p_zle, s->p_odstep, (unsigned)(uint16_t)(s->t_zdarz - s->p_t));
    return k < n ? k : n - 1;
}
