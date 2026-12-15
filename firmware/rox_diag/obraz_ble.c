/* obraz_ble.c - patrz obraz_ble.h. */
#include "obraz_ble.h"
#include <string.h>

bool obraz_start(obraz_t *o, uint32_t len, uint32_t crc)
{
    o->aktywny = false; o->got = 0; o->zap = 0; o->zle = 0;
    if (len < 256 || len > o->max) return false;
    o->len = len; o->crc = crc; o->aktywny = true;
    return true;
}

uint32_t obraz_wolne(const obraz_t *o)
{
    if (!o->aktywny) return 0;
    uint32_t w = o->pier_n - 4u - (o->got - o->zap), r = o->len - o->got;   /* 4 B zapasu na dopelnienie konca obrazu */
    if (o->got - o->zap > o->pier_n - 4u) w = 0;
    return w < r ? w : r;
}

uint32_t obraz_bajty(obraz_t *o, const uint8_t *d, uint32_t n)
{
    uint32_t w = obraz_wolne(o);
    if (n > w) n = w;
    for (uint32_t i = 0; i < n; i++) o->pier[(o->got + i) % o->pier_n] = d[i];
    o->got += n;
    if (n && o->got == o->len)
        for (uint32_t i = o->got; i & 3u; i++) o->pier[i % o->pier_n] = 0xFF;
    return n;
}

bool obraz_kawalek(obraz_t *o, const uint8_t *d, uint32_t n)
{
    if (!o->aktywny || n < 5) { o->zle++; return false; }
    uint32_t off = (uint32_t)d[0] | (uint32_t)d[1] << 8 | (uint32_t)d[2] << 16 | (uint32_t)d[3] << 24;
    uint32_t k = n - 4;
    if (off > o->len || k > o->len - off) { o->zle++; return false; }
    if (off < o->got && off + k <= o->got) return true;     /* powtorzony kawalek (PC ponowil) - nic nie psuje */
    if (off != o->got || k > obraz_wolne(o)) { o->zle++; return false; }   /* dziura albo flash nie nadaza: PC wysle od "got" */
    obraz_bajty(o, d + 4, k);
    return true;
}

uint32_t obraz_blok(obraz_t *o, const uint8_t **d)
{
    if (!o->aktywny) return 0;
    uint32_t n = o->got - o->zap;
    if (n >= OBRAZ_BLOK) n = OBRAZ_BLOK;
    else if (o->got != o->len) return 0;                    /* niepelny blok tylko na koncu obrazu */
    *d = o->pier + o->zap % o->pier_n;
    return (n + 3u) & ~3u;
}

void obraz_zapisane(obraz_t *o, uint32_t n)
{
    o->zap += n;
    if (o->zap > o->len) o->zap = o->len;
}

int obraz_koniec(obraz_t *o, const uint8_t *bank, uint32_t (*crc32)(const uint8_t *, uint32_t))
{
    if (!o->aktywny || o->got != o->len) return 1;
    if (o->zap != o->len) return 3;
    o->aktywny = false;
    return crc32(bank, o->len) == o->crc ? 0 : 2;
}

bool obraz_strona_czysta(const uint8_t *s)
{
    const uint32_t *w = (const uint32_t *)(const void *)s;
    for (uint32_t i = 0; i < OBRAZ_STRONA / 4u; i++) if (w[i] != 0xFFFFFFFFu) return false;
    return true;
}

int32_t obraz_miejsce(const uint8_t *bank, uint32_t bank_n, uint32_t len)
{
    uint32_t trzeba = (len + OBRAZ_STRONA - 1u) / OBRAZ_STRONA, pod = 0;
    for (uint32_t s = 0; s < bank_n / OBRAZ_STRONA; s++) {
        pod = obraz_strona_czysta(bank + s * OBRAZ_STRONA) ? pod + 1u : 0u;
        if (trzeba && pod == trzeba) return (int32_t)((s + 1u - trzeba) * OBRAZ_STRONA);
    }
    return -1;
}
