/* radar_ant.h - kanal ANT+ radaru rowerowego (typ 40) i stan odbioru. Logika celow w radar.c (testy na PC),
 * tu tylko kanal SoftDevice. Wolane z radio.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "radar.h"

#define RADAR_ANT_CHANNELS 1    /* ile kanalow ANT dochodzi do kanalow radio.c */
/* Numer kanalu: 0 tetno, 1 predkosc, 2-4 kadencja/moc (ant_cp.h), 5 pilot, 6 radar. */
#include "ant_cp.h"
#define RADAR_ANT_CH (3 + ANTCP_CHANNELS)

uint32_t radar_ant_open(void);                                 /* po ustawieniu klucza sieci */
bool radar_ant_event(uint8_t ch, uint8_t ev, const void *ant_msg); /* true = kanal nasz, obsluzone */
void radar_ant_reset(void);                                    /* przy wylaczeniu radia */
bool radar_get(radar_view_t *v);                               /* aktualne cele; false = radar nie nadaje */
int radar_alert_poll(void);                                    /* RADAR_ALERT_* - wolac co obieg petli ekranu; wola ui_draw_new w main.c */
void radar_sim(unsigned n, const uint16_t *d0);             /* symulacja na RADAR_SIM_MS; n = 0 konczy; konsola: radar test */
void radar_alert_sound(int a);                                 /* sygnal przez kolejke nut (nie blokuje) */
int radar_ant_status(char *b, int n);                          /* linie do "hr stan" i "radar stan" */
