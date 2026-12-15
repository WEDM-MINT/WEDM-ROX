/* tel.h - komendy aplikacji telefonu -> polecenia PMTK modulu GPS */
#ifndef TEL_H
#define TEL_H
#include <stdint.h>
#include <stdbool.h>

typedef struct { int Y, M, D, h, m, s; } tel_czas_t;
typedef struct { int fix, used, view; uint32_t ack_ok, ack_bad; } tel_gps_t;

void tel_data(int64_t ms, tel_czas_t *c);
int tel_pmtk740(int64_t ms, char *b, int n);
int tel_pmtk741(int64_t ms, int32_t lat_e7, int32_t lon_e7, int32_t alt_cm, char *b, int n);
int tel_pmtk721(const uint8_t *rek, char *b, int n);
int tel_nmea(const char *body, char *b, int n);
void tel_cmd(const uint8_t *d, uint16_t n);     /* zapis na charakterystyke RX */
int tel_status(char *b, int n);                 /* tekst charakterystyki STATUS */

/* dostarcza main.c (na PC: zaslepki w testy/test_tel.c) */
bool rox_gps_send(const char *body);            /* tresc bez "$" i sumy */
void rox_gps_info(tel_gps_t *g);
bool rox_czas(int r, int m, int d, int h, int mi, int s);      /* ustaw zegar licznika (UTC) */
#endif
