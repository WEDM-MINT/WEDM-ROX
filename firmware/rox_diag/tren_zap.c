/* tren_zap.c - opis w tren_zap.h. */
#include "tren_zap.h"
#include <string.h>

static uint32_t crc32(const void *d, int n)
{
    const uint8_t *p = d; uint32_t c = 0xFFFFFFFFu;
    for (int i = 0; i < n; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}

int tz_spakuj(const staty_t *s, uint32_t nr, uint32_t *buf)
{
    memset(buf, 0, (size_t)TZ_SLOW * 4);
    buf[0] = TZ_ZNACZNIK;
    buf[1] = nr;
    memcpy(&buf[3], s, sizeof *s);
    buf[2] = crc32(&buf[3], (int)sizeof *s) ^ nr;
    return TZ_SLOW;
}

bool tz_rozpakuj(const uint32_t *buf, staty_t *s, uint32_t *nr)
{
    if (buf[0] != TZ_ZNACZNIK || buf[1] == 0xFFFFFFFFu) return false;
    if ((crc32(&buf[3], (int)sizeof *s) ^ buf[1]) != buf[2]) return false;
    memcpy(s, &buf[3], sizeof *s);
    if (nr) *nr = buf[1];
    return true;
}

int tz_adres(int i) { return (i / TZ_NA_STR) * 1024 + (i % TZ_NA_STR) * TZ_SLOW; }

static bool wolne_miejsce(const uint32_t *m)
{
    for (int k = 0; k < TZ_SLOW; k++) if (m[k] != 0xFFFFFFFFu) return false;
    return true;
}

int tz_najnowszy(const uint32_t *obszar, staty_t *s, uint32_t *nr)
{
    int naj = -1; uint32_t naj_nr = 0; staty_t t;
    for (int i = 0; i < TZ_MIEJSC; i++) {
        uint32_t n;
        if (tz_rozpakuj(obszar + tz_adres(i), &t, &n) && (naj < 0 || n > naj_nr)) { naj = i; naj_nr = n; if (s) *s = t; }
    }
    if (naj >= 0 && nr) *nr = naj_nr;
    return naj;
}

int tz_wolne(const uint32_t *obszar)
{
    int ost = -1;
    for (int i = 0; i < TZ_MIEJSC; i++) if (!wolne_miejsce(obszar + tz_adres(i))) ost = i;
    return ost + 1 < TZ_MIEJSC ? ost + 1 : -1;
}

bool tz_pusty(const uint32_t *obszar, int strona)
{
    for (int k = 0; k < 1024; k++) if (obszar[strona * 1024 + k] != 0xFFFFFFFFu) return false;
    return true;
}
