/* strojenie.c - opis w strojenie.h. Lista nastaw: SJ_LISTA w strojenie.h. */
#include "strojenie.h"
#include <stdio.h>
#include <string.h>

#define SJ_DEF(id, n, j, o, mi, ma, d) [SJ_##id] = {n, j, o, mi, ma, d},
#define SJ_DOM(id, n, j, o, mi, ma, d) [SJ_##id] = d,
const sj_def_t sj_def[SJ_N] = { SJ_WSZYSTKIE(SJ_DEF) };
int32_t sj_w[SJ_N] = { SJ_WSZYSTKIE(SJ_DOM) };          /* od startu fabryczne - moduly i testy nie musza wolac sj_domyslne */

void sj_domyslne(void) { for (int i = 0; i < SJ_N; i++) sj_w[i] = sj_def[i].dom; }

int sj_szukaj(const char *n)
{
    for (int i = 0; i < SJ_N; i++) if (!strcmp(n, sj_def[i].nazwa)) return i;
    return -1;
}

bool sj_ustaw(int id, int32_t v)
{
    if (id < 0 || id >= SJ_N || v < sj_def[id].min || v > sj_def[id].max) return false;
    sj_w[id] = v;
    return true;
}

int sj_lista(char *b, int n)
{
    int o = 0;
    for (int i = 0; i < SJ_N && o < n; i++)
        o += snprintf(b + o, (size_t)(n - o), "%-10s = %ld %s%s  [%ld..%ld, fabr. %ld] %s\n", sj_def[i].nazwa, (long)sj_w[i],
            sj_def[i].jedn, sj_w[i] != sj_def[i].dom ? " *" : "", (long)sj_def[i].min, (long)sj_def[i].max, (long)sj_def[i].dom, sj_def[i].opis);
    return o > n ? n : o;
}

static uint32_t crc(const uint32_t *w, int n)
{
    uint32_t c = 0x12345678u;
    for (int i = 0; i < n; i++) { c ^= w[i]; c = (c << 7) | (c >> 25); c *= 0x9E3779B1u; }
    return c;
}

uint32_t sj_crc_test(const uint32_t *w, int n) { return crc(w, n); }   /* testy na PC */

void sj_spakuj(uint32_t *w)
{
    w[0] = SJ_MAGIC; w[1] = SJ_N;
    for (int i = 0; i < SJ_N; i++) w[2 + i] = (uint32_t)sj_w[i];
    w[SJ_SLOW - 1] = crc(w, SJ_SLOW - 1);
}

/* wpis z mniejsza liczba nastaw (starsza wersja programu) tez jest dobry - brakujace
 * nastawy dostaja fabryczne, a zmienione przez uzytkownika zostaja. Wpis: magic, n, n wartosci, crc. */
static bool sj_wazny(const uint32_t *w)
{
    uint32_t n = w[1];
    return w[0] == SJ_MAGIC && n >= 1 && n <= SJ_N && w[2 + n] == crc(w, (int)(2 + n));
}

bool sj_rozpakuj(const uint32_t *w)
{
    if (!sj_wazny(w)) return false;
    for (int i = 0; i < SJ_N; i++) {               /* kazda wartosc sprawdzona z zakresem - zla zostaje fabryczna */
        int32_t v = i < (int)w[1] ? (int32_t)w[2 + i] : sj_def[i].dom;
        sj_w[i] = (v >= sj_def[i].min && v <= sj_def[i].max) ? v : sj_def[i].dom;
    }
    return true;
}

int sj_najnowszy(const uint32_t *s)
{
    int r = -1;
    for (int i = 0; i < SJ_WPISOW; i++)            /* bez przerwy na pustym: po zlym zapisie moze byc dziura */
        if (sj_wazny(s + i * SJ_SLOT)) r = i;
    return r;
}

int sj_wolny(const uint32_t *s)
{
    for (int i = 0; i < SJ_WPISOW; i++) {
        bool pusty = true;
        for (int k = 0; k < SJ_SLOW; k++) if (s[i * SJ_SLOT + k] != 0xFFFFFFFFu) { pusty = false; break; }
        if (pusty) return i;
    }
    return -1;
}
