/*
 * ROX WEDM - wlasny firmware dla Sigma ROX 11.1 EVO (nRF52840).
 *
 * Moduly: main.c (sprzet, ekran, czujniki, GPS, petla), konsola.c (USB CDC:
 * polecenia, zrzuty, wgrywanie), radio.c (SoftDevice S340: BLE + ANT+),
 * ant_spd.c (dekoder predkosci, testowany na PC).
 *
 * Zasady bezpieczenstwa (dlaczego tak):
 *  - flash zapisuje tylko "wgraj" (konsola.c, z RAM) - dane fabryczne na QSPI
 *    i SPI 16 MB nietkniete do czasu ich kopii;
 *  - przerwania: tylko USBD, lancuchem MBR -> SoftDevice -> 0x31000 (VTOR = 0);
 *    SoftDevice wlaczany poleceniem "hr start" (radio.c);
 *  - watchdog 7 s karmiony z petli; HardFault -> natychmiastowy restart;
 *  - okres probny po wgraniu: bez USB w 20 s restart bez 0xA9 -> bootloader
 *    wraca do paczki z dysku;
 *  - ladowanie baterii: ladowanie.c, co 1 s po pomiarze ADC; przed SYSTEMOFF i w HardFault
 *    oba piny ladowarki na 0 (rejestry GPIO przezywaja SYSTEMOFF, a firmware nie pilnowalby temperatury).
 * Piny: firmware/board/rox11_board.h.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "nrf.h"
#include "rox11_board.h"
#include "font8x16.h"
#include "rox.h"
#include "tel.h"
#include "czas.h"
#include "nrf_soc.h"
#include "rox_fonts.h"
#include "akcel.h"
#include "autowyl.h"
#include "strojenie.h"
#include "ant_spd.h"
#include "tren_zap.h"
#include "jasnosc.h"
#include "ladowanie.h"
#include "nav.h"
#include "krzyz.h"
#include "krz_tekst.h"
#include "krz_zapis.h"
#include "pamiec.h"
#include "funkcje.h"
#include "staty.h"
#include "fun_wyglad.h"
#include "strefy.h"
#include "wskaznik.h"
#include "czujnik.h"   /* CZJ_* dla ekranu Baterie */
#include "radar_ant.h"
#include "ikona.h"
#include "lista_czuj.h"
#include "lista_rys.h"
#include "ikony.h"
#include "dodatki.h"
#include "rys.h"
#include "dod_rower.h"
#include "ant_pwr_cal.h"
#include "bootguard.h"

#ifdef BEZ_ANT
#define FW_NAME "ROX WEDM v0.73 BLE"
#else
#define FW_NAME "ROX WEDM v0.73"
#endif
const char rox_fw_name[] = FW_NAME;

/* ------------------------------------------------------------------ GPIO */
static NRF_GPIO_Type *port_of(uint32_t pin) { return (pin >> 5) ? NRF_P1 : NRF_P0; }
static void pin_set(uint32_t p) { port_of(p)->OUTSET = 1u << (p & 31); }
static void pin_clr(uint32_t p) { port_of(p)->OUTCLR = 1u << (p & 31); }
static void pin_write(uint32_t p, bool v) { if (v) pin_set(p); else pin_clr(p); }
static bool pin_read(uint32_t p) { return (port_of(p)->IN >> (p & 31)) & 1u; }
/* wyjscie: DIR=1, INPUT=disconnect; drive_h -> H0H1 (0x303) */
static void pin_out(uint32_t p, bool level, bool drive_h)
{
    pin_write(p, level);
    port_of(p)->PIN_CNF[p & 31] = 1u | (1u << 1) | ((drive_h ? 3u : 0u) << 8);
}
/* wejscie: pull 0 = brak, 1 = w dol, 3 = w gore */
static void pin_in(uint32_t p, uint32_t pull)
{
    port_of(p)->PIN_CNF[p & 31] = (pull << 2);
}

/* ------------------------------------------------------------------ czas */
static void timer_init(void)
{
    NRF_TIMER1->TASKS_STOP = 1;
    NRF_TIMER1->MODE = 0;
    NRF_TIMER1->BITMODE = 3;          /* 32 bit */
    NRF_TIMER1->PRESCALER = 4;        /* 1 MHz */
    NRF_TIMER1->TASKS_CLEAR = 1;
    NRF_TIMER1->TASKS_START = 1;
}
static uint32_t micros(void) { NRF_TIMER1->TASKS_CAPTURE[0] = 1; return NRF_TIMER1->CC[0]; }
static uint32_t ms_acc, us_last, us_rem;
static uint32_t millis(void)
{
    uint32_t now = micros();
    us_rem += now - us_last;
    us_last = now;
    ms_acc += us_rem / 1000u;
    us_rem %= 1000u;
    return ms_acc;
}

/* ------------------------------------------------------------------ WDT */
static void wdt_feed(void)
{
    for (int i = 0; i < 8; i++) NRF_WDT->RR[i] = WDT_RR_RR_Reload;
}
static void wdt_init(void)
{
    /* Jesli bootloader juz go uruchomil, konfiguracji nie da sie zmienic -
     * wtedy tylko karmimy wszystkie rejestry RR. */
    if (!(NRF_WDT->RUNSTATUS & 1u)) {
        NRF_WDT->CONFIG = 1u;                     /* biegnie w uspieniu, stoi przy debugu */
        NRF_WDT->CRV = (WDT_TIMEOUT_MS * 32768u) / 1000u;
        NRF_WDT->RREN = 1u;
        NRF_WDT->TASKS_START = 1;
    }
    wdt_feed();
}
static void delay_ms(uint32_t ms)
{
    uint32_t t0 = millis();
    while (millis() - t0 < ms) wdt_feed();
}

/* ------------------------------------------------------------------ zegar */
static void hfclk_start(void)
{
    NRF_CLOCK->EVENTS_HFCLKSTARTED = 0;
    NRF_CLOCK->TASKS_HFCLKSTART = 1;
    uint32_t t = 0;
    while (!NRF_CLOCK->EVENTS_HFCLKSTARTED && ++t < 2000000u) { }
}

/* ------------------------------------------------------------------ LCD */
/* Panel ma kolejnosc BGR (zdjecie kamera: 0xFFE0 wyszedl blekitny),
 * wiec czerwony i niebieski zamienione tu, a init LCD zostaje bez zmian. */
#define BGR(r5, g6, b5) (uint16_t)(((b5) << 11) | ((g6) << 5) | (r5))
#define C_BLACK  BGR(0, 0, 0)
#define C_WHITE  BGR(31, 63, 31)
#define C_YELLOW BGR(31, 63, 0)
#define C_GREEN  BGR(0, 63, 0)
#define C_RED    BGR(31, 0, 0)
#define C_CYAN   BGR(0, 63, 31)
#define C_GRAY   BGR(16, 32, 16)

static uint8_t lcd_buf[24 * 48 * 2];   /* najwiekszy znak: skala 3 */
uint16_t rox_fb[LCD_HEIGHT][LCD_WIDTH];  /* kopia ekranu dla polecenia "zrzut" */

static void spim_tx(const uint8_t *d, uint32_t n)
{
    while (n) {
        uint32_t k = n > sizeof(lcd_buf) ? sizeof(lcd_buf) : n;
        const uint8_t *src = d;
        if ((uint32_t)d < 0x20000000u) { memcpy(lcd_buf, d, k); src = lcd_buf; } /* EasyDMA tylko z RAM */
        NRF_SPIM3->TXD.PTR = (uint32_t)src;
        NRF_SPIM3->TXD.MAXCNT = k;
        NRF_SPIM3->RXD.MAXCNT = 0;
        NRF_SPIM3->EVENTS_END = 0;
        NRF_SPIM3->TASKS_START = 1;
        uint32_t t = 0;
        while (!NRF_SPIM3->EVENTS_END && ++t < 100000u) { if ((t & 1023u) == 0) wdt_feed(); }
        d += k; n -= k;
    }
}
static void lcd_cmd(uint8_t c) { pin_clr(LCD_PIN_DC); spim_tx(&c, 1); }
static void lcd_dat(const uint8_t *d, uint32_t n) { pin_set(LCD_PIN_DC); spim_tx(d, n); }
static void lcd_cmdd(uint8_t c, const uint8_t *d, uint32_t n) { lcd_cmd(c); if (n) lcd_dat(d, n); }

static void spim_freq(uint32_t f)
{
    NRF_SPIM3->ENABLE = 0;
    NRF_SPIM3->FREQUENCY = f;
    NRF_SPIM3->ENABLE = 7;
}

static void lcd_wlacz(void)   /* DISPON po pierwszej klatce, potem podswietlenie (wolajacy) */
{
    pin_set(LCD_PIN_CS); lcd_cmd(0x29); pin_clr(LCD_PIN_CS);
    delay_ms(20);
}
static void lcd_init(void)
{
    /* Kolejnosc i bajty sprawdzone na liczniku, razem z
     * osobliwosciami (C2 wyslane dwa razy, 0x0E dopisane do C4) - z nimi ekran
     * dziala, wiec nie poprawiamy. Dluzsze opoznienia sa bezpieczne. */
    pin_out(LCD_PIN_DC, 0, true);
    pin_out(LCD_PIN_CS, 0, true);
    pin_out(LCD_PIN_SCK, 0, true);
    pin_out(LCD_PIN_MOSI, 0, true);
    pin_out(LCD_PIN_SS, 1, true);
    NRF_SPIM3->ENABLE = 0;
    NRF_SPIM3->PSEL.SCK = LCD_PIN_SCK;
    NRF_SPIM3->PSEL.MOSI = LCD_PIN_MOSI;
    NRF_SPIM3->PSEL.MISO = 0xFFFFFFFFu;
    NRF_SPIM3->PSEL.CSN = LCD_PIN_SS;
    NRF_SPIM3->CSNPOL = 0;
    NRF_SPIM3->CONFIG = 0;                 /* tryb 0, MSB */
    NRF_SPIM3->ORC = 0xFF;
    NRF_SPIM3->SHORTS = 0;
    NRF_SPIM3->INTENCLR = 0xFFFFFFFFu;
    spim_freq(SPIM_FREQUENCY_FREQUENCY_M2);

    pin_set(LCD_PIN_CS);
    lcd_cmd(0x01); delay_ms(150);
    lcd_cmd(0x11); delay_ms(255);
    static const uint8_t frm[] = {0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D};
    lcd_cmdd(0xB1, frm, 3);
    lcd_cmdd(0xB2, frm, 3);
    lcd_cmdd(0xB3, frm, 6);
    static const uint8_t b4[] = {0x07}, c0[] = {0xA2, 0x02, 0x84}, c1[] = {0xC5},
        c2a[] = {0x0A, 0x00}, c2b[] = {0x8A, 0x2A}, c4[] = {0x8A, 0xEE, 0x0E},
        m1[] = {0xC8}, cm[] = {0x05}, m2[] = {0xC0};
    lcd_cmdd(0xB4, b4, 1);
    lcd_cmdd(0xC0, c0, 3);
    lcd_cmdd(0xC1, c1, 1);
    lcd_cmdd(0xC2, c2a, 2);
    lcd_cmdd(0xC2, c2b, 2);
    lcd_cmdd(0xC4, c4, 3);
    lcd_cmd(0x20);
    lcd_cmdd(0x36, m1, 1);
    lcd_cmdd(0x3A, cm, 1);
    static const uint8_t e0[] = {0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D,
                                 0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10};
    static const uint8_t e1[] = {0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D,
                                 0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10};
    lcd_cmdd(0xE0, e0, 16);
    lcd_cmdd(0xE1, e1, 16);
    lcd_cmd(0x13); delay_ms(10);
    /* Przeciw bialemu ekranowi: DISPON (0x29) dopiero po zamalowaniu RAM ekranu na czarno - lcd_wlacz().
     * Wyswietlacz bez obrazu przy zapalonym podswietleniu swieci na bialo. */
    lcd_cmdd(0x36, m2, 1);
    pin_clr(LCD_PIN_CS);
    spim_freq(SPIM_FREQUENCY_FREQUENCY_M16);
}

static void lcd_window(int x, int y, int w, int h)
{
    uint8_t ca[4] = {0, (uint8_t)x, 0, (uint8_t)(x + w - 1)};
    uint8_t ra[4] = {0, (uint8_t)y, 0, (uint8_t)(y + h - 1)};
    lcd_cmdd(0x2A, ca, 4);
    lcd_cmdd(0x2B, ra, 4);
    lcd_cmd(0x2C);
    pin_set(LCD_PIN_DC);
}

static void lcd_fill(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    pin_set(LCD_PIN_CS);
    lcd_window(x, y, w, h);
    uint32_t px = (uint32_t)w * h, chunk = sizeof(lcd_buf) / 2;
    for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) rox_fb[yy][xx] = c;
    for (uint32_t i = 0; i < chunk; i++) { lcd_buf[2 * i] = c >> 8; lcd_buf[2 * i + 1] = c & 0xFF; }
    while (px) {
        uint32_t k = px > chunk ? chunk : px;
        spim_tx(lcd_buf, k * 2);
        px -= k;
    }
    pin_clr(LCD_PIN_CS);
}

static void lcd_char(int x, int y, char ch, uint16_t fg, uint16_t bg, int s)
{
    if (ch < 32 || ch > 126) ch = '?';
    const uint8_t *g = FONT8X16[ch - 32];
    int w = 8 * s, h = 16 * s, i = 0;
    for (int r = 0; r < h; r++) {
        uint8_t bits = g[r / s];
        for (int col = 0; col < w; col++) {
            uint16_t c = (bits & (0x80 >> (col / s))) ? fg : bg;
            if (y + r < LCD_HEIGHT && x + col < LCD_WIDTH) rox_fb[y + r][x + col] = c;
            lcd_buf[i++] = c >> 8;
            lcd_buf[i++] = c & 0xFF;
        }
    }
    pin_set(LCD_PIN_CS);
    lcd_window(x, y, w, h);
    spim_tx(lcd_buf, (uint32_t)i);
    pin_clr(LCD_PIN_CS);
}

/* Linie tekstu 16 znakow x 10 wierszy; rysujemy tylko zmienione. */
char shown[10][17];
static void text_row(int row, const char *s, uint16_t fg, uint16_t bg)
{
    char line[17];
    int n = (int)strlen(s);
    for (int i = 0; i < 16; i++) line[i] = i < n ? s[i] : ' ';
    line[16] = 0;
    for (int i = 0; i < 16; i++)
        if (line[i] != shown[row][i]) lcd_char(i * 8, row * 16, line[i], fg, bg, 1);
    memcpy(shown[row], line, 17);
}
static char shown_big[8];
static void text_big(const char *s)       /* wiersze 1-3, skala 3, 5 znakow */
{
    for (int i = 0; i < 5 && s[i]; i++)
        if (s[i] != shown_big[i]) { lcd_char(4 + i * 24, 16, s[i], C_WHITE, C_BLACK, 3); shown_big[i] = s[i]; }
}

/* ------------------------------------------------------------------ nowy ekran (czcionki z kafelkow) */
/* kroj z licznika 480x480 (firmware/czcionki, gen_rox.py),
 * rysowany do rox_fb i wysylany calym ekranem (40 kB SPI 16 MHz = ok. 20 ms).
 * Tryb wybiera polecenie "ui stary|60|40|znaki". */
static int ui_prev = 1;                   /* ekran jazdy, do ktorego wraca ekran Czujniki */
static int ui_mode = 1;                   /* domyslnie nowy ekran 60 px; 0 stary, 1 nowy 60 px, 2 nowy 40 px, 3 arkusz znakow */
static void fb_fill(int x, int y, int w, int h, uint16_t c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++)
        if (i >= 0 && i < LCD_WIDTH && j >= 0 && j < LCD_HEIGHT) rox_fb[j][i] = c;
}
static void lcd_push_fb(void)
{
    pin_set(LCD_PIN_CS);
    lcd_window(0, 0, LCD_WIDTH, LCD_HEIGHT);
    const uint16_t *p = &rox_fb[0][0];
    uint32_t px = LCD_WIDTH * LCD_HEIGHT, chunk = sizeof(lcd_buf) / 2;
    while (px) {
        uint32_t k = px > chunk ? chunk : px;
        for (uint32_t i = 0; i < k; i++) { lcd_buf[2 * i] = p[i] >> 8; lcd_buf[2 * i + 1] = p[i] & 0xFF; }
        spim_tx(lcd_buf, k * 2);
        p += k; px -= k;
    }
    pin_clr(LCD_PIN_CS);
}
static int fb_text(const uint8_t *f, int x, int base, const char *t, uint16_t c)
{
    return rf_draw(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, f, x, base, t, c);
}
static int fb_right(const uint8_t *f, int base, const char *t, uint16_t c)
{
    return fb_text(f, LCD_WIDTH - 4 - rf_width(f, t), base, t, c);
}

/* ------------------------------------------------------------------ PWM: LED + jasnosc */
/* piny odwrocone, DIV_128, top 1041 (ok. 120 Hz),
 * kanal 0-2 diody, kanal 3 jasnosc podswietlenia. 1041 = wylaczone. */
/* 25 kHz zamiast 120 Hz: przy 120 Hz podswietlenie
 * cicho brzeczalo - test przez USB (pwmhz/jasnosc),
 * na sluch: przy 100 % i przy 25 kHz cicho. Jasnosc reguluje sie tak samo
 * (kamera, stala ekspozycja: 100/60/20/5 % -> 62/50/32/16). */
static uint16_t pwm_top = 640u;    /* 16 MHz / 640 = 25 kHz */
static uint16_t pwm0_seq[4];
static uint16_t pwm1_seq[1];
static void pwm0_apply(void) { NRF_PWM0->TASKS_SEQSTART[0] = 1; }
static void pwm0_init(void)
{
    static const uint32_t pins[4] = {LED_PIN_CH0, LED_PIN_CH1, LED_PIN_CH2, LCD_PIN_BL_PWM};
    NRF_PWM0->ENABLE = 0;
    for (int i = 0; i < 4; i++) { pin_out(pins[i], 0, false); NRF_PWM0->PSEL.OUT[i] = pins[i]; pwm0_seq[i] = pwm_top; }
    NRF_PWM0->MODE = 0;
    NRF_PWM0->PRESCALER = 0;
    NRF_PWM0->COUNTERTOP = pwm_top;
    NRF_PWM0->DECODER = 2;            /* Individual, RefreshCount */
    NRF_PWM0->LOOP = 0;
    NRF_PWM0->SHORTS = 0;
    NRF_PWM0->INTENCLR = 0xFFFFFFFFu;
    NRF_PWM0->SEQ[0].PTR = (uint32_t)pwm0_seq;
    NRF_PWM0->SEQ[0].CNT = 4;
    NRF_PWM0->SEQ[0].REFRESH = 0;
    NRF_PWM0->SEQ[0].ENDDELAY = 0;
    NRF_PWM0->ENABLE = 1;
    pwm0_apply();
}
static uint16_t pct_to_cmp(int p) { if (p < 0) p = 0; if (p > 100) p = 100; return (uint16_t)(pwm_top - (pwm_top * p) / 100); }
static void led_rgb(int r, int g, int b)
{
    pwm0_seq[0] = pct_to_cmp(r); pwm0_seq[1] = pct_to_cmp(g); pwm0_seq[2] = pct_to_cmp(b);
    pwm0_apply();
}
static int backlight = 60;
static bool jas_auto = true;             /* automatyczna jasnosc z LTR-390; przyciski +/- lub "jasnosc N" -> recznie */
static jas_t jas = { .przes = 15 };      /* +15 % */
static void backlight_set(int p)
{
    if (p < 0) p = 0;
    if (p > 100) p = 100;
    backlight = p;
    pwm0_seq[3] = pct_to_cmp(p);
    pwm0_apply();
}

/* ------------------------------------------------------------------ brzeczyk (PWM1) */
static uint32_t beep_end;
static bool beep_on;
static void buzzer_init(void)
{
    NRF_PWM1->ENABLE = 0;
    pin_out(BUZZER_PIN, 1, false);    /* odwrocony: spoczynek = 1 */
    NRF_PWM1->PSEL.OUT[0] = BUZZER_PIN;
    for (int i = 1; i < 4; i++) NRF_PWM1->PSEL.OUT[i] = 0xFFFFFFFFu;
    NRF_PWM1->MODE = 0;
    NRF_PWM1->PRESCALER = 0;          /* 16 MHz */
    NRF_PWM1->DECODER = 0;
    NRF_PWM1->LOOP = 0;
    NRF_PWM1->SHORTS = 0;
    NRF_PWM1->INTENCLR = 0xFFFFFFFFu;
    NRF_PWM1->SEQ[0].PTR = (uint32_t)pwm1_seq;
    NRF_PWM1->SEQ[0].CNT = 1;
    NRF_PWM1->SEQ[0].REFRESH = 0;
    NRF_PWM1->SEQ[0].ENDDELAY = 0;
}
/* glosnosc = wypelnienie PWM (100 -> 50 %, najglosniej; mniej -> ciszej). */
static void beep_vol(uint32_t hz, uint32_t ms, uint32_t vol)
{
    uint32_t top = 16000000u / hz;
    if (top > 32767u) top = 32767u;
    if (vol > 100) vol = 100;
    uint32_t d = top * vol * vol / 20000u;       /* kwadratowo: male wartosci dla cichych tonow */
    if (vol && d < 1) d = 1;
    NRF_PWM1->COUNTERTOP = top;
    pwm1_seq[0] = (uint16_t)d;
    NRF_PWM1->ENABLE = 1;
    NRF_PWM1->TASKS_SEQSTART[0] = 1;
    beep_on = true;
    beep_end = millis() + ms;
}
static bool aud_on;
static void beep(uint32_t hz, uint32_t ms) { if (!aud_on) beep_vol(hz, ms, 100); }
/* Dzwieki (menu szybkie "Dzwieki"): klikniecia, start, trening, wylaczanie. Domyslnie WYLACZONE. Alarm wypadku gra zawsze (beep wprost). */
/* glosnosc 0..5 i rodzaj pisku z menu (nastawy dzw_glos, dzw_rodz). Poziomy dobrane tak, zeby kazdy byl slyszalnie
 * glosniejszy (wypelnienie 2, 4,5, 10, 21, 50 % = ok. -24, -17, -10, -4, 0 dB). */
static const uint8_t dzw_vol[NAV_DZ_GLOS_MAX + 1] = { 0, 20, 30, 45, 65, 100 };
static void dzw(uint32_t hz, uint32_t ms) { int g = SJ(DZW_GLOS); if (g && !aud_on) beep_vol(hz, ms, dzw_vol[g]); }

/* ------------------------------------------------------------------ nagranie przez piezo */
/* PWM1 jako prosty przetwornik: nosna 64 kHz (top 250, poza sluchem),
 * kazda probka powtarzana 8 okresow -> 8000 probek/s. Dwa bufory na zmiane (SEQ0/SEQ1),
 * dopelniane w petli glownej po zdarzeniu SEQEND. Dane 8 bit bez znaku (128 = cisza). */
#define AUD_N 512
static uint32_t aud_top = 250;           /* nosna = 16 MHz / top; refresh tak, by bylo 8000 probek/s */
static uint16_t aud_buf[2][AUD_N];
static const uint8_t *aud_src;
static uint32_t aud_len, aud_pos, aud_cisza;   /* aud_cisza: bufory dopelnione po koncu danych */
static int aud_vol;
static void aud_fill(int b)
{
    if (aud_pos >= aud_len) aud_cisza++;
    for (int i = 0; i < AUD_N; i++) {
        int v = 128;
        if (aud_pos < aud_len) v = aud_src[aud_pos++];
        v = 128 + (v - 128) * aud_vol / 100;
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        aud_buf[b][i] = (uint16_t)((uint32_t)v * aud_top / 256u);
    }
}
void rox_audio_stop(void);
static uint32_t aud_rate = 8000;
void rox_audio_play(const uint8_t *d, uint32_t n, int vol, uint32_t top, uint32_t rate)
{
    aud_rate = rate < 4000 ? 4000 : rate > 32000 ? 32000 : rate;
    rox_audio_stop();
    aud_top = top < 100 ? 100 : top > 2000 ? 2000 : top;
    aud_src = d; aud_len = n; aud_pos = 0; aud_cisza = 0; aud_vol = vol < 0 ? 0 : vol > 400 ? 400 : vol;
    aud_fill(0); aud_fill(1);
    NRF_PWM1->ENABLE = 0;
    NRF_PWM1->MODE = 0; NRF_PWM1->PRESCALER = 0; NRF_PWM1->DECODER = 0;
    NRF_PWM1->COUNTERTOP = aud_top;
    for (int b = 0; b < 2; b++) {
        NRF_PWM1->SEQ[b].PTR = (uint32_t)aud_buf[b];
        NRF_PWM1->SEQ[b].CNT = AUD_N;
        uint32_t rf = 16000000u / aud_top / aud_rate;
        NRF_PWM1->SEQ[b].REFRESH = rf ? rf - 1u : 0u;
        NRF_PWM1->SEQ[b].ENDDELAY = 0;
    }
    NRF_PWM1->LOOP = 1;
    NRF_PWM1->SHORTS = PWM_SHORTS_LOOPSDONE_SEQSTART0_Msk;
    NRF_PWM1->EVENTS_SEQEND[0] = 0; NRF_PWM1->EVENTS_SEQEND[1] = 0;
    NRF_PWM1->ENABLE = 1;
    NRF_PWM1->TASKS_SEQSTART[0] = 1;
    aud_on = true;
}
void rox_audio_stop(void)
{
    if (!aud_on) return;
    aud_on = false;
    NRF_PWM1->SHORTS = 0;
    NRF_PWM1->TASKS_STOP = 1;
    NRF_PWM1->ENABLE = 0;
    buzzer_init();                               /* przywraca ustawienia dla beep() */
}
static void aud_poll(void)
{
    if (!aud_on) return;
    if (NRF_PWM1->EVENTS_SEQEND[0]) { NRF_PWM1->EVENTS_SEQEND[0] = 0; aud_fill(0); }
    if (NRF_PWM1->EVENTS_SEQEND[1]) { NRF_PWM1->EVENTS_SEQEND[1] = 0; aud_fill(1); }
    /* wczesniej warunek aud_pos >= aud_len + 2*AUD_N nigdy nie byl spelniony
     * (aud_pos staje na aud_len) - po nagraniu grala dalej cisza, na nosnej 16 kHz slyszalna jako szum */
    if (aud_cisza >= 3) rox_audio_stop();
}

/* Kolejka nut z PC (polecenie "nuty HZ,MS,GLOSNOSC ..."); HZ 0 = pauza. */
typedef struct { uint16_t hz, ms; uint8_t vol; } nuta_t;
static nuta_t nuty[512];
static volatile uint16_t nuty_w, nuty_r;
static uint32_t pauza_end;
static bool pauza_on;
int rox_nuty_dodaj(uint32_t hz, uint32_t ms, uint32_t vol)
{
    uint16_t w = (uint16_t)((nuty_w + 1) % 512);
    if (w == nuty_r) return -1;
    nuty[nuty_w] = (nuta_t){(uint16_t)hz, (uint16_t)(ms > 10000 ? 10000 : ms), (uint8_t)(vol > 100 ? 100 : vol)};
    nuty_w = w;
    return 0;
}
int rox_nuty_wolne(void) { return (int)((nuty_r + 511 - nuty_w) % 512); }
void rox_nuty_stop(void) { nuty_r = nuty_w; }
static void nuty_poll(void)
{
    if (pauza_on && (int32_t)(millis() - pauza_end) < 0) return;
    pauza_on = false;
    if (beep_on || aud_on || nuty_r == nuty_w) return;
    nuta_t n = nuty[nuty_r];
    nuty_r = (uint16_t)((nuty_r + 1) % 512);
    if (n.hz >= 100 && n.vol) beep_vol(n.hz, n.ms, n.vol);
    else { pauza_on = true; pauza_end = millis() + n.ms; }
}
static void beep_poll(void)
{
    if (beep_on && (int32_t)(millis() - beep_end) >= 0) {
        NRF_PWM1->TASKS_STOP = 1;
        NRF_PWM1->ENABLE = 0;
        beep_on = false;
    }
}

/* ------------------------------------------------------------------ I2C (TWIM0) */
static uint8_t i2c_tx_buf[8];
static void i2c_init(void)
{
    NRF_TWIM0->ENABLE = 0;
    uint32_t cnf = (3u << 2) | (6u << 8);  /* wejscie, pull-up, S0D1 (jak nrfx) */
    port_of(I2C_PIN_SCL)->PIN_CNF[I2C_PIN_SCL & 31] = cnf;
    port_of(I2C_PIN_SDA)->PIN_CNF[I2C_PIN_SDA & 31] = cnf;
    NRF_TWIM0->PSEL.SCL = I2C_PIN_SCL;
    NRF_TWIM0->PSEL.SDA = I2C_PIN_SDA;
    NRF_TWIM0->FREQUENCY = TWIM_FREQUENCY_FREQUENCY_K400;
    NRF_TWIM0->INTENCLR = 0xFFFFFFFFu;
    NRF_TWIM0->ENABLE = 6;
}
static bool i2c_xfer(uint8_t addr, const uint8_t *tx, uint32_t ntx, uint8_t *rx, uint32_t nrx)
{
    if (ntx > sizeof(i2c_tx_buf)) return false;
    if (ntx) memcpy(i2c_tx_buf, tx, ntx);
    NRF_TWIM0->ADDRESS = addr;
    NRF_TWIM0->EVENTS_STOPPED = 0;
    NRF_TWIM0->EVENTS_ERROR = 0;
    NRF_TWIM0->ERRORSRC = 7;
    NRF_TWIM0->TXD.PTR = (uint32_t)i2c_tx_buf;
    NRF_TWIM0->TXD.MAXCNT = ntx;
    NRF_TWIM0->RXD.PTR = (uint32_t)rx;
    NRF_TWIM0->RXD.MAXCNT = nrx;
    if (ntx && nrx) {
        NRF_TWIM0->SHORTS = TWIM_SHORTS_LASTTX_STARTRX_Msk | TWIM_SHORTS_LASTRX_STOP_Msk;
        NRF_TWIM0->TASKS_STARTTX = 1;
    } else if (ntx) {
        NRF_TWIM0->SHORTS = TWIM_SHORTS_LASTTX_STOP_Msk;
        NRF_TWIM0->TASKS_STARTTX = 1;
    } else {
        NRF_TWIM0->SHORTS = TWIM_SHORTS_LASTRX_STOP_Msk;
        NRF_TWIM0->TASKS_STARTRX = 1;
    }
    uint32_t t0 = millis();
    while (!NRF_TWIM0->EVENTS_STOPPED) {
        if (NRF_TWIM0->EVENTS_ERROR || millis() - t0 > 20) {
            NRF_TWIM0->TASKS_STOP = 1;
            uint32_t t1 = millis();
            while (!NRF_TWIM0->EVENTS_STOPPED && millis() - t1 < 5) { }
            NRF_TWIM0->ERRORSRC = 7;
            return false;
        }
    }
    return true;
}
static bool i2c_wr(uint8_t a, uint8_t reg, uint8_t v) { uint8_t b[2] = {reg, v}; return i2c_xfer(a, b, 2, 0, 0); }
static bool i2c_rd(uint8_t a, uint8_t reg, uint8_t *d, uint32_t n) { return i2c_xfer(a, &reg, 1, d, n); }

/* ------------------------------------------------------------------ DPS310 */
static bool dps_ok;
static int32_t c0, c1, c00, c10, c01, c11, c20, c21, c30;
static int32_t sx(uint32_t v, int bits) { return (v & (1u << (bits - 1))) ? (int32_t)(v - (1u << bits)) : (int32_t)v; }
static int32_t dps_tdec, dps_pdeci;   /* temp x10, cisnienie hPa x10 */
static bool dps_init(void)
{
    uint8_t id = 0, b[18], st = 0, src = 0;
    if (!i2c_rd(I2C_ADDR_DPS310, 0x0D, &id, 1) || (id & 0xF0) != 0x10) return false;
    uint32_t t0 = millis();
    do { i2c_rd(I2C_ADDR_DPS310, 0x08, &st, 1); } while ((st & 0xC0) != 0xC0 && millis() - t0 < 100);
    if (!i2c_rd(I2C_ADDR_DPS310, 0x10, b, 18)) return false;
    c0 = sx(((uint32_t)b[0] << 4) | (b[1] >> 4), 12);
    c1 = sx(((uint32_t)(b[1] & 0x0F) << 8) | b[2], 12);
    c00 = sx(((uint32_t)b[3] << 12) | ((uint32_t)b[4] << 4) | (b[5] >> 4), 20);
    c10 = sx(((uint32_t)(b[5] & 0x0F) << 16) | ((uint32_t)b[6] << 8) | b[7], 20);
    c01 = sx(((uint32_t)b[8] << 8) | b[9], 16);
    c11 = sx(((uint32_t)b[10] << 8) | b[11], 16);
    c20 = sx(((uint32_t)b[12] << 8) | b[13], 16);
    c21 = sx(((uint32_t)b[14] << 8) | b[15], 16);
    c30 = sx(((uint32_t)b[16] << 8) | b[17], 16);
    i2c_rd(I2C_ADDR_DPS310, 0x28, &src, 1);
    /* errata temperatury DPS310 */
    i2c_wr(I2C_ADDR_DPS310, 0x0E, 0xA5);
    i2c_wr(I2C_ADDR_DPS310, 0x0F, 0x96);
    i2c_wr(I2C_ADDR_DPS310, 0x62, 0x02);
    i2c_wr(I2C_ADDR_DPS310, 0x0E, 0x00);
    i2c_wr(I2C_ADDR_DPS310, 0x0F, 0x00);
    i2c_wr(I2C_ADDR_DPS310, 0x06, 0x00);            /* PRS_CFG: 1x */
    i2c_wr(I2C_ADDR_DPS310, 0x07, src & 0x80);      /* TMP_CFG: zrodlo jak wspolczynniki, 1x */
    i2c_wr(I2C_ADDR_DPS310, 0x09, 0x00);
    return true;
}
static bool dps_meas(uint8_t cmd, uint8_t rdy, uint8_t reg, int32_t *raw)
{
    uint8_t st = 0, b[3];
    if (!i2c_wr(I2C_ADDR_DPS310, 0x08, cmd)) return false;
    uint32_t t0 = millis();
    do { if (!i2c_rd(I2C_ADDR_DPS310, 0x08, &st, 1)) return false; } while (!(st & rdy) && millis() - t0 < 30);
    if (!(st & rdy) || !i2c_rd(I2C_ADDR_DPS310, reg, b, 3)) return false;
    *raw = sx(((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2], 24);
    return true;
}
static int32_t dps_pa;
static void dps_read(void)
{
    int32_t tr, pr;
    if (!dps_ok) return;
    if (!dps_meas(0x02, 0x20, 0x03, &tr) || !dps_meas(0x01, 0x10, 0x00, &pr)) return;
    const float k = 524288.0f;                 /* oversampling 1x */
    float ts = tr / k, ps = pr / k;
    float t = c0 * 0.5f + c1 * ts;
    float p = c00 + ps * (c10 + ps * (c20 + ps * c30)) + ts * c01 + ts * ps * (c11 + ps * c21);
    dps_tdec = (int32_t)(t * 10.0f);
    dps_pa = (int32_t)p;                       /* 1 Pa = ok. 8 cm wysokosci (nachylenie) */
    dps_pdeci = (int32_t)(p / 10.0f);          /* Pa -> hPa x10 */
}

/* ------------------------------------------------------------------ LTR-390 */
static bool ltr_ok;
static uint32_t ltr_als;
static bool ltr_init(void)
{
    uint8_t id = 0;
    if (!i2c_rd(I2C_ADDR_LTR390, 0x06, &id, 1)) return false;
    i2c_wr(I2C_ADDR_LTR390, 0x04, 0x23);           /* 18 bit, 200 ms */
    i2c_wr(I2C_ADDR_LTR390, 0x05, 0x02);           /* wzmocnienie 6x */
    i2c_wr(I2C_ADDR_LTR390, 0x00, 0x02);           /* ALS wlaczony */
    return true;
}
static void ltr_read(void)
{
    uint8_t b[3];
    if (ltr_ok && i2c_rd(I2C_ADDR_LTR390, 0x0D, b, 3))
        ltr_als = b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)(b[2] & 0x0F) << 16);
}

/* ------------------------------------------------------------------ akcelerometr LIS3DH @0x19 */
/* 50 Hz, +-8 g, tryb HR (12 bit, 4 mg/cyfre), BDU. Logika w akcel.c (testy na PC). */
static akc_t akc;
static bool akc_ok;
static bool akc_init_hw(void)
{
    uint8_t id = 0;
    if (!i2c_rd(I2C_ADDR_ACCEL, 0x0F, &id, 1) || id != 0x33) return false;
    i2c_wr(I2C_ADDR_ACCEL, 0x20, 0x47);            /* CTRL_REG1: 50 Hz, osie XYZ */
    i2c_wr(I2C_ADDR_ACCEL, 0x23, 0xB8);            /* CTRL_REG4: BDU, +-16 g, HR (prog 12 g - przy +-8 g czujnik sie nasycal) */
    akc_init(&akc);
    return true;
}
/* samoczynne wylaczenie nieuzywanego licznika - logika w autowyl.c */
static aw_t aw;
static bool uspiony, budz_konsola;   /* uspienie (uspij/obudz nizej) */
void rox_aktywnosc(void) { aw_aktywnosc(&aw, millis()); budz_konsola = true; }    /* polecenie z konsoli (USB/BLE) = uzywany, budzi */
int rox_autowyl(char *b, int n, int ustaw_s)                 /* ustaw_s < 0 = tylko stan; 0 = wylacz funkcje */
{
    if (ustaw_s >= 0) { aw.czas_ms = (uint32_t)ustaw_s * 1000u; aw_aktywnosc(&aw, millis()); }   /* bez zapisu - test; na stale: rox stroj autowyl S */
    return snprintf(b, (size_t)n, "autowyl: %s%lu s, bezczynnosc %lu s, ruch=%d akc=%d uspiony=%d\n", aw.czas_ms ? "" : "WYL ",
        (unsigned long)(aw.czas_ms / 1000), (unsigned long)((millis() - aw.t_akt) / 1000), akc_ok && akc_ruch(&akc, millis()), akc_ok, uspiony);
}
static void akc_read(uint32_t now)
{
    uint8_t b[6];
    static uint8_t skip = 10;                      /* pierwszy pomiar po wlaczeniu dawal 4 g (falszywe uderzenie) */
    if (!akc_ok || !i2c_rd(I2C_ADDR_ACCEL, 0x28 | 0x80, b, 6)) return;   /* 0x80 = auto-inkrementacja */
    if (skip) { skip--; return; }
    int16_t x = (int16_t)(b[0] | b[1] << 8) >> 4, y = (int16_t)(b[2] | b[3] << 8) >> 4, z = (int16_t)(b[4] | b[5] << 8) >> 4;
    akc_update(&akc, (int16_t)(x * 12), (int16_t)(y * 12), (int16_t)(z * 12), now);   /* +-16 g HR: 12 mg na jednostke */
}
int rox_akcel(char *b, int n, const char *cmd, int arg)
{
    if (!akc_ok) return snprintf(b, (size_t)n, "akcelerometr: brak\n");
    if (cmd && !strcmp(cmd, "zeruj")) akc_zeruj(&akc);
    else if (cmd && !strcmp(cmd, "kasuj")) akc_kasuj_alarm(&akc);
    else if (cmd && !strcmp(cmd, "prog") && arg > 0) akc.prog_uderz = (uint16_t)arg;
    else if (cmd && !strcmp(cmd, "budz") && arg > 0) akc.prog_budz = (uint16_t)arg;   /* czulosc budzenia, mg */
    else if (cmd && !strcmp(cmd, "dziennik")) return akc_dziennik(&akc, b, n, millis());
    int p = akc_pochylenie10(&akc);
    return snprintf(b, (size_t)n, "x=%d y=%d z=%d mg  |a|=%ld max=%ld mg  pochylenie=%d.%d st  ruch=%d  stan=%s  prog=%u mg  v=%d jechal=%d  budz=%u mg podniesiony=%d\n",
        akc.x, akc.y, akc.z, (long)akc.a, (long)akc.a_max, p / 10, p % 10, akc_ruch(&akc, millis()),
        akc.stan == AKC_ALARM ? "ALARM" : akc.stan == AKC_UDERZENIE ? "uderzenie" : "spokoj", akc.prog_uderz,
        akc.v10, akc.t_jazda && millis() - akc.t_jazda < 3000, akc.prog_budz, akc_budz(&akc, millis()));
}

/* ------------------------------------------------------------------ RTC S-35390A */
static uint8_t rtc_h, rtc_m, rtc_s, rtc_rok, rtc_mies, rtc_dz, rtc_hpl;   /* rtc_hpl: godzina polska (czas.c) */
static bool rtc_ok;
/* zegar RTC chodzi sam (trzyma UTC); GPS tylko go poprawia: po fixie, gdy rozjazd >= 2 s,
 * najwyzej raz na godzine. Ekran zawsze czyta RTC. */
static volatile bool rtc_gps_nowy; static int rtc_g[6]; static uint32_t rtc_sync_ms; static bool rtc_sync_byl;
static uint32_t rtc_ustawien;
static uint8_t rev8(uint8_t v) { v = (v >> 4) | (v << 4); v = ((v & 0xCC) >> 2) | ((v & 0x33) << 2); return ((v & 0xAA) >> 1) | ((v & 0x55) << 1); }
static uint8_t bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static void rtc_read(void)
{
    uint8_t b[7];
    rtc_ok = i2c_xfer(I2C_ADDR_S35390A | 2u, 0, 0, b, 7);   /* rozkaz 1 = realtime data 1, bajty LSB-first */
    if (!rtc_ok) return;
    rtc_h = (uint8_t)czas_rtc_godz(rev8(b[4]));
    rtc_m = bcd(rev8(b[5]) & 0x7F);
    rtc_s = bcd(rev8(b[6]) & 0x7F);
    rtc_rok = bcd(rev8(b[0])); rtc_mies = bcd(rev8(b[1]) & 0x1F); rtc_dz = bcd(rev8(b[2]) & 0x3F);
    /* zegar RTC trzyma UTC - na ekran czas polski z zimowym/letnim */
    int hpl = rtc_h;
    if (rtc_mies >= 1 && rtc_mies <= 12 && rtc_dz >= 1) czas_pl(2000 + rtc_rok, rtc_mies, rtc_dz, rtc_h, &hpl);
    rtc_hpl = (uint8_t)hpl;
    if (rtc_gps_nowy) {                          /* swiezy czas z GPS (RMC z fixem) */
        rtc_gps_nowy = false;
        uint32_t now = millis();
        long d = czas_roznica(rtc_g[0], rtc_g[1], rtc_g[2], rtc_g[3], rtc_g[4], rtc_g[5],
                              2000 + rtc_rok, rtc_mies, rtc_dz, rtc_h, rtc_m, rtc_s);
        if ((d >= 2 || d <= -2) && (!rtc_sync_byl || now - rtc_sync_ms > 3600000u)) {
            uint8_t w[7];
            czas_rtc_bcd(rtc_g[0], rtc_g[1], rtc_g[2], rtc_g[3], rtc_g[4], rtc_g[5], w);
            for (int i = 0; i < 7; i++) w[i] = rev8(w[i]);
            if (i2c_xfer(I2C_ADDR_S35390A | 2u, w, 7, 0, 0)) { rtc_ustawien++; rtc_sync_ms = now; rtc_sync_byl = true; }
        }
    }
}

/* licznik lezacy w domu pokazywal date sprzed doby - zegar poprawial tylko fix GPS.
 * Telefon i komputer znaja czas; nastawa z nich od razu, bez limitu raz na godzine. */
bool rox_czas(int r, int m, int d, int h, int mi, int s)
{
    if (r < 2026 || r > 2099 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) return false;
    rtc_gps_nowy = false;                              /* BLE wola z przerwania: najpierw dane, potem flaga */
    rtc_g[0] = r; rtc_g[1] = m; rtc_g[2] = d; rtc_g[3] = h; rtc_g[4] = mi; rtc_g[5] = s;
    rtc_sync_byl = false; rtc_gps_nowy = true;
    return true;
}

/* ------------------------------------------------------------------ SAADC */
static int16_t adc_res[3];
static int16_t adc_val[3];
static void adc_sample(void)
{
    NRF_SAADC->ENABLE = 0;
    NRF_SAADC->RESOLUTION = 2;                     /* 12 bit */
    NRF_SAADC->OVERSAMPLE = 0;
    NRF_SAADC->INTENCLR = 0xFFFFFFFFu;
    for (int i = 0; i < 8; i++) { NRF_SAADC->CH[i].PSELP = 0; NRF_SAADC->CH[i].PSELN = 0; }
    /* GAIN: 3 = 1/3, 2 = 1/4; REFSEL wewn. 0,6 V; TACQ 10 us */
    NRF_SAADC->CH[0].CONFIG = (3u << 8) | (2u << 16);
    NRF_SAADC->CH[0].PSELP = 1;                    /* AIN0 P0.02 bateria */
    NRF_SAADC->CH[1].CONFIG = (3u << 8) | (2u << 16);
    NRF_SAADC->CH[1].PSELP = 2;                    /* AIN1 P0.03 NTC */
    NRF_SAADC->CH[2].CONFIG = (2u << 8) | (2u << 16);
    NRF_SAADC->CH[2].PSELP = 7;                    /* AIN6 P0.30 VBUS */
    NRF_SAADC->RESULT.PTR = (uint32_t)adc_res;
    NRF_SAADC->RESULT.MAXCNT = 3;
    NRF_SAADC->ENABLE = 1;
    NRF_SAADC->EVENTS_STARTED = 0; NRF_SAADC->EVENTS_END = 0; NRF_SAADC->EVENTS_STOPPED = 0;
    NRF_SAADC->TASKS_START = 1;
    uint32_t t0 = millis();
    while (!NRF_SAADC->EVENTS_STARTED && millis() - t0 < 5) { }
    NRF_SAADC->TASKS_SAMPLE = 1;
    while (!NRF_SAADC->EVENTS_END && millis() - t0 < 10) { }
    NRF_SAADC->TASKS_STOP = 1;
    while (!NRF_SAADC->EVENTS_STOPPED && millis() - t0 < 15) { }
    NRF_SAADC->ENABLE = 0;
    for (int i = 0; i < 3; i++) adc_val[i] = adc_res[i];
}

/* ------------------------------------------------------------------ ladowanie baterii */
/* Logika w ladowanie.c (testy na PC); tu tylko piny. Ladowarka nie ma wlasnej ochrony temperaturowej,
 * wiec jej wlaczenie zalezy od tego kodu - dlatego piny na 0 przed SYSTEMOFF i w HardFault. */
static chg_t chg;
static int chg_wymus_off = 0;  /* od startu auto: decyduje ladowanie.c (temperatura, napiecie); "ladowanie 0" = wylaczone do restartu */
static int bat_pct = -1;
static bat_proc_t bat_pr = { .pct = -1 };
static uint32_t chg_on_t;                       /* ostatnia chwila z wlaczona ladowarka */
#define BAT_HIST_N 360
static uint16_t bat_hist[BAT_HIST_N], bat_hist_i, bat_hist_n;   /* bity 0-11 ADC, 12 USB, 13 ladowarka on */
static uint32_t bat_hist_t, bat_hist_ts[BAT_HIST_N];   /* czas pomiaru (ms), bo pierwsze 2 min co 1 s */
static int bat_ik = BAT_IK_ZWYKLA;               /* stan ikony baterii (laduje / pelna / wstrzymane) */
static void chg_piny(int tryb)                   /* kolejnosc: najpierw ENABLE, potem FAST; off: oba na 0 */
{
    pin_write(CHG_PIN_ENABLE, tryb != CHG_OFF);
    pin_write(CHG_PIN_FAST, tryb == CHG_FAST);
}
static void chg_update(uint32_t now)             /* raz na 1 s, po adc_sample() */
{
    chg_we_t w = { adc_val[0], adc_val[1], adc_val[2], pin_read(VBUS_PIN_PRESENT), pin_read(CHG_PIN_FULL) };
    if (chg.tryb != CHG_OFF) chg_on_t = now;
    bat_pct = bat_proc_krok(&bat_pr, w.bat, w.usb, chg.tryb == CHG_OFF && now - chg_on_t >= 2000, now);
    if (now - bat_hist_t >= (now < 120000 ? 1000u : 10000u) || bat_hist_n == 0) {   /* pierwsze 2 min po starcie co 1 s */     /* historia surowego pomiaru co 10 s (1 h) do "rox bateria" */
        bat_hist_t = now;
        bat_hist_ts[bat_hist_i] = now;
        bat_hist[bat_hist_i] = (uint16_t)((w.bat & 0x0FFF) | (w.usb ? 0x1000 : 0) | (chg.tryb != CHG_OFF ? 0x2000 : 0));
        bat_hist_i = (uint16_t)((bat_hist_i + 1) % BAT_HIST_N);
        if (bat_hist_n < BAT_HIST_N) bat_hist_n++;
    }
    if (chg_wymus_off) {
        memset(&chg, 0, sizeof chg);             /* po powrocie do auto: swieza przerwa 2,3 s */
        chg.powod = CHG_P_RECZNIE;
        chg_piny(CHG_OFF);
        bat_ik = chg_ikona(&chg, w.usb, bat_ik);
        return;
    }
    chg_piny(chg_krok(&chg, &w, now));
    bat_ik = chg_ikona(&chg, w.usb, bat_ik);
}
void rox_chg_wymus(int auto_on) { chg_wymus_off = !auto_on; if (chg_wymus_off) { chg.powod = CHG_P_RECZNIE; chg_piny(CHG_OFF); } }
/* k-ty pomiar od najstarszego; false = brak. Wiek w s liczony od ostatniego pomiaru. */
bool rox_bat_hist(int k, int *wiek_s, int *adc, int *usb, int *chg_on)
{
    if (k < 0 || k >= bat_hist_n) return false;
    int idx = (bat_hist_i + BAT_HIST_N - bat_hist_n + k) % BAT_HIST_N;
    uint16_t v = bat_hist[idx];
    *wiek_s = (int)((rox_millis() - bat_hist_ts[idx]) / 1000); *adc = v & 0x0FFF; *usb = (v >> 12) & 1; *chg_on = (v >> 13) & 1;
    return true;
}
int rox_chg_status(char *b, int n)
{
    int e = ntc_etykieta(adc_val[1]);
    return snprintf(b, (size_t)n, "ladowarka=%s powod=%s bat_mv=%d procent=%d temp_ntc=%dC%s\n",
                    chg_tryb_txt(chg.tryb), chg_powod_txt(chg.powod), bat_mv(adc_val[0]), bat_pct < 0 ? 0 : bat_pct, e,
                    (adc_val[1] < 200 || adc_val[1] > 3900) ? "(NTC_BLAD)" : "");
}

/* ------------------------------------------------------------------ GPS (UARTE0) */
#define RXN 256   /* ok. 22 ms przy 115200 - dane szybko na ekranie */
static uint8_t rxb[2][RXN];
static int rx_fill;
static uint32_t gps_baud = UARTE_BAUDRATE_BAUDRATE_Baud115200;
static uint32_t gps_bytes, gps_ok_sent, gps_t_switch;
static char nl[100];
static int nl_len = -1;
static int g_fix, g_used, g_view, g_speed10; /* predkosc km/h x10 */
static int g_alt; static bool g_alt_ok;   /* wysokosc z GGA, m */
static char g_time[9] = "--:--:--";
static char g_status = 'V';
static uint32_t g_ack_ok, g_ack_bad;
static int32_t g_lat, g_lon;             /* stopnie x1e7 z RMC */     /* potwierdzenia PMTK001 */
static uint8_t gps_txb[200];            /* PMTK721 ma do ok. 180 znakow */             /* UARTE czyta tylko z RAM (EasyDMA) */

static void uart_stop(void)
{
    /* Zgodnie z dokumentacja: bez skrotu, STOPRX, czekac na RXTO, potem ENABLE=0. */
    NRF_UARTE0->SHORTS = 0;
    if (NRF_UARTE0->ENABLE) {
        NRF_UARTE0->EVENTS_RXTO = 0;
        NRF_UARTE0->TASKS_STOPRX = 1;
        uint32_t t0 = millis();
        while (!NRF_UARTE0->EVENTS_RXTO && millis() - t0 < 10) { }
    }
    NRF_UARTE0->ENABLE = 0;
}
static void uart_start(void)
{
    uart_stop();
    NRF_UARTE0->PSEL.TXD = GPS_PIN_TX;
    NRF_UARTE0->PSEL.RXD = GPS_PIN_RX;
    NRF_UARTE0->PSEL.RTS = 0xFFFFFFFFu;
    NRF_UARTE0->PSEL.CTS = 0xFFFFFFFFu;
    NRF_UARTE0->BAUDRATE = gps_baud;
    NRF_UARTE0->CONFIG = 0;
    NRF_UARTE0->INTENCLR = 0xFFFFFFFFu;
    NRF_UARTE0->SHORTS = UARTE_SHORTS_ENDRX_STARTRX_Msk;
    NRF_UARTE0->ENABLE = 8;
    rx_fill = 0;
    NRF_UARTE0->EVENTS_ENDRX = 0;
    NRF_UARTE0->EVENTS_RXSTARTED = 0;
    NRF_UARTE0->EVENTS_ERROR = 0;
    NRF_UARTE0->RXD.PTR = (uint32_t)rxb[0];
    NRF_UARTE0->RXD.MAXCNT = RXN;
    NRF_UARTE0->TASKS_STARTRX = 1;
}
static void gps_init(void)
{
    pin_out(GPS_PIN_POWER_EN, 1, false);           /* zasilanie MT3333 (P1.07 = 1) */
    pin_out(GPS_PIN_TX, 1, false);
    pin_in(GPS_PIN_RX, 3);
    uart_start();
    gps_t_switch = millis();
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static const char *field(const char *s, int n)  /* n-te pole po przecinkach */
{
    while (n && *s) { if (*s == ',') n--; s++; }
    return s;
}
static int atoi_f(const char *s) { int v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
/* predkosc z RMC w mm/s z dwoma miejscami po przecinku wezla (g_speed10 obcina do 0,1 - przy pomiarze kola dawaloby to 0,5 % bledu) */
static int g_vmms; static uint32_t g_rmc_n;
static int wezly_mms(const char *s)
{
    int v = 0, d = 0;
    for (; *s >= '0' && *s <= '9'; s++) v = v * 10 + (*s - '0');
    if (*s == '.') for (s++; d < 2 && *s >= '0' && *s <= '9'; s++, d++) v = v * 10 + (*s - '0');
    for (; d < 2; d++) v *= 10;
    return (int)((int64_t)v * 514444 / 100000);
}
static int dec10(const char *s)        /* "12.34" -> 123 (x10) */
{
    int v = atoi_f(s) * 10;
    while (*s >= '0' && *s <= '9') s++;
    if (*s == '.' && s[1] >= '0' && s[1] <= '9') v += s[1] - '0';
    return v;
}
/* "5213.1234" (ddmm.mmmm) -> stopnie x1e7; dd = 2 albo 3 cyfry */
static int32_t nmea_deg(const char *s, int dd, char hemi)
{
    int32_t deg = 0;
    for (int i = 0; i < dd; i++) { if (s[i] < '0' || s[i] > '9') return 0; deg = deg * 10 + (s[i] - '0'); }
    s += dd;
    int64_t min_e7 = 0, scale = 10000000;          /* minuty x1e7 */
    while (*s >= '0' && *s <= '9') min_e7 = min_e7 * 10 + (*s++ - '0');
    min_e7 *= scale;
    if (*s == '.') {
        s++;
        int64_t f = 1000000;
        while (*s >= '0' && *s <= '9' && f) { min_e7 += (*s++ - '0') * f; f /= 10; }
    }
    int32_t v = deg * 10000000 + (int32_t)(min_e7 / 60);
    return (hemi == 'S' || hemi == 'W') ? -v : v;
}
static void nmea_line(void)
{
    /* nl = "GPRMC,...*hh" bez '$' */
    char *star = strchr(nl, '*');
    if (!star || hexv(star[1]) < 0 || hexv(star[2]) < 0) return;
    uint8_t cs = 0;
    for (char *p = nl; p < star; p++) cs ^= (uint8_t)*p;
    if (cs != (uint8_t)(hexv(star[1]) * 16 + hexv(star[2]))) return;
    gps_ok_sent++;
    const char *t = nl + 2;
    if (!strncmp(t, "GGA,", 4)) {
        g_fix = atoi_f(field(nl, 6));
        g_used = atoi_f(field(nl, 7));
        { const char *a = field(nl, 9); g_alt_ok = g_fix > 0 && ((*a >= '0' && *a <= '9') || *a == '-');   /* wysokosc n.p.m. z GPS */
          if (g_alt_ok) g_alt = *a == '-' ? -atoi_f(a + 1) : atoi_f(a); }
    } else if (!strncmp(t, "RMC,", 4)) {
        const char *tm = field(nl, 1);
        bool ok6 = true;                         /* 6 cyfr przed koncem napisu */
        for (int i = 0; i < 6 && ok6; i++) ok6 = tm[i] >= '0' && tm[i] <= '9';
        if (ok6) {
            g_time[0] = tm[0]; g_time[1] = tm[1]; g_time[3] = tm[2];
            g_time[4] = tm[3]; g_time[6] = tm[4]; g_time[7] = tm[5];
        }
        g_status = *field(nl, 2);
        if (g_status == 'A') {
            const char *dt = field(nl, 9);       /* ddmmyy */
            bool okd = ok6;
            for (int i = 0; i < 6 && okd; i++) okd = dt[i] >= '0' && dt[i] <= '9';
            if (okd) {
                rtc_g[0] = 2000 + (dt[4] - '0') * 10 + (dt[5] - '0'); rtc_g[1] = (dt[2] - '0') * 10 + (dt[3] - '0');
                rtc_g[2] = (dt[0] - '0') * 10 + (dt[1] - '0');
                rtc_g[3] = (tm[0] - '0') * 10 + (tm[1] - '0'); rtc_g[4] = (tm[2] - '0') * 10 + (tm[3] - '0');
                rtc_g[5] = (tm[4] - '0') * 10 + (tm[5] - '0');
                rtc_gps_nowy = true;
            }
            g_lat = nmea_deg(field(nl, 3), 2, *field(nl, 4));
            g_lon = nmea_deg(field(nl, 5), 3, *field(nl, 6));
        }
        g_speed10 = (dec10(field(nl, 7)) * 1852) / 1000;
        g_vmms = wezly_mms(field(nl, 7)); g_rmc_n++;
    } else if (!strncmp(nl, "PMTK001,", 8)) {
        /* "PMTK001,740,3": 3 = przyjete; 0-2 = zle/nieobslugiwane/nieudane */
        if (atoi_f(field(nl, 2)) == 3) g_ack_ok++; else g_ack_bad++;
    } else if (!strncmp(nl, "GPGSV,", 6)) {
        g_view = atoi_f(field(nl, 3));
    }
}
static void gps_bytes_in(const uint8_t *b, uint32_t n)
{
    gps_bytes += n;
    for (uint32_t i = 0; i < n; i++) {
        char c = (char)b[i];
        if (c == '$') { nl_len = 0; continue; }
        if (nl_len < 0) continue;
        if (c == '\r' || c == '\n') { nl[nl_len] = 0; nmea_line(); nl_len = -1; continue; }
        if (nl_len < (int)sizeof(nl) - 1) nl[nl_len++] = c; else nl_len = -1;
    }
}
static void gps_poll(void)
{
    if (NRF_UARTE0->EVENTS_ERROR) { NRF_UARTE0->EVENTS_ERROR = 0; NRF_UARTE0->ERRORSRC = 0xF; }
    if (NRF_UARTE0->EVENTS_ENDRX) {
        NRF_UARTE0->EVENTS_ENDRX = 0;
        int done = rx_fill;
        uint32_t n = NRF_UARTE0->RXD.AMOUNT;
        rx_fill ^= 1;
        gps_bytes_in(rxb[done], n);
    }
    if (NRF_UARTE0->EVENTS_RXSTARTED) {
        NRF_UARTE0->EVENTS_RXSTARTED = 0;
        NRF_UARTE0->RXD.PTR = (uint32_t)rxb[rx_fill ^ 1];
    }
    /* Brak poprawnych zdan przez 6 s -> druga predkosc. Bez warunku na bajty:
     * przy zlej predkosci UART i tak odbiera smieci. */
    if (gps_ok_sent == 0 && millis() - gps_t_switch > 6000) {
        gps_baud = (gps_baud == UARTE_BAUDRATE_BAUDRATE_Baud115200) ? UARTE_BAUDRATE_BAUDRATE_Baud9600
                                                                     : UARTE_BAUDRATE_BAUDRATE_Baud115200;
        uart_start();
        gps_t_switch = millis();
    }
}

/* ------------------------------------------------------------------ uspienie */
/* Ekran i podswietlenie wylaczone, GPS bez zasilania (linie UART odlaczone, zeby nie zasilaly go przez diody -
 * jak w power_off). Radio, USB, ladowanie i petla dzialaja, wiec trening w pauzie zostaje w RAM. Opis: autowyl.h. */
static staty_t staty;                      /* deklaracje dla uspij/power_off (definicje nizej) */
static void tz_zapisz(void);
static bool sj_czeka;
static void sj_zapisz(void);
static void prz_zapisz(void);
static void jazda_domknij(void);
static bool lcz_czeka;
static bool lcz_weryf;                 /* zapis listy zlecony - po zakonczeniu sprawdz, czy sie udal */
static void lcz_zapisz(void);
static void tz_kasuj_obszar(void);
static const uint32_t *tz_obszar(void);
static int bl_przed_snem = 50;
/* plynne zmiany podswietlenia (PWM P1.09) zamiast skoku - wlaczanie, uspienie,
 * przyciemnienie. Blokujace, krok co 10 ms (najwyzej ok. 0,5 s). */
static void bl_plynnie(int cel, int ms)
{
    int od = backlight, kroki = ms / 10;
    if (kroki < 1) kroki = 1;
    for (int i = 1; i <= kroki; i++) { backlight_set(od + (cel - od) * i / kroki); delay_ms(10); wdt_feed(); }
}
static bool przyc;                                 /* ekran przyciemniony przed uspieniem */
static int bl_przed_przyc = 50;
static void bl_odciemnij(void) { if (przyc) { przyc = false; bl_plynnie(bl_przed_przyc, 150); } }
/* zrobione w uspiony licznik zrywa polaczenia BLE z czujnikami (tetno, predkosc, moc, pilot),
 * bo licznik trzymajacy jedyne polaczenie (np. SPD70W na kablu godzinami) nie pozwala czujnikowi zasnac. Po obudzeniu radio samo laczy
 * z powrotem (blec_poll). ANT+ nie ma polaczen, zostaje. Opis v0.51 w FW_NAME mowil, ze to jest, a kod tego nie robil.
 * ble_przez_sen: przywracamy tylko to, co sami wylaczylismy ("hr ble 0" z konsoli zostaje wylaczone). */
static bool ble_przez_sen;
static void uspij(void)
{
    if (uspiony) return;
    uspiony = true;
    if (radio_on && !radio_ble_wyl()) { radio_ble_enable(false); ble_przez_sen = true; }
    if (staty.stan != ST_STOP) tz_zapisz();        /* przed uspieniem - na wypadek rozladowania */
    /* sam BL_EN NIE gasi podswietlenia - swieci tez przez PWM P1.09. Uspiony licznik mial
     * caly bialy ekran (panel po DISPOFF jest bialy, podswietlenie dalej z PWM). Gasimy oba. */
    int bl_teraz = przyc ? bl_przed_przyc : backlight;
    if (bl_teraz > 0) bl_przed_snem = bl_teraz;    /* ciemny (start od kabla) nie nadpisuje jasnosci na obudzenie */
    przyc = false;
    bl_plynnie(0, SJ(PLYNNIE_MS));                 /* powoli gasnie */
    pin_clr(LCD_PIN_BL_EN);
    pin_set(LCD_PIN_CS); lcd_cmd(0x28); lcd_cmd(0x10); pin_clr(LCD_PIN_CS);   /* DISPOFF, SLPIN */
    uart_stop();
    NRF_P0->PIN_CNF[GPS_PIN_TX & 31] = 2u;
    NRF_P0->PIN_CNF[GPS_PIN_RX & 31] = 2u;
    pin_clr(GPS_PIN_POWER_EN);
    g_speed10 = 0; g_fix = 0;                      /* GPS wylaczony - stara predkosc nie moze uzbrajac alarmu */
}
static void ui_draw_new(uint32_t now);
static void obudz(void)
{
    if (!uspiony) return;
    uspiony = false;
    /* BEZ warunku radio_on. Uspiony (autowyl), potem "wylaczony przy kablu" (radio_stop): przy budzeniu
     * radio jeszcze stalo, wiec BLE nie wracalo, a znacznik ginal - licznik nie szukal juz zadnego czujnika BLE. */
    if (ble_przez_sen) { ble_przez_sen = false; radio_ble_enable(true); }
    pin_set(GPS_PIN_POWER_EN);
    NRF_P0->PIN_CNF[GPS_PIN_TX & 31] = 1u;          /* wyjscie */
    NRF_P0->PIN_CNF[GPS_PIN_RX & 31] = 0u;          /* wejscie */
    uart_start();
    pin_set(LCD_PIN_CS); lcd_cmd(0x11); delay_ms(120); pin_clr(LCD_PIN_CS);   /* SLPOUT */
    if (ui_mode) ui_draw_new(millis());            /* najpierw aktualny obraz w pamieci ekranu, potem wlaczenie i swiatlo */
    pin_set(LCD_PIN_CS); lcd_cmd(0x29); pin_clr(LCD_PIN_CS);   /* DISPON */
    backlight_set(0);
    pin_set(LCD_PIN_BL_EN);
    bl_plynnie(bl_przed_snem, SJ(PLYNNIE_MS));                /* powoli sie rozjasnia */
}

/* "wylaczony przy kablu": ekran ciemny, GPS i radio stop, ladowanie i konsola USB dzialaja */
static bool wyl_kabel;
static void wyl_kabel_wejdz(void)
{
    if (wyl_kabel) return;
    wyl_kabel = true;
    if (staty.stan != ST_STOP) tz_zapisz();        /* trening zostaje */
    radio_stop();
    uspij();
}
static void wyl_kabel_wyjdz(void)                  /* POWER: wlaczenie */
{
    if (!wyl_kabel) return;
    wyl_kabel = false;
    obudz();
    if (!radio_on) radio_start();
}

/* ------------------------------------------------------------------ wylaczanie */
static bool krz_brudny;                        /* definicje nizej, przy krzyzowce */
static uint32_t krz_zapis_t;
static void krz_zapis_task(uint32_t now);
static void wyl_kabel_wejdz(void);
/* domkniecie zapisow przy wylaczeniu i przed "rox restart/zimny/bootloader" (radio juz stoi, flash przez NVMC):
 * nastawy i lista czujnikow, takze ponowienie listy, gdy poprzedni zapis sie nie udal. Wczesniej restart tracil zapis w toku. */
void rox_zapisy_domknij(void)
{
    pamiec_wymus();
    if (sj_czeka) { sj_zapisz(); pamiec_wymus(); }
    if (prz_niezapisane()) { prz_zapisz(); pamiec_wymus(); }
    jazda_domknij();
    for (int i = 0; i < 4; i++) {                                      /* 65: do 4 prob, kazda w nastepne wolne miejsce */
        if (!lcz_czeka && (!lcz_weryf || lcz_zapisane(&g_lcz, (const uint32_t *)LCZ_STRONA))) break;
        lcz_zapisz(); pamiec_wymus();
    }
    lcz_weryf = false;
}
static void power_off(void)
{
    /* z kablem USB nie wylaczamy procesora (w SYSTEMOFF ladowarka stoi bez nadzoru = licznik by sie nie
     * ladowal, a kabel i tak budzi), tylko "wylaczony przy kablu": ekran ciemny, radio stop, ladowanie dziala.
     * Wyjecie kabla -> prawdziwe wylaczenie, POWER -> wlaczenie. Przy USB ekran ladowania zamiast wylaczenia. */
    if (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) { wyl_kabel_wejdz(); return; }
    chg_piny(CHG_OFF);                             /* GPIO przezywa SYSTEMOFF - ladowarka bez nadzoru NTC nie moze zostac wlaczona */
    radio_stop();                                  /* POWER/CLOCK wolne od SoftDevice */
    if (krz_brudny) { krz_zapis_t = millis(); krz_zapis_task(millis()); }   /* wybor sprzed 10 s tez zostaje */
    pamiec_wymus();                                /* radio stoi, wiec kasowanie strony sie uda */
    rox_zapisy_domknij();                          /* 65: nastawy i lista czujnikow */
    NRF_POWER->GPREGRET2 = bg_ok(NRF_POWER->GPREGRET2);   /* swiadome wylaczenie to nie awaria startu (GPREGRET2 przezywa SYSTEMOFF) */
    text_row(4, "", C_WHITE, C_BLACK);
    text_row(5, "  WYLACZANIE", C_YELLOW, C_BLACK);
    dzw(1000, 150);
    delay_ms(200);
    beep_poll();
    led_rgb(0, 0, 0);
    pin_clr(GPS_PIN_POWER_EN);                     /* GPS bez zasilania */
    { uint32_t t0 = millis();                      /* czekamy na puszczenie, inaczej od razu sie obudzi */
      while (pin_read(BTN_PIN_POWER) && millis() - t0 < 10000) wdt_feed(); }
    delay_ms(100);
    if (przyc) { przyc = false; }
    bl_plynnie(0, SJ(PLYNNIE_MS)); pin_clr(LCD_PIN_BL_EN);    /* najpierw podswietlenie (PWM i BL_EN), potem DISPOFF */
    pin_set(LCD_PIN_CS);
    lcd_cmd(0x28);                                 /* DISPOFF */
    lcd_cmd(0x10);                                 /* SLPIN */
    pin_clr(LCD_PIN_CS);
    pin_clr(LCD_PIN_BL_EN);
    NRF_PWM0->TASKS_STOP = 1;
    delay_ms(5);
    /* po
     * wylaczeniu PWM piny wracaja do OUT, a tam bylo 1 = podswietlenie na pelno (PWM 0 % to staly stan NISKI),
     * akurat gdy panel po DISPOFF jest bialy. Najpierw OUT = 0, potem odlaczenie PWM. */
    pin_clr(LCD_PIN_BL_PWM); pin_clr(LED_PIN_CH0); pin_clr(LED_PIN_CH1); pin_clr(LED_PIN_CH2);
    NRF_PWM0->ENABLE = 0;
    /* trzy piny diody LED (P1.08, P0.07, P0.08) odlaczone od bufora (PIN_CNF = 2) przed SYSTEMOFF - GPIO przezywa
     * SYSTEMOFF, a wyjscia na 0 przy diodzie aktywnej niskim dawalyby staly prad. Podswietlenia (P1.09) nie ruszamy. */
    port_of(LED_PIN_CH0)->PIN_CNF[LED_PIN_CH0 & 31] = 2u;
    port_of(LED_PIN_CH1)->PIN_CNF[LED_PIN_CH1 & 31] = 2u;
    port_of(LED_PIN_CH2)->PIN_CNF[LED_PIN_CH2 & 31] = 2u;
    uart_stop();
    /* linie GPS odlaczone, zeby nie zasilaly wylaczonego modulu przez diody */
    NRF_P0->PIN_CNF[GPS_PIN_TX & 31] = 2u;
    NRF_P0->PIN_CNF[GPS_PIN_RX & 31] = 2u;
    NRF_TWIM0->ENABLE = 0;
    NRF_SPIM3->ENABLE = 0;
    /* budzenie: POWER (P1.05) poziom wysoki, bez podciagania */
    NRF_P1->PIN_CNF[5] = (0u << 2) | (2u << 16);   /* wejscie, SENSE = High */
    NRF_P0->LATCH = 0xFFFFFFFFu;
    NRF_P1->LATCH = 0xFFFFFFFFu;
    NRF_POWER->SYSTEMOFF = 1;
    for (;;) { __WFE(); }
}


/* ------------------------------------------------------------------ API dla konsoli USB (rox.h) */
uint32_t rox_resetreas;
static bool vbus_at_boot;
static bool crc_skip_set;
void rox_hfclk_start(void) { if (!radio_on) hfclk_start(); }
static uint8_t virt_mask;
static uint32_t virt_end;
uint32_t rox_millis(void) { return millis(); }
void rox_wdt_feed(void) { wdt_feed(); }
void rox_press(uint8_t mask, uint32_t ms) { if (ms < 1) ms = 1; if (ms > 10000) ms = 10000; virt_mask = mask; virt_end = millis() + ms; }
static nav_t nav;
void rox_jas_przes(int p) { jas.przes = p < -40 ? -40 : p > 50 ? 50 : p; jas.cel = jas_krzywa(jas.f, jas.przes); nav.jas_przes = (int8_t)jas.przes; }
void rox_backlight(int p) { if (p < 0 && !jas_auto) jas.jas = backlight; jas_auto = p < 0; if (p >= 0) backlight_set(p); }   /* p < 0 = automatycznie */
void rox_backlight_en(bool on) { pin_write(LCD_PIN_BL_EN, on); }
void rox_led(int r, int g, int b) { led_rgb(r, g, b); }
void rox_beep(uint32_t hz, uint32_t ms) { if (hz >= 100 && hz <= 20000) beep(hz, ms); }
void rox_gps_power(bool on) { pin_write(GPS_PIN_POWER_EN, on); }

/* Polecenie do MT3333 (tresc bez "$" i sumy). Czeka na koniec nadawania,
 * najwyzej 150 ms (70 znakow przy 9600 Bd = 73 ms). */
bool rox_gps_send(const char *body)
{
    int n = tel_nmea(body, (char *)gps_txb, sizeof gps_txb);
    if (n <= 0 || !NRF_UARTE0->ENABLE) return false;
    NRF_UARTE0->EVENTS_ENDTX = 0;
    NRF_UARTE0->TXD.PTR = (uint32_t)gps_txb;
    NRF_UARTE0->TXD.MAXCNT = (uint32_t)n;
    NRF_UARTE0->TASKS_STARTTX = 1;
    uint32_t t0 = millis();
    while (!NRF_UARTE0->EVENTS_ENDTX && millis() - t0 < 150) { }
    bool ok = NRF_UARTE0->EVENTS_ENDTX;
    NRF_UARTE0->TASKS_STOPTX = 1;
    return ok;
}
void rox_gps_info(tel_gps_t *g)
{
    g->fix = g_fix; g->used = g_used; g->view = g_view;
    g->ack_ok = g_ack_ok; g->ack_bad = g_ack_bad;
}
void rox_buzzer_pin(int mode)
{
    if (beep_on) return;
    if (mode == 2) pin_in(BUZZER_PIN, 0); else pin_out(BUZZER_PIN, mode != 0, false);
}
void rox_pwm0_hz(uint32_t hz)
{
    /* Do sprawdzania, czy piszczy PWM podswietlenia/diod. */
    if (hz < 10 || hz > 100000) return;
    uint32_t pre = 0;
    while (pre < 7 && (16000000u >> pre) / hz > 32767u) pre++;
    uint32_t top = (16000000u >> pre) / hz;
    if (top < 100) top = 100;
    if (top > 32767) top = 32767;
    NRF_PWM0->TASKS_STOP = 1;
    pwm_top = (uint16_t)top;
    NRF_PWM0->PRESCALER = pre;
    NRF_PWM0->COUNTERTOP = top;
    backlight_set(backlight);
    led_rgb(0, 0, 0);
}
bool rox_i2c(uint8_t a, const uint8_t *tx, uint32_t ntx, uint8_t *rx, uint32_t nrx) { return i2c_xfer(a, tx, ntx, rx, nrx); }
void rox_power_off(void) { power_off(); }
int rox_temp10(void) { return dps_ok ? (int)dps_tdec : INT16_MIN; }   /* temperatura do porad o zerowaniu miernika mocy */
int rox_status(char *b, int n)
{
    return snprintf(b, (size_t)n,
        "baro_ok=%d cisnienie_hPa=%ld.%ld temp_C=%s%ld.%ld\n"
        "swiatlo_ok=%d als=%lu f=%lu jasnosc_auto=%d cel=%d przes=%d\n"
        "rtc_ok=%d rtc=%02d:%02d:%02d rtc_data=20%02d-%02d-%02d pl=%02d rtc_z_gps=%lu\n"
        "gps_zdania=%lu gps_bajty=%lu fix=%d status=%c sat=%d/%d v_kmh=%d.%d utc=%s baud=%s pmtk_ok=%lu pmtk_zle=%lu poz=%s%ld.%07ld,%s%ld.%07ld\n"
        "adc_bat=%d adc_ntc=%d adc_vbus=%d vbus=%d chg_full=%d\n"
        "jasnosc=%d pwm_top=%u przyciski=%c%c%c%c%c czas_ms=%lu resetreas=%08lX crc_skip=%d\n",
        dps_ok, (long)(dps_pdeci / 10), (long)(dps_pdeci % 10), dps_tdec < 0 ? "-" : "",
        (long)((dps_tdec < 0 ? -dps_tdec : dps_tdec) / 10), (long)((dps_tdec < 0 ? -dps_tdec : dps_tdec) % 10),
        ltr_ok, (unsigned long)ltr_als, (unsigned long)jas.f, jas_auto, jas.cel, jas.przes, rtc_ok, rtc_h, rtc_m, rtc_s, rtc_rok, rtc_mies, rtc_dz, rtc_hpl, (unsigned long)rtc_ustawien,
        (unsigned long)gps_ok_sent, (unsigned long)gps_bytes, g_fix, g_status, g_used, g_view,
        g_speed10 / 10, g_speed10 % 10, g_time, gps_baud == UARTE_BAUDRATE_BAUDRATE_Baud9600 ? "9600" : "115200",
        (unsigned long)g_ack_ok, (unsigned long)g_ack_bad,
        g_lat < 0 ? "-" : "", (long)((g_lat < 0 ? -g_lat : g_lat) / 10000000), (long)((g_lat < 0 ? -g_lat : g_lat) % 10000000),
        g_lon < 0 ? "-" : "", (long)((g_lon < 0 ? -g_lon : g_lon) / 10000000), (long)((g_lon < 0 ? -g_lon : g_lon) % 10000000),
        adc_val[0], adc_val[1], adc_val[2], pin_read(VBUS_PIN_PRESENT), pin_read(CHG_PIN_FULL),
        backlight, (unsigned)pwm_top,
        pin_read(BTN_PIN_POWER) ? 'P' : '-', !pin_read(BTN_PIN_OK) ? 'O' : '-', !pin_read(BTN_PIN_BACK) ? 'B' : '-',
        !pin_read(BTN_PIN_UP) ? '+' : '-', !pin_read(BTN_PIN_DOWN) ? 'm' : '-', (unsigned long)millis(), (unsigned long)rox_resetreas, crc_skip_set);
}

/* "dane": biezace wartosci jazdy w jednej linii klucz=wartosc dla aplikacji telefonu
 * - zakladka Ride odpytuje to co sekunde przez konsole BLE.
 * -1 = brak danej (czujnik nie polaczony, brak pomiaru). */
static int wys_baro(int32_t hpa10);
int rox_dane(char *b, int n)
{
    int v = radio_speed10();
    return snprintf(b, (size_t)n,
        "v10=%d v10_gps=%d kad=%d moc=%d hr=%d bat=%d usb=%d fix=%d sat=%d temp10=%ld hpa10=%ld wys=%d jas=%d godz=%02d:%02d\n",
        v, g_fix ? g_speed10 : -1, radio_cadence(), radio_power(), radio_on ? (int)radio_hr() : -1,
        bat_pct, pin_read(VBUS_PIN_PRESENT), g_fix, g_used, dps_ok ? (long)dps_tdec : -9999L, dps_ok ? (long)dps_pdeci : -1L,
        dps_ok ? wys_baro(dps_pdeci) : -9999, backlight, rtc_hpl, rtc_m);
}

/* ------------------------------------------------------------------ strony i menu */
/* nawigacja ("+"/"-" strony, MENU = menu szybkie), logika w nav.c.
 * Bateria licznika w pasku kazdej strony i menu, baterie czujnikow na stronie Czujniki. */

static char toast[28]; static uint32_t toast_end;
static void pokaz(const char *t, uint32_t ms) { snprintf(toast, sizeof toast, "%s", t); toast_end = millis() + ms; }
/* Pisk przycisku: rodzaj wybiera uzytkownik i jest JEDNAKOWY dla wszystkich przyciskow - probka w menu = to, co potem slychac. "Rozne" = jak dawniej, wysokosc
 * zalezna od przycisku (klikanie bez patrzenia). Pierwszy ton od razu, drugi
 * z kolejki nut; gdy kolejka gra cos innego (np. ostrzezenie), drugiego nie dokladamy. */
static void pisk(uint32_t hz, int rodz, int glos)
{
    if (!glos || aud_on) return;
    uint32_t v = dzw_vol[glos], h2 = hz * 3 / 2;
    bool wolna = nuty_r == nuty_w;
    switch (rodz) {
    case NAV_DR_KLIK:  beep_vol(hz, 8, v); break;
    case NAV_DR_NISKI: beep_vol(hz / 3, 50, v); break;
    case NAV_DR_PODWOJNY: beep_vol(hz, 25, v); if (wolna) { rox_nuty_dodaj(0, 35, 0); rox_nuty_dodaj(hz, 25, v); } break;
    case NAV_DR_GORA:  beep_vol(hz, 35, v); if (wolna) rox_nuty_dodaj(h2, 45, v); break;
    case NAV_DR_DOL:   beep_vol(h2, 35, v); if (wolna) rox_nuty_dodaj(hz, 45, v); break;
    default:           beep_vol(hz, 40, v); break;
    }
}
#define PISK_HZ 2000u
static void klik(uint32_t hz) { int r = SJ(DZW_RODZ); pisk(r == NAV_DR_ROZNE ? hz : PISK_HZ, r, SJ(DZW_GLOS)); }
/* kursor listy czujnikow trzymany po URZADZENIU, nie po numerze wiersza - znalezione znikaja po 30 s (lcz_czysc)
 * i pojawiaja sie w trakcie, wiec wiersze sie przesuwaja, a kursor "uciekal" na inne urzadzenie (START dodawal nie to, co widac).
 * Wolane przed rysowaniem i przed obsluga klawisza. Gdy uzytkownik sam przesunal kursor (cz_poz != kurs_poz) - bierzemy nowe miejsce. */
static lcz_urz_t kurs_urz;
static bool kurs_ma;
static uint8_t kurs_poz;
static void cz_synch(void)
{
    if (nav.ekran != NAV_E_CZUJNIKI) { kurs_ma = false; return; }
    if (kurs_ma && nav.cz_poz == kurs_poz) {
        int p = lcz_poz_urz(&g_lcz, &kurs_urz);
        if (p >= 0) nav.cz_poz = (uint8_t)p;
        else if (nav.cz_ekr == NAV_CZ_ZASTAP) nav.cz_ekr = NAV_CZ_LISTA;          /* urzadzenie z pytania zniklo z listy */
    }
    nav_cz_ustaw(&nav, g_lcz.n_d, g_lcz.n_z);
    const lcz_urz_t *u = lcz_urz_poz(&g_lcz, nav.cz_poz);
    kurs_ma = u != 0;
    if (u) kurs_urz = *u;
    kurs_poz = nav.cz_poz;
    nav.cz_zast = u && nav.cz_poz <= nav.cz_nz && lcz_zastapi(&g_lcz, nav.cz_poz - 1) >= 0;
}
/* Jedna sciezka dla przyciskow fizycznych i pilota BLE: dzwiek klikniecia + nawigacja. Wolajacy robi
 * "ruch" (natychmiastowe przerysowanie) i menu_akcja() z wynikiem. Dlugi STOP (1 s) ma wlasny ton jak dotad. */
static int wejscie(int key, bool dlugi)
{
    static const uint16_t hz[] = {3000, 2000, 1500, 2500, 1200};      /* indeks = NAV_K_PW, OK, BK, PLUS, MINUS */
    klik(dlugi && key == NAV_K_BK ? 1000 : hz[key]);
    cz_synch();                                                        /* kursor listy czujnikow stoi przy swoim urzadzeniu */
    return nav_klawisz(&nav, key, dlugi);
}

/* wysokosc z cisnienia (atmosfera wzorcowa, 1013,25 hPa), tablica co 25 hPa od 1100 do 450, blad interpolacji < 2,5 m.
 * Bez kalibracji (pogoda zmienia ja o kilkadziesiat m) - dlatego na stronie z "~" i obok wysokosc z GPS. */
static int wys_baro(int32_t hpa10)
{
    static const int16_t t[27] = { -698, -502, -302, -97, 111, 323, 540, 762, 989, 1220, 1457, 1700, 1949, 2204, 2466,
                                   2735, 3012, 3297, 3591, 3894, 4206, 4530, 4865, 5213, 5574, 5951, 6344 };
    int32_t d = 11000 - hpa10;                    /* ile 0,1 hPa ponizej 1100 */
    if (d < 0) d = 0;
    if (d > 6499) d = 6499;
    int i = (int)(d / 250);
    return t[i] + (int)((t[i + 1] - t[i]) * (d - i * 250) / 250);
}

/* kolory ikon
 * jako 0xRRGGBB (fun_wyglad.c), tu zamiana na format panelu. */
static uint16_t kol24(uint32_t rgb) { return BGR((rgb >> 19) & 31, (rgb >> 10) & 63, (rgb >> 3) & 31); }
#define C_CIEMNY BGR(5, 10, 5)
static staty_t staty;                     /* definicja nizej; tu tylko do kropki zapisu */
/* Pasek: czarny, godzina, kropka zapisu (czerwona = jazda, zolta = pauza, bez napisu),
 * bateria ikona_bateria z blyskawica przy ladowaniu. Tytul tylko gdy sie miesci - strony z ikonami go
 * nie potrzebuja, ekrany bez ikon (Czujniki, GPS, Menu) tak. */
/* wskaznik krzyzowki w pasku - wariant kolorow do wyboru na liczniku (`wsk kolor 0|1|2`): 0 = szare, wybrana biala; 1 = wybrana w kolorze
 * ikony funkcji; 2 = wszystkie w kolorach ikon (wybrana jasna, reszta ciemniej); 3 = kolorowe wiersze (fun_kolor_wiersza). Po wyborze wariant zostanie domyslny. */
static krz_t krz;
static int wsk_kolor = 3;                    /* 3 = kazdy wiersz w swoim kolorze */
static int bat_widok;                         /* KRZ_BAT_* (ekran Baterie) */
static uint16_t skaluj(uint16_t c, int num, int den)  /* jasnosc koloru BGR 5-6-5 razy num/den */
{
    return (uint16_t)(((((c >> 11) * num) / den) << 11) | (((((c >> 5) & 63) * num) / den) << 5) | (((c & 31) * num) / den));
}
static void wskaznik_krz(void)
{
    static wsk_prost_t r[WSK_MAX];
    int n = wsk_licz(&krz, 16, 112, LCD_WIDTH / 2, 1, r, WSK_MAX);
    static const uint8_t szary[3] = { 14, 9, 5 }, szary_wyb[3] = { 31, 19, 9 };   /* poziomy 0..31 */
    static const uint8_t proc[3] = { 100, 60, 30 };
    for (int i = 0; i < n; i++) {
        const wsk_prost_t *p = &r[i];
        uint16_t ik = kol24(fun_wyglad(p->fun).rgb), k;
        int g = p->wyb ? szary_wyb[p->odl] : szary[p->odl];
        uint16_t sz = BGR(g, g * 2, g);
        if (wsk_kolor == 3) {   /* wariant 3: caly wiersz w kolorze wiersza, wybrana funkcja biezacego biala */
            const krz_poziom_t *wp = &krz.p[p->wiersz];
            uint16_t kw = kol24(fun_kolor_wiersza(wp->f, wp->n));
            k = (p->wyb && p->odl == 0) ? C_WHITE : skaluj(kw, p->wyb ? proc[p->odl] : proc[p->odl] * 2 / 3, 100);
        } else if (wsk_kolor == 1 && p->wyb) k = skaluj(ik, proc[p->odl], 100);
        else if (wsk_kolor == 2) k = skaluj(ik, p->wyb ? proc[p->odl] : proc[p->odl] / 3, 100);
        else k = sz;
        fb_fill(p->x, p->y, p->w, p->h, k);
    }
}
void rox_wsk_kolor(int w) { wsk_kolor = w < 0 || w > 3 ? 0 : w; }
static void pasek_tytulu(const char *t)
{
    /* bez baterii (ekran Baterie pod funkcja Bateria) i bez zegara (funkcja
     * Godzina w wierszu Czas). Kropka zapisu calkiem z lewej, na ekranach jazdy wskaznik krzyzowki na srodku,
     * w menu tytul. */
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data);
    fb_fill(0, 0, LCD_WIDTH, 18, C_BLACK);
    if (staty.stan != ST_STOP) {
        uint16_t k = staty.stan == ST_JAZDA ? C_RED : C_YELLOW;
        for (int j = 0; j < 9; j++) for (int i = 0; i < 9; i++) {
            int dx = 2 * i - 8, dy = 2 * j - 8;
            if (dx * dx + dy * dy <= 72) fb_fill(3 + i, 5 + j, 1, 1, k);
        }
    }
    if (nav.ekran == NAV_E_STRONA) wskaznik_krz();
    else if (t && t[0]) fb_text(sm, (LCD_WIDTH - rf_width(sm, t)) / 2, 15, t, C_GRAY);
    fb_fill(0, 17, LCD_WIDTH, 1, C_CIEMNY);
}
/* ikona wysrodkowana w punkcie (cx, cy) */
static void fb_ikona(const uint8_t *ik, int cx, int cy, uint16_t k)
{
    ikona_rysuj(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, ik, cx - ik[0] / 2, cy - ik[1] / 2, k);
}
static void ui_draw_sensors(void)                 /* uklad z6: 4 czujniki po 34 px; bateria licznika jest w pasku */
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data);
    static const char *const nm[4] = {"T\xC4\x99tno", "Pr\xC4\x99" "dko\xC5\x9B\xC4\x87", "Kadencja", "Moc"};
    char s[24];
    pasek_tytulu("Czujniki");
    for (int i = 0; i < 4; i++) {
        int y0 = 21 + i * 34;
        czj_info_t in;
        bool ok = radio_czujnik_info(i, &in);
        fb_text(sm, 4, y0 + 15, nm[i], ok ? C_WHITE : C_GRAY);
        fb_right(sm, y0 + 15, ok ? (in.src == 1 ? "ANT+" : "BLE") : "brak", ok ? C_CYAN : C_GRAY);
        if (!ok) continue;
        if (!in.bat.known) { fb_text(sm, 4, y0 + 30, "bateria ?", C_GRAY); continue; }
        uint16_t col = in.bat.status >= BAT_ST_CRIT ? C_RED : in.bat.status == BAT_ST_LOW ? C_YELLOW : C_GREEN;
        if (in.bat.pct >= 0) {
            fb_fill(4, y0 + 20, 62, 10, C_GRAY);  /* ramka */
            fb_fill(5, y0 + 21, 60, 8, C_BLACK);
            fb_fill(5, y0 + 21, in.bat.pct * 60 / 100, 8, col);
            snprintf(s, sizeof s, "%d%%", in.bat.pct);
            fb_text(sm, 72, y0 + 30, s, col);
        } else {
            fb_text(sm, 4, y0 + 30, bat_status_name(in.bat.status), col);   /* bez procentu: slowo (nowa/dobra/ok/niska/krytyczna) */
        }
    }
}
/* wiersz strony: opis malym krojem nad wartoscia 20 px (41 px na wiersz; pomiary krojow: male 19+4, srednie 28+6 px) */
static void wiersz(int y0, const char *nazwa, const char *wart, uint16_t col)
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data), *m = ROXF_MID20(rox_fonts_data);
    fb_text(sm, 4, y0 + 16, nazwa, C_GRAY);
    fb_right(m, y0 + 40, wart, col);
}
static void ui_draw_wysokosc(void)
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data);
    char s[24];
    pasek_tytulu(nav_strona_nazwa(NAV_S_WYSOKOSC));
    if (dps_ok) snprintf(s, sizeof s, "~%d m", wys_baro(dps_pdeci));
    wiersz(21, "Z barometru", dps_ok ? s : "--", dps_ok ? C_WHITE : C_GRAY);
    if (g_alt_ok) snprintf(s, sizeof s, "%d m", g_alt);
    wiersz(62, "Z GPS", g_alt_ok ? s : "--", g_alt_ok ? C_WHITE : C_GRAY);
    if (dps_ok) {
        int32_t ta = dps_tdec < 0 ? -dps_tdec : dps_tdec;
        fb_text(sm, 4, 119, "Ci\xC5\x9Bnienie i temp.", C_GRAY);
        snprintf(s, sizeof s, "%ld.%ld hPa", (long)(dps_pdeci / 10), (long)(dps_pdeci % 10));
        fb_text(sm, 4, 140, s, C_CYAN);
        snprintf(s, sizeof s, "%s%ld.%ld\xC2\xB0" "C", dps_tdec < 0 ? "-" : "", (long)(ta / 10), (long)(ta % 10));
        fb_right(sm, 140, s, C_CYAN);
    }
}
static void ui_draw_gps(void)
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data);
    char s[24];
    pasek_tytulu("GPS");
    wiersz(21, "Stan", g_status == 'A' ? "FIX" : gps_ok_sent ? "szukam" : "brak danych", g_status == 'A' ? C_GREEN : C_YELLOW);
    snprintf(s, sizeof s, "%d / %d", g_used, g_view);
    wiersz(62, "Satelity", s, C_WHITE);
    if (g_status == 'A') {
        int32_t la = g_lat < 0 ? -g_lat : g_lat, lo = g_lon < 0 ? -g_lon : g_lon;
        snprintf(s, sizeof s, "%ld.%05ld %c", (long)(la / 10000000), (long)(la % 10000000 / 100), g_lat < 0 ? 'S' : 'N');
        fb_text(sm, 4, 122, s, C_WHITE);
        snprintf(s, sizeof s, "%ld.%05ld %c", (long)(lo / 10000000), (long)(lo % 10000000 / 100), g_lon < 0 ? 'W' : 'E');
        fb_text(sm, 4, 140, s, C_WHITE);
    }
    snprintf(s, sizeof s, "UTC %s", g_time);
    fb_right(sm, g_status == 'A' ? 104 : 140, s, C_GRAY);
}
static void fun_dane(fun_dane_t *d);
/* strona Jazda = "4 pola" (predkosc, moc, tetno, dystans): ikona + liczba do prawej,
 * bez jednostek. GPS i barometr sa na swoich stronach (GPS, Wysokosc i baro). */
static void ui_draw_jazda(void)
{
    const uint8_t *m = ROXF_MID20(rox_fonts_data);
    static const uint16_t id[4] = { 1, 105, 126, 4 };
    fun_dane_t d; fun_dane(&d);
    char v[16];
    pasek_tytulu("");
    for (int n = 0; n < 4; n++) {
        int y = 19 + n * 35;
        if (n) fb_fill(0, y - 1, LCD_WIDTH, 1, C_CIEMNY);
        fun_wyglad_t w = fun_wyglad(id[n]);
        fb_ikona(w.ikona, 16, y + 17, kol24(w.rgb));
        bool ok = fun_wartosc(id[n], &d, v, sizeof v);
        fb_text(m, LCD_WIDTH - 6 - rf_width(m, v), y + 27, v, ok ? C_WHITE : C_GRAY);
    }
}
/* menu jako lista z ikonami, wybrany na tle w kolorze ikony, wartosc ustawienia po
 * prawej. bez napisu "Menu" i bez kresek stron na dole; 5 wierszy, lista sie przewija. Pozycje bez zmian (nav.c). */
static void ui_draw_menu(void)
{
    static int gora;
    pasek_tytulu("");
    menu_rys(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &nav, &gora, SJ(DZW_GLOS), SJ(KOLO_ROZM));
}
/* : Menu > Czujniki otwiera od razu liste - dodane (sparowane), potem widziane teraz; skan dziala sam w tle.
 * Rysowanie w lista_rys.c (ten sam kod daje podglad na PC), przyciski w nav.c, lista i zapis w lista_czuj.c. */
/* :
 * dodane, pod nimi "Szukaj", a znalezione dopiero po jego wybraniu; bez napisu u gory. Zastepuje skan samoczynny z  */
#define CZ_SZUKAJ_MS 30000u                        /* ANT+ zmienia typ czujnika co kilka s, wiec krocej mogloby cos pominac */
static bool cz_szukal;                             /* od otwarcia listy bylo szukanie (znalezione zostaja na liscie, dopoki jest otwarta) */
static void ui_draw_czujniki(void)
{
    static lcz_stan_t st[LCZ_DOD_MAX];
    cz_synch();                                    /* (zawiera nav_cz_ustaw) */
    for (int i = 0; i < g_lcz.n_d; i++) { int b; st[i].pol = radio_urz_stan(&g_lcz.d[i], &b); st[i].bat = (int8_t)b; }
    pasek_tytulu(0);                               /* sama kropka zapisu, bez napisu */
    if (nav.cz_ekr == NAV_CZ_LISTA) {
        int g = nav.cz_gora;
        lcz_rys_lista(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &g_lcz, nav.cz_poz, &g, st, radio_lista_szuka() ? LCZ_SZ_TRWA : cz_szukal ? LCZ_SZ_KONIEC : LCZ_SZ_NIE, millis());
        nav.cz_gora = (int16_t)g;
    } else if (nav.cz_ekr == NAV_CZ_ZASTAP) {      /* "Zastapic?" - nowe znalezione zamiast dodanego tego samego rodzaju i radia */
        int k = lcz_zastapi(&g_lcz, nav.cz_poz - 1);
        if (k >= 0) lcz_rys_zastap(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &g_lcz.z[nav.cz_poz - 1], &g_lcz.d[k]);
    } else {
        int k = nav.cz_poz - 1 - nav.cz_nz;        /* > = 0: nav_cz_ustaw wraca do listy, gdy kursor nie stoi na dodanym */
        lcz_rys_szcz(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &g_lcz.d[k], &st[k], nav.cz_ekr == NAV_CZ_USUN);
    }
}
static kp_t kpom;                                  /* pomiar obwodu z GPS, dziala tylko przy otwartym ekranie pomiaru */
static void ui_draw_kolo(void)                     /* Menu > Kolo, rysuje lista_rys.c (ten sam kod daje podglad PNG) */
{
    pasek_tytulu(0);
    kolo_rys(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &nav, (int)KOLO_MM(), &kpom);
}
static void ui_draw_jasnosc(void) { jasnosc_rys(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, nav.jas_przes, backlight); }

/* akcje z menu szybkiego */
static bool pcal_czeka;
/* krz (menu krzyzowka, krzyz.c - uklad domyslny + zestaw A) zadeklarowany wyzej */
static staty_t staty;                     /* statystyki jazdy (staty.c) */
/* trening w toku zapisywany we flash (tren_zap.h) - co 2 min jazdy, przy uspieniu, przy wylaczeniu
 * i przy zakonczeniu (zapis ze stanem STOP = nic do wznowienia). Po starcie niezakonczony trening wraca jako PAUZA. */
static uint32_t tz_nr, t_tz;
static bool tz_czeka;
static const uint32_t *tz_obszar(void) { return (const uint32_t *)TZ_OD; }
static staty_t sym_staty;
static bool sym_odlozony;                                  /* prawdziwy trening czeka w sym_staty */
static void tz_zapisz(void)
{
    if (sym_odlozony) { tz_czeka = false; return; }   /* udawana jazda nie trafia do zapisu */
    if (!pamiec_wolna()) { tz_czeka = true; return; }   /* trwa zapis ukladu - nastepna sekunda */
    tz_czeka = false;
    int w = tz_wolne(tz_obszar());
    if (w < 0) return;                                    /* pelny - kasowanie przy wylaczeniu albo starcie (bez radia) */
    static uint32_t b[TZ_SLOW];
    tz_spakuj(&staty, ++tz_nr, b);
    int a = tz_adres(w);
    pamiec_zapisz_str(TZ_OD + (uint32_t)(a / 1024) * 0x1000u, b, TZ_SLOW, a % 1024, false);
    t_tz = millis();
}
static void tz_kasuj_obszar(void)                          /* tylko bez radia */
{
    for (int p = 0; p < TZ_STRON; p++) if (!tz_pusty(tz_obszar(), p)) pamiec_kasuj_teraz(TZ_OD + (uint32_t)p * 0x1000u);
}
/* dane dodatkow (TSS, strefy, podjazdy...) we flash razem z treningiem - tylko przy wylaczaniu i restarcie (radio stoi) */
static uint32_t dod_wersja(void) { uint32_t h = 2166136261u; for (const char *c = __DATE__ __TIME__; *c; c++) { h ^= (uint8_t)*c; h *= 16777619u; } return h; }
static bool dod_wrocily;                                   /* przy starcie dane dodatkow wrocily z flash */
static void jazda_domknij(void)                            /* 67: trening w toku zostaje na nastepne wlaczenie */
{
    bool dod = true;
    if (sym_odlozony) { staty = sym_staty; sym_odlozony = false; dod_sym.wl = dod_sym.proba = false; dod = false; }   /* wraca prawdziwy */
    if (staty.stan == ST_STOP) return;
    if (tz_wolne(tz_obszar()) < 0) tz_kasuj_obszar();
    tz_zapisz(); pamiec_wymus();
    if (!dod) return;
    static uint32_t b[DOD_ZAPIS_SLOW];
    int n = dod_zapis(b, DOD_ZAPIS_SLOW, dod_wersja(), &staty);
    for (int p = 0; p * 1024 < n; p++) {
        uint32_t s = DOD_ZAPIS_STRONA + (uint32_t)p * 0x1000u;
        pamiec_kasuj_teraz(s);
        for (int o = p * 1024; o < n && o < (p + 1) * 1024; o += 256) {   /* pamiec.c bierze najwyzej 256 slow naraz */
            pamiec_zapisz_str(s, b + o, n - o > 256 ? 256 : n - o, o % 1024, false); pamiec_wymus();
        }
        wdt_feed();
    }
}
/* strojenie - odczyt przy starcie, zapis po zmianie (wpisy dopisywane, kasowanie strony tylko bez radia) */
/* lista dodanych urzadzen we flash (lista_czuj.h, strona 0xD8000) - wpisy dopisywane, kasowanie strony tylko bez radia
 * (start, wylaczanie); jak nastawy (sj_*). Brak zapisu = dawne "moje czujniki". */
static bool lcz_czeka;
static void lcz_zapisz(void)
{
    if (!pamiec_wolna()) { lcz_czeka = true; return; }
    const uint32_t *s = (const uint32_t *)LCZ_STRONA;
    int w = lcz_wolny(s);
    if (w < 0) { lcz_czeka = true; if (!radio_on) { pamiec_kasuj_teraz(LCZ_STRONA); w = 0; } else return; }   /* pelna: przy wylaczeniu */
    lcz_czeka = false;
    uint32_t b[LCZ_SLOT];
    int n = lcz_spakuj(&g_lcz, b);
    pamiec_zapisz_str(LCZ_STRONA, b, n, w * LCZ_SLOT, false);
    lcz_weryf = true;                                /* po zakonczeniu zapisu sprawdz wynik (lcz_zapis_sprawdz) */
}
/* pamiec.c po nieudanym zapisie (5 prob albo zla zawartosc) po prostu konczy zlecenie, a miejsce zostaje zuzyte -
 * dawniej lista zostawala wtedy tylko w RAM i znikala po restarcie. Teraz sprawdzamy zawartosc strony i ponawiamy w nastepne wolne miejsce. */
static void lcz_zapis_sprawdz(void)
{
    if (!lcz_weryf || !pamiec_wolna()) return;
    lcz_weryf = false;
    if (!lcz_zapisane(&g_lcz, (const uint32_t *)LCZ_STRONA)) lcz_czeka = true;
}
static void lcz_start(void)                         /* przed radiem */
{
    const uint32_t *s = (const uint32_t *)LCZ_STRONA;
    int n = lcz_najnowszy(s);
    lcz_domyslne(&g_lcz);
    if (n >= 0) lcz_rozpakuj(&g_lcz, s + n * LCZ_SLOT);
    if (lcz_wolny(s) < 0) { pamiec_kasuj_teraz(LCZ_STRONA); if (n >= 0) { lcz_zapisz(); pamiec_wymus(); } }
}
static bool sj_czeka;
static void sj_zastosuj(void)                      /* nastawy -> pola modulow, ktore trzymaja kopie */
{
    akc.prog_ruch = (uint16_t)SJ(RUCH_MG); akc.prog_uderz = (uint16_t)SJ(WYP_MG);
    akc.prog_jazda = akc.prog_stoi = (uint16_t)SJ(WYP_V10); akc.prog_budz = (uint16_t)SJ(BUDZ_MG);
    akc.budz_probek = (uint8_t)(SJ(BUDZ_MS) / 20 < 1 ? 1 : SJ(BUDZ_MS) / 20 > 255 ? 255 : SJ(BUDZ_MS) / 20);
    aw.czas_ms = (uint32_t)SJ(AUTOWYL_S) * 1000u; aw.wyl_ms = (uint32_t)SJ(WYLACZ_S) * 1000u;
}
static void sj_zapisz(void)
{
    if (!pamiec_wolna()) { sj_czeka = true; return; }
    const uint32_t *s = (const uint32_t *)SJ_STRONA;
    int w = sj_wolny(s);
    if (w < 0) { sj_czeka = true; if (!radio_on) { pamiec_kasuj_teraz(SJ_STRONA); w = 0; } else return; }   /* pelna: przy wylaczeniu */
    sj_czeka = false;
    static uint32_t b[SJ_SLOW];
    sj_spakuj(b);
    pamiec_zapisz_str(SJ_STRONA, b, SJ_SLOW, w * SJ_SLOT, false);
}
static uint32_t prz_nr;
static void prz_zapisz(void)                        /* przebieg rowerow (dod_rower.h) */
{
    if (!pamiec_wolna()) return;                    /* prz_brudny zostaje - nastepna sekunda */
    int w = prz_wolne((const uint32_t *)PRZ_STRONA);
    if (w < 0) {                                    /* obie strony pelne: kasowanie tylko bez radia (wylaczanie) */
        int s = radio_on ? -1 : prz_do_kasowania((const uint32_t *)PRZ_STRONA);
        if (s < 0) return;
        pamiec_kasuj_teraz(PRZ_STRONA + (uint32_t)s * 0x1000u);
        w = prz_wolne((const uint32_t *)PRZ_STRONA);
        if (w < 0) return;
    }
    static uint32_t b[PRZ_SLOT];
    prz_spakuj(&prz, ++prz_nr, b);
    prz_brudny = false;
    pamiec_zapisz_str(PRZ_STRONA + (uint32_t)(w / PRZ_NA_STR) * 0x1000u, b, PRZ_SLOT, w % PRZ_NA_STR * PRZ_SLOT, false);
}
static void prz_start(void)                         /* przy starcie, przed radiem */
{
    prz_najnowszy((const uint32_t *)PRZ_STRONA, &prz, &prz_nr);
    int s = prz_do_kasowania((const uint32_t *)PRZ_STRONA);
    if (s >= 0) pamiec_kasuj_teraz(PRZ_STRONA + (uint32_t)s * 0x1000u);
}
static void sj_start(void)                          /* przy starcie, przed radiem */
{
    const uint32_t *s = (const uint32_t *)SJ_STRONA;
    int n = sj_najnowszy(s);
    if (n >= 0) sj_rozpakuj(s + n * SJ_SLOT);
    if (sj_wolny(s) < 0) { pamiec_kasuj_teraz(SJ_STRONA); if (n >= 0) { sj_zapisz(); pamiec_wymus(); } }
    sj_zastosuj();
}
int rox_stroj(char *b, int n, const char *nazwa, const char *wart)   /* konsola: lista / ustaw / domyslne */
{
    if (nazwa && !strcmp(nazwa, "domyslne")) { sj_domyslne(); sj_zastosuj(); sj_zapisz(); return snprintf(b, (size_t)n, "strojenie: fabryczne\n"); }
    if (nazwa && wart) {
        int id = sj_szukaj(nazwa);
        if (id < 0) return snprintf(b, (size_t)n, "BLAD: nie ma nastawy %s (lista: rox stroj)\n", nazwa);
        if (!sj_ustaw(id, (int32_t)atoi_f(wart))) return snprintf(b, (size_t)n, "BLAD: %s poza zakresem %ld..%ld\n", nazwa, (long)sj_def[id].min, (long)sj_def[id].max);
        sj_zastosuj(); sj_zapisz();
        return snprintf(b, (size_t)n, "%s = %ld %s (zapisane)\n", nazwa, (long)sj_w[id], sj_def[id].jedn);
    }
    return sj_lista(b, n);
}

static void tz_start(void)                                 /* przy starcie, przed radiem */
{
    staty_t z; uint32_t nr;
    bool jest = tz_najnowszy(tz_obszar(), &z, &nr) >= 0;
    if (jest) tz_nr = nr;
    bool wznow = jest && z.stan != ST_STOP;
    if (wznow) {
        staty = z; staty.stan = ST_PAUZA; staty.wolno_ms = 0;
        dod_wrocily = dod_odczyt((const uint32_t *)DOD_ZAPIS_STRONA, DOD_ZAPIS_SLOW, dod_wersja(), &staty);
    }
    bool pusty = true;
    for (int p = 0; p < TZ_STRON; p++) if (!tz_pusty(tz_obszar(), p)) pusty = false;
    /* pelny, trening zakonczony albo stare dane bez zadnego zapisu: czysty obszar */
    if (!pusty && (tz_wolne(tz_obszar()) < 0 || !wznow)) {
        tz_kasuj_obszar();
        if (wznow) { tz_zapisz(); pamiec_wymus(); }
    }
}
int rox_tren(char *b, int n)                               /* "rox trening": stan zapisu treningu */
{
    staty_t z; uint32_t nr = 0;
    int i = tz_najnowszy(tz_obszar(), &z, &nr);
    return snprintf(b, (size_t)n, "trening: stan=%d dyst=%lu m czas=%lu s; zapis: nr=%lu miejsce=%d/%d wolne=%d zapisany_stan=%d dodatki=%s\n",
        staty.stan, (unsigned long)(staty.jazda.dyst_mm / 1000), (unsigned long)(staty.jazda.czas_ms / 1000),
        (unsigned long)nr, i, TZ_MIEJSC, tz_wolne(tz_obszar()), i >= 0 ? z.stan : -1, dod_wrocily ? "wrocily" : "od_startu");
}
static void menu_akcja(int ak)
{
    if (ak == NAV_A_ZERUJ_MOC) krz_idz(&krz, FUN_EKRAN_CZUJNIKI);   /* jak dotad: wynik widac na Czujnikach */
    switch (ak) {
    case NAV_A_CZ_OTWORZ:                         /* sama lista dodanych, bez skanu */
        lcz_wyczysc_znalezione(&g_lcz);
        kurs_ma = false;                          /* nowe otwarcie - kursor od poczatku */
        if (!radio_on) radio_start();             /* lista bez radia byla pusta  - wlaczamy je */
        cz_szukal = false;
        if (!radio_on) pokaz("Radio wy\xC5\x82\xC4\x85" "czone", 2000);
        break;
    case NAV_A_CZ_SZUKAJ:                         /* kazde nacisniecie = szukanie od nowa */
        lcz_wyczysc_znalezione(&g_lcz);
        if (!radio_on) radio_start();
        radio_lista_skan(CZ_SZUKAJ_MS);
        cz_szukal = true;
        break;
    case NAV_A_CZ_DODAJ: {                        /* START na znalezionym: dodaj, zapisz we flash, polacz */
        int r = lcz_dodaj(&g_lcz, nav.cz_poz - 1, 0);
        if (r) {
            nav_cz_ustaw(&nav, g_lcz.n_d, g_lcz.n_z);
            /* kursor na "Szukaj". Gdy stawal na nowo dodanym, dalsze START-y otwieraly dane, pytanie
             * i usuwaly wlasnie dodany czujnik. */
            nav.cz_poz = 0; kurs_ma = false;
            lcz_zapisz();
            radio_lista_zastosuj();
        }
        pokaz(r == 2 ? "Zast\xC4\x85piono" : r ? "Dodano" : "Lista pe\xC5\x82na", 1500);
        break; }
    case NAV_A_CZ_USUN:                           /* potwierdzone usuniecie dodanego */
        if (lcz_usun(&g_lcz, nav.cz_poz - 1 - nav.cz_nz)) { lcz_zapisz(); radio_lista_zastosuj(); pokaz("Usuni\xC4\x99to", 1500); }
        nav_cz_ustaw(&nav, g_lcz.n_d, g_lcz.n_z);
        break;
    case NAV_A_KOLO_OTWORZ:                       /* ekran Kolo - pokazuje zapisane nastawy */
        for (int i = 0; i < NAV_KOLO_N; i++) nav.kolo_zap[i] = nav.kolo_mm[i] = (uint16_t)sj_w[SJ_KOLO_NR(i)];
        nav.kolo_rozm = nav.kolo_zrozm = (uint8_t)SJ(KOLO_ROZM);
        _Static_assert(NAV_KOLO_N == KOLO_N && PRZ_N == KOLO_N, "tyle samo kol w menu, nastawach i przebiegach");
        break;
    case NAV_A_KOLO_GPS:
        kp_start(&kpom, (int)KOLO_MM());
        break;
    case NAV_A_KOLO_ZAPISZ:                       /* od razu dla wszystkich obliczen (KOLO_MM), zapis jak inne nastawy; dystans liczy sie dalej z predkosci, bez skoku */
        sj_ustaw(SJ_KOLO_NR(nav.kolo_rozm), nav.kolo_mm[nav.kolo_rozm]);
        sj_ustaw(SJ_KOLO_ROZM, nav.kolo_rozm);
        sj_zastosuj(); sj_zapisz();
        pokaz("Zapisano", 1500);
        break;
    case NAV_A_ZERUJ_MOC: {
        int r = radio_pcal_start();
        pcal_czeka = r == 0;
        pokaz(r == 0 ? "Zerowanie..." : r == PCAL_BLK_NO_SENSOR ? "Brak miernika" : r == PCAL_BLK_NO_DATA ? "Brak danych mocy" :
              r == PCAL_BLK_MOVING ? "Zatrzymaj korb\xC4\x99" : r == PCAL_BLK_SETTLING ? "Chwil\xC4\x99, korba stoi?" :
              r == PCAL_BLK_BUSY ? "Zerowanie trwa" : "Radio wy\xC5\x82\xC4\x85" "czone", r == 0 ? 8000 : 2500);
        break; }
    case NAV_A_DZW_OTWORZ: nav.dzw_gl = (uint8_t)SJ(DZW_GLOS); nav.dzw_ro = (uint8_t)SJ(DZW_RODZ); break;
    case NAV_A_DZW_PROBA:                         /* od razu slychac wybor; rodzaj slychac tez przy wylaczonych dzwiekach */
        rox_nuty_stop();
        beep_end = millis();                      /* ucina klikniecie starym dzwiekiem */
        {
            int gl = nav.dzw_ekr == NAV_DZ_RODZ && !nav.dzw_gl ? 3 : nav.dzw_gl;
            pisk(PISK_HZ, nav.dzw_ro, gl);
            if (nav.dzw_ekr == NAV_DZ_RODZ && nav.dzw_ro == NAV_DR_ROZNE) {       /* "Rozne": po kolei tony przyciskow (START juz zagral) */
                static const uint16_t hz[] = { 1500, 2500, 1200, 3000 };           /* STOP,,, MENU - jak w wejscie() */
                for (int i = 0; i < 4; i++) { rox_nuty_dodaj(0, 60, 0); rox_nuty_dodaj(hz[i], 40, dzw_vol[gl]); }
            }
        }
        break;
    case NAV_A_DZW_ZAPISZ:
        sj_ustaw(SJ_DZW_GLOS, nav.dzw_gl); sj_ustaw(SJ_DZW_RODZ, nav.dzw_ro);
        sj_zastosuj(); sj_zapisz();
        break;
    case NAV_A_USPIJ: power_off(); break;
    case NAV_A_JAS_ZMIANA: rox_jas_przes(nav.jas_przes); if (!jas_auto) rox_backlight(-1); break;
    }
}
static void pcal_wynik(void)                      /* wynik zerowania z miernika -> komunikat */
{
    if (!pcal_czeka) return;
    int st = radio_pcal_state(), off;
    if (st == PCAL_ST_OK) {
        char t[28];
        if (radio_pcal_offset(&off)) snprintf(t, sizeof t, "Zero OK: %d", off); else snprintf(t, sizeof t, "Zero OK");
        pokaz(t, 4000); pcal_czeka = false; radio_pcal_ack();
    } else if (st == PCAL_ST_FAIL || st < 0) { pokaz("Zerowanie nieudane", 4000); pcal_czeka = false; radio_pcal_ack(); }
}

/* ------------------------------------------------------------------ krzyzowka */
/* Menu "krzyzowka": +/- poziom, START/STOP funkcja w poziomie, kazdy poziom pamieta
 * wybor; dlugi START = trening start/pauza, dlugi STOP = okrazenie, STOP 3 s = koniec jazdy (z potwierdzeniem).
 * Sterowanie zaakceptowane (zestaw A). Logika w krzyz.c, staty.c, funkcje.c. */
/* uklad z telefonu i wybor w poziomach przetrwaja wylaczenie. Zapis 10 s po ostatniej zmianie
 * (przyciski), zeby przy szybkim klikaniu nie kasowac strony flash co chwile; z telefonu od razu. */
static krz_tekst_t krz_tx = { .zestaw = 'A' };
static bool krz_brudny;
static uint32_t krz_zapis_t;
static void krz_zmiana(uint32_t za_ms) { krz_brudny = true; krz_zapis_t = millis() + za_ms; }
static void krz_zapis_task(uint32_t now)
{
    if (!krz_brudny || (int32_t)(now - krz_zapis_t) < 0) return;
    krz_brudny = false;
    if (!pamiec_wolna()) { krz_brudny = true; return; }   /* poprzedni zapis jeszcze trwa */
    static uint32_t b[KRZ_ZAP_SLOW];
    krz_t k = krz; k.akt = k.start;            /* sam aktywny poziom nie jest powodem do zapisu */
    int n = krz_spakuj(&k, krz_tx.zestaw, b);
    krz_dodatki_wpisz(b, strefy_ust.ftp, (uint8_t)strefy_ust.hr_max);   /* FTP i tetno maks. */
    krz_opcja_baterie_wpisz(b, bat_widok);
    krz_t s; char z;
    int ost = krz_strona_czytaj(pamiec_odczyt(), &s, &z);
    if (ost >= 0 && !memcmp(pamiec_odczyt() + ost * n, b, (size_t)n * 4)) return;   /* juz zapisane */
    int w = krz_strona_wolne(pamiec_odczyt());
    if (w >= 0) pamiec_zapisz(b, n, w * n, false);
    else if (!radio_on) pamiec_zapisz(b, n, 0, true);   /* strona pelna: kasowanie tylko bez radia */
    else { krz_brudny = true; krz_zapis_t = now + 60000u; }
    /* kasowanie przy nasluchu ANT nigdy sie nie udaje, a zlecenie blokowalo kolejke
     * pamieci do wylaczenia - stal zapis treningu i strojenia. Uklad zapisze sie przy wylaczeniu (power_off). */
}
void rox_strefy_zmiana(void) { krz_zmiana(0); }   /* "strefy ftp/hrmax" z konsoli - zapis od razu */
int rox_krz(const char *linia, char *b, int n)   /* polecenia "funkcje" i "krz ..." (konsola USB i BLE) */
{
    bool zap;
    int k = krz_tekst(&krz, &krz_tx, linia, b, n, &zap);
    if (zap) krz_zmiana(0);
    return k;
}
static uint32_t koniec_potw_do;           /* "Zakonczyc jazde?" czeka na START */
static int v10_teraz(void)                /* czujnik kola ma pierwszenstwo */
{
    spd_krok_spadku_ms = (uint32_t)SJ(V_SPADEK); spd_okno_sr_ms = (uint32_t)SJ(V_SREDNIA);
    int v = radio_speed10();
    if (v < 0) return g_speed10;
    /* : predkosc gotowa z SPD70W
     * (0xFF70) idzie dalej bez progu postoju, bez postoju z GPS i bez sredniej - znieksztalcilyby wartosc, ktora czujnik juz policzyl (0 = stoi tez od niego) */
    if (radio_speed_wlasny()) return v;
    /* ponizej granicy postoju = 0 (nastawa v_min) */
    /* 0 przekazane dalej, zeby licznik czasu postoju z GPS tez sie wyzerowal (inaczej po wolnym
     * ruszeniu GPS od razu dawal 0, bez czekania 3 s) */
    if (v < (int)SJ(V_MIN)) v = 0;
    /* postoj z GPS dla czujnikow, ktore go nie zglaszaja (wolane z kilku miejsc - stan zalezy od czasu) */
    static spd_gps_t gs;
    return spd_gps_stoi(&gs, v, g_fix ? g_speed10 : -1, millis(), (int)SJ(GPS_STOJ_V10), (uint32_t)SJ(GPS_STOJ_MS), (int)SJ(GPS_STOJ_CZ));
}
static int wys_teraz(bool *ok)            /* barometr (plynniejszy), bez niego GPS */
{
    if (dps_ok) { *ok = true; return wys_baro(dps_pdeci); }
    *ok = g_alt_ok;
    return g_alt;
}
static void fun_dane(fun_dane_t *d)
{
    d->st = &staty;
    /* na ekran co 0,5 km/h z progiem; staty_teraz bierze pelna dokladnosc */
    static int v_pok = -1;
    d->v10 = spd_ekran(&v_pok, v10_teraz(), (int)SJ(V_KROK), (int)SJ(V_PROG));
    d->hr = radio_on ? (int)radio_hr() : -1;
    d->pwr = radio_power();
    d->prawa = radio_balans();
    d->cad = radio_cadence();
    d->alt = wys_teraz(&d->alt_ok);
    d->hpa10 = dps_ok ? (int)dps_pdeci : -1;
    d->temp10 = (int)dps_tdec; d->temp_ok = dps_ok;
    d->bat = bat_pct;
    d->sat_u = g_used; d->sat_v = g_view;
    if (dod_sym.wl) {                                  /* udawana jazda do testow */
        d->v10 = spd_ekran(&v_pok, dod_sym.v10, (int)SJ(V_KROK), (int)SJ(V_PROG));
        d->hr = dod_sym.hr; d->pwr = dod_sym.pwr; d->cad = dod_sym.cad;
        d->alt = dod_sym.alt_cm / 100; d->alt_ok = true; d->temp10 = dod_sym.temp10; d->temp_ok = true;
    }
    d->godz = rtc_hpl; d->min = rtc_m; d->sek = rtc_s; d->zegar_ok = rtc_ok;
}
static wykres_t wyk;
static uint32_t dod_przes_ms;              /* o tyle "dod przewin" wyprzedzil zegar licznika */
static void dod_teraz(const staty_wej_t *s, const fun_dane_t *d, uint32_t dt)
{
    dod_wej_t w = { .now_ms = millis() + dod_przes_ms, .dt_ms = dt, .st = &staty, .v10 = s->v10, .hr = s->hr, .pwr = s->pwr, .cad = s->cad,
        .alt_ok = dps_ok, .pa = dps_ok ? (int)dps_pa : -1, .temp10 = d->temp10, .temp_ok = d->temp_ok,
        .bat_pct = bat_pct, .bat_mv = bat_mv(adc_val[0]), .usb = pin_read(VBUS_PIN_PRESENT),
        .fix = g_fix, .sat = g_used, .v10_gps = g_fix ? g_speed10 : -1, .lat = g_lat, .lon = g_lon,
        .rok = 2000 + rtc_rok, .mies = rtc_mies, .dz = rtc_dz, .godz = rtc_hpl, .min = rtc_m, .sek = rtc_s, .zegar_ok = rtc_ok,
        .utc_min = rtc_h * 60 + rtc_m, .kolo_mm = (int)KOLO_MM(), .kolo_czuj = radio_speed10() >= 0,
        .bez_ruchu_s = (millis() - aw.t_akt) / 1000 };
    if (dps_ok) w.alt_cm = dod_wys_cm(w.pa);
    if (dod_sym.wl) { w.alt_cm = dod_sym.alt_cm; w.alt_ok = true; w.kolo_czuj = true; w.bez_ruchu_s = 0; }
    dod_krok(&w);
    if (prz_brudny) prz_zapisz();
}
static void staty_teraz(uint32_t dt)      /* co 1 s z petli */
{
    static uint32_t sym_t;
    const bool sym = dod_sym.wl || dod_sym.proba;
    if (sym != sym_odlozony) {                         /* prawdziwy trening na bok / z powrotem */
        if (sym) { if (staty.stan != ST_STOP) tz_zapisz(); sym_staty = staty; staty_init(&staty); staty.auto_start = sym_staty.auto_start; staty.auto_pauza = sym_staty.auto_pauza; sym_t = millis(); }
        else staty = sym_staty;
        sym_odlozony = sym; dod_start();
    }
    if (sym && millis() - sym_t > 3600000u) dod_sym.wl = dod_sym.proba = false;
    if (dod_sym.wl) {
        dod_sym.alt_cm += dod_sym.wzn_cm_s;
    }
    fun_dane_t d; fun_dane(&d);
    staty_wej_t w = { .v10 = v10_teraz(), .hr = d.hr > 0 ? d.hr : -1, .pwr = d.pwr, .cad = d.cad, .alt = d.alt, .alt_ok = d.alt_ok };
    if (dod_sym.wl) w.v10 = dod_sym.v10;
    staty_krok(&staty, &w, dt);
    dod_teraz(&w, &d, dt);
    wykres_dodaj(&wyk, d.pwr, d.hr);   /* 5 minut do wykresu na ekranie Trening */
}
int rox_dod_przewin(int s)                 /* "dod przewin S" - S sekund udawanej jazdy w jednej chwili */
{
    if (!dod_sym.wl) return 0;
    if (s > 14400) s = 14400;
    for (int i = 0; i < s; i++) { dod_przes_ms += 1000; staty_teraz(1000); if (i % 50 == 0) wdt_feed(); }
    return s;
}
/* rys.h: rysowanie dla ekranow dodatkow */
static const uint8_t *rys_f(int k) { return k == RYS_80 ? ROXF_BIG80(rox_fonts_data) : k == RYS_40 ? ROXF_BIG40(rox_fonts_data) : k == RYS_20 ? ROXF_MID20(rox_fonts_data) : ROXF_SMALL13(rox_fonts_data); }
void rys_prost(int x, int y, int w, int h, uint32_t rgb)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w > 0 && h > 0) fb_fill(x, y, w, h, kol24(rgb));
}
int rys_szer(int k, const char *t) { return rf_width(rys_f(k), t); }
void rys_tekst(int k, int x, int y, const char *t, uint32_t rgb) { fb_text(rys_f(k), x, y, t, kol24(rgb)); }
void rys_prawo(int k, int x, int y, const char *t, uint32_t rgb) { fb_text(rys_f(k), x - rys_szer(k, t), y, t, kol24(rgb)); }
void rys_srodek(int k, int y, const char *t, uint32_t rgb) { fb_text(rys_f(k), (LCD_WIDTH - rys_szer(k, t)) / 2, y, t, kol24(rgb)); }
void rys_ikona(const uint8_t *ik, int cx, int cy, uint32_t rgb) { fb_ikona(ik, cx, cy, kol24(rgb)); }
/* przycisk w widoku jazdy -> krzyzowka; dzwieki rozne dla poziomu i funkcji, zeby klikac bez patrzenia */
static void krz_klawisz(int klaw, int sposob, uint32_t now)
{
    if (koniec_potw_do && (int32_t)(now - koniec_potw_do) < 0) {
        koniec_potw_do = 0;
        if (klaw == KRZ_K_OK && sposob == KRZ_KROTKO) {
            staty_koniec(&staty);
            dzw(800, 400);
            pokaz("Jazda zako\xC5\x84" "czona", 2500);
        } else pokaz("Anulowano", 1200);
        return;
    }
    koniec_potw_do = 0;
    if (dod_klawisz(klaw, sposob)) { klik(1800); return; }   /* ekran nalozony (np. podjazd); po pytaniu o koniec jazdy */
    /* na brzegu wiersza/krzyzowki nic sie nie przesuwa - krotki niski pisk, zeby bylo wiadomo, ze to koniec,
     * a nie ze przycisk nie zadzialal. Tylko przy wlaczonych dzwiekach, jak klikniecia. */
    int pa = (klaw >= 0 && klaw < KRZ_KLAW && sposob >= 0 && sposob < KRZ_SPOS) ? krz.mapa[klaw][sposob] : KRZ_A_NIC;
    if ((pa == KRZ_A_POZ_NAST || pa == KRZ_A_POZ_POPRZ || pa == KRZ_A_FUN_NAST || pa == KRZ_A_FUN_POPRZ)
        && krz_granica(&krz, pa)) { dzw(400, 120); return; }
    int a = krz_przycisk(&krz, klaw, sposob, false);
    if (a >= KRZ_A_POZ_NAST && a <= KRZ_A_POZ_START) krz_zmiana(10000);
    char t[28];
    switch (a) {
    case KRZ_A_POZ_NAST:  klik(2600); break;
    case KRZ_A_POZ_POPRZ: klik(2200); break;
    case KRZ_A_FUN_NAST:  klik(1800); break;
    case KRZ_A_FUN_POPRZ: klik(1500); break;
    case KRZ_A_POZ_START: klik(2000); break;
    case KRZ_A_TRENING:
        staty_start_pauza(&staty);
        dzw(staty.stan == ST_JAZDA ? 3000 : 1200, 200);
        pokaz(staty.stan == ST_JAZDA ? (staty.czas_calk_ms ? "Wznowiono" : "Start") : "Pauza", 1500);
        return;
    case KRZ_A_OKRAZENIE:
        if (staty.stan == ST_STOP) { pokaz("Brak jazdy", 1200); return; }
        staty_okrazenie(&staty);
        dzw(2400, 200);
        snprintf(t, sizeof t, "Okr\xC4\x85\xC5\xBC" "enie %u", staty.okr_nr);
        pokaz(t, 1500);
        return;
    case KRZ_A_KONIEC:
        if (staty.stan == ST_STOP) { pokaz("Brak jazdy", 1200); return; }
        dzw(1000, 300);
        koniec_potw_do = now + 5000;
        pokaz("Koniec? START = tak", 5000);
        return;
    default: return;
    }
}
/* szablon "1 duze + 2 male" - ikona i dopisek (np. "3 s"), duza liczba do prawej, pod linia
 * dwa male pola z ikonami. Zawsze te same miejsca, wiec przy +/- zmieniaja sie tylko liczby. Bez jednostek przy ikonach. Funkcja bez ikony: nazwa. */
static void pole_male(uint16_t id, const fun_dane_t *d, int x_ik, int x_prawa)
{
    const uint8_t *m = ROXF_MID20(rox_fonts_data);
    char v[16];
    fun_wyglad_t w = fun_wyglad(id);
    if (w.ikona) fb_ikona(w.ikona, x_ik, 144, kol24(w.rgb));
    bool ok = fun_wartosc(id, d, v, sizeof v);
    fb_text(m, x_prawa - rf_width(m, v), 154, v, ok ? C_WHITE : C_GRAY);
}
/*
 * uklad jak st_big() w ui.c licznika ESP32 - 2 cyfry 80 px + ostatnia cyfra 40 px (z kropka przed nia przy liczbie
 * dziesietnej), ikona nad ostatnia cyfra, dopisek nad ikona. Miejsca stale dla wszystkich funkcji. Wartosc, ktorej tak
 * nie da sie podzielic (czas, 1000 W, 12.34 km, ujemna), idzie 40 px (albo 20 px) do prawej pod ikona. */
enum { D_BASE = 124 };                      /* linia bazowa duzej wartosci; linia oddzielajaca male pola 128 */
static bool podziel_duza(const char *v, char *hi, char *lo, bool *dec)
{
    int n = (int)strlen(v), cyfr = 0;
    if (!strcmp(v, "--")) { strcpy(hi, "--"); strcpy(lo, "-"); *dec = false; return true; }
    if (n < 1 || n > 4) return false;
    *dec = n >= 3 && v[n - 2] == '.';
    for (int k = 0; k < n; k++) {
        if (v[k] >= '0' && v[k] <= '9') cyfr++;
        else if (!(*dec && k == n - 2)) return false;
    }
    if (cyfr > 3 || v[n - 1] < '0' || v[n - 1] > '9') return false;
    int nh = *dec ? n - 2 : n - 1;
    memcpy(hi, v, (size_t)nh); hi[nh] = 0;
    lo[0] = v[n - 1]; lo[1] = 0;
    return true;
}
static void ui_draw_funkcja(uint16_t id)
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data), *b80 = ROXF_BIG80(rox_fonts_data), *b40 = ROXF_BIG40(rox_fonts_data);
    const fun_opis_t *o = fun_opis(id);
    fun_dane_t d; fun_dane(&d);
    char v[16], hi[8], lo[4];
    bool ok = fun_wartosc(id, &d, v, sizeof v), dec;
    uint16_t kv = ok ? C_WHITE : C_GRAY;
    pasek_tytulu("");
    /* stale miejsca: xb = prawa krawedz 2 duzych cyfr, xs = lewa krawedz malej cyfry */
    const int wb = rf_width(b80, "00"), wd = rf_width(b40, "."), ws = rf_width(b40, "0");
    const int x0 = (LCD_WIDTH - (wb + wd + ws)) / 2, xb = x0 + wb, xs = xb + wd;
    if (podziel_duza(v, hi, lo, &dec)) {
        fb_text(b80, xb - rf_width(b80, hi), D_BASE, hi, kv);
        if (dec) fb_text(b40, xb, D_BASE, ".", kv);
        fb_text(b40, xs, D_BASE, lo, kv);
    } else if (strchr(v, ':') && strchr(v, ':') != strrchr(v, ':')) {
        /* h:mm:ss nie miesci sie w 40 px, wiec godziny i minuty
         * 40 px, a sekundy male obok - widac tez, ze to h:mm, a nie m:ss */
        const uint8_t *m20 = ROXF_MID20(rox_fonts_data);
        const char *sek = strrchr(v, ':') + 1;
        char hm[12]; snprintf(hm, sizeof hm, "%.*s", (int)(sek - 1 - v), v);
        int ws2 = rf_width(m20, "00"), x = LCD_WIDTH - 3 - ws2;
        const uint8_t *f = rf_width(b40, hm) <= x - 4 ? b40 : m20;       /* od 100 h wszystko male */
        fb_text(m20, x, D_BASE, sek, kv);
        fb_text(f, x - 4 - rf_width(f, hm), D_BASE, hm, kv);
    } else if (strchr(v, '.') && rf_width(b40, v) > LCD_WIDTH - 6) {
        /* cisnienie "1011.2" za szerokie na 40 px - calosci 40 px, kropka i ulamek male */
        const uint8_t *m20 = ROXF_MID20(rox_fonts_data);
        const char *ul = strchr(v, '.');
        char c[12]; snprintf(c, sizeof c, "%.*s", (int)(ul - v), v);
        int x = LCD_WIDTH - 4 - rf_width(m20, ul);
        fb_text(m20, x, D_BASE, ul, kv);
        fb_text(rf_width(b40, c) <= x - 2 ? b40 : m20, x - 2 - rf_width(rf_width(b40, c) <= x - 2 ? b40 : m20, c), D_BASE, c, kv);
    } else {
        const uint8_t *f = rf_width(b40, v) <= LCD_WIDTH - 6 ? b40 : ROXF_MID20(rox_fonts_data);
        fb_text(f, LCD_WIDTH - 4 - rf_width(f, v), D_BASE, v, kv);
    }
    fun_wyglad_t w = fun_wyglad(id);
    if (w.ikona) {
        int iy = D_BASE - 40 - 4 - w.ikona[1];                       /* ikona tuz nad mala cyfra */
        int ix = xs + w.ikona[0] <= LCD_WIDTH - 1 ? xs : LCD_WIDTH - 1 - w.ikona[0];
        ikona_rysuj(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, w.ikona, ix, iy, kol24(w.rgb));
        /* dopisek w kolorze ikony, nad ikona przy prawej */
        if (w.dopisek[0]) fb_right(sm, 40, w.dopisek, kol24(w.rgb));   /* nad cyframi (od y 44): "w gore" nachodzilo */
    } else fb_text(sm, 4, 34, o ? o->nazwa : "?", C_GRAY);
    fb_fill(0, 128, LCD_WIDTH, 1, C_CIEMNY);
    uint16_t a, b;
    fun_male(id, &a, &b);
    pole_male(a, &d, 13, 60);
    pole_male(b, &d, 77, LCD_WIDTH - 4);
}
/*
 * ekran TRENING jak w ESP32 (ui.c st_zone + zbar + w_graph): moc 3 s i tetno w kolorze strefy, obok ikona, numer
 * strefy i procent FTP / tetna maks., pod kazda pasek stref ze znacznikiem, na dole wykres 5 minut (moc zolta
 * z wypelnieniem, tetno czerwone). Strefy i progi: strefy.c. */
static uint16_t przyciemnij(uint16_t c)       /* ok. 1/3 jasnosci (format BGR 5-6-5) */
{
    return (uint16_t)((((c >> 11) / 3) << 11) | ((((c >> 5) & 63) / 3) << 5) | ((c & 31) / 3));
}
static void pasek_stref(int zestaw, int y, int wart, bool jest)
{
    const strefy_t *z = strefy(zestaw);
    const int x = 3, w = LCD_WIDTH - 6, h = 5, lo = z->b[0], hi = z->b[z->n];
    int p = (int)strefy_proc(zestaw, wart);
    if (p < lo) p = lo;
    if (p > hi) p = hi;
    const int xv = x + (p - lo) * w / (hi - lo);
    for (int i = 0; i < z->n; i++) {
        int x0 = x + (z->b[i] - lo) * w / (hi - lo), xe = x + (z->b[i + 1] - lo) * w / (hi - lo) - 1;
        uint16_t k = kol24(z->rgb[i]);
        int xb = !jest ? x0 : xv < x0 ? x0 : xv > xe ? xe : xv;
        fb_fill(x0, y, xb - x0, h, k);
        fb_fill(xb, y, xe - xb, h, przyciemnij(k));
    }
    if (jest) fb_fill(xv - 1, y - 2, 2, h + 4, C_WHITE);
}
static void blok_strefy(int zestaw, int y, int wart, bool jest, const uint8_t *ik, const char *dop)
{
    const uint8_t *b40 = ROXF_BIG40(rox_fonts_data), *m = ROXF_MID20(rox_fonts_data), *sm = ROXF_SMALL13(rox_fonts_data);
    char v[16];
    uint16_t k = jest ? kol24(strefa_rgb(zestaw, wart)) : C_GRAY;
    /* w strefie 1 napisy biale (szary zlewal sie z "brak danych"); pasek strefy 1
     * zostaje szary. Ikona zawsze w kolorze funkcji (blyskawica zolta, serce czerwone), nie strefy - latwo odroznic. */
    if (jest && strefa_nr(zestaw, wart) == 0) k = C_WHITE;
    const uint16_t kik = kol24(fun_wyglad(zestaw == STR_MOC ? 105 : 126).rgb);
    if (jest) snprintf(v, sizeof v, "%d", wart); else snprintf(v, sizeof v, "--");
    const int base = y + 40, xe = 3 + rf_width(b40, "000");   /* liczba do prawej na stalym miejscu */
    const uint8_t *f = rf_width(b40, v) <= xe - 2 ? b40 : m;
    fb_text(f, xe - rf_width(f, v), base, v, k);
    /* prawa kolumna (48 px): u gory ikona i strefa, na dole dopisek i procent - w 128 px nie mieszcza sie obok siebie
     * tak duze jak w ESP32 (pierwsza proba nachodzila na siebie) */
    ikona_rysuj(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, ik, xe + 3, y + 1, kik);
    if (dop[0]) fb_text(sm, xe + 3, base, dop, C_GRAY);
    if (jest) {
        snprintf(v, sizeof v, "Z%d", strefa_nr(zestaw, wart) + 1);
        fb_right(sm, y + 13, v, k);
        unsigned pr = strefy_proc(zestaw, wart);
        snprintf(v, sizeof v, "%u%%", pr > 999 ? 999u : pr % 1000u);
        fb_right(sm, base, v, C_GRAY);
    }
    pasek_stref(zestaw, base + 4, wart, jest);
}
static void wykres_5min(int y, int h)
{
    const int x = 2, w = LCD_WIDTH - 4;
    int pmax = strefy_ust.ftp * 3 / 2 > 100 ? strefy_ust.ftp * 3 / 2 : 100, hrmax = strefy_ust.hr_max;
    fb_fill(x, y, w, h, BGR(2, 4, 2));
    for (int i = 0; i <= 5; i++) fb_fill(x + w - 1 - i * (w - 1) / 5, y, 1, h, C_CIEMNY);   /* co minute */
    int ppy = -1, phy = -1;
    for (int c = 0; c < w; c++) {
        int p, hr;
        if (!wykres_probka(&wyk, (w - 1 - c) * WYK_N / w, &p, &hr)) continue;
        if (p >= 0) {
            int yp = y + h - 2 - (p > pmax ? pmax : p) * (h - 3) / pmax;
            fb_fill(x + c, yp, 1, y + h - yp, BGR(10, 22, 0));
            int a = ppy < 0 || yp < ppy ? yp : ppy, b = ppy < 0 || yp > ppy ? yp : ppy;
            fb_fill(x + c, a, 1, b - a + 1, C_YELLOW);
            ppy = yp;
        } else ppy = -1;
        if (hr > 0) {
            int q = hr - 40 < 0 ? 0 : hr - 40, dz = hrmax - 40 > 1 ? hrmax - 40 : 1;
            int yh = y + h - 2 - (q > dz ? dz : q) * (h - 3) / dz;
            int a = phy < 0 || yh < phy ? yh : phy, b = phy < 0 || yh > phy ? yh : phy;
            fb_fill(x + c, a, 1, b - a + 1, C_RED);
            phy = yh;
        } else phy = -1;
    }
}
static void ui_draw_trening(void)
{
    fun_dane_t d; fun_dane(&d);
    pasek_tytulu("");
    int p3 = staty_pwr_okno(&staty, 3);
    /* moc zawsze 3 s; bez dopisku "3 s" - w 48 px kolumny nachodzil na procent */
    blok_strefy(STR_MOC, 19, p3, d.pwr >= 0 && p3 >= 0, ico_BOLT, "");
    blok_strefy(STR_HR, 70, d.hr, d.hr > 0, ico_HEART, "");
    wykres_5min(122, 32);
}
/* ------------------------------------------------------------------ main */
/* kazde auto z radaru to kropka przy prawej krawedzi - u gory rower (0 m),
 * na dole 150 m, jak w liczniku ESP32 (pojazd nadjezdza od dolu). Bez pasa i bez linii; kropka z czarna obwodka,
 * zeby byla widoczna na cyfrach. Kolor: pomaranczowy = zbliza sie, czerwony = szybko. Dzwiek przy nowym aucie. */
enum { RAD_Y0 = 24, RAD_Y1 = 152, RAD_M = 150 };
static void radar_prawo(void)
{
    radar_view_t rv;
    radar_alert_sound(radar_alert_poll());
    if (!radar_get(&rv) || !rv.active) return;
    for (int i = 0; i < rv.n; i++) {
        int d = rv.t[i].dist_m > RAD_M ? RAD_M : rv.t[i].dist_m;
        int cy = RAD_Y0 + d * (RAD_Y1 - RAD_Y0) / RAD_M, cx = LCD_WIDTH - 6;
        uint16_t k = rv.t[i].threat == RADAR_FAST ? C_RED : kol24(0xFF8C1Eu);
        for (int j = -5; j <= 5; j++) for (int q = -5; q <= 5; q++) {
            int r2 = j * j + q * q;
            if (r2 <= 25) fb_fill(cx + q, cy + j, 1, 1, r2 <= 16 ? k : C_BLACK);
        }
    }
}
/* ekran Baterie pod funkcja Bateria (35) - baterie wszystkich polaczonych
 * elementow naraz: licznik pierwszy, reszta od najslabszej. Bez nazw (ikony). Kolor: zielony, <=20 % zolty,
 * <=10 % czerwony. Domyslnie siatka 2x4, lista jako opcja z aplikacji
 * (`baterie lista|siatka`, zapis z ukladem krzyzowki). Lista: +/- zmieniaja funkcje krzyzowki, wiec strony listy
 * przelaczaja sie same co 4 s. Radar nie podaje baterii - go nie ma. Makieta. */
typedef struct { const uint8_t *ik; uint16_t k; int pct; const char *slowo; bool laduje; } bat_el_t;
static uint16_t bat_kol(int p) { return p <= 10 ? C_RED : p <= 20 ? C_YELLOW : C_GREEN; }
static int bat_elementy(bat_el_t *e)
{
    int n = 0;
    e[n++] = (bat_el_t){ ico_MIKROKONTROLER, C_WHITE, bat_pct, bat_pct < 0 ? "--" : 0, bat_ik == BAT_IK_LADUJE };
    static const uint16_t fid[CZJ_N] = { 126, 1, 135, 105, 0 };
    for (int s = 0; s < CZJ_N; s++) {
        czj_info_t in;
        if (!radio_czujnik_info(s, &in) || !in.bat.known) continue;
        bat_el_t x = { s == CZJ_PREDKOSC ? ico_WHEEL : s == CZJ_PILOT ? ico_BTN : fun_wyglad(fid[s]).ikona,
                       s == CZJ_PILOT ? C_WHITE : kol24(fun_wyglad(fid[s]).rgb), in.bat.pct, 0, false };
        if (x.pct < 0) {                      /* czujnik podaje tylko ocene slowna (ANT+) */
            int st = in.bat.status;
            x.pct = st == BAT_ST_NEW ? 100 : st == BAT_ST_GOOD ? 80 : st == BAT_ST_OK ? 60 : st == BAT_ST_LOW ? 20 : st >= BAT_ST_CRIT ? 5 : 50;
            x.slowo = st == BAT_ST_LOW || st >= BAT_ST_CRIT ? bat_status_name(st) : st ? "ok" : "?";
        }
        int i = n;                            /* od najslabszej (licznik zostaje pierwszy) */
        while (i > 1 && e[i - 1].pct > x.pct) { e[i] = e[i - 1]; i--; }
        e[i] = x; n++;
    }
    return n;
}
static void bat_pasek(int x, int y, int w, int h, int p)
{
    fb_fill(x, y, w, h, C_CIEMNY);
    if (p > 0) fb_fill(x, y, (w * (p > 100 ? 100 : p) + 99) / 100, h, bat_kol(p));
}
/* wszystkie elementy, ktore licznik umie polaczyc, zawsze w tych samych miejscach - polaczone w kolorze
 * z procentem, niepolaczone szare; bez zielonych paskow; na dole cisnienie z barometru (bezwzgledne, hPa, nieprzeliczone na poziom
 * morza). Osobnej kadencji nie ma (idzie z miernika mocy). Polaczony, ale nie podaje baterii (radar, SPD70W): ikona w kolorze i "--". */
static void bat_siatka(void)
{
    const uint8_t *m = ROXF_MID20(rox_fonts_data), *sm = ROXF_SMALL13(rox_fonts_data);
    static const struct { int czj; const uint8_t *ik; uint32_t rgb; } el[6] = {
        { -1, ico_MIKROKONTROLER, 0xFFFFFF }, { CZJ_TETNO, ico_HEART, 0xE63232 }, { CZJ_PREDKOSC, ico_WHEEL, 0x3CAAFF },
        { CZJ_MOC, ico_BOLT, 0xFFD200 },      { CZJ_PILOT, ico_BTN, 0xB46EFF },   { -2, ico_RADAR, 0xFF8C1E } };
    char v[12];
    for (int i = 0; i < 6; i++) {
        int x = (i % 3) * 43, y = 19 + (i / 3) * 54, p = -1;
        const char *slowo = 0;
        bool jest = true;
        if (el[i].czj == -1) p = bat_pct;
        else if (el[i].czj == -2) { radar_view_t rv; jest = radar_get(&rv) && rv.active; }
        else {
            czj_info_t in;
            jest = radio_czujnik_info(el[i].czj, &in);
            if (jest && in.bat.known) {
                p = in.bat.pct;
                if (p < 0) {                          /* ANT+ bez procentu: slowo zamiast zmyslonej liczby */
                    int st = in.bat.status;
                    slowo = st == BAT_ST_LOW || st >= BAT_ST_CRIT ? bat_status_name(st) : st ? "ok" : 0;
                    if (slowo) p = st == BAT_ST_LOW ? 20 : st >= BAT_ST_CRIT ? 5 : 60;       /* tylko do koloru */
                }
            }
        }
        fb_ikona(el[i].ik, x + 21, y + 14, jest ? kol24(el[i].rgb) : kol24(0x606060));
        if (i == 0 && bat_ik == BAT_IK_LADUJE) ikona_rysuj(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, ico_LADOWANIE, x + 33, y - 1, C_WHITE);
        if (slowo) snprintf(v, sizeof v, "%s", slowo); else if (p >= 0) snprintf(v, sizeof v, "%d", p); else snprintf(v, sizeof v, "--");
        const uint8_t *f = rf_width(m, v) <= 41 ? m : sm;
        fb_text(f, x + 21 - rf_width(f, v) / 2, y + 50, v, p >= 0 ? bat_kol(p) : kol24(jest ? 0xA0A0A0 : 0x606060));
    }
    fb_fill(0, 128, LCD_WIDTH, 1, C_CIEMNY);
    fb_ikona(ico_CISNIENIE, 21, 144, dps_ok ? C_WHITE : kol24(0x606060));
    if (dps_ok) snprintf(v, sizeof v, "%ld", (long)((dps_pdeci + 5) / 10)); else snprintf(v, sizeof v, "--");
    fb_text(m, LCD_WIDTH - 6 - rf_width(m, v), 154, v, dps_ok ? C_WHITE : C_GRAY);
}
static void ui_draw_baterie(uint32_t now)
{
    const uint8_t *sm = ROXF_SMALL13(rox_fonts_data), *m = ROXF_MID20(rox_fonts_data);
    bat_el_t e[1 + CZJ_N];
    int n = bat_elementy(e);
    char v[12];
    pasek_tytulu("");
    if (bat_widok == KRZ_BAT_LISTA) {
        int n_str = (n + 4) / 5, str = n_str > 1 ? (int)(now / 4000) % n_str : 0;
        for (int r = 0; r < 5; r++) {
            int i = str * 5 + r; if (i >= n) break;
            int y = 19 + r * 28, p = e[i].pct < 0 ? 0 : e[i].pct;
            fb_ikona(e[i].ik, 17, y + 14, e[i].k);
            bat_pasek(35, y + 11, 46, 6, p);
            if (e[i].laduje) ikona_rysuj(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, ico_LADOWANIE, 35, y - 1, C_WHITE);
            if (e[i].slowo) fb_right(e[i].slowo[0] == 'k' || e[i].slowo[0] == 'n' ? sm : m, y + 22, e[i].slowo, e[i].pct < 0 ? C_GRAY : bat_kol(p));
            else { snprintf(v, sizeof v, "%d", p); fb_text(m, LCD_WIDTH - 12 - rf_width(m, v), y + 22, v, bat_kol(p)); fb_right(sm, y + 22, "%", bat_kol(p)); }
        }
        for (int i = 0; i < n_str && n_str > 1; i++) fb_fill(LCD_WIDTH / 2 - n_str * 5 + i * 10, 156, 6, 3, i == str ? C_WHITE : C_GRAY);
        return;
    }
    bat_siatka();
}
void rox_baterie_widok(int w) { bat_widok = w == KRZ_BAT_LISTA ? KRZ_BAT_LISTA : KRZ_BAT_SIATKA; krz_zmiana(0); }
int rox_baterie_widok_jaki(void) { return bat_widok; }
/* "dod pokaz ID" - podglad pola albo ekranu bez zmiany ukladu krzyzowki (do testow); 0 = krzyzowka */
static uint16_t dod_pokaz;
static uint16_t fun_teraz(void) { return dod_pokaz ? dod_pokaz : krz_funkcja(&krz); }
bool rox_dod_pokaz(int id) { if (id && !fun_opis((uint16_t)id)) return false; dod_pokaz = (uint16_t)id; return true; }
static void ui_draw_new(uint32_t now)
{
    (void)now;
    const uint8_t *m = ROXF_MID20(rox_fonts_data), *sm = ROXF_SMALL13(rox_fonts_data);
    fb_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, C_BLACK);
    if (ui_mode == 3) {
        static const char *l[] = { "0123456789 !,.:%/+-x\xC2\xB0", "ABCDEFGHIJKLMNOPQRS", "TUVWXYZ abcdefghijkl",
            "mnopqrstuvwxyz ()=?",
            "\xC4\x85\xC4\x87\xC4\x99\xC5\x82\xC5\x84\xC3\xB3\xC5\x9B\xC5\xBA\xC5\xBC \xC4\x84\xC4\x86\xC4\x98\xC5\x81\xC5\x83\xC3\x93\xC5\x9A\xC5\xB9\xC5\xBB" };
        int y = 14;
        for (int i = 0; i < 5; i++, y += 16) fb_text(sm, 2, y, l[i], C_WHITE);
        y += 6;
        fb_text(m, 2, y + 14, "0123456789", C_YELLOW); y += 24;
        fb_text(m, 2, y + 14, "Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87 g\xC4\x99\xC5\x9B", C_WHITE); y += 24;
        fb_text(m, 2, y + 14, "\xC4\x84\xC4\x98\xC5\x81\xC5\x83\xC3\x93\xC5\x9A\xC5\xB9\xC5\xBB Hz", C_WHITE);
        lcd_push_fb();
        return;
    }
    if (akc.stan == AKC_ALARM) {                 /* wypadek? - caly ekran czerwony */
        fb_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, C_RED);
        static const char *l[] = { "Le\xC5\xBCysz bez ruchu?", "Naci\xC5\x9Bnij dowolny", "przycisk" };
        fb_text(m, (LCD_WIDTH - rf_width(m, "UDERZENIE")) / 2, 40, "UDERZENIE", C_WHITE);
        for (int i = 0; i < 3; i++) fb_text(sm, (LCD_WIDTH - rf_width(sm, l[i])) / 2, 74 + i * 18, l[i], C_WHITE);
        lcd_push_fb();
        return;
    }
    if (nav.ekran == NAV_E_MENU) ui_draw_menu();
    else if (nav.ekran == NAV_E_JASNOSC) ui_draw_jasnosc();
    else if (nav.ekran == NAV_E_KOLO) ui_draw_kolo();
    else if (nav.ekran == NAV_E_DZWIEKI) dzwieki_rys(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT, &nav);
    else if (nav.ekran == NAV_E_ZERUJ) zeruj_rys(&rox_fb[0][0], LCD_WIDTH, LCD_HEIGHT);
    else if (nav.ekran == NAV_E_CZUJNIKI) ui_draw_czujniki();
    else if (dod_nakladka()) { }
    else {
        switch (fun_teraz()) {             /* dawne strony sa funkcjami krzyzowki (1001-1004) */
        case FUN_EKRAN_CZUJNIKI: ui_draw_sensors(); break;
        case FUN_EKRAN_WYSOKOSC: ui_draw_wysokosc(); break;
        case FUN_EKRAN_GPS: ui_draw_gps(); break;
        case FUN_EKRAN_TRENING: ui_draw_trening(); break;
        case FUN_EKRAN_JAZDA: ui_draw_jazda(); break;
        case 35: ui_draw_baterie(millis()); break;   /* funkcja Bateria = ekran baterii wszystkich elementow */
        default:
            if (fun_ekran(fun_teraz())) { pasek_tytulu(""); if (dod_rysuj(fun_teraz())) break; }
            ui_draw_funkcja(fun_teraz()); break;
        }
        /* bez podgladu krzyzowki na 1,5 s po kliknieciu - zaslanial wartosc. Orientacja: pasek = poziom, napis nad liczba = funkcja,
         * wskaznik w pasku u gory = miejsce w poziomie. */
    }
    radar_prawo();
    if (toast[0] && (int32_t)(millis() - toast_end) < 0) {   /* krotki komunikat po akcji z menu */
        int w = rf_width(sm, toast) + 12;
        fb_fill((LCD_WIDTH - w) / 2, 60, w, 24, C_WHITE);
        fb_fill((LCD_WIDTH - w) / 2 + 1, 61, w - 2, 22, C_BLACK);
        fb_text(sm, (LCD_WIDTH - w) / 2 + 6, 77, toast, C_WHITE);
    } else toast[0] = 0;
    lcd_push_fb();
}
void rox_ui(int mode)
{
    if (mode == 4) { nav.ekran = NAV_E_STRONA; krz_idz(&krz, FUN_EKRAN_CZUJNIKI); mode = ui_prev; }   /* "ui czujniki" = strona 2 */
    if (mode == 1 || mode == 2) ui_prev = mode;
    ui_mode = mode;
    if (!mode) {                               /* powrot do starego: wymus pelne przerysowanie */
        lcd_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, C_BLACK);
        memset(shown, 0, sizeof shown); memset(shown_big, 0, sizeof shown_big);
        text_row(0, " " FW_NAME, C_BLACK, C_YELLOW);
    }
}

/* Blad procesora (np. zly adres w "peek"): od razu restart zamiast petli w
 * Default_Handler i 7 s do WDT. Po resecie programowym GPREGRET2 (0xA9) z
 * okresu po 10 s nadal stoi, wiec bootloader wraca do tej wersji; przed 10 s
 * - do paczki z dysku. */
void HardFault_Handler(void)
{
    chg_piny(CHG_OFF);                             /* ladowarka off, zanim program przestanie pilnowac temperatury */
    /* obraz jest dopasowany do CRC z ustawien DFU, wiec bootloader nie zatrzyma wadliwej wersji
     * sam - przed 10 s pracy (crc_skip_set == false) idziemy prosto w tryb aktualizacji, jak dawniej CRC. */
    if (!crc_skip_set) NRF_POWER->GPREGRET = BL_GPREGRET_DFU;
    NVIC_SystemReset();
}

static uint32_t gpr2_start;                    /* GPREGRET2 z chwili startu */
int main(void)
{
    NRF_NVMC->ICACHECNF = NVMC_ICACHECNF_CACHEEN_Msk;   /* pamiec podreczna flasha - SystemInit jej nie wlacza */
    rox_resetreas = NRF_POWER->RESETREAS;          /* zapamietany dla "stan" */
    pin_out(LCD_PIN_BL_EN, 0, false);              /* podswietlenie zgaszone od pierwszej chwili, zanim ekran ma obraz */
    NRF_POWER->RESETREAS = 0xFFFFFFFFu;            /* czyscimy, zeby nastepny start mial czysty powod */
    {   /* straz startu - drugi z rzedu start przerwany przez WDT/LOCKUP -> tryb aktualizacji */
        gpr2_start = NRF_POWER->GPREGRET2;        /* BG_RADIO = start po wgraniu */
        bg_wynik_t bg = bg_start(rox_resetreas, NRF_POWER->GPREGRET2);
        NRF_POWER->GPREGRET2 = bg.gpregret2;
        if (bg.dfu) { NRF_POWER->GPREGRET = BL_GPREGRET_DFU; NVIC_SystemReset(); }
    }
    /* Sprzatanie po bootloaderze: PPI, GPIOTE,
     * przerwania, QSPI. Nie uzywamy pamieci flash - ich CS na pull-up. */
    for (int i = 0; i < 8; i++) { NVIC->ICER[i] = 0xFFFFFFFFu; NVIC->ICPR[i] = 0xFFFFFFFFu; }
    NRF_PPI->CHENCLR = 0xFFFFFFFFu;
    for (int i = 0; i < 8; i++) NRF_GPIOTE->CONFIG[i] = 0;
    NRF_QSPI->ENABLE = 0;
    NRF_SPIM2->ENABLE = 0;
    pin_in(QSPI_PIN_CSN, 3);
    pin_in(EXTFLASH_PIN_CS, 3);
    NRF_TIMER1->SHORTS = 0;
    timer_init();
    wdt_init();
    hfclk_start();

    /* Ladowarka wylaczona. */
    pin_out(CHG_PIN_ENABLE, 0, false);
    pin_out(CHG_PIN_FAST, 0, false);
    pin_in(CHG_PIN_FULL, 0);
    pin_in(VBUS_PIN_PRESENT, 0);
    vbus_at_boot = (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0;
    pin_out(ADC_PIN_DIV_EN, 0, false);

    pin_in(BTN_PIN_POWER, 0);
    pin_in(BTN_PIN_OK, 3);
    pin_in(BTN_PIN_BACK, 3);
    pin_in(BTN_PIN_UP, 3);
    pin_in(BTN_PIN_DOWN, 3);

    pwm0_init();
    buzzer_init();
    lcd_init();
    lcd_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, C_BLACK);
    memset(shown, 0, sizeof(shown));
    lcd_wlacz();                                  /* obraz czarny -> DISPON -> podswietlenie (bez bialego blysku) */
    bool start_kabel = (rox_resetreas & POWER_RESETREAS_VBUS_Msk) != 0;   /* obudzony wlozeniem kabla */
    if (!start_kabel) { int c = backlight; backlight_set(0); pin_out(LCD_PIN_BL_EN, 1, false); bl_plynnie(c, SJ(PLYNNIE_MS)); }
    else { bl_przed_snem = backlight; backlight_set(0); }

    /* przy starcie bez zoltego paska z nazwa wersji - ekran czarny do pierwszego obrazu; wersja: `rox wersja` */
    led_rgb(40, 0, 0); delay_ms(150);
    led_rgb(0, 40, 0); delay_ms(150);
    led_rgb(0, 0, 40); delay_ms(150);
    led_rgb(0, 0, 0);

    i2c_init();
    dps_ok = dps_init();
    ltr_ok = ltr_init();
    akc_ok = akc_init_hw();
    aw_init(&aw, millis());                       /* samoczynne wylaczenie */
    gps_init();
    /* Przerwania lancuchem MBR -> SoftDevice -> nasza tablica 0x31000 (VTOR = 0).
     *  v0.5 z VTOR=0x31000 zawisla - TinyUSB w trybie SoftDevice
     * wola sd_softdevice_is_enabled (SVC), a SVC musi trafic do MBR/SD. */
    SCB->VTOR = 0;
    konsola_init();
    /* SysTick/PendSV mogly zostac po bootloaderze - Default_Handler to petla */
    SysTick->CTRL = 0;
    SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
    __enable_irq();

    uint32_t t_akc = 0, t_alarm = 0, t_aw = 0;
    bool aw_ostrz = false;
    uint32_t t_draw = 0, t_slow = 0, t_btn = 0, t_led = 0, pwr_t0 = 0, adc_t0 = 0, bk_t0 = 0;
    nav_init(&nav, jas.przes);
    krz_domyslne(&krz);                          /* uklad domyslny */
    int krz_m = krz_strona_czytaj(pamiec_odczyt(), &krz, &krz_tx.zestaw);
    if (krz_m < 0) krz_domyslne(&krz);
    else {                                       /* FTP i tetno maks. zapisane przy ukladzie */
        uint16_t f; uint8_t h;
        if (krz_dodatki_czytaj(pamiec_odczyt() + krz_m * (int)KRZ_ZAP_SLOW, &f, &h)) { strefy_ust.ftp = f; strefy_ust.hr_max = h; }
        bat_widok = krz_opcja_baterie_czytaj(pamiec_odczyt() + krz_m * (int)KRZ_ZAP_SLOW);
    }   /* zapisany z telefonu */
    if (krz_strona_wolne(pamiec_odczyt()) < 0) {   /* strona pelna: kasowanie i ostatni zapis od poczatku, zanim ruszy radio */
        static uint32_t b[KRZ_ZAP_SLOW];
        krz_t k = krz; k.akt = k.start;
        int nz = krz_spakuj(&k, krz_tx.zestaw, b);
        krz_dodatki_wpisz(b, strefy_ust.ftp, (uint8_t)strefy_ust.hr_max);   /* inaczej FTP ginie */
        krz_opcja_baterie_wpisz(b, bat_widok);
        pamiec_zapisz(b, nz, 0, true);
        pamiec_wymus();
    }
    staty_init(&staty);
    dod_start();
    prz_start();
    sj_start();                                  /* nastawy z pamieci */
    lcz_start();                                 /* lista dodanych czujnikow (przed radiem) */
    tz_start();                                  /* niezakonczony trening wraca jako pauza */
    if (start_kabel) { wyl_kabel = true; uspij(); }   /* kabel obudzil wylaczony licznik - laduje z ciemnym ekranem */
    bool led_on = false, adc_pending = false;
    uint8_t prev = pin_read(BTN_PIN_POWER) ? 1 : 0;   /* POWER trzymany po wybudzeniu nie liczy sie jako wcisniecie */
    char s[48];

    for (;;) {
        wdt_feed();
        konsola_task();
        radio_poll();
        pamiec_task();
        uint32_t now = millis();
        krz_zapis_task(now);
        /* GPREGRET2 = 0xA9 (bootloader pomija CRC przy nastepnym resecie) dopiero
         * po 10 s stabilnej pracy i nie po resecie od WDT/LOCKUP. Dlaczego
         * wadliwy obraz z "wgraj" wpadlby w petle
         * WDT -> start -> WDT; bez 0xA9 bootloader policzy CRC, nie zgodzi sie
         * i pokaze bezpieczny ekran Firmware Update. */
        /* Okres probny po wgraniu przez kabel (reset programowy przy USB): gdy
         * nowa wersja nie polaczy sie z PC w 20 s, restart BEZ 0xA9 - bootloader
         * nie zgodzi CRC i sam wgra paczke F-0GB-23 lezaca na dysku licznika
         * (sprawdzone: v0.5 zawisla, licznik wrocil do v0.2). */
        bool probation = (rox_resetreas & POWER_RESETREAS_SREQ_Msk) && vbus_at_boot;
        if (probation && !crc_skip_set && !rox_usb_mounted() && now > 20000) {
            /* dawniej restart bez 0xA9 i niezgodny CRC; teraz CRC zawsze sie zgadza, wiec tryb aktualizacji wprost */
            NRF_POWER->GPREGRET2 = bg_ok(NRF_POWER->GPREGRET2);
            NRF_POWER->GPREGRET = BL_GPREGRET_DFU;
            NVIC_SystemReset();
        }
        if (!crc_skip_set && now > 10000 && (!probation || rox_usb_mounted()) &&
            !(rox_resetreas & (POWER_RESETREAS_DOG_Msk | POWER_RESETREAS_LOCKUP_Msk))) {
            if (radio_on) { sd_power_gpregret_clr(1, BG_TRY); sd_power_gpregret_set(1, BL_GPREGRET2_SKIPCRC); }
            else NRF_POWER->GPREGRET2 = BL_GPREGRET2_SKIPCRC;   /* zapis calego rejestru kasuje tez BG_TRY */
            crc_skip_set = true;
        }
        /* Radio (opaska, czujniki, telefon) samo po 10 s stabilnej pracy, ale tylko
         * po zwyklym wlaczeniu: po resecie programowym/WDT/LOCKUP nie, zeby blad
         * w radiu nie zapetlil restartow (wtedy "rox hr start"). */
        static bool radio_auto;
        if (!radio_auto && crc_skip_set && !wyl_kabel && !konsola_wgrywa()) {
            radio_auto = true;
            if (!(rox_resetreas & (POWER_RESETREAS_SREQ_Msk | POWER_RESETREAS_DOG_Msk | POWER_RESETREAS_LOCKUP_Msk)) ||
                ((gpr2_start & BG_RADIO) && !(rox_resetreas & (POWER_RESETREAS_DOG_Msk | POWER_RESETREAS_LOCKUP_Msk))))
                radio_start();                   /* tez po wgraniu (kabel/BLE), ale nie po awarii */
        }
        gps_poll();
        beep_poll();
        nuty_poll();
        aud_poll();

        /* przyciski co 20 ms */
        if (now - t_btn >= 20) {
            t_btn = now;
            uint8_t k = (pin_read(BTN_PIN_POWER) ? 1 : 0) | (!pin_read(BTN_PIN_OK) ? 2 : 0) |
                        (!pin_read(BTN_PIN_BACK) ? 4 : 0) | (!pin_read(BTN_PIN_UP) ? 8 : 0) |
                        (!pin_read(BTN_PIN_DOWN) ? 16 : 0);
            if (virt_mask && (int32_t)(now - virt_end) < 0) k |= virt_mask; else virt_mask = 0;
            /* przycisk wcisniety w uspieniu tylko budzi - jest pomijany az do puszczenia */
            static uint8_t polknij;
            if (uspiony && (k & ~prev) && (!wyl_kabel || ((k & ~prev) & 1))) {   /* wylaczony przy kablu: tylko POWER */
                if (wyl_kabel) wyl_kabel_wyjdz(); else obudz();
                aw_aktywnosc(&aw, now); polknij = k; t_draw = now - 250;
            }
            if (wyl_kabel) { prev = k; polknij = k; }      /* inne przyciski przy "wylaczonym" nic nie robia */
            polknij &= k; k &= (uint8_t)~polknij;
            uint8_t pressed = k & ~prev;
            if (k) { aw_aktywnosc(&aw, now); bl_odciemnij(); }   /* przycisk (takze trzymany) = uzywany */
            if (pressed && akc.stan == AKC_ALARM) { akc_kasuj_alarm(&akc); pressed = 0; dzw(1000, 100); }   /* przycisk kasuje alarm */
            /* przyciski przez nav.c - "+"/"-" strony i pozycje menu, MENU krotko = menu szybkie
             * (na puszczenie, przed 1 s), MENU 3 s = wylaczenie, STOP dlugo 1 s = strona 1. Jasnosc juz nie na +/- (jest w menu). */
            int ak = NAV_A_NIC;
            bool ruch = false;
            cz_synch();   /* 76: znalezione dochodza NAD dodanymi - kursor najpierw idzie za swoim urzadzeniem */
            if (nav.ekran == NAV_E_STRONA) {
                /* widok jazdy = krzyzowka. Krotkie nacisniecie dziala na puszczenie (bo ten sam przycisk ma
                 * tez "dlugo"); "dlugo" po 1 s trzymania, a gdy przycisk ma "bardzo dlugo" (STOP), to "dlugo" na
                 * puszczenie miedzy 1 a 3 s, "bardzo dlugo" po 3 s trzymania. */
                static const uint8_t bit[KRZ_KLAW] = { 1, 2, 4, 16, 8 };   /* KRZ_K_*: PW, OK, BK, "+" (bit 16), "-" (bit 8) */
                static uint32_t kt0[KRZ_KLAW]; static bool kdl[KRZ_KLAW];
                for (int i = KRZ_K_OK; i < KRZ_KLAW; i++) {
                    uint8_t b = bit[i];
                    if (pressed & b) { kt0[i] = now ? now : 1; kdl[i] = false; }
                    if (!kt0[i]) continue;
                    uint32_t dur = now - kt0[i];
                    bool bd = krz_ma_bdlugo(&krz, i);
                    if (k & b) {
                        if (!kdl[i] && dur > (bd ? 3000u : 1000u)) { kdl[i] = true; krz_klawisz(i, bd ? KRZ_BDLUGO : KRZ_DLUGO, now); ruch = true; }
                    } else {
                        if (!kdl[i]) { krz_klawisz(i, dur < 1000 ? KRZ_KROTKO : KRZ_DLUGO, now); ruch = true; }
                        kt0[i] = 0;
                    }
                }
            } else {
                if (pressed & 2)  { ak = wejscie(NAV_K_OK, false); ruch = true; }
                if (pressed & 4)  { ak = wejscie(NAV_K_BK, false); ruch = true; bk_t0 = now ? now : 1; }
                if ((k & 4) && bk_t0 && now - bk_t0 > 1000) { bk_t0 = 0; wejscie(NAV_K_BK, true); ruch = true; }
                if (!(k & 4)) bk_t0 = 0;
                if (pressed & 16) { ak = wejscie(NAV_K_PLUS, false); ruch = true; }   /* fizyczny "+" = bit 16 */
                if (pressed & 8)  { ak = wejscie(NAV_K_MINUS, false); ruch = true; }
            }
            if (pressed & 1)  { klik(3000); pwr_t0 = now ? now : 1; }
            if ((k & 1) && pwr_t0 && now - pwr_t0 > 3000) power_off();
            if (!(k & 1) && (prev & 1) && pwr_t0 && now - pwr_t0 < 1000) { ak = nav_klawisz(&nav, NAV_K_PW, false); ruch = true; }
            if (!(k & 1)) pwr_t0 = 0;
            menu_akcja(ak);
            /* pilot BLE Remote One - zdarzenia z kolejki ta sama sciezka co przyciski fizyczne (wejscie + menu_akcja + przerysowanie) */
            int pk; bool pd;
            for (int n_p = 0; n_p < 8 && radio_pilot_pop(&pk, &pd); n_p++) {
                aw_aktywnosc(&aw, now);                  /* pilot = uzywany */
                if (akc.stan == AKC_ALARM) { akc_kasuj_alarm(&akc); dzw(1000, 100); continue; }   /* jak przycisk fizyczny: pierwszy kasuje alarm */
                if (nav.ekran == NAV_E_STRONA && pk != NAV_K_PW) { krz_klawisz(pk, pd ? KRZ_DLUGO : KRZ_KROTKO, now); ruch = true; continue; }
                menu_akcja(wejscie(pk, pd));
                ruch = true;
            }
            if (ruch) t_draw = now - 250;                /* ekran od razu po przycisku */
            if (k != prev && !ui_mode) {   /* podglad klawiszy tylko w starym ekranie - na nowym rysowal sie stara czcionka na pasku (artefakty) */
                snprintf(s, sizeof s, "KL %s%s%s%s%s", k & 1 ? "PW " : "", k & 2 ? "OK " : "",
                         k & 4 ? "BK " : "", k & 16 ? "+ " : "", k & 8 ? "-" : "");
                text_row(0, k ? s : " " FW_NAME, C_BLACK, C_YELLOW);
            }
            prev = k;
        }
        if (led_on && now - t_led > 300) { led_rgb(0, 0, 0); led_on = false; }

        /* pomiary co 1 s; ADC: dzielnik wl., 20 ms, pomiar, wyl. */
        if (now - t_slow >= 1000) {
            if (t_slow) staty_teraz(now - t_slow);   /* statystyki jazdy co 1 s */
            {   /* alarm z dodatkow, gdy poprzedni napis zszedl z ekranu; po kroku, zeby dzwiek interwalu nie byl spozniony o 1 s */
                char t[28] = ""; int dz;
                if (uspiony) dod_alarm_wyczysc();
                else if (dod_alarm_sam_dzwiek(&dz) || ((!toast[0] || (int32_t)(now - toast_end) >= 0) && dod_alarm_pop(t, sizeof t, &dz))) {
                    if (t[0]) pokaz(t, 5000);
                    if (dz == DOD_INFO) dzw(2400, 150);
                    else if (dz == DOD_UWAGA) for (int i = 0; i < 3; i++) { rox_nuty_dodaj(2800, 150, 100); rox_nuty_dodaj(0, 80, 0); }
                }
            }
            t_slow = now;
            pin_set(ADC_PIN_DIV_EN);
            adc_t0 = now; adc_pending = true;
            dps_read();
            ltr_read();
            if (jas_auto && ltr_ok) { if (!jas.have) jas.jas = backlight; jas_pomiar(&jas, ltr_als); }
            rtc_read();
        }
        if (adc_pending && now - adc_t0 >= 20) {
            adc_sample();
            pin_clr(ADC_PIN_DIV_EN);
            adc_pending = false;
            chg_update(now);                       /* ladowanie raz na 1 s po pomiarze */
        }

        /* akcelerometr co 20 ms (50 Hz); alarm wypadku: pisk co 1 s, ekran alarmu */
        if (now - t_akc >= 20) { t_akc = now; akc_predkosc(&akc, v10_teraz(), now); akc_read(now); }   /* alarm tylko po jezdzie */
        if (jas_auto && !uspiony && !przyc && jas_krok(&jas, now)) backlight_set(jas.jas);   /* plynnie 1 % co 10/30 ms */
        if (akc.stan == AKC_ALARM && now - t_alarm >= 1000) { t_alarm = now; beep(3000, 300); }

        /* samoczynne wylaczenie - tylko trening zatrzymany, licznik bez ruchu, bez kabla USB (autowyl.h) */
        if (now - t_aw >= 1000) {
            t_aw = now;
            /* zapis treningu co 2 min i przy kazdej zmianie stanu (start, pauza, koniec) */
            static uint8_t tz_stan_bylo = 0xFF;
            if (tz_stan_bylo == 0xFF) tz_stan_bylo = staty.stan;
            if (sj_czeka) sj_zapisz();              /* zapis nastaw czekal na wolna pamiec */
            lcz_zapis_sprawdz();                    /* zapis listy nieudany -> ponow w nastepne wolne miejsce */
            if (lcz_czeka) lcz_zapisz();            /* to samo dla listy czujnikow */
        {   /* pomiar obwodu kola - krok po kazdym zdaniu RMC, dopoki ekran pomiaru jest otwarty */
            static uint32_t rmc;
            if (nav.ekran == NAV_E_KOLO && nav.kolo_ekr == NAV_KOLO_GPS && rmc != g_rmc_n) {
                int v100 = radio_speed100();
                kp_krok(&kpom, now, g_fix > 0, g_used, g_vmms, v100 < 0 ? -1 : v100 * 25 / 9);
                if (kpom.st == KP_GOTOWE) nav.kolo_wyn = (uint16_t)(kpom.wynik < 0 || kpom.wynik > 65535 ? 0 : kpom.wynik);
            }
            rmc = g_rmc_n;
        }
            if (cz_szukal && (nav.ekran != NAV_E_CZUJNIKI || uspiony)) { cz_szukal = false; radio_lista_skan(0); }   /* wyjscie z listy konczy szukanie */
            if (tz_czeka || (staty.stan != ST_STOP && now - t_tz >= (uint32_t)SJ(TRZAPIS_S) * 1000u) || staty.stan != tz_stan_bylo)   /* kazda zmiana stanu: start, pauza, koniec */
                tz_zapisz();
            tz_stan_bylo = staty.stan;
            aw_wej_t aw_w = { .trening = staty.stan == ST_STOP ? AW_TR_STOP : staty.stan == ST_JAZDA ? AW_TR_JAZDA : AW_TR_PAUZA,
                              .akc_ok = akc_ok, .ruch = akc_ok && akc_ruch(&akc, now), .budz = akc_ok && akc_budz(&akc, now),
                              .usb = (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0 };
            if (akc.stan == AKC_ALARM) aw_w.trening = AW_TR_JAZDA;   /* alarm wypadku ma piszczec i swiecic, nie gasnac */
            static bool usb_bylo;
            if (aw_w.usb != usb_bylo) { usb_bylo = aw_w.usb; aw_aktywnosc(&aw, now); budz_konsola = true; }   /* kabel wlozony/wyjety = uzywany */
            if (wyl_kabel && !aw_w.usb) power_off();     /* kabel wyjety przy "wylaczonym" -> wylaczenie */
            if (!wyl_kabel && uspiony && (aw_budz(&aw_w) || budz_konsola)) { obudz(); t_draw = now - 250; }
            budz_konsola = false;
            int aw_s = wyl_kabel ? AW_NIC : aw_krok(&aw, &aw_w, now);
            {   /* minuta przed uspieniem/wylaczeniem ekran schodzi do 5 % */
                bool p = !uspiony && !wyl_kabel && aw_przyciemnij(&aw, now);
                if (p && !przyc) { bl_przed_przyc = backlight; przyc = true; if (backlight > SJ(PRZYC_PROC)) bl_plynnie(SJ(PRZYC_PROC), 500); }
                else if (!p && przyc) bl_odciemnij();
            }
            if (aw_s == AW_USPIJ) uspij();
            if (aw_s == AW_WYLACZ) power_off();
            if (aw_s == AW_OSTRZEZ) {
                char t[28];
                snprintf(t, sizeof t, "Wy\xC5\x82\xC4\x85" "cz\xC4\x99 za %lu s", (unsigned long)aw_zostalo_s(&aw, now));
                if (!aw_ostrz) dzw(600, 150);    /* raz na poczatku odliczania, tylko przy wlaczonych dzwiekach */
                aw_ostrz = true;
                pokaz(t, 1300);
            } else if (aw_ostrz) { aw_ostrz = false; toast_end = millis(); }   /* odwolane - komunikat znika */
        }

        /* ekran co 250 ms, a nowy ekran od razu po zmianie predkosci
         * (czekanie na rysowanie dokladalo srednio 125 ms; rysowanie ok. 20 ms, min. 60 ms odstepu) */
        static int sp_pok = -2;
        int sp_teraz = radio_speed10() >= 0 ? radio_speed10() : g_speed10;
        if (ui_mode && !uspiony && (now - t_draw >= 250 || (sp_teraz != sp_pok && now - t_draw >= 60))) {
            sp_pok = sp_teraz;
            t_draw = now;
            pcal_wynik();
            ui_draw_new(now);
        } else if (!ui_mode && !uspiony && now - t_draw >= 250) {   /* bez !ui_mode uspiony licznik rysowal tu stary ekran i migal on po obudzeniu */
            t_draw = now;
            int sp = radio_speed10() >= 0 ? radio_speed10() : g_speed10;   /* czujnik kola ma pierwszenstwo */
            snprintf(s, sizeof s, "%3d.%d", sp / 10, sp % 10);
            text_big(s);
            if (radio_hr()) snprintf(s, sizeof s, "km/h HR%3u s%02d", radio_hr(), g_used);
            else snprintf(s, sizeof s, "km/h  sat %02d/%02d", g_used, g_view);
            text_row(4, s, C_GRAY, C_BLACK);
            if (gps_ok_sent)
                snprintf(s, sizeof s, "GPS %s %lu", g_status == 'A' ? "FIX " : "szuk", (unsigned long)(gps_ok_sent % 100000));
            else
                snprintf(s, sizeof s, "GPS %s B%lu", gps_baud == UARTE_BAUDRATE_BAUDRATE_Baud9600 ? "9k6" : "115k",
                         (unsigned long)(gps_bytes % 100000));
            text_row(5, s, g_status == 'A' ? C_GREEN : C_YELLOW, C_BLACK);
            snprintf(s, sizeof s, "UTC %s", g_time);
            text_row(6, s, C_WHITE, C_BLACK);
            /* wczesniej "else" bylo przypiete do warunku ujemnej
             * temperatury, wiec przy dzialajacym barometrze pisalo "baro: brak". */
            if (dps_ok) {
                int32_t ta = dps_tdec < 0 ? -dps_tdec : dps_tdec;
                snprintf(s, sizeof s, "%4ld.%ldhPa %s%ld.%ldC", (long)(dps_pdeci / 10), (long)(dps_pdeci % 10),
                         dps_tdec < 0 ? "-" : "", (long)(ta / 10), (long)(ta % 10));
            } else
                snprintf(s, sizeof s, "baro: brak");
            text_row(7, s, C_CYAN, C_BLACK);
            if (rtc_ok)
                snprintf(s, sizeof s, "L%-5lu %02d:%02d:%02d", (unsigned long)(ltr_als / 5), rtc_hpl, rtc_m, rtc_s);
            else
                snprintf(s, sizeof s, "L%-5lu RTC brak", (unsigned long)(ltr_als / 5));
            text_row(8, s, C_WHITE, C_BLACK);
            snprintf(s, sizeof s, "B%4d U%s F%d J%d", adc_val[0], pin_read(VBUS_PIN_PRESENT) ? "1" : "0",
                     pin_read(CHG_PIN_FULL) ? 1 : 0, backlight);
            text_row(9, s, C_WHITE, C_BLACK);
        }
    }
}
