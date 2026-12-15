/*
 * tel.c - komendy z aplikacji telefonu (ta sama co dla licznika AMOLED,
 * protokol: osobny projekt licznika ESP32) przelozone na
 * polecenia modulu GPS MediaTek MT3333 (PMTK).
 *
 * Dlaczego ten sam protokol: aplikacja szuka licznika po UUID uslugi
 * 6c1f0001-..., wiec licznik z ta usluga dziala z nia bez zmian. Efemerydy
 * u-blox (0x02-0x04) MT3333 nie przyjmie - na razie sa tylko liczone,
 * format EPO rozpracowuje sie osobno.
 *
 * Logika bez sprzetu (testy na PC: testy/test_tel.c); sprzet dostarcza
 * rox_gps_send i rox_gps_info (main.c).
 */
#include <string.h>
#include <stdio.h>
#include "tel.h"

static int put(char *b, int n, int at, const char *s)
{
    while (*s && at < n - 1) b[at++] = *s++;
    b[at < n ? at : n - 1] = 0;
    return at;
}

static int put_u(char *b, int n, int at, uint32_t v, int width)
{
    char t[12];
    int k = 0;
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v || k < width);
    while (k && at < n - 1) b[at++] = t[--k];
    b[at < n ? at : n - 1] = 0;
    return at;
}

/* Stopnie x1e7 -> "-52.1234567" (bez printf %lld/%f - nano.specs ich nie ma) */
static int put_deg(char *b, int n, int at, int32_t e7)
{
    uint32_t a = e7 < 0 ? (uint32_t)(-(int64_t)e7) : (uint32_t)e7;
    if (e7 < 0) at = put(b, n, at, "-");
    at = put_u(b, n, at, a / 10000000u, 1);
    at = put(b, n, at, ".");
    return put_u(b, n, at, a % 10000000u, 7);
}

/* Dni od 1970-01-01 -> data (algorytm H. Hinnanta "civil_from_days") */
void tel_data(int64_t ms, tel_czas_t *c)
{
    int64_t s = ms / 1000;
    int64_t d = s / 86400;
    int32_t r = (int32_t)(s - d * 86400);
    if (r < 0) { r += 86400; d--; }
    c->h = r / 3600; c->m = r / 60 % 60; c->s = r % 60;
    d += 719468;
    int64_t era = (d >= 0 ? d : d - 146096) / 146097;
    uint32_t doe = (uint32_t)(d - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    c->D = (int)(doy - (153 * mp + 2) / 5 + 1);
    c->M = (int)(mp < 10 ? mp + 3 : mp - 9);
    c->Y = (int)(yoe + era * 400 + (c->M <= 2));
}

static int put_czas(char *b, int n, int at, const tel_czas_t *c)
{
    at = put_u(b, n, at, (uint32_t)c->Y, 4); at = put(b, n, at, ",");
    at = put_u(b, n, at, (uint32_t)c->M, 2); at = put(b, n, at, ",");
    at = put_u(b, n, at, (uint32_t)c->D, 2); at = put(b, n, at, ",");
    at = put_u(b, n, at, (uint32_t)c->h, 2); at = put(b, n, at, ",");
    at = put_u(b, n, at, (uint32_t)c->m, 2); at = put(b, n, at, ",");
    return put_u(b, n, at, (uint32_t)c->s, 2);
}

/* PMTK740: czas UTC dla modulu */
int tel_pmtk740(int64_t ms, char *b, int n)
{
    tel_czas_t c;
    tel_data(ms, &c);
    int at = put(b, n, 0, "PMTK740,");
    return put_czas(b, n, at, &c);
}

/* PMTK741: przyblizona pozycja */
int tel_pmtk741(int64_t ms, int32_t lat_e7, int32_t lon_e7, int32_t alt_cm, char *b, int n)
{
    tel_czas_t c;
    tel_data(ms, &c);
    int at = put(b, n, 0, "PMTK741,");
    at = put_deg(b, n, at, lat_e7); at = put(b, n, at, ",");
    at = put_deg(b, n, at, lon_e7); at = put(b, n, at, ",");
    int32_t alt = alt_cm / 100;
    if (alt < 0) { at = put(b, n, at, "-"); alt = -alt; }
    at = put_u(b, n, at, (uint32_t)alt, 1); at = put(b, n, at, ",");
    return put_czas(b, n, at, &c);
}

/* "$" + tresc + "*CS\r\n" */
int tel_nmea(const char *body, char *b, int n)
{
    static const char hx[] = "0123456789ABCDEF";
    uint8_t cs = 0;
    for (const char *p = body; *p; p++) cs ^= (uint8_t)*p;
    int at = put(b, n, 0, "$");
    at = put(b, n, at, body);
    char t[6] = {'*', hx[cs >> 4], hx[cs & 15], '\r', '\n', 0};
    at = put(b, n, at, t);
    return at < n - 1 ? at : -1;
}

static int32_t rd32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

static char wynik[24];
static uint32_t epo_n;          /* rekordy EPO wyslane do modulu */          /* "ok"/"err ..." po komendach z wynikiem; pusty = brak */
static uint32_t ramki_ubx;      /* efemerydy u-blox odebrane (MT3333 ich nie przyjmie) */

/* Rekord EPO (72 B = 18 slow LE): slowo 0 = godzina GPS
 * (bity 0-23) + PRN (24-31), slowo 17 = XOR slow 0..16. Zdanie:
 * "PMTK721,<PRN>,<18 slow>", hex bez zer wiodacych.
 * Zwraca dlugosc tresci albo -1 przy zlej sumie. */
int tel_pmtk721(const uint8_t *rek, char *b, int n)
{
    uint32_t w[18], x = 0;
    for (int i = 0; i < 18; i++) w[i] = (uint32_t)rd32(rek + 4 * i);
    for (int i = 0; i < 17; i++) x ^= w[i];
    if (x != w[17] || !(w[0] >> 24)) return -1;
    int at = snprintf(b, (size_t)n, "PMTK721,%lX", (unsigned long)(w[0] >> 24));
    for (int i = 0; i < 18 && at > 0 && at < n; i++)
        at += snprintf(b + at, (size_t)(n - at), ",%lX", (unsigned long)w[i]);
    return at < n ? at : -1;
}

/* Dokladnosc pozycji powyzej 100 km - nie podawac jej modulowi */
#define TEL_ACC_MAX_CM (100000u * 100u)

void tel_cmd(const uint8_t *d, uint16_t n)
{
    if (!n) return;
    char s[200];
    wynik[0] = 0;
    switch (d[0]) {
    case 0x01: {
        if (n < 25) { strcpy(wynik, "err krotka 0x01"); return; }
        int64_t ms = (int64_t)((uint64_t)(uint32_t)rd32(d + 1) | (uint64_t)(uint32_t)rd32(d + 5) << 32);
        int32_t lat = rd32(d + 9), lon = rd32(d + 13), alt = rd32(d + 17);
        uint32_t acc = (uint32_t)rd32(d + 21);
        if (ms < 1600000000000LL) { strcpy(wynik, "err czas"); return; }
        tel_pmtk740(ms, s, sizeof s);
        rox_gps_send(s);
        {   /* zegar licznika tez - bez fixu GPS (w domu) nigdy sie nie poprawial i pokazywal zla date */
            tel_czas_t c;
            tel_data(ms, &c);
            rox_czas(c.Y, c.M, c.D, c.h, c.m, c.s);
        }
        if ((lat || lon) && acc <= TEL_ACC_MAX_CM) {
            tel_pmtk741(ms, lat, lon, alt, s, sizeof s);
            rox_gps_send(s);
        }
        break;
    }
    case 0x02: ramki_ubx = 0; break;
    case 0x03: ramki_ubx++; break;
    case 0x04: case 0x05: break;
    case 0x06:                                  /* rekord EPO */
        if (n < 73 || tel_pmtk721(d + 1, s, sizeof s) < 0) { strcpy(wynik, "err rekord EPO"); return; }
        if (rox_gps_send(s)) epo_n++;
        break;
    default:
        strcpy(wynik, "err nieobslugiwane");
        break;
    }
}

/* STATUS (do 64 B): "[wynik ]ok=N bad=N fix=F sat=U/V ubx=N" - ok/bad = potwierdzenia
 * PMTK001 od modulu; aplikacja przy ok=0 uznaje licznik za "po restarcie" i wysyla dane. */
int tel_status(char *b, int n)
{
    tel_gps_t g;
    rox_gps_info(&g);
    return snprintf(b, (size_t)n, "%s%sok=%u bad=%u fix=%d sat=%d/%d ubx=%u epo=%u",
                    wynik, wynik[0] ? " " : "", (unsigned)g.ack_ok, (unsigned)g.ack_bad,
                    g.fix, g.used, g.view, (unsigned)ramki_ubx, (unsigned)epo_n);
}
