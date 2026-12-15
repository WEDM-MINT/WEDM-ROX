#include <stdio.h>
#include "../czas.h"
static int bledy;
static void sp(int y, int m, int d, int h, int off_ok, int hpl_ok)
{
    int hpl; int off = czas_pl(y, m, d, h, &hpl);
    if (off != off_ok || hpl != hpl_ok) { printf("BLAD %04d-%02d-%02d %02d UTC: off=%d h=%d (ma byc %d %d)\n", y, m, d, h, off, hpl, off_ok, hpl_ok); bledy++; }
}
int main(void)
{
    sp(2026, 12, 11, 8, 1, 9);     /* dzis: 08 UTC = 09 w Polsce */
    sp(2026, 7, 1, 12, 2, 14);     /* lato */
    sp(2026, 3, 29, 0, 1, 1);      /* 2026: zmiana 29.03 01:00 UTC */
    sp(2026, 3, 29, 1, 2, 3);
    sp(2026, 10, 25, 0, 2, 2);     /* 2026: powrot 25.10 01:00 UTC */
    sp(2026, 10, 25, 1, 1, 2);
    sp(2025, 3, 30, 1, 2, 3);      /* 2025: 30.03 */
    sp(2027, 10, 31, 0, 2, 2);     /* 2027: 31.10 */
    sp(2026, 12, 31, 23, 1, 0);    /* przejscie przez polnoc */
    unsigned char b[7];
    czas_rtc_bcd(2026, 12, 11, 15, 7, 59, b);   /* piatek */
    if (b[0] != 0x26 || b[1] != 0x12 || b[2] != 0x11 || b[3] != 5 || b[4] != (0x15 | 0x40) || b[5] != 0x07 || b[6] != 0x59) { printf("BLAD bcd\n"); bledy++; }
    czas_rtc_bcd(2026, 3, 1, 9, 0, 0, b);       /* niedziela */
    if (b[3] != 0 || b[4] != 0x09) { printf("BLAD bcd2\n"); bledy++; }
    if (czas_roznica(2026, 12, 11, 8, 19, 45, 2026, 12, 11, 8, 18, 16) != 89) { printf("BLAD roznica\n"); bledy++; }
    if (czas_roznica(2027, 1, 1, 0, 0, 0, 2026, 12, 31, 23, 59, 59) != 1) { printf("BLAD roznica2\n"); bledy++; }
    if (czas_rtc_godz(0x44) != 16 || czas_rtc_godz(0x56) != 16 || czas_rtc_godz(0x04) != 4 || czas_rtc_godz(0x40) != 12 || czas_rtc_godz(0x00) != 0 || czas_rtc_godz(0x63) != 23 || czas_rtc_godz(0x51) != 23) { printf("BLAD: godzina z RTC 12/24 h\n"); return 1; }
    printf("czas: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
