/* Testy odbioru programu do banku we flash. */
#include <stdio.h>
#include <string.h>
#include "../obraz_ble.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
#define STR 12
static uint8_t pier[4096] __attribute__((aligned(4))), bank[STR * 4096] __attribute__((aligned(4))), src[40000];
static bool kaw(obraz_t *o, uint32_t off, uint32_t n)
{
    uint8_t d[300]; d[0] = off; d[1] = off >> 8; d[2] = off >> 16; d[3] = off >> 24;
    memcpy(d + 4, src + off, n);
    return obraz_kawalek(o, d, n + 4);
}
/* flash: zapis tylko zeruje bity i tylko w czystym miejscu, blok w jednej stronie */
static int zapisz(obraz_t *o, uint8_t *b)
{
    const uint8_t *d; uint32_t n = obraz_blok(o, &d);
    if (!n) return 0;
    OK(n % 4 == 0 && n <= OBRAZ_BLOK && o->zap % 4 == 0, "blok wyrownany");
    OK(d >= pier && d + n <= pier + sizeof pier, "blok w pierscieniu");
    OK(o->zap / 4096 == (o->zap + n - 1) / 4096, "blok w jednej stronie");
    for (uint32_t i = 0; i < n; i++) { OK(b[o->zap + i] == 0xFF, "zapis w czyste"); b[o->zap + i] &= d[i]; }
    obraz_zapisane(o, n);
    return 1;
}

int main(void)
{
    for (int i = 0; i < 40000; i++) src[i] = (uint8_t)(i * 7 + (i >> 8) * 13 + 3);
    obraz_t o = { .pier = pier, .pier_n = sizeof pier, .max = sizeof bank };
    memset(bank, 0xFF, sizeof bank);
    OK(!obraz_start(&o, sizeof bank + 1, 0), "za dlugi obraz");
    OK(!obraz_start(&o, 100, 0), "za krotki obraz");
    OK(obraz_start(&o, 3000, crc32(src, 3000)), "start");
    OK(kaw(&o, 0, 194) && o.got == 194, "pierwszy kawalek");
    OK(!kaw(&o, 388, 194) && o.zle == 1 && o.got == 194, "dziura odrzucona");
    OK(kaw(&o, 0, 194) && o.got == 194, "powtorzony kawalek bez szkody");
    OK(!zapisz(&o, bank), "niepelny blok czeka");
    OK(obraz_koniec(&o, bank, crc32) == 1, "niepelny");
    for (uint32_t off = 194; off < 3000; off += 194) kaw(&o, off, off + 194 > 3000 ? 3000 - off : 194);
    OK(o.got == 3000, "komplet");
    OK(!kaw(&o, 2990, 20), "za koncem obrazu");
    uint8_t zly[8] = {0xFE, 0xFF, 0xFF, 0xFF, 1, 2, 3, 4}; OK(!obraz_kawalek(&o, zly, 8), "przesuniecie zawijajace 32 bity");
    OK(obraz_koniec(&o, bank, crc32) == 3, "czeka na zapis do flash");
    while (zapisz(&o, bank)) { }
    OK(!memcmp(bank, src, 3000), "dane zgodne");
    OK(obraz_koniec(&o, bank, crc32) == 0 && !o.aktywny, "CRC zgodne");
    OK(!kaw(&o, 0, 10), "po koncu nic nie przyjmuje");
    /* miejsce w banku: po pierwszym obrazie strona 0 zajeta */
    OK(obraz_miejsce(bank, sizeof bank, 3000) == 4096, "nastepna czysta strona");
    OK(obraz_miejsce(bank, sizeof bank, 11 * 4096) == 4096, "jedenascie stron");
    OK(obraz_miejsce(bank, sizeof bank, 11 * 4096 + 1) == -1, "za malo czystych stron");
    bank[6 * 4096 - 1] = 0; OK(obraz_miejsce(bank, sizeof bank, 5 * 4096) == 6 * 4096, "ciag przerwany w ostatnim bajcie strony");
    /* dlugie obrazy kazdej dlugosci mod 4, rozne kawalki, zapis rzadszy niz odbior (pierscien sie zapelnia i zawija) */
    for (uint32_t len = 39990; len < 39998; len++) for (uint32_t k = 1; k < 260; k += 43) {
        memset(bank, 0xFF, sizeof bank);
        obraz_start(&o, len, crc32(src, len));
        int kr = 0, odrz = 0;
        while (o.got < len && kr < 200000) {
            uint32_t n = len - o.got < k ? len - o.got : k;
            if (!kaw(&o, o.got, n)) { odrz++; zapisz(&o, bank); }
            if (++kr % 97 == 0) zapisz(&o, bank);
        }
        OK(odrz > 0 || k < 40, "pelny pierscien odrzuca");
        while (zapisz(&o, bank)) { }
        OK(obraz_koniec(&o, bank, crc32) == 0, "dlugi obraz CRC");
        OK(bank[len] == 0xFF, "za obrazem czysto");
    }
    /* kabel: porcje wieksze niz wolne miejsce sa przycinane, nie gubione */
    memset(bank, 0xFF, sizeof bank); obraz_start(&o, 39997, crc32(src, 39997));
    while (o.got < o.len) { obraz_bajty(&o, src + o.got, 5000); zapisz(&o, bank); }
    while (zapisz(&o, bank)) { }
    OK(obraz_koniec(&o, bank, crc32) == 0, "kabel CRC");
    memset(bank, 0xFF, sizeof bank); obraz_start(&o, 3000, 0x12345678);
    obraz_bajty(&o, src, 3000); while (zapisz(&o, bank)) { }
    OK(obraz_koniec(&o, bank, crc32) == 2, "zle CRC");
    uint8_t krotki[3] = {0}; OK(!obraz_kawalek(&o, krotki, 3), "za krotki kawalek");
    printf("obraz_ble: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
