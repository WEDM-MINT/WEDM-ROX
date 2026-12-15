/*
 * konsola.c - polecenia z portu USB (CDC).
 *
 * Po co: sterowanie licznikiem z komputera: czytac stan, naciskac
 * przyciski, robic zrzut ekranu i wgrywac nowa wersje programu
 * przez ten sam kabel. Narzedzie po stronie PC: firmware/rox.py.
 *
 * Protokol: jedna linia tekstu = polecenie; kazda odpowiedz konczy linia ".".
 * "wgraj DLUGOSC CRC": po "GOTOWY" PC wysyla surowy obraz aplikacji (bin),
 * licznik sprawdza CRC-32, zapisuje go od 0x31000 i restartuje sie.
 *
 * Dlaczego samodzielne wgrywanie dziala bez paczki F-0GB-23: przy GPREGRET2 z bitami
 * 0xA9 bootloader pomija CRC aplikacji, a GPREGRET & 0xB1
 * wlacza tryb aktualizacji. Strony aplikacji nie sa chronione ACL
 * (chroni tylko bootloader i strone ustawien), wiec NVMC moze je pisac.
 * Po calkowitym zaniku zasilania bootloader liczy CRC obrazu wg ustawien DFU. Od
 * rox.py dopasowuje obraz do tych ustawien (firmware/utrwal.py: 4 bajty w
 * nieuzywanym wektorze 0x20), wiec CRC sie zgadza. Gdy to zawiedzie: "Firmware Update"
 * i paczka z build_pkg.py zwykla droga.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "nrf.h"
#include "tusb.h"
#include "radar_ant.h"
#include "strefy.h"
#include "dodatki.h"
#include "rox.h"
#include "pamiec.h"
#include "tel.h"
#include "rox11_board.h"
#include "bootguard.h"
#include "obraz_ble.h"



#define APP_BASE     APP_START_ADDR
/* nowy program czeka na sprawdzenie CRC w wolnej czesci flash, nie w RAM. Bufor 140 KB w RAM
 * zabieral prawie cala pamiec i ograniczal program. Uklad: program 0x31000..0x83FFF (pilnuje rox_diag.ld), bank
 * 0x84000..0xD3FFF, dalej strony danych (0xD8000 lista, 0xD9000 nastawy, 0xDA000 trening, 0xE3000 krzyzowka). */
#define BANK_OD      0x84000u
#define BANK_N       0x50000u            /* 320 KB - najdluzszy program; 0xD4000..0xD5FFF = dane dodatkow (dodatki.h) */
#define BANK         ((const uint8_t *)BANK_OD)

/* Pierscien odbioru obrazu; ten sam bufor trzyma nagranie "glos" (nigdy naraz): 48 KB = 3 s przy 16000 probek/s */
#define PIER_N       (16u * 1024u)
static uint8_t img[48u * 1024u] __attribute__((aligned(4)));
static obraz_t ob = { .pier = img, .pier_n = PIER_N, .max = BANK_N };
static uint32_t ob_od;                   /* poczatek obrazu w banku (adres flash, poczatek strony) */
static bool bank_czysty;                 /* sprzatanie skonczone - nie ma czego szukac */
static uint32_t bank_sprz_t;             /* != 0: o tej chwili zatrzymaj radio, wyczysc bank i wlacz radio */
static bool img_radio;                   /* kabel: radio dzialalo przed wgrywaniem (wraca po nieudanym) */
static uint32_t img_len, img_crc, img_got, img_t0;
static bool img_rx;
static bool img_audio;
static uint32_t ob_wgraj_t;         /* != 0: o tej chwili zapisz obraz (czas na odczyt odpowiedzi przez telefon/PC) */
static int glos_vol = 100, glos_top = 250, glos_rate = 8000;                   /* "glos" - odbior nagrania zamiast obrazu programu */

/* jeden wspolny bufor odpowiedzi poleceń zamiast osobnego "static char b[...]" w kazdym poleceniu (razem ok. 11 kB RAM, * a RAM byl pelny). Polecenia wykonuja sie pojedynczo z petli glownej (USB albo BLE), nigdy jedno w drugim. */
static char kb[8192];                    /* wspolny bufor na linie i odpowiedz */
#define KB_N sizeof kb
static char line[256];   /* "krz poziom" z 10 funkcjami i nazwa nie miescil sie w 96 */
static int line_n;

/* ------------------------------------------------------------ wyjscie */
/* tx_stuck: host trzyma port, ale nie czyta - po pierwszym przekroczeniu
 * czasu reszta odpowiedzi tego polecenia jest pomijana, zeby petla glowna
 * (ekran, przyciski) nie stala minutami. */
static bool tx_stuck;
/* Konsola przez BLE: aplikacja telefonu wysyla te same
 * polecenia co USB, a odpowiedz zbiera sie tu zamiast w porcie CDC. Dzieki temu
 * kazde nowe polecenie konsoli jest od razu dostepne w aplikacji. */
static char *ble_out;
static uint32_t ble_max, ble_len;
static void wr(const char *s, uint32_t n)
{
    if (ble_out) {
        while (n-- && ble_len < ble_max) ble_out[ble_len++] = *s++;
        return;
    }
    uint32_t t0 = rox_millis();
    while (n) {
        if (tx_stuck || !tud_cdc_connected()) return;
        if (rox_millis() - t0 > 1000) { tx_stuck = true; return; }
        uint32_t k = tud_cdc_write(s, n);
        if (k) t0 = rox_millis();          /* limit 1 s od ostatniego postepu, nie na cale polecenie */
        s += k; n -= k;
        if (n) { tud_cdc_write_flush(); tud_task(); rox_wdt_feed(); }
    }
}
static void out(const char *s) { wr(s, (uint32_t)strlen(s)); }
static void outf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void outf(const char *fmt, ...)
{
    char b[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    if (n > 0) wr(b, n < (int)sizeof b ? (uint32_t)n : sizeof b - 1);
}
static void end(void) { out(".\n"); if (!ble_out) tud_cdc_write_flush(); }

/* ------------------------------------------------------------ CRC-32 (zlib) */
static uint32_t crc32(const uint8_t *d, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *d++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

/* ------------------------------------------------------------ zapis flasha z RAM */
/* Funkcja dziala z RAM (sekcja .data), bo w trakcie kasuje kod, z ktorego
 * normalnie wykonuje sie program. Nie wola nic z flasha, sama karmi WDT. */
__attribute__((section(".data.ramfunc"), noinline, long_call, used))
static void flash_and_reset(const uint32_t *src, uint32_t words, uint32_t gpr2)
{
    __asm volatile ("cpsid i" ::: "memory");
    uint32_t end_a = APP_BASE + words * 4u;
    for (uint32_t a = APP_BASE; a < end_a; a += 4096u) {
        NRF_NVMC->CONFIG = 2u;
        while (!NRF_NVMC->READY) { }
        NRF_NVMC->ERASEPAGE = a;
        while (!NRF_NVMC->READY) { for (int i = 0; i < 8; i++) NRF_WDT->RR[i] = 0x6E524635u; }
    }
    NRF_NVMC->CONFIG = 1u;
    while (!NRF_NVMC->READY) { }
    for (uint32_t i = 0; i < words; i++) {
        *(volatile uint32_t *)(APP_BASE + 4u * i) = src[i];
        while (!NRF_NVMC->READY) { }
        if ((i & 1023u) == 0) for (int k = 0; k < 8; k++) NRF_WDT->RR[k] = 0x6E524635u;
    }
    NRF_NVMC->CONFIG = 0u;
    while (!NRF_NVMC->READY) { }
    NRF_POWER->GPREGRET2 = gpr2;                           /* bootloader: pomin CRC aplikacji (+ BG_RADIO) */
    __asm volatile ("dsb" ::: "memory");
    *(volatile uint32_t *)0xE000ED0Cu = 0x05FA0004u;   /* SYSRESETREQ */
    for (;;) { }
}

/* Po bledzie odbioru wyrzucamy resztki obrazu, zeby nie trafily do parsera polecen. */
static void rx_drain(void)
{
    uint32_t t0 = rox_millis();
    while (rox_millis() - t0 < 500) { tud_task(); tud_cdc_read_flush(); rox_wdt_feed(); }
}

/* ------------------------------------------------------------ bank programu */
static bool obraz_wektory_ok(const uint8_t *b, uint32_t n)   /* MSP w RAM, Reset w obrazie */
{
    uint32_t msp = ((const uint32_t *)b)[0], rst = ((const uint32_t *)b)[1];
    return msp >= 0x20000000u && msp <= 0x20040000u && rst >= APP_BASE && rst < APP_BASE + n && (rst & 1u);
}

/* Nastepny blok z pierscienia do flash przez pamiec.c (z radiem: SoftDevice, bez radia: NVMC; jedna kolejka z zapisem danych) */
static bool bank_pisz(void)
{
    static uint32_t w_toku;
    const uint8_t *d;
    if (!pamiec_wolna()) return false;
    if (w_toku) {                        /* poprzedni blok skonczony; nieudany (radio nie mialo przerwy) idzie jeszcze raz */
        w_toku = 0;
        uint32_t k = obraz_blok(&ob, &d);
        if (k && !memcmp((const void *)(ob_od + ob.zap), d, k)) obraz_zapisane(&ob, k);
    }
    uint32_t n = obraz_blok(&ob, &d), a = ob_od + ob.zap;
    if (!n) return false;
    pamiec_zapisz_str(a & ~(OBRAZ_STRONA - 1u), (const uint32_t *)(const void *)d, (int)(n / 4u), (int)(a % OBRAZ_STRONA / 4u), false);
    w_toku = n;
    return true;
}
/* Tylko bez radia: wszystko, co jest w pierscieniu, od razu */
static void bank_pisz_teraz(void)
{
    for (int i = 0; i < 64; i++) {       /* pierscien to 16 blokow; limit, zeby uszkodzona strona nie zatrzymala programu */
        pamiec_wymus(); rox_wdt_feed();
        if (!bank_pisz()) return;
    }
}
static void bank_kasuj(uint32_t n)       /* bez radia; strona ok. 85 ms, czyste pomija */
{
    pamiec_wymus();
    for (uint32_t p = 0; p < n; p += OBRAZ_STRONA) {
        rox_wdt_feed();
        if (!obraz_strona_czysta(BANK + p)) pamiec_kasuj_teraz(BANK_OD + p);
    }
}
/* Po wgraniu w banku zostaje kopia programu. Przy wlaczonym radiu kasowanie sie nie udaje (ANT slucha stale), wiec sprzatamy
 * po starcie, zanim ruszy radio: jedna strona na 30 ms, zeby licznik w tym czasie dzialal. */
static void bank_sprzataj(void)
{
    static uint32_t p, t;
    if (bank_czysty || radio_on || img_rx || ob.aktywny || ob_wgraj_t || !pamiec_wolna()) return;
    uint32_t now = rox_millis();
    if (now < 1500 || now - t < 30) return;
    while (p < BANK_N && obraz_strona_czysta(BANK + p)) p += OBRAZ_STRONA;
    if (p >= BANK_N) { bank_czysty = true; p = 0; return; }
    pamiec_kasuj_teraz(BANK_OD + p);
    t = rox_millis();
}

/* Przy wgrywaniu kablem radio musi stac do konca (radio_start w radio.c i samowlaczenie w main.c pytaja tutaj) */
bool konsola_wgrywa(void) { return img_rx && !img_audio; }

static void img_blad(void)               /* kabel: wgrywanie nieudane - stary program dziala dalej, radio wraca */
{
    img_rx = false; ob.aktywny = false; bank_czysty = false;
    if (img_radio) { img_radio = false; radio_start(); }
}

static void img_finish(void)
{
    if (img_audio) {                              /* nagranie 8 bit -> odtwarzanie przez piezo */
        img_rx = false; img_audio = false;
        uint32_t c = crc32(img, img_len);
        if (c != img_crc) { rx_drain(); outf("BLAD CRC licznik %08lX, PC %08lX\n", (unsigned long)c, (unsigned long)img_crc); end(); return; }
        rox_audio_play(img, img_len, glos_vol, (uint32_t)glos_top, (uint32_t)glos_rate);
        outf("CRC OK, gram %lu ms\n", (unsigned long)(img_len * 1000u / (uint32_t)glos_rate));
        end();
        return;
    }
    const uint8_t *b = (const uint8_t *)ob_od;
    int w = obraz_koniec(&ob, b, crc32);
    if (w) { img_blad(); rx_drain(); outf("BLAD CRC licznik %08lX, PC %08lX (%d)\n", (unsigned long)crc32(b, img_len), (unsigned long)img_crc, w); end(); return; }
    if (!obraz_wektory_ok(b, img_len)) {
        img_blad(); rx_drain(); outf("BLAD obraz: MSP %08lX Reset %08lX\n", (unsigned long)((const uint32_t *)b)[0], (unsigned long)((const uint32_t *)b)[1]); end(); return;
    }
    img_rx = false;
    outf("CRC OK %08lX, wgrywam %lu B i restart\n", (unsigned long)img_crc, (unsigned long)img_len);
    end();
    uint32_t t0 = rox_millis();
    while (rox_millis() - t0 < 300) { tud_task(); rox_wdt_feed(); }
    tud_disconnect();
    t0 = rox_millis();
    while (rox_millis() - t0 < 50) { rox_wdt_feed(); }
    flash_and_reset((const uint32_t *)ob_od, (img_len + 3u) / 4u, BL_GPREGRET2_SKIPCRC | BG_RADIO);
}

/* ------------------------------------------------------------ wgrywanie przez BLE */

void konsola_obraz_kawalek(const uint8_t *d, uint32_t n) { obraz_kawalek(&ob, d, n); }

static void bwgraj(int n, char **a)
{
    if (n >= 3) {
        uint32_t len = (uint32_t)strtoul(a[1], 0, 0), c = (uint32_t)strtoul(a[2], 0, 16);
        if (img_rx || ob_wgraj_t || len > BANK_N) { out("BLAD dlugosc\n"); return; }
        if (!pamiec_wolna()) { out("BLAD trwa zapis, sprobuj za chwile\n"); return; }
        ob.aktywny = false; bank_pisz();  /* domyka blok po przerwanym wgrywaniu */
        int32_t m = obraz_miejsce(BANK, BANK_N, len);
        if (m < 0) {                      /* np. po przerwanym wgrywaniu: kasowac mozna tylko bez radia */
            bank_sprz_t = (rox_millis() + 1000u) | 1u;
            out("CZYSZCZE bank, polacz sie za 15 s\n"); return;
        }
        if (!obraz_start(&ob, len, c)) { out("BLAD dlugosc\n"); return; }
        rox_audio_stop();                 /* nagranie lezy w tym samym buforze co pierscien */
        ob_od = BANK_OD + (uint32_t)m; bank_czysty = false;
        radio_tel_szybko(true);
        outf("OK czekam na %lu B (kawalki 0x31)\n", (unsigned long)len);
    } else if (n == 2 && !strcmp(a[1], "stan")) {
        outf("OK got=%lu len=%lu zle=%lu %s\n", (unsigned long)ob.got, (unsigned long)ob.len, (unsigned long)ob.zle,
             ob.aktywny ? "odbior" : "-");
    } else if (n == 2 && !strcmp(a[1], "koniec")) {
        int w = obraz_koniec(&ob, (const uint8_t *)ob_od, crc32);
        if (w == 1 || w == 2) radio_tel_szybko(false);
        if (w == 1) outf("BLAD niepelny %lu/%lu\n", (unsigned long)ob.got, (unsigned long)ob.len);
        else if (w == 3) outf("CZEKAJ zapis %lu/%lu\n", (unsigned long)ob.zap, (unsigned long)ob.len);
        else if (w == 2) out("BLAD CRC\n");
        else if (!obraz_wektory_ok((const uint8_t *)ob_od, ob.len)) out("BLAD obraz (wektory)\n");
        else {
            img_len = ob.len;
            outf("OK CRC %08lX, wgrywam %lu B za 1 s i restart\n", (unsigned long)ob.crc, (unsigned long)ob.len);
            ob_wgraj_t = rox_millis() + 1000u; if (!ob_wgraj_t) ob_wgraj_t = 1;
        }
    } else if (n == 2 && !strcmp(a[1], "stop")) { ob.aktywny = false; radio_tel_szybko(false); out("OK\n"); }
    else out("BLAD bwgraj DLUGOSC CRC | stan | koniec | stop\n");
}

static void bwgraj_poll(void)       /* w petli: zapis obrazu z BLE (radio trzeba zatrzymac, NVMC) */
{
    bank_pisz();
    bank_sprzataj();
    if (bank_sprz_t && (int32_t)(rox_millis() - bank_sprz_t) >= 0) {
        bank_sprz_t = 0;
        bool r = radio_on;
        radio_stop(); bank_kasuj(BANK_N); bank_czysty = true;
        if (r) radio_start();
    }
    if (!ob_wgraj_t || (int32_t)(rox_millis() - ob_wgraj_t) < 0) return;
    radio_stop();
    if (rox_usb_mounted()) { tud_disconnect(); uint32_t t0 = rox_millis(); while (rox_millis() - t0 < 50) rox_wdt_feed(); }
    flash_and_reset((const uint32_t *)ob_od, (img_len + 3u) / 4u, BL_GPREGRET2_SKIPCRC | BG_RADIO);
}

/* ------------------------------------------------------------ polecenia */
static uint8_t btn_mask(const char *s)
{
    if (!strcmp(s, "ok")) return ROX_BTN_OK;
    if (!strcmp(s, "back") || !strcmp(s, "wstecz")) return ROX_BTN_BACK;
    if (!strcmp(s, "plus") || !strcmp(s, "+") || !strcmp(s, "gora")) return ROX_BTN_UP;
    if (!strcmp(s, "minus") || !strcmp(s, "-") || !strcmp(s, "dol")) return ROX_BTN_DOWN;
    if (!strcmp(s, "power") || !strcmp(s, "zasilanie")) return ROX_BTN_POWER;
    return 0;
}

static const char POMOC[] =
    "stan | dane | ekran | zrzut | wersja\n"
    "bwgraj DLUGOSC CRC|stan|koniec|stop (+ zapisy 0x31 przez BLE) | crc ADR DLUGOSC  (bez kabla, rox --ble)\n"
    "funkcje | krz | krz nowy|poziom WYB ID,ID NAZWA|start N|zestaw A|B|C|zapisz|domyslne  (krzyzowka z telefonu)\n"
    "klik ok|back|plus|minus|power [ms]   (power >3000 ms = wylaczenie!)\n"
    "jasnosc 0-100|auto|przes -40..50 | podswietlenie 0|1 | led r g b (0-100) | dzwiek hz ms\n"
    "glos LEN CRC [GL] + dane  (nagranie 8 kHz 8 bit, wysyla glos.py)\n"
    "nuty HZ,MS,GLOSNOSC ... | nuty stop  (kolejka melodii; HZ 0 = pauza)\n"
    "gps 0|1 | pwmhz N (PWM diod+podswietlenia) | buzpin 0|1|z\n"
    "i2c skan | i2c czytaj ADR REJ N | i2c pisz ADR REJ WART   (hex)\n"
    "peek ADR [N] | poke ADR WART   (hex, rejestry/RAM)\n"
    "ui stary|60|40|znaki|czujniki  (wyglad ekranu; przycisk OK przelacza jazda <-> czujniki)\n"
    "stroj [NAZWA WARTOSC|domyslne]  (wszystkie nastawy dostrajajace, zapis w pamieci)\n"
    "akcel [zeruj|kasuj|prog MG|budz MG|dziennik]  (akcelerometr, alarm wypadku)\n"
    "trening  (stan i zapis treningu w toku)\n"
    "autowyl [S]  (samowylaczenie po S s bez ruchu i bez treningu, 0 = wyl.; po restarcie 300)\n"
    "hr start|stop|stan|log|logzeruj|czujnik N|ble 0/1  (tetno BLE/ANT, predkosc ANT)\n"
    "czujnik [tetno|predkosc|kadencja|moc|pilot ant|ble|auto]  (radio czujnika; bez argumentow: skad idzie dana)\n"
    "czujniki  (jedna linia na czujnik: radio, numer/adres, bateria)\n"
    "radar stan | radar test [N odl1 odl2 ...]  (samochody z radaru ANT+; test = 10 s symulacji aut na ekranie)\n"
    "czujniki moje|dowolne  (ANT+: tylko moje czujniki - domyslnie, albo pierwszy uslyszany - testy z symulatorem)\n"
    "ble skan | ble stan | ble polacz tetno|predkosc|kadencja|moc|pilot ADRES|-  (czujniki BLE: CSC 1816, moc 1818, tetno 180D)\n"
    "moc zeruj | moc autozero 0|1 | moc pozniej | moc wynik | moc stan  (zerowanie miernika mocy)\n"
    "bateria  (historia pomiaru baterii co 10 s z ostatniej godziny)\n"
    "ladowanie 0|auto  (0 = ladowarka wylaczona do testow; auto = decyduje program)\n"
    "restart | zimny (jak po zaniku zasilania, bootloader liczy CRC) | bootloader (ekran Firmware Update) | wylacz\n"
    "wgraj DLUGOSC CRC32hex  (potem surowy obraz .bin)\n"
    "wsk kolor 0|1|2|3 (kolory wskaznika krzyzowki) | baterie [siatka|lista] (widok ekranu Baterie)\n"
    "strefy [ftp W] [hrmax BPM]  (strefy mocy i tetna na ekranie Trening; zapisywane z ukladem krzyzowki)\n";

static void cmd(char *l)
{
    char *a[12] = {0};
    int n = 0;
    tx_stuck = false;
    rox_aktywnosc();               /* praca z PC przez konsole = licznik uzywany, nie wylaczac */
    /* krzyzowka - cala linia do krz_tekst (nazwa poziomu moze miec spacje, strtok by ja pocial) */
    if (!strcmp(l, "funkcje") || !strncmp(l, "krz ", 4) || !strcmp(l, "krz")) {
        char *b = kb;
        int k = rox_krz(l, b, KB_N);
        if (k > 0) wr(b, (uint32_t)k);
        end();
        return;
    }
    /* strtok_r zamiast strtok: strtok ciagnie malloc/abort (-4,7 kB) */
    char *sv;
    for (char *t = strtok_r(l, " \t", &sv); t && n < (int)(sizeof a / sizeof a[0]); t = strtok_r(NULL, " \t", &sv)) a[n++] = t;
    if (!n) { end(); return; }
    const char *c = a[0];

    if (!strcmp(c, "restart") || !strcmp(c, "zimny") || !strcmp(c, "bootloader") || !strcmp(c, "wylacz")) radio_stop();   /* POWER/NVMC wolne */
    if (!strcmp(c, "pomoc") || !strcmp(c, "help")) out(POMOC);
    else if (!strcmp(c, "czas")) {             /* zegar z komputera (UTC): czas 2026 12 15 7 30 0; rox.py wysyla sam */
        int v[6];
        for (int i = 0; i < 6; i++) v[i] = i + 1 < n ? atoi(a[i + 1]) : -1;
        out(rox_czas(v[0], v[1], v[2], v[3], v[4], v[5]) ? "ok\n" : "blad: czas ROK MIES DZIEN GODZ MIN SEK (UTC)\n");
    }
    else if (!strcmp(c, "dod")) {              /* dodatki i udawana jazda do testow */
        if (n >= 3 && !strcmp(a[1], "przewin")) outf("przewiniete %d s\n", rox_dod_przewin(atoi(a[2])));
        else if (n >= 3 && !strcmp(a[1], "pokaz")) out(rox_dod_pokaz(atoi(a[2])) ? "ok\n" : "blad: nieznana funkcja\n");
        else { dod_tekst(kb, KB_N, n, a); out(kb); }
    }
    else if (!strcmp(c, "dane")) { char b[200]; int k = rox_dane(b, sizeof b); if (k > 0) wr(b, (uint32_t)(k < (int)sizeof b ? k : (int)sizeof b - 1)); }
    else if (!strcmp(c, "strefy")) {   /* FTP i tetno maks. do stref (ekran Trening) */
        uint16_t ftp = strefy_ust.ftp, hr = strefy_ust.hr_max;   /* najpierw sprawdz wszystko */
        for (int i = 1; i < n; i += 2) {
            long v = i + 1 < n ? strtol(a[i + 1], NULL, 10) : -1;
            if (!strcmp(a[i], "ftp") && v >= 50 && v <= 600) ftp = (uint16_t)v;
            else if (!strcmp(a[i], "hrmax") && v >= 100 && v <= 230) hr = (uint16_t)v;
            else { outf("BLAD %s (ftp 50-600, hrmax 100-230)\n", a[i]); end(); return; }
        }
        strefy_ust.ftp = ftp; strefy_ust.hr_max = hr;
        if (n > 1) rox_strefy_zmiana();
        outf("OK ftp %u W, hrmax %u bpm\n", strefy_ust.ftp, strefy_ust.hr_max);
    }
    else if (!strcmp(c, "wsk") && n >= 3 && !strcmp(a[1], "kolor")) {   /* wybor kolorow na liczniku */
        int w = atoi(a[2]);
        if (w < 0 || w > 3) outf("BLAD wsk kolor 0|1|2|3\n"); else { rox_wsk_kolor(w); outf("OK wsk kolor %d\n", w); }
    }
    else if (!strcmp(c, "baterie")) {   /* widok ekranu Baterie (aplikacja telefonu) */
        if (n >= 2 && !strcmp(a[1], "lista")) rox_baterie_widok(1);
        else if (n >= 2 && !strcmp(a[1], "siatka")) rox_baterie_widok(0);
        else if (n >= 2) { outf("BLAD baterie siatka|lista\n"); end(); return; }
        outf("OK baterie %s\n", rox_baterie_widok_jaki() ? "lista" : "siatka");
    }
    else if (!strcmp(c, "wersja")) outf("%s, zbudowano %s %s\n", rox_fw_name, __DATE__, __TIME__);
    else if (!strcmp(c, "stan")) {
        char b[512];
        int k = rox_status(b, sizeof b);
        if (k < 0) k = 0;
        if (k > (int)sizeof b - 1) k = sizeof b - 1;
        wr(b, (uint32_t)k);
        k = rox_chg_status(b, sizeof b);           /* osobna linia ladowania (bufor wyzej jest prawie pelny) */
        if (k < 0) k = 0;
        if (k > (int)sizeof b - 1) k = sizeof b - 1;
        wr(b, (uint32_t)k);
        k = pamiec_stan(b, sizeof b);
        if (k > 0) wr(b, (uint32_t)(k < (int)sizeof b ? k : (int)sizeof b - 1));
        k = radio_pilot_status(b, sizeof b);       /* pilot Remote One (polaczenie, ostatnie zdarzenie, ramki) */
        if (k < 0) k = 0;
        if (k > (int)sizeof b - 1) k = sizeof b - 1;
        wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "ekran")) { for (int i = 0; i < 10; i++) outf("%d|%.16s|\n", i, shown[i]); }
    else if (!strcmp(c, "zrzut")) {
        outf("ZRZUT %u %u %u\n", (unsigned)LCD_WIDTH, (unsigned)LCD_HEIGHT, (unsigned)sizeof(rox_fb));
        wr((const char *)rox_fb, sizeof(rox_fb));
        out("\n");
    }
    else if (!strcmp(c, "klik") && n >= 2) {
        uint8_t m = 0;
        char *sv2;
        for (char *p = strtok_r(a[1], "+,", &sv2); p; p = strtok_r(NULL, "+,", &sv2)) m |= btn_mask(p);
        if (!strcmp(a[1], "+")) m = ROX_BTN_UP;
        uint32_t ms = n >= 3 ? (uint32_t)atoi(a[2]) : 120u;
        if (!m) out("BLAD nieznany przycisk\n"); else { rox_press(m, ms); outf("wcisniete %u ms\n", (unsigned)ms); }
    }
    else if (!strcmp(c, "jasnosc") && n >= 3 && !strcmp(a[1], "przes")) rox_jas_przes(atoi(a[2]));
    else if (!strcmp(c, "jasnosc") && n >= 2) rox_backlight(!strcmp(a[1], "auto") ? -1 : atoi(a[1]));
    else if (!strcmp(c, "bateria")) {          /* historia pomiaru baterii co 10 s (najstarszy pierwszy) */
        int w, a, u, g;
        for (int k = 0; rox_bat_hist(k, &w, &a, &u, &g); k++) outf("-%ds adc=%d mv=%d usb=%d chg=%d\n", w, a, a * 4500 / 4095, u, g);
    }
    else if (!strcmp(c, "ladowanie") && n >= 2) rox_chg_wymus(strcmp(a[1], "0") != 0);   /* "1" = auto; fast na sile celowo brak */
    else if (!strcmp(c, "podswietlenie") && n >= 2) rox_backlight_en(atoi(a[1]) != 0);
    else if (!strcmp(c, "led") && n >= 4) rox_led(atoi(a[1]), atoi(a[2]), atoi(a[3]));
    else if (!strcmp(c, "dzwiek") && n >= 3) {
        int ms = atoi(a[2]);
        rox_beep((uint32_t)atoi(a[1]), (uint32_t)(ms < 1 ? 1 : ms > 10000 ? 10000 : ms));
    }
    else if (!strcmp(c, "nuty")) {            /* nuty HZ,MS,GL ... (do 5 na linie) | nuty stop; odpowiada wolnym miejscem */
        if (n >= 2 && !strcmp(a[1], "stop")) rox_nuty_stop();
        else for (int i = 1; i < n; i++) {
            char *sv3; char *h = strtok_r(a[i], ",", &sv3), *m = strtok_r(NULL, ",", &sv3), *v = strtok_r(NULL, ",", &sv3);
            if (h && m) rox_nuty_dodaj((uint32_t)atoi(h), (uint32_t)atoi(m), v ? (uint32_t)atoi(v) : 100u);
        }
        outf("%d\n", rox_nuty_wolne());
    }
    else if (!strcmp(c, "gps") && n >= 2) rox_gps_power(atoi(a[1]) != 0);
    else if (!strcmp(c, "pmtk") && n >= 2) outf(rox_gps_send(a[1]) ? "OK\n" : "BLAD wysylania\n");
    else if (!strcmp(c, "pwmhz") && n >= 2) rox_pwm0_hz((uint32_t)atoi(a[1]));
    else if (!strcmp(c, "buzpin") && n >= 2) rox_buzzer_pin(a[1][0] == 'z' ? 2 : atoi(a[1]));
    else if (!strcmp(c, "i2c") && n >= 2) {
        if (!strcmp(a[1], "skan")) {
            for (int ad = 8; ad < 0x78; ad++) { uint8_t v; if (rox_i2c((uint8_t)ad, 0, 0, &v, 1)) outf("0x%02X ", ad); }
            out("\n");
        } else if (!strcmp(a[1], "czytaj") && n >= 5) {
            uint8_t r = (uint8_t)strtoul(a[3], 0, 16), b[32];
            uint32_t k = (uint32_t)strtoul(a[4], 0, 0); if (k > 32) k = 32;
            if (rox_i2c((uint8_t)strtoul(a[2], 0, 16), &r, 1, b, k)) { for (uint32_t i = 0; i < k; i++) outf("%02X ", b[i]); out("\n"); }
            else out("BLAD NACK\n");
        } else if (!strcmp(a[1], "pisz") && n >= 5) {
            uint8_t b[2] = {(uint8_t)strtoul(a[3], 0, 16), (uint8_t)strtoul(a[4], 0, 16)};
            out(rox_i2c((uint8_t)strtoul(a[2], 0, 16), b, 2, 0, 0) ? "OK\n" : "BLAD NACK\n");
        } else out("BLAD i2c\n");
    }
    else if (!strcmp(c, "peek") && n >= 2) {
        uint32_t ad = (uint32_t)strtoul(a[1], 0, 16) & ~3u, k = n >= 3 ? (uint32_t)strtoul(a[2], 0, 0) : 1u;
        if (k > 64) k = 64;
        /* tylko istniejaca pamiec: inaczej HardFault -> WDT -> ekran Firmware Update */
        bool okr = (ad + 4 * k <= 0x00100000u) || (ad >= 0x10000000u && ad + 4 * k <= 0x10001000u) ||
                   (ad >= 0x20000000u && ad + 4 * k <= 0x20040000u) || (ad >= 0x40000000u && ad + 4 * k <= 0x50001000u) ||
                   (ad >= 0xE000E000u && ad + 4 * k <= 0xE000F000u);
        if (!okr) { out("BLAD adres poza pamiecia\n"); end(); return; }
        for (uint32_t i = 0; i < k; i++) outf("%08lX: %08lX\n", (unsigned long)(ad + 4 * i), (unsigned long)*(volatile uint32_t *)(ad + 4 * i));
    }
    else if (!strcmp(c, "poke") && n >= 3) {
        uint32_t ad = (uint32_t)strtoul(a[1], 0, 16) & ~3u;
        if (ad >= 0x4001E000u && ad < 0x4001F000u) out("BLAD NVMC zablokowany\n");   /* flash tylko przez "wgraj" */
        else if (radio_on && ad >= 0x40000000u && ad < 0x40002000u) out("BLAD POWER/CLOCK/RADIO trzyma SoftDevice\n");
        else if (!((ad >= 0x20000000u && ad < 0x20040000u) || (ad >= 0x40000000u && ad < 0x50001000u) || (ad >= 0xE000E000u && ad < 0xE000F000u)))
            out("BLAD adres\n");
        else { *(volatile uint32_t *)ad = (uint32_t)strtoul(a[2], 0, 16); out("OK\n"); }
    }
    else if (!strcmp(c, "restart")) {
        rox_zapisy_domknij();                  /* restart czeka na zapis nastaw i listy czujnikow (radio_stop juz wywolane wyzej) */
        out("restart\n"); end();
        uint32_t t0 = rox_millis(); while (rox_millis() - t0 < 100) tud_task();
        NRF_POWER->GPREGRET2 = BL_GPREGRET2_SKIPCRC;
        NVIC_SystemReset();
    }
    else if (!strcmp(c, "zimny")) {
        /* symulacja startu po zaniku zasilania - bootloader widzi GPREGRET/GPREGRET2 = 0, wiec liczy CRC
         * (RESETREAS bedzie SREQ, nie OFF; bootloader sprawdza tylko bit OFF i GPREGRET2). */
        rox_zapisy_domknij();
        out("zimny start: GPREGRET/GPREGRET2 = 0, bootloader liczy CRC (nie przetrwa = ekran Firmware Update)\n"); end();
        uint32_t t0 = rox_millis(); while (rox_millis() - t0 < 100) tud_task();
        NRF_POWER->GPREGRET = 0;
        NRF_POWER->GPREGRET2 = 0;
        NVIC_SystemReset();
    }
    else if (!strcmp(c, "bootloader")) {
        rox_zapisy_domknij();
        out("bootloader: tryb aktualizacji (wyjscie BACK)\n"); end();
        uint32_t t0 = rox_millis(); while (rox_millis() - t0 < 100) tud_task();
        NRF_POWER->GPREGRET = BL_GPREGRET_DFU;
        NVIC_SystemReset();
    }
    else if (!strcmp(c, "trening")) {
        char b[200]; rox_tren(b, sizeof b); out(b);
    }
    else if (!strcmp(c, "stroj")) {   /* wszystkie nastawy w jednym miejscu */
        char *b = kb;   /* 1800 ucinalo koniec, 3000 nie miescilo sie w RAM - przy nowych nastawach skracac opisy; 27 nastaw = 2275 znakow (test_strojenie pilnuje limitu) */
        rox_stroj(b, KB_N, n >= 2 ? a[1] : 0, n >= 3 ? a[2] : 0);
        out(b);
    }
    else if (!strcmp(c, "autowyl")) {
        char b[120];
        int w = n >= 2 ? atoi(a[1]) : -1;
        if (n >= 2 && (w < 0 || w > 86400)) outf("BLAD autowyl 0..86400\n");
        else { rox_autowyl(b, sizeof b, w); out(b); }
    }
    else if (!strcmp(c, "akcel")) {
        char b[600];
        rox_akcel(b, sizeof b, n >= 2 ? a[1] : 0, n >= 3 ? atoi(a[2]) : 0);
        out(b);
    }
    else if (!strcmp(c, "ui") && n >= 2) {
        rox_ui(!strcmp(a[1], "60") ? 1 : !strcmp(a[1], "40") ? 2 : !strcmp(a[1], "znaki") ? 3 : !strcmp(a[1], "czujniki") ? 4 : 0);
        out("OK\n");
    }
    else if (!strcmp(c, "hr") && n >= 2) {
        if (!strcmp(a[1], "start")) { uint32_t e = radio_start(); if (e) outf("BLAD radio 0x%lX\n", (unsigned long)e); }
        else if (!strcmp(a[1], "stop")) radio_stop();
        else if (!strcmp(a[1], "czujnik") && n >= 3) radio_spd_select((uint16_t)atoi(a[2]));
        else if (!strcmp(a[1], "logzeruj")) radio_spd_log_clear();
        else if (!strcmp(a[1], "ble") && n >= 3) radio_ble_enable(atoi(a[2]) != 0);
        else if (!strcmp(a[1], "log")) {
            char b[48]; int k2;
            outf("LOG ms czas_obrotu obroty pokazana bajt0 (bledy_odbioru_ant=%lu teraz=%lu)\n",
                 (unsigned long)radio_ant_fails(), (unsigned long)rox_millis());
            for (int i = 0; (k2 = radio_spd_log(b, sizeof b, i)) > 0; i++) wr(b, (uint32_t)k2);
            end(); return;
        }
        char *b = kb; int k = radio_status(b, KB_N);   /* static: stos programu ma 8 kB */
        if (k > (int)KB_N - 1) k = KB_N - 1;
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "czujnik")) {          /* wybor radia: czujnik tetno|predkosc|kadencja|moc ant|ble|auto */
        char *b = kb; int k = radio_czujnik_cmd(b, KB_N, n - 1, a + 1);
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "radar") && n >= 2 && !strcmp(a[1], "test")) {   /* radar test [N odl1 odl2 ...]: 10 s symulacji */
        uint16_t d[RADAR_MAX]; static const uint16_t def[2] = { 90, 45 };
        unsigned cnt = n >= 3 ? (unsigned)atoi(a[2]) : 2;
        if (cnt > RADAR_MAX) cnt = RADAR_MAX;
        for (unsigned i = 0; i < cnt; i++) d[i] = ((unsigned)n >= 4 + i) ? (uint16_t)atoi(a[3 + i]) : (cnt == 2 && n < 4 ? def[i] : (uint16_t)(30 + 25 * i));
        radar_sim(cnt, d);
        outf("radar test: %u aut przez %u s\n", cnt, (unsigned)(RADAR_SIM_MS / 1000));
    }
    else if (!strcmp(c, "radar")) {            /* radar stan */
        char *b = kb; int k = radar_ant_status(b, KB_N);
        if (k > (int)KB_N - 1) k = KB_N - 1;
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "lista")) {            /* to samo, co ekran Menu > Czujniki; "lista skan" = skan na 15 s bez ekranu */
        if (n >= 2 && !strcmp(a[1], "skan")) { radio_lista_skan(15000); outf("skan 15 s - potem: lista\n"); }
        else { char *b = kb; int k = radio_lista_tekst(b, KB_N); if (k > 0) wr(b, (uint32_t)k); }
    }
    else if (!strcmp(c, "czujniki") && n >= 2) {   /* moje (domyslnie) | dowolne (testy z symulatorem) */
        if (!strcmp(a[1], "moje") || !strcmp(a[1], "dowolne")) {
            radio_ant_moje(!strcmp(a[1], "moje"));
            outf("OK czujniki %s%s\n", a[1], radio_on ? " - zadziala po: rox hr stop; rox hr start" : "");
        } else outf("BLAD czujniki moje|dowolne\n");
    }
    else if (!strcmp(c, "czujniki")) {         /* jedna linia na czujnik: radio, numer/adres, bateria */
        char *b = kb;
        int k = radio_on ? radio_czujniki(b, KB_N) : snprintf(b, KB_N, "radio wylaczone (hr start)\n");
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "ble")) {              /* czujniki BLE: skan | stan | polacz CZUJNIK ADRES */
        char *b = kb; int k = radio_ble_cmd(b, KB_N, n - 1, a + 1);
        if (k > (int)KB_N - 1) k = KB_N - 1;
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "moc")) {              /* zerowanie miernika mocy: zeruj | autozero 0|1 | pozniej | wynik | stan */
        char b[1024]; int k = radio_pcal_cmd(b, sizeof b, n >= 2 ? a[1] : "stan", n >= 3 ? atoi(a[2]) : -1);
        if (k > 0) wr(b, (uint32_t)k);
    }
    else if (!strcmp(c, "wylacz")) { out("wylaczam (budzi tylko przycisk zasilania)\n"); end(); rox_power_off(); }
    else if (!strcmp(c, "glos") && n >= 3) {     /* glos DLUGOSC CRC [GLOSNOSC] + bajty 8 kHz u8 */
        img_len = (uint32_t)strtoul(a[1], 0, 0);
        img_crc = (uint32_t)strtoul(a[2], 0, 16);
        glos_vol = n >= 4 ? atoi(a[3]) : 100;
        glos_top = n >= 5 ? atoi(a[4]) : 250;
        glos_rate = n >= 6 ? atoi(a[5]) : 8000;
        if (img_len < 1 || img_len > sizeof img || ob.aktywny) { out("BLAD dlugosc\n"); end(); return; }
        rox_audio_stop();
        img_got = 0; img_rx = true; img_audio = true; img_t0 = rox_millis();
        out("GOTOWY\n"); tud_cdc_write_flush();
        return;
    }
    else if (!strcmp(c, "wgraj") && n >= 3) {
        img_len = (uint32_t)strtoul(a[1], 0, 0);
        img_crc = (uint32_t)strtoul(a[2], 0, 16);
        if (img_len < 256 || img_len > BANK_N || ob_wgraj_t) { out("BLAD dlugosc\n"); end(); return; }
        rox_audio_stop();                        /* nagranie lezy w tym samym buforze co pierscien */
        img_radio = radio_on; radio_stop();      /* bez radia flash pisze sie wprost i od razu */
        ob.aktywny = false; pamiec_wymus(); bank_pisz();   /* resztka przerwanego wgrywania przez BLE */
        int32_t m = obraz_miejsce(BANK, BANK_N, img_len);
        if (m < 0) { bank_kasuj((img_len + OBRAZ_STRONA - 1u) & ~(OBRAZ_STRONA - 1u)); m = 0; }   /* do 7 s, WDT karmiony */
        ob_od = BANK_OD + (uint32_t)m; bank_czysty = false;
        obraz_start(&ob, img_len, img_crc);
        img_got = 0; img_rx = true; img_audio = false; img_t0 = rox_millis();
        out("GOTOWY\n"); tud_cdc_write_flush();
        return;                                  /* bez "." - dalej leci obraz */
    }
    else if (!strcmp(c, "bwgraj")) bwgraj(n, a);                     /* wgrywanie przez BLE */
    else if (!strcmp(c, "crc") && n >= 3) {                           /* CRC-32 pamieci (utrwal przez BLE) */
        uint32_t ad = (uint32_t)strtoul(a[1], 0, 16), ln = (uint32_t)strtoul(a[2], 0, 0);
        if (ad < APP_BASE || ad + ln > 0x100000u) out("BLAD zakres\n");
        else outf("%08lX\n", (unsigned long)crc32((const uint8_t *)ad, ln));
    }
    else { out("BLAD nieznane polecenie (pomoc)\n"); }
    end();
}

/* ------------------------------------------------------------ konsola przez BLE */
/* Wykonuje jedna linie polecenia z aplikacji telefonu i zwraca dlugosc odpowiedzi
 * w b (z koncowa linia "."). "wgraj" i "glos" zostaja tylko na USB, bo po nich
 * leca surowe dane portem, ktorych przez BLE nie ma. */
int konsola_ble(const char *l, uint32_t n, char *b, uint32_t max)
{
    char t[sizeof line];
    if (n > sizeof t - 1) n = sizeof t - 1;
    memcpy(t, l, n); t[n] = 0;
    for (uint32_t i = 0; i < n; i++) if (t[i] == '\r' || t[i] == '\n') t[i] = 0;
    ble_out = b; ble_max = max; ble_len = 0;
    if (!strncmp(t, "wgraj", 5) || !strncmp(t, "glos", 4)) { out("BLAD tylko przez USB\n"); end(); }
    else cmd(t);
    ble_out = 0;
    return (int)ble_len;
}

/* ------------------------------------------------------------ petla */
static void konsola_power_poll(void)
{
    /* Zdarzenia VBUS odpytywane zamiast przerwania POWER_CLOCK (tam nic innego nie trzeba). */
    /* Decyzja z biezacego USBREGSTATUS, nie z samych flag zdarzen: przy
     * drgajacym styku mogly czekac wszystkie trzy naraz, a READY po REMOVED
     * czekaloby w dcd_nrf5x.c w nieskonczonosc. */
    if (radio_on) return;                  /* przy SoftDevice zdarzenia USB przychodza z sd_evt_get (radio.c) */
    if (!(NRF_POWER->EVENTS_USBDETECTED | NRF_POWER->EVENTS_USBREMOVED | NRF_POWER->EVENTS_USBPWRRDY)) return;
    NRF_POWER->EVENTS_USBDETECTED = 0;
    NRF_POWER->EVENTS_USBREMOVED = 0;
    NRF_POWER->EVENTS_USBPWRRDY = 0;
    uint32_t st = NRF_POWER->USBREGSTATUS;
    if (!(st & POWER_USBREGSTATUS_VBUSDETECT_Msk)) {
        tusb_hal_nrf_power_event(1);
        rox_hfclk_start();                 /* TinyUSB zatrzymuje kwarc HF, a GPS/UART go potrzebuje */
        return;
    }
    tusb_hal_nrf_power_event(0);
    if ((st & POWER_USBREGSTATUS_OUTPUTRDY_Msk) && NRF_USBD->ENABLE) tusb_hal_nrf_power_event(2);
}

void konsola_init(void)
{
    /* Czysty stan USBD: sterownik TinyUSB czeka na zdarzenie READY tylko wtedy,
     * gdy sam wlaczy peryferium - wlaczone wczesniej (np. przez bootloader)
     * zawiesiloby petle w tusb_hal_nrf_power_event. */
    NRF_USBD->USBPULLUP = 0;
    NRF_USBD->ENABLE = 0;
    NRF_POWER->EVENTS_USBDETECTED = 0;
    NRF_POWER->EVENTS_USBREMOVED = 0;
    NRF_POWER->EVENTS_USBPWRRDY = 0;
    NVIC_SetPriority(USBD_IRQn, 6);      /* SoftDevice zabrania priorytetow 0, 1, 4 */
    tud_init(0);
    uint32_t st = NRF_POWER->USBREGSTATUS;
    if (st & POWER_USBREGSTATUS_VBUSDETECT_Msk) tusb_hal_nrf_power_event(0);
    if (st & POWER_USBREGSTATUS_OUTPUTRDY_Msk) tusb_hal_nrf_power_event(2);
}

void konsola_task(void)
{
    konsola_power_poll();
    bwgraj_poll();
    tud_task();
    if (img_rx && rox_millis() - img_t0 > 20000) { if (img_audio) { img_rx = false; img_audio = false; } else img_blad(); rx_drain(); out("BLAD czas odbioru obrazu\n"); end(); }
    while (tud_cdc_available()) {
        if (img_rx) {
            if (img_audio) img_got += tud_cdc_read(img + img_got, img_len - img_got);
            else {
                uint8_t d[256];
                uint32_t k = obraz_wolne(&ob);       /* ile na pewno wejdzie - bajty z portu nie moga przepasc */
                k = tud_cdc_read(d, k < sizeof d ? k : sizeof d);
                img_got += obraz_bajty(&ob, d, k);
                bank_pisz_teraz();
            }
            if (img_got >= img_len) img_finish();
            continue;
        }
        char ch;
        if (tud_cdc_read(&ch, 1) != 1) break;
        if (ch == '\r') continue;
        if (ch == '\n') { line[line_n] = 0; line_n = 0; cmd(line); continue; }
        if (line_n < (int)sizeof(line) - 1) line[line_n++] = ch;
    }
}

static bool mounted_once;
bool rox_usb_mounted(void) { return mounted_once; }
void tud_mount_cb(void) { mounted_once = true; }

uint32_t tusb_time_millis_api(void) { return rox_millis(); }
void USBD_IRQHandler(void) { tud_int_handler(0); }
