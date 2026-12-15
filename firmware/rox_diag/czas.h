/* czas.h - czas polski z UTC.
 * Zima CET = UTC+1, lato CEST = UTC+2: od ostatniej niedzieli marca 01:00 UTC
 * do ostatniej niedzieli pazdziernika 01:00 UTC (zasada UE). Bez sprzetu - testy na PC. */
#pragma once
/* godzina polska z UTC; zwraca przesuniecie (1 albo 2), rok pelny (np. 2026) */
int czas_pl(int rok, int mies, int dzien, int h, int *h_pl);
/* 7 bajtow BCD dla zegara S-35390A (rok, mies, dzien, dzien tyg. 0=niedz., godz. z flaga PM >= 12, min, s),
 * jeszcze bez odwrocenia bitow (robi to main.c). Rok 2000-2099. */
void czas_rtc_bcd(int rok, int mies, int dzien, int h, int mi, int s, unsigned char out[7]);
/* godzina z rejestru S-35390A. Uklad bywa w trybie 12 h (0..11 + bit PM 0x40) - bez tego bitu po poludniu
 * licznik pokazywal 12 godzin mniej. W trybie 24 h bit PM tez jest ustawiony, ale godzina juz ma >= 12. */
int czas_rtc_godz(unsigned char r);
/* roznica w sekundach a - b (daty jak wyzej) */
long czas_roznica(int r1, int m1, int d1, int h1, int mi1, int s1, int r2, int m2, int d2, int h2, int mi2, int s2);
