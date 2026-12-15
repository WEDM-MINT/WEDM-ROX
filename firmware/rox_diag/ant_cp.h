/* ant_cp.h - czujniki ANT+ kadencji (122), predkosci+kadencji (121) i miernik mocy (11):
 * kanaly SoftDevice. Logika w ant_cad.c / ant_pwr.c / ant_spd.c (testy na PC), tu tylko
 * obsluga kanalow. Wolane z radio.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "ant_pwr_cal.h"
#include "bat.h"

#define ANTCP_CHANNELS 3        /* ile kanalow ANT dochodzi do kanalow radio.c (0 - tetno, 1 - predkosc) */
#define ANTCP_CH_CAD 2
#define ANTCP_CH_CSC 3
#define ANTCP_CH_PWR 4

uint32_t antcp_open(void);                                     /* po ustawieniu klucza sieci; otwiera kanaly 2-4 */
bool antcp_event(uint8_t ch, uint8_t ev, const void *ant_msg, uint32_t wheel_mm); /* true = kanal nasz, obsluzone */
void antcp_reset(void);                                        /* przy wylaczeniu radia */
int antcp_cadence(void);                                       /* obr/min z czujnika 122, potem 121, potem z miernika mocy; -1 = brak */
int antcp_balans(void);                                        /* udzial prawej nogi %, -1 = brak */
int antcp_power(void);                                         /* moc W z miernika, -1 = brak */
int antcp_speed10(uint32_t wheel_mm);                          /* km/h x10 z czujnika 121, -1 = brak */
int antcp_status(char *b, int n, uint32_t wheel_mm);           /* linie do "hr" (radio_status) */

/* Zerowanie miernika mocy (logika: ant_pwr_cal.c; transport ANT+: strona 0x01, acknowledged 0xAA/0xAB) */
void antcp_poll(void);                                         /* wolac z radio_poll() po obsludze zdarzen */
int antcp_pcal_start(void);                                    /* 0 = wyslane, inaczej PCAL_BLK_* (ant_pwr_cal.h) */
void antcp_pcal_later(void);                                   /* "pozniej" - 15 min bez porad */
void antcp_pcal_ack(void);                                     /* ekran pokazal wynik */
int antcp_pcal_state(void);                                    /* PCAL_ST_* */
int antcp_pcal_reason(void);                                   /* PCAL_R_* */
int antcp_pcal_blocked(void);                                  /* 0 = mozna zerowac teraz, inaczej PCAL_BLK_* */
unsigned antcp_pcal_advice(void);                              /* PCAL_ADV_* (0 = nie przypominaj) */
unsigned antcp_pcal_warn(void);                                /* PCAL_W_* ostatniego wyniku */
int antcp_pcal_still_ms(void);                                 /* ile ms spokoju korby brakuje */
bool antcp_pcal_offset(int *off);                              /* ostatni offset z miernika */
int antcp_pcal_cmd(char *b, int n, const char *cmd, int arg);  /* polecenie konsoli "moc ..." */

/* Wspolne zerowanie dla ANT+ i BLE */
pcal_t *antcp_cal(void);                                       /* stan zerowania, ten sam dla obu transportow */
void antcp_cal_allow(bool on);                                 /* false = strony ANT+ nie karmia zerowania (miernik wybrany po BLE) */
bool antcp_pwr_live(void);                                     /* miernik ANT+ nadaje (swieze strony) */
int antcp_info(int s, uint16_t *dev, const bat_t **bat);      /* numer i bateria czujnika (1 predkosc, 2 kadencja, 3 moc) po ANT+; 1 = swiezy */
