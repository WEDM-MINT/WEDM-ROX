/* ant_cp.c - patrz ant_cp.h
 *
 * Kanaly: kanal slave, siec ANT+ (klucz ustawia radio.c),
 * czestotliwosc 57 (2457 MHz), okresy: 122 -> 8102, 121 -> 8086, 11 -> 8182.
 * Wyszukiwanie "dowolny czujnik tego typu" (numer 0), bez konca szukania w niskim priorytecie
 * (jak tetno i predkosc w radio.c). */
#include <string.h>
#include <stdio.h>
#include "nrf_soc.h"
#include "rox.h"
#include "ant_interface.h"
#include "ant_parameters.h"
#include "bez_ant.h"
#include "ant_cp.h"
#include "ant_spd.h"
#include "ant_cad.h"
#include "ant_pwr.h"
#include "ant_pwr_cal.h"
#include "lista_czuj.h"
#include "bat.h"

typedef struct {
    uint8_t state;            /* 0 wylaczony, 1 szuka, 2 odbiera */
    uint16_t dev;             /* numer urzadzenia z ostatniej wiadomosci */
    uint32_t count, t_last;
} sens_t;

static sens_t s_cad, s_csc, s_pwr;
static bat_t b_cad, b_csc, b_pwr;       /* bateria z ANT+ strony wspolnej 0x52 */
static cad_t cad_c;           /* czujnik 122 */
static cad_t csc_c;           /* kadencja z czujnika 121 */
static spd_t csc_s;           /* predkosc z czujnika 121 */
static pwr_t pw;
static pcal_t cal;            /* zerowanie miernika mocy (ant_pwr_cal.c) */
static bool cal_ant_ok = true; /* false: miernik wybrany po BLE, strony ANT+ nie karmia zerowania */

static uint32_t chan(uint8_t ch, uint8_t type, uint16_t period)
{
    uint32_t e;
    if ((e = sd_ant_channel_assign(ch, CHANNEL_TYPE_SLAVE, 0, 0))) return e;
    if ((e = sd_ant_channel_id_set(ch, radio_ant_nr(type), type, 0))) return e;   /* moje czujniki */
    if ((e = sd_ant_channel_radio_freq_set(ch, 57))) return e;
    if ((e = sd_ant_channel_period_set(ch, period))) return e;
    if ((e = sd_ant_channel_rx_search_timeout_set(ch, 0))) return e;                  /* bez wysokiego priorytetu */
    if ((e = sd_ant_channel_low_priority_rx_search_timeout_set(ch, 0xFF))) return e;  /* szukaj bez konca */
    return sd_ant_channel_open(ch);
}

static void reset_data(void)
{
    cad_init(&cad_c, 4, false);
    cad_init(&csc_c, 1, true);
    memset(&csc_s, 0, sizeof csc_s);
    pwr_init(&pw);
    pcal_init(&cal);
    bat_init(&b_cad); bat_init(&b_csc); bat_init(&b_pwr);
}

static bool osobna_kadencja(void) { return !radio_ant_czy_moje() || !lcz_radia(&g_lcz, LCZ_MOC); }

uint32_t antcp_open(void)
{
    uint32_t e;
    reset_data();
    /* Gdy na liscie czujnikow jest miernik mocy, kadencja idzie z niego - osobne kanaly kadencji (122, 121) zamkniete,
     * zeby nie zlapac cudzego czujnika. Bez miernika: pierwszy uslyszany czujnik kadencji (na liscie nie ma takiego rodzaju). */
    if (!osobna_kadencja()) { s_cad.state = 0; s_csc.state = 0; }
    else {
        if ((e = chan(ANTCP_CH_CAD, 122, 8102))) return e;
        s_cad.state = 1;
        if ((e = chan(ANTCP_CH_CSC, 121, 8086))) return e;
        s_csc.state = 1;
    }
    if ((e = chan(ANTCP_CH_PWR, 11, 8182))) return e;
    s_pwr.state = 1;
    return 0;
}

void antcp_reset(void)
{
    s_cad.state = s_csc.state = s_pwr.state = 0;
    reset_data();
}

static void baseline_reset(uint8_t ch)
{
    if (ch == ANTCP_CH_CAD) cad_c.have = false;
    else if (ch == ANTCP_CH_CSC) { csc_c.have = false; csc_s.have = false; }
    else { pw.have10 = false; pw.haveT = false; }
}

bool antcp_event(uint8_t ch, uint8_t ev, const void *ant_msg, uint32_t wheel_mm)
{
    sens_t *s = ch == ANTCP_CH_CAD ? &s_cad : ch == ANTCP_CH_CSC ? &s_csc : ch == ANTCP_CH_PWR ? &s_pwr : 0;
    if (!s) return false;
    const ANT_MESSAGE *m = ant_msg;
    if (ev == EVENT_RX) {
        uint8_t mid = m->ANT_MESSAGE_ucMesgID;
        if (mid == MESG_BROADCAST_DATA_ID || mid == MESG_ACKNOWLEDGED_DATA_ID) {
            const uint8_t *d = m->ANT_MESSAGE_aucPayload;
            uint32_t now = rox_millis();
            if (s->state == 2 && now - s->t_last > 5000) baseline_reset(ch);   /* po przerwie zawiniete liczniki czasu */
            /* Strony 0x50-0x52 (producent, produkt, bateria) maja w bajtach 4-7 inne dane niz strony pomiaru - nie do dekodera */
            /* czujnik 121 nie ma stron wspolnych (bajt 0 to czas korby) */
            bool common = ch != ANTCP_CH_CSC && (d[0] & 0x7Fu) >= 0x50 && (d[0] & 0x7Fu) <= 0x52;
            if ((d[0] & 0x7Fu) == 0x52) bat_ant_common(ch == ANTCP_CH_CAD ? &b_cad : ch == ANTCP_CH_CSC ? &b_csc : &b_pwr, d, now);
            if (common) { /* tylko bateria */ }
            else if (ch == ANTCP_CH_CAD)
                cad_update(&cad_c, (uint16_t)(d[4] | (d[5] << 8)), (uint16_t)(d[6] | (d[7] << 8)));
            else if (ch == ANTCP_CH_CSC) {
                cad_update(&csc_c, (uint16_t)(d[0] | (d[1] << 8)), (uint16_t)(d[2] | (d[3] << 8)));
                /* czujnik 121 nie ma numeru strony - bajty 0-1 to czas korby. Bez
                 * wyzerowania d[0] czas korby 0x?05 z nieparzystym bajtem 1 udawal strone 5 "stoi" (falszywe 0 w jezdzie). */
                uint8_t ds[8]; memcpy(ds, d, 8); ds[0] = 0; ds[1] = 0;
                spd_update(&csc_s, ds, now, wheel_mm);    /* bajty 4-7 czujnika 121 = jak strona czujnika predkosci */
            } else pwr_update(&pw, d);
            if (m->ANT_MESSAGE_ucExtMesgBF & MSG_EXT_ID_MASK)
                s->dev = (uint16_t)(m->ANT_MESSAGE_aucExtData[0] | (m->ANT_MESSAGE_aucExtData[1] << 8));
            s->count++; s->t_last = now; s->state = 2;
            if (ch == ANTCP_CH_PWR && cal_ant_ok) {         /* zerowanie: obecnosc miernika, ruch korby, odpowiedzi strony 0x01 */
                pcal_seen(&cal, now, PCAL_LINK_ANT, s->dev);
                if (d[0] >= 0x10 && d[0] <= 0x12) pcal_motion(&cal, now, pw.cad, pw.watts);
                else if (d[0] == 0x01) pcal_rx_ant(&cal, now, d);
            }
        }
    } else if (ev == EVENT_TRANSFER_TX_COMPLETED || ev == EVENT_TRANSFER_TX_FAILED) {
        if (ch == ANTCP_CH_PWR) pcal_tx_done(&cal, rox_millis(), ev == EVENT_TRANSFER_TX_COMPLETED);   /* wynik prosby 0xAA/0xAB */
    } else if (ev == EVENT_CHANNEL_CLOSED) {
        baseline_reset(ch);
        sd_ant_channel_open(ch);
        s->state = 1;
    } else if (ev == EVENT_RX_SEARCH_TIMEOUT || ev == EVENT_RX_FAIL_GO_TO_SEARCH) {
        baseline_reset(ch);
        s->state = 1;
    }
    return true;
}

/* Zerowanie jest jedno (pcal_t), a miernik moze byc po ANT+ albo BLE: radio.c wybiera zrodlo,
 * transport BLE (ble_cen.c) dostaje wspolny stan przez antcp_cal(). */
pcal_t *antcp_cal(void) { return &cal; }
void antcp_cal_allow(bool on) { cal_ant_ok = on; }

/* ----- zerowanie miernika mocy (logika w ant_pwr_cal.c; tu tylko wysylka acknowledged na kanale mocy) ----- */
void antcp_poll(void)
{
    uint32_t now = rox_millis();
    pcal_temp(&cal, (int16_t)rox_temp10());
    pcal_tick(&cal, now);
    pcal_tx_t tx; uint8_t b[8];
    /* tylko gdy miernik jest po ANT+; zerowanie miernika po BLE wysle modul BLE tym samym pcal_take_tx (docs sek. 6.7) */
    if (cal.link == PCAL_LINK_ANT && s_pwr.state == 2 && pcal_take_tx(&cal, now, &tx)) {
        pcal_encode_ant(&tx, b);
        if (sd_ant_acknowledge_message_tx(ANTCP_CH_PWR, 8, b) != NRF_SUCCESS) pcal_tx_busy(&cal, now);
    }
}

int antcp_pcal_start(void) { return pcal_start(&cal, rox_millis()); }
void antcp_pcal_later(void) { pcal_later(&cal, rox_millis()); }
void antcp_pcal_ack(void) { pcal_ack_result(&cal); }
int antcp_pcal_state(void) { return pcal_state(&cal); }
int antcp_pcal_reason(void) { return pcal_reason(&cal); }
int antcp_pcal_blocked(void) { return pcal_can_start(&cal, rox_millis()); }
unsigned antcp_pcal_advice(void) { return pcal_advice(&cal, rox_millis()); }
unsigned antcp_pcal_warn(void) { return pcal_warn(&cal); }
int antcp_pcal_still_ms(void) { return (int)pcal_still_left_ms(&cal, rox_millis()); }
bool antcp_pcal_offset(int *off) { int16_t o; if (!pcal_offset(&cal, &o)) return false; *off = o; return true; }

/* polecenie konsoli "moc ..." (zeruj | autozero 0|1 | pozniej | stan) */
int antcp_pcal_cmd(char *b, int n, const char *c, int arg)
{
    uint32_t now = rox_millis();
    int k = 0;
    if (c && !strcmp(c, "zeruj")) {
        int r = pcal_start(&cal, now);
        static const char *const why[] = { "wyslane", "brak miernika mocy", "brak stron mocy z miernika (nie wiem, czy korba stoi)",
            "korba sie kreci albo jest moc - zatrzymaj i zdejmij nogi z pedalow", "korba dopiero stanela - poczekaj",
            "zerowanie juz trwa", "niedostepne" };
        k = snprintf(b, (size_t)n, "zeruj: %s", why[r]);
        if (r == PCAL_BLK_SETTLING) k += snprintf(b + k, (size_t)(n - k), " (jeszcze %d ms)", antcp_pcal_still_ms());
        k += snprintf(b + k, (size_t)(n - k), "\n");
    } else if (c && !strcmp(c, "autozero") && (arg == 0 || arg == 1)) {
        int r = pcal_set_auto(&cal, now, arg == 1);
        k = snprintf(b, (size_t)n, "autozero %d: %s\n", arg, r == PCAL_BLK_NONE ? "wyslane" : r == PCAL_BLK_NO_SENSOR ? "brak miernika mocy" :
                     r == PCAL_BLK_BUSY ? "zerowanie juz trwa" : "niedostepne po BLE");
    } else if (c && !strcmp(c, "pozniej")) {
        pcal_later(&cal, now);
        k = snprintf(b, (size_t)n, "pozniej: 15 min bez porad\n");
    } else if (c && !strcmp(c, "wynik")) {
        pcal_ack_result(&cal);
        k = snprintf(b, (size_t)n, "wynik zatwierdzony\n");
    } else if (!c || !strcmp(c, "stan")) {
        k = pcal_format(&cal, now, b, n);
    } else k = snprintf(b, (size_t)n, "moc zeruj | moc autozero 0|1 | moc pozniej | moc wynik | moc stan\n");
    return k < n ? k : n - 1;
}

static bool live(const sens_t *s) { return s->state == 2 && rox_millis() - s->t_last < 5000; }
bool antcp_pwr_live(void) { return live(&s_pwr); }

int antcp_cadence(void)
{
    bool os = osobna_kadencja();      /* miernik dodany w czasie jazdy: od razu kadencja z niego */
    if (os && live(&s_cad)) return cad_c.rpm;
    if (os && live(&s_csc)) return csc_c.rpm;
    if (live(&s_pwr)) return pw.cad;
    return -1;
}

int antcp_balans(void) { return live(&s_pwr) ? (int)pw.right_pct : -1; }
int antcp_power(void) { return live(&s_pwr) ? (int)pw.watts : -1; }

int antcp_speed10(uint32_t wheel_mm)
{
    return live(&s_csc) ? (int)spd_shown(&csc_s, rox_millis(), wheel_mm) : -1;
}

static const char *st(const sens_t *s) { return s->state == 2 ? "odbiera" : s->state == 1 ? "szuka" : "wylaczone"; }

int antcp_status(char *b, int n, uint32_t wheel_mm)
{
    return snprintf(b, (size_t)n,
                    "kadencja=%s rpm=%u odczyty_cad=%lu nr_czujnika=%u obroty=%lu\n"
                    "predkosc_kadencja=%s rpm=%u kmh=%u.%u odczyty_csc=%lu nr_czujnika=%u\n"
                    "moc=%s w=%u inst_w=%u kad=%u prawa=%d odczyty_moc=%lu nr_miernika=%u strony=%lu te=%u/%u ps=%u/%u\n",
                    st(&s_cad), cad_c.rpm, (unsigned long)s_cad.count, s_cad.dev, (unsigned long)cad_c.total,
                    st(&s_csc), csc_c.rpm, spd_shown(&csc_s, rox_millis(), wheel_mm) / 10u,
                    spd_shown(&csc_s, rox_millis(), wheel_mm) % 10u, (unsigned long)s_csc.count, s_csc.dev,
                    st(&s_pwr), pw.watts, pw.inst_w, pw.cad, pw.right_pct, (unsigned long)s_pwr.count, s_pwr.dev,
                    (unsigned long)pw.pages, pw.lte, pw.rte, pw.lps, pw.rps);
}

/* Numer urzadzenia i bateria czujnika s (CZJ_*: 1 predkosc, 2 kadencja, 3 moc) po ANT+; 1 = jest swiezy czujnik. */
int antcp_info(int s, uint16_t *dev, const bat_t **bat)
{
    if (s == 1 && live(&s_csc)) { *dev = s_csc.dev; *bat = &b_csc; return 1; }
    if (s == 2) {
        if (live(&s_cad)) { *dev = s_cad.dev; *bat = &b_cad; return 1; }
        if (live(&s_csc)) { *dev = s_csc.dev; *bat = &b_csc; return 1; }
        if (live(&s_pwr)) { *dev = s_pwr.dev; *bat = &b_pwr; return 1; }
    }
    if (s == 3 && live(&s_pwr)) { *dev = s_pwr.dev; *bat = &b_pwr; return 1; }
    return 0;
}
