#include "czas.h"

/* dni od 1970-01-01 (algorytm civil_from_days odwrotny, H. Hinnant) */
static long dni(int y, int m, int d)
{
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = y - era * 400;
    long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* dzien miesiaca ostatniej niedzieli (miesiac 31-dniowy: marzec, pazdziernik) */
static int ostatnia_niedziela(int y, int m)
{
    long d31 = dni(y, m, 31);
    int dt = (int)((d31 + 4) % 7);   /* 1970-01-01 = czwartek (4); 0 = niedziela */
    return 31 - dt;
}

int czas_pl(int rok, int mies, int dzien, int h, int *h_pl)
{
    long t = dni(rok, mies, dzien) * 24 + h;                       /* godziny UTC */
    long od = dni(rok, 3, ostatnia_niedziela(rok, 3)) * 24 + 1;
    long do_ = dni(rok, 10, ostatnia_niedziela(rok, 10)) * 24 + 1;
    int off = (t >= od && t < do_) ? 2 : 1;
    if (h_pl) *h_pl = (h + off) % 24;
    return off;
}

static unsigned char bcd(int v) { return (unsigned char)(((v / 10) << 4) | (v % 10)); }

void czas_rtc_bcd(int rok, int mies, int dzien, int h, int mi, int s, unsigned char out[7])
{
    out[0] = bcd(rok % 100); out[1] = bcd(mies); out[2] = bcd(dzien);
    out[3] = (unsigned char)((dni(rok, mies, dzien) + 4) % 7);
    out[4] = (unsigned char)(bcd(h) | (h >= 12 ? 0x40 : 0));   /* bit AM/PM (nota S-35390A) */
    out[5] = bcd(mi); out[6] = bcd(s);
}

long czas_roznica(int r1, int m1, int d1, int h1, int mi1, int s1, int r2, int m2, int d2, int h2, int mi2, int s2)
{
    return ((dni(r1, m1, d1) - dni(r2, m2, d2)) * 24 + (h1 - h2)) * 3600L + (mi1 - mi2) * 60L + (s1 - s2);
}

int czas_rtc_godz(unsigned char r)
{
    int h = ((r >> 4) & 3) * 10 + (r & 15);
    return (r & 0x40) && h < 12 ? h + 12 : h;
}
