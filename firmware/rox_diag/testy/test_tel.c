/* Testy tel.c na PC: czas, pozycja, suma NMEA, komendy z telefonu. */
#include <stdio.h>
#include <string.h>
#include "../tel.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

static char wyslane[4][200];
static int n_wyslane;
bool rox_gps_send(const char *body) { if (n_wyslane < 4) strcpy(wyslane[n_wyslane++], body); return true; }
static int czas_rok;
bool rox_czas(int r, int m, int d, int h, int mi, int s) { (void)m; (void)d; (void)h; (void)mi; (void)s; czas_rok = r; return true; }
void rox_gps_info(tel_gps_t *g) { g->fix = 1; g->used = 4; g->view = 9; g->ack_ok = 2; g->ack_bad = 0; }

static void le32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

int main(void)
{
    char b[100];
    tel_czas_t c;
    tel_data(0, &c);
    SPR(c.Y == 1970 && c.M == 1 && c.D == 1 && c.h == 0, "epoka");
    tel_data(1765441256000LL, &c);              /* 2025-12-11 08:20:56 UTC */
    SPR(c.Y == 2025 && c.M == 12 && c.D == 11 && c.h == 8 && c.m == 20 && c.s == 56, "data 2025-12-11");
    tel_data(1709164800000LL, &c);              /* 2024-02-29 00:00:00 przestepny */
    SPR(c.Y == 2024 && c.M == 2 && c.D == 29, "29 lutego");

    tel_pmtk740(1765441256000LL, b, sizeof b);
    SPR(!strcmp(b, "PMTK740,2025,12,11,08,20,56"), "PMTK740");
    tel_pmtk741(1765441256000LL, 521234567, -1234567, -550, b, sizeof b);
    SPR(!strcmp(b, "PMTK741,52.1234567,-0.1234567,-5,2025,12,11,08,20,56"), "PMTK741");

    /* suma z dokumentacji MTK: $PMTK605*31 */
    tel_nmea("PMTK605", b, sizeof b);
    SPR(!strcmp(b, "$PMTK605*31\r\n"), "suma NMEA");
    SPR(tel_nmea("PMTK605", b, 8) < 0, "za maly bufor");

    /* komenda 0x01 jak z aplikacji */
    uint8_t k[25] = {1};
    uint64_t ms = 1765441256000ULL;
    le32(k + 1, (uint32_t)ms); le32(k + 5, (uint32_t)(ms >> 32));
    le32(k + 9, 521234567); le32(k + 13, 210000000); le32(k + 17, 10000); le32(k + 21, 1500);
    tel_cmd(k, sizeof k);
    SPR(n_wyslane == 2, "0x01 wysyla 2 polecenia");
    SPR(!strcmp(wyslane[0], "PMTK740,2025,12,11,08,20,56"), "0x01 czas");
    SPR(!strcmp(wyslane[1], "PMTK741,52.1234567,21.0000000,100,2025,12,11,08,20,56"), "0x01 pozycja");
    tel_status(b, sizeof b);
    SPR(!strncmp(b, "ok=2 bad=0 fix=1 sat=4/9", 24), "STATUS");
    SPR(strlen(b) <= 64, "STATUS do 64 B");

    /* bez pozycji (lat=lon=0) i z za duza niepewnoscia: tylko czas */
    n_wyslane = 0;
    le32(k + 9, 0); le32(k + 13, 0);
    tel_cmd(k, sizeof k);
    SPR(n_wyslane == 1, "bez pozycji tylko czas");
    n_wyslane = 0;
    le32(k + 9, 521234567); le32(k + 21, 20000000);
    tel_cmd(k, sizeof k);
    SPR(n_wyslane == 1, "pozycja 200 km - pominieta");

    /* krotka ramka i nieobslugiwana komenda */
    n_wyslane = 0;
    tel_cmd(k, 10);
    tel_status(b, sizeof b);
    SPR(n_wyslane == 0 && !strncmp(b, "err krotka", 10), "krotka 0x01");
    uint8_t f[] = {0x10, 1, 0, 0, 0, 'a'};
    tel_cmd(f, sizeof f);
    tel_status(b, sizeof b);
    SPR(!strncmp(b, "err nieobslugiwane ok=2", 23), "plik - nieobslugiwany");
    uint8_t r = 5;
    tel_cmd(&r, 1);
    tel_status(b, sizeof b);
    SPR(!strncmp(b, "ok=2", 4), "0x05 kasuje wynik");

    /* rekord EPO -> PMTK721: rekord z sumom XOR, PRN 5, godzina 0x0A1B2C */
    {
        uint8_t rek[73] = {6};
        uint32_t w[18] = {0}, x = 0;
        w[0] = (5u << 24) | 0x0A1B2Cu; w[1] = 0x12; w[15] = 0x1000001C; w[16] = 0xDEADBEEF;
        for (int i = 0; i < 17; i++) x ^= w[i];
        w[17] = x;
        for (int i = 0; i < 18; i++) le32(rek + 1 + 4 * i, w[i]);
        char z[200];
        int m = tel_pmtk721(rek + 1, z, sizeof z);
        char ocz[200];
        snprintf(ocz, sizeof ocz, "PMTK721,5,50A1B2C,12,0,0,0,0,0,0,0,0,0,0,0,0,0,1000001C,DEADBEEF,%X", x);
        SPR(m > 0 && !strcmp(z, ocz), "PMTK721 zgodne ze wzorem");
        n_wyslane = 0;
        tel_cmd(rek, sizeof rek);
        tel_status(b, sizeof b);
        SPR(n_wyslane == 1 && strstr(b, "epo=1"), "0x06 wysyla rekord");
        rek[10] ^= 1;                               /* zepsuta suma */
        n_wyslane = 0;
        tel_cmd(rek, sizeof rek);
        tel_status(b, sizeof b);
        SPR(n_wyslane == 0 && !strncmp(b, "err rekord EPO", 14), "0x06 zla suma odrzucona");
        SPR(strlen(b) <= 64, "STATUS z bledem do 64 B");
    }
    printf("tel: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
