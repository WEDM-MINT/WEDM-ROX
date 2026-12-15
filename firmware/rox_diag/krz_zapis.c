/* krz_zapis.c - patrz krz_zapis.h. */
#include "krz_zapis.h"
#include "krz_tekst.h"
#include <string.h>

#define ZNACZNIK 0x315A524Bu   /* "KRZ1" */

uint32_t krz_crc32(const void *d, int n)      /* CRC-32/ISO-HDLC, jak zlib.crc32 */
{
    const uint8_t *p = d;
    uint32_t c = 0xFFFFFFFFu;
    while (n-- > 0) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}

int krz_spakuj(const krz_t *k, char zestaw, uint32_t *buf)
{
    memset(buf, 0xFF, KRZ_ZAP_SLOW * 4);      /* 0xFF = jak skasowany flash */
    uint8_t *dane = (uint8_t *)(buf + 3);
    memcpy(dane, k, sizeof *k);
    dane[sizeof *k] = (uint8_t)zestaw;
    buf[0] = ZNACZNIK;
    buf[1] = (uint32_t)sizeof *k;
    buf[2] = krz_crc32(dane, (int)sizeof *k + 1);
    return KRZ_ZAP_SLOW;
}

int krz_strona_czytaj(const uint32_t *str, krz_t *k, char *zestaw)
{
    for (int i = KRZ_MIEJSC - 1; i >= 0; i--)
        if (krz_rozpakuj(str + i * (int)KRZ_ZAP_SLOW, k, zestaw)) return i;
    return -1;
}

int krz_strona_wolne(const uint32_t *str)
{
    int w = 0;                                  /* za ostatnim zajetym (tez uszkodzonym) miejscem */
    for (int i = 0; i < KRZ_MIEJSC; i++)
        for (int j = 0; j < (int)KRZ_ZAP_SLOW; j++)
            if (str[i * (int)KRZ_ZAP_SLOW + j] != 0xFFFFFFFFu) { w = i + 1; break; }
    return w < KRZ_MIEJSC ? w : -1;
}

bool krz_rozpakuj(const uint32_t *buf, krz_t *k, char *zestaw)
{
    if (buf[0] != ZNACZNIK || buf[1] != sizeof *k) return false;
    const uint8_t *dane = (const uint8_t *)(buf + 3);
    if (krz_crc32(dane, (int)sizeof *k + 1) != buf[2]) return false;
    krz_t t;
    memcpy(&t, dane, sizeof t);
    if (krz_blad(&t)) return false;
    for (int i = 0; i < KRZ_KLAW; i++)
        for (int j = 0; j < KRZ_SPOS; j++) if (t.mapa[i][j] >= KRZ_AKCJI) return false;
    t.akt = t.start;                           /* po wlaczeniu: poziom domowy, wybory w poziomach zostaja */
    *k = t;
    char z = (char)dane[sizeof t];
    *zestaw = (z == 'A' || z == 'B' || z == 'C') ? z : '?';
    return true;
}

/* patrz krz_zapis.h. 4 bajty: ftp (2), tetno maks. (1), kontrola (1). */
#define DOD_OD (12 + (int)sizeof(krz_t) + 1)
_Static_assert(DOD_OD + 4 <= (int)KRZ_ZAP_SLOW * 4, "brak miejsca na dodatki w zapisie krzyzowki");
static uint8_t dod_kontrola(uint16_t f, uint8_t h) { return (uint8_t)((f & 0xFF) ^ (f >> 8) ^ h ^ 0xA5); }
void krz_dodatki_wpisz(uint32_t *buf, uint16_t ftp, uint8_t hr_max)
{
    uint8_t *p = (uint8_t *)buf + DOD_OD;
    p[0] = (uint8_t)(ftp & 0xFF); p[1] = (uint8_t)(ftp >> 8); p[2] = hr_max; p[3] = dod_kontrola(ftp, hr_max);
}
bool krz_dodatki_czytaj(const uint32_t *buf, uint16_t *ftp, uint8_t *hr_max)
{
    const uint8_t *p = (const uint8_t *)buf + DOD_OD;
    uint16_t f = (uint16_t)(p[0] | (p[1] << 8));
    if (p[3] != dod_kontrola(f, p[2]) || f < 50 || f > 600 || p[2] < 100 || p[2] > 230) return false;
    *ftp = f; *hr_max = p[2];
    return true;
}

/* patrz krz_zapis.h - jeden bajt za dodatkami */
#define OPC_OD (DOD_OD + 4)
_Static_assert(OPC_OD + 1 <= (int)KRZ_ZAP_SLOW * 4, "brak miejsca na opcje w zapisie krzyzowki");
void krz_opcja_baterie_wpisz(uint32_t *buf, int widok) { ((uint8_t *)buf)[OPC_OD] = widok == KRZ_BAT_LISTA ? 'L' : 0xFF; }
int krz_opcja_baterie_czytaj(const uint32_t *buf) { return ((const uint8_t *)buf)[OPC_OD] == 'L' ? KRZ_BAT_LISTA : KRZ_BAT_SIATKA; }
