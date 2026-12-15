/* radar_ant.c - patrz radar_ant.h
 *
 * Kanal: slave, siec ANT+, typ urzadzenia 40,
 * czestotliwosc 57 (2457 MHz), okres 4084 (0xFF4, ok. 8 Hz), brak szukania wysokiego priorytetu.
 * Roznice swiadome: numer urzadzenia 0 i typ transmisji 0, szukanie bez konca w niskim
 * priorytecie (jak tetno i predkosc w radio.c). Nie wysylamy nic do radaru. */
#include <string.h>
#include <stdio.h>
#include "nrf_soc.h"
#include "rox.h"
#include "ant_interface.h"
#include "ant_parameters.h"
#include "bez_ant.h"
#include "radar_ant.h"

static radar_t R;
static uint8_t state;               /* 0 wylaczony, 1 szuka, 2 odbiera */
static uint16_t dev;
static uint32_t n_rx, n_fail, n_search, t_last;
static uint32_t alerts[3];
static bool sim_on;                 /* "radar test": cele wstrzykiwane na RADAR_SIM_MS (logika w radar_sim_fill) */
static radar_t S;
static uint32_t sim_t0;
static unsigned sim_n;
static uint16_t sim_d[RADAR_MAX];

static uint32_t chan(void)
{
    uint32_t e;
    const uint8_t ch = RADAR_ANT_CH;
    if ((e = sd_ant_channel_assign(ch, CHANNEL_TYPE_SLAVE, 0, 0))) return e;
    if ((e = sd_ant_channel_id_set(ch, 0, 40, 0))) return e;
    if ((e = sd_ant_channel_radio_freq_set(ch, 57))) return e;
    if ((e = sd_ant_channel_period_set(ch, 4084))) return e;
    if ((e = sd_ant_channel_rx_search_timeout_set(ch, 0))) return e;
    if ((e = sd_ant_channel_low_priority_rx_search_timeout_set(ch, 0xFF))) return e;
    return sd_ant_channel_open(ch);
}

uint32_t radar_ant_open(void)
{
    radar_init(&R);
    uint32_t e = chan();
    if (!e) state = 1;
    return e;
}

void radar_ant_reset(void)
{
    state = 0;
    radar_init(&R);
}

bool radar_ant_event(uint8_t ch, uint8_t ev, const void *ant_msg)
{
    if (ch != RADAR_ANT_CH) return false;
    const ANT_MESSAGE *m = ant_msg;
    if (ev == EVENT_RX) {
        uint8_t mid = m->ANT_MESSAGE_ucMesgID;
        if (mid == MESG_BROADCAST_DATA_ID || mid == MESG_ACKNOWLEDGED_DATA_ID) {
            uint32_t now = rox_millis();
            radar_ant_rx(&R, m->ANT_MESSAGE_aucPayload, now);
            if (m->ANT_MESSAGE_ucExtMesgBF & MSG_EXT_ID_MASK)
                dev = (uint16_t)(m->ANT_MESSAGE_aucExtData[0] | (m->ANT_MESSAGE_aucExtData[1] << 8));
            n_rx++; t_last = now; state = 2;
        }
    } else if (ev == EVENT_RX_FAIL) {
        n_fail++;
    } else if (ev == EVENT_CHANNEL_CLOSED) {
        sd_ant_channel_open(ch);
        radar_init(&R);
        state = 1;
    } else if (ev == EVENT_RX_SEARCH_TIMEOUT || ev == EVENT_RX_FAIL_GO_TO_SEARCH) {
        n_search++;
        radar_init(&R);                 /* utrata radaru czysci liste celow */
        state = 1;
    }
    return true;
}

static bool live(void) { return state == 2 && rox_millis() - t_last < 5000; }

void radar_sim(unsigned n, const uint16_t *d0)
{
    if (n > RADAR_MAX) n = RADAR_MAX;
    sim_n = n;
    for (unsigned i = 0; i < n; i++) sim_d[i] = d0[i];
    sim_t0 = rox_millis();
    sim_on = n > 0;
    radar_init(&S);
}

static bool sim_live(void)
{
    if (!sim_on) return false;
    uint32_t now = rox_millis();
    if (now - sim_t0 >= RADAR_SIM_MS) { sim_on = false; return false; }
    uint8_t ll = S.last_level, lc = S.last_count;
    radar_sim_fill(&S, sim_n, sim_d, now - sim_t0, now);
    S.last_level = ll; S.last_count = lc;
    return true;
}

bool radar_get(radar_view_t *v)
{
    memset(v, 0, sizeof *v);
    if (sim_live()) { radar_view(&S, rox_millis(), v); return true; }
    if (!live()) return false;
    radar_view(&R, rox_millis(), v);
    return true;
}

int radar_alert_poll(void)
{
    radar_view_t v;
    radar_t *r = sim_on ? &S : &R;
    if (!radar_get(&v)) { r->last_level = 0; r->last_count = 0; return RADAR_ALERT_NONE; }
    int a = radar_alert(r, &v);
    alerts[a]++;
    return a;
}

/* sygnal przy wzroscie zagrozenia; nowe auto przy tym samym poziomie - pojedynczy pisk. */
void radar_alert_sound(int a)
{
    if (a == RADAR_ALERT_LEVEL) {
        rox_nuty_dodaj(2000, 80, 100); rox_nuty_dodaj(0, 80, 0); rox_nuty_dodaj(2500, 80, 100);
    } else if (a == RADAR_ALERT_NEW) {
        rox_nuty_dodaj(1800, 100, 100);
    }
}

int radar_ant_status(char *b, int n)
{
    int k = snprintf(b, (size_t)n, "radar=%s nr_urzadzenia=%u odczyty_radar=%lu bledy=%lu szukanie=%lu sygnaly=%lu/%lu ",
                     state == 2 ? "odbiera" : state == 1 ? "szuka" : "wylaczone", dev, (unsigned long)n_rx,
                     (unsigned long)n_fail, (unsigned long)n_search, (unsigned long)alerts[RADAR_ALERT_NEW],
                     (unsigned long)alerts[RADAR_ALERT_LEVEL]);
    if (k > 0 && k < n) k += radar_text(&R, rox_millis(), b + k, n - k);
    if (k > 0 && k < n - 1) { b[k++] = '\n'; b[k] = 0; }
    return k;
}
