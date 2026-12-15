/* Wspolny interfejs main.c <-> konsola.c.
 * main.c ma sprzet, konsola.c ma polecenia z USB; tu tylko to, czego
 * konsola potrzebuje, zeby nie widziala wnetrza sterownikow. */
#ifndef ROX_H
#define ROX_H
#include <stdint.h>
#include <stdbool.h>
#include "bat.h"

#define ROX_BTN_POWER 1
#define ROX_BTN_OK    2
#define ROX_BTN_BACK  4
#define ROX_BTN_UP    16   /* fizyczny "+" to bit 16 */
#define ROX_BTN_DOWN  8

extern char shown[10][17];
extern uint16_t rox_fb[160][128];
extern const char rox_fw_name[];

uint32_t rox_millis(void);
void rox_wdt_feed(void);
void rox_press(uint8_t mask, uint32_t ms);            /* wirtualny przycisk */
int  rox_status(char *b, int n);                       /* stan czujnikow tekstem */
void rox_backlight(int pct);
void rox_jas_przes(int pct);   /* przesuniecie auto-jasnosci, % */
void rox_backlight_en(bool on);
void rox_led(int r, int g, int b);
void rox_beep(uint32_t hz, uint32_t ms);
void rox_gps_power(bool on);
void rox_pwm0_hz(uint32_t hz);                         /* czestotliwosc PWM diod i podswietlenia */
void rox_buzzer_pin(int mode);                         /* 0, 1, 2 = odlaczony */
bool rox_i2c(uint8_t addr, const uint8_t *tx, uint32_t ntx, uint8_t *rx, uint32_t nrx);
void rox_power_off(void);
void rox_chg_wymus(int auto_on);                       /* 0 = ladowarka wymuszona off, 1 = auto */
int  rox_chg_status(char *b, int n);
bool rox_bat_hist(int k, int *wiek_s, int *adc, int *usb, int *chg_on);   /* historia baterii */                   /* linia "ladowarka=... powod=..." */
extern uint32_t rox_resetreas;                         /* RESETREAS z chwili startu */
void rox_hfclk_start(void);
bool rox_usb_mounted(void);
void rox_ui(int mode);
void rox_zapisy_domknij(void);                          /* dokoncz zapisy nastaw i listy czujnikow (radio zatrzymane) - przed restartem/wylaczeniem */
int rox_nuty_dodaj(uint32_t hz, uint32_t ms, uint32_t vol);
int rox_nuty_wolne(void);
void rox_audio_play(const uint8_t *d, uint32_t n, int vol, uint32_t top, uint32_t rate);
void rox_audio_stop(void);
void rox_nuty_stop(void);
int rox_akcel(char *b, int n, const char *cmd, int arg);   /* stan akcelerometru; cmd: zeruj, kasuj, prog */                                  /* 0 stary ekran, 1 nowy 60 px, 2 nowy 40 px, 3 znaki */                             /* USB raz polaczone z PC od startu */

/* radio.c (SoftDevice S340, BLE) */
extern bool radio_on;
uint32_t radio_start(void);
void radio_stop(void);
void radio_tel_szybko(bool szybko);              /* krotki odstep polaczenia na czas wgrywania */
void radio_poll(void);
uint16_t radio_hr(void);
int radio_speed10(void);                                 /* km/h x10 z czujnika kola, -1 = brak */
bool radio_speed_wlasny(void);                           /* ta predkosc jest gotowa z czujnika (wlasny protokol 0xFF70) */
int radio_speed100(void);                               /* km/h x100 z czujnika kola, -1 = brak */
int radio_cadence(void);                                /* obr/min z czujnika kadencji / predkosc+kadencja / miernika mocy, -1 = brak */
int radio_balans(void);                                 /* udzial prawej nogi %, -1 = brak */
int radio_power(void);                                  /* W z miernika mocy ANT+, -1 = brak */
int radio_status(char *b, int n);
/* zerowanie miernika mocy (stale PCAL_* w ant_pwr_cal.h) - dla ekranu/menu */
int radio_pcal_start(void);                              /* 0 = wyslane, inaczej PCAL_BLK_* (-1 radio wylaczone) */
void radio_pcal_later(void);                             /* "pozniej" */
void radio_pcal_ack(void);                               /* wynik pokazany */
int radio_pcal_state(void);                              /* PCAL_ST_*, -1 radio wylaczone */
int radio_pcal_reason(void);                             /* PCAL_R_* */
int radio_pcal_blocked(void);                            /* 0 = mozna zerowac teraz, inaczej PCAL_BLK_* */
unsigned radio_pcal_advice(void);                        /* PCAL_ADV_*: czy przypomniec o zerowaniu */
unsigned radio_pcal_warn(void);                          /* PCAL_W_* ostatniego wyniku */
int radio_pcal_still_ms(void);                           /* ile ms spokoju korby brakuje */
bool radio_pcal_offset(int *off);                        /* ostatni offset */
int radio_pcal_cmd(char *b, int n, const char *cmd, int arg);   /* polecenie konsoli "moc" */
int rox_temp10(void);                                    /* temperatura barometru x0,1 C; INT16_MIN = brak */
int radio_spd_log(char *b, int n, int i);
uint32_t radio_ant_fails(void);
void radio_spd_select(uint16_t dev);
void radio_spd_log_clear(void);
void radio_ble_enable(bool on);
bool radio_ble_wyl(void);                               /* BLE wylaczone */
/* lista czujnikow */
#include "lista_czuj.h"
bool radio_urz_stan(lcz_urz_t *u, int *bat);             /* dodane urzadzenie polaczone? bateria % albo -1 */
void radio_lista_skan(uint32_t ms);                      /* skan BLE i ANT+ na kolejne ms; 0 = koniec (tylko na zyczenie) */
bool radio_lista_szuka(void);
void radio_lista_zastosuj(void);                         /* po zmianie listy dodanych: tryby, adresy BLE, numery ANT+ */
int radio_lista_tekst(char *b, int n);                   /* polecenie "lista" */
int radio_czujnik_cmd(char *b, int n, int argc, char **argv);   /* polecenie "czujnik": wybor radia na czujnik */
int radio_zrodla(char *b, int n);
typedef struct { uint8_t src; uint8_t mode; uint16_t dev; uint8_t addr[6]; char name[20]; bat_t bat; } czj_info_t;   /* src: 0 brak, 1 ANT+, 2 BLE; mode: 0 auto, 1 ant, 2 ble */
bool radio_czujnik_info(int s, czj_info_t *i);           /* s = czj_t (0 tetno, 1 predkosc, 2 kadencja, 3 moc, 4 pilot); false = brak czujnika */
int radio_czujniki(char *b, int n);                      /* polecenie "czujniki" */
bool radio_bat_warn(void);                               /* ktorys czujnik ma niska/krytyczna bateria */
bool radio_pilot_pop(int *key, bool *dlugi);                    /* zdarzenie pilota Remote One jako NAV_K_* */
int radio_pilot_status(char *b, int n);                          /* linia "pilot: ..." */
int radio_ble_cmd(char *b, int n, int argc, char **argv);       /* polecenie "ble": skan, polacz, stan */

void tusb_hal_nrf_power_event(uint32_t event);           /* dcd_nrf5x.c, bez naglowka */

/* konsola.c */
void konsola_init(void);
void konsola_task(void);
uint16_t radio_ant_nr(uint8_t typ);              /* moj czujnik dla typu ANT+, 0 = dowolny */
void radio_ant_moje(bool moje);
bool radio_ant_czy_moje(void);
int rox_tren(char *b, int n);                     /* stan zapisu treningu */
void rox_aktywnosc(void);                         /* polecenie konsoli = licznik uzywany */
int rox_stroj(char *b, int n, const char *nazwa, const char *wart);   /* strojenie */
int rox_autowyl(char *b, int n, int ustaw_s);     /* stan / czas samowylaczenia w s (0 = wyl.) */
void rox_wsk_kolor(int w);                        /* kolory wskaznika krzyzowki 0/1/2 */
void rox_baterie_widok(int w);                    /* 0 siatka, 1 lista (zapis z ukladem) */
int rox_baterie_widok_jaki(void);
void rox_strefy_zmiana(void);                    /* zapisz FTP i tetno maks. */
int rox_krz(const char *linia, char *b, int n);  /* "funkcje", "krz ..." - krzyzowka z telefonu */
int rox_dane(char *b, int n);                 /* "dane" - wartosci jazdy dla aplikacji */
int konsola_ble(const char *l, uint32_t n, char *b, uint32_t max);
bool rox_czas(int r, int m, int d, int h, int mi, int s);   /* zegar z telefonu albo komputera, UTC */
bool rox_dod_pokaz(int id);                         /* podglad pola/ekranu, 0 = koniec */
int rox_dod_przewin(int s);                        /* policz s sekund udawanej jazdy od razu */
bool konsola_wgrywa(void);                        /* trwa wgrywanie programu kablem */
void konsola_obraz_kawalek(const uint8_t *d, uint32_t n);   /* 0x31 [przesuniecie u32][dane] */   /* polecenie z aplikacji telefonu */
#endif
