/* ant_pwr_cal.c - patrz ant_pwr_cal.h. Logika zerowania miernika mocy.
 *
 * Dlaczego tak:
 *  - miernik stosuje offset od razu i nie ma "cofnij", wiec warunki sprawdzamy PRZED kazda wysylka (takze ponowna);
 *  - moc = moment x kadencja, wiec przy stojacej korbie moc = 0 nawet z noga na pedale: obciazenia pedalu z mocy
 *    nie widac, wykrywamy je dopiero po skoku offsetu wzgledem poprzedniego zerowania (ostrzezenie PCAL_W_JUMP);
 *  - przed wyslaniem sprawdzamy warunki, a po odpowiedzi porownujemy offset z poprzednim. */
#include <stdio.h>
#include <string.h>
#include "ant_pwr_cal.h"

static bool older(uint32_t now, uint32_t t, uint32_t ms) { return (uint32_t)(now - t) >= ms; }

void pcal_init(pcal_t *p)
{
    memset(p, 0, sizeof *p);
    p->az = PCAL_AZ_NONE;
    p->temp10 = PCAL_NO_TEMP;
    p->last_temp10 = PCAL_NO_TEMP;
}

static void log_add(pcal_t *p, uint32_t now, uint8_t kind, uint8_t result, uint8_t reason, uint8_t warn, int16_t off)
{
    pcal_log_t *e = &p->log[p->log_w];
    e->ms = now; e->kind = kind; e->result = result; e->reason = reason; e->warn = warn;
    e->link = p->link; e->az = p->az; e->offset = off; e->temp10 = p->temp10;
    p->log_w = (uint8_t)((p->log_w + 1u) % PCAL_LOG_N);
    if (p->log_n < PCAL_LOG_N) p->log_n++;
}

const pcal_log_t *pcal_log_get(const pcal_t *p, unsigned i)
{
    if (i >= p->log_n) return NULL;
    return &p->log[(p->log_w + PCAL_LOG_N - 1u - i) % PCAL_LOG_N];
}

static void fail(pcal_t *p, uint32_t now, uint8_t reason)
{
    p->state = PCAL_ST_FAIL; p->reason = reason; p->tx_out = false;
    p->t_result = now; p->n_fail++; p->res_val = false; p->res_warn = 0;
    log_add(p, now, p->kind, 0, reason, 0, 0);
}

void pcal_seen(pcal_t *p, uint32_t now, pcal_link_t link, uint16_t dev)
{
    if (!p->connected || p->link != link || (p->have_dev && p->dev != dev)) {
        bool newdev = p->have_dev && p->dev != dev;
        if (!p->connected) p->t_connect = now;
        if (newdev || !p->have_dev) {          /* nowy miernik: stare porownania nie obowiazuja */
            p->have_last = false; p->last_temp10 = PCAL_NO_TEMP; p->zeroed_session = false;
            p->az = PCAL_AZ_NONE; p->res_val = false; p->res_warn = 0;
            p->t_connect = now; p->have_data = false; p->later_set = false;
            if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) fail(p, now, PCAL_R_LOST);
        }
        p->connected = true; p->link = (uint8_t)link; p->dev = dev; p->have_dev = true;
    }
    p->t_seen = now;
}

void pcal_motion(pcal_t *p, uint32_t now, int cad, int watts)
{
    bool mv = cad > 0 || watts > 0;
    if (!p->have_data) p->t_motion = now;       /* zanim zobaczymy dane, zakladamy ruch: spokoj liczymy od pierwszej strony */
    p->have_data = true; p->t_data = now; p->moving_now = mv;
    if (mv) {
        p->t_motion = now;
        if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) p->moved = true;
    }
}

void pcal_temp(pcal_t *p, int16_t temp10) { p->temp10 = temp10; }

uint32_t pcal_still_left_ms(const pcal_t *p, uint32_t now)
{
    if (!p->have_data) return PCAL_STILL_MS;
    uint32_t d = (uint32_t)(now - p->t_motion);
    return d >= PCAL_STILL_MS ? 0 : PCAL_STILL_MS - d;
}

pcal_blk_t pcal_can_start(const pcal_t *p, uint32_t now)
{
    if (!p->connected) return PCAL_BLK_NO_SENSOR;
    if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) return PCAL_BLK_BUSY;
    if (!p->have_data || older(now, p->t_data, PCAL_DATA_MAX_MS)) return PCAL_BLK_NO_DATA;
    if (p->moving_now) return PCAL_BLK_MOVING;
    if (pcal_still_left_ms(p, now)) return PCAL_BLK_SETTLING;
    return PCAL_BLK_NONE;
}

static void begin(pcal_t *p, uint32_t now, uint8_t kind, uint8_t auto_on)
{
    p->state = PCAL_ST_SENDING; p->kind = kind; p->auto_on = auto_on; p->tries = 0; p->reason = PCAL_R_NONE;
    p->tx_out = false; p->moved = false; p->t_start = now; p->t_next = now; p->res_val = false; p->res_warn = 0;
}

pcal_blk_t pcal_start(pcal_t *p, uint32_t now)
{
    pcal_blk_t b = pcal_can_start(p, now);
    if (b != PCAL_BLK_NONE) return b;
    begin(p, now, PCAL_TX_MANUAL, 0);
    return PCAL_BLK_NONE;
}

pcal_blk_t pcal_set_auto(pcal_t *p, uint32_t now, bool on)
{
    if (!p->connected) return PCAL_BLK_NO_SENSOR;
    if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) return PCAL_BLK_BUSY;
    if (p->link != PCAL_LINK_ANT) return PCAL_BLK_UNSUPPORTED;     /* w CPS nie ma kodu "auto-zero" */
    begin(p, now, PCAL_TX_AUTO, on ? 1 : 0);
    return PCAL_BLK_NONE;
}

void pcal_later(pcal_t *p, uint32_t now) { p->later_until = now + PCAL_LATER_MS; p->later_set = true; }
void pcal_ack_result(pcal_t *p) { if (p->state == PCAL_ST_OK || p->state == PCAL_ST_FAIL) p->state = PCAL_ST_IDLE; }

void pcal_tick(pcal_t *p, uint32_t now)
{
    if (p->connected && older(now, p->t_seen, PCAL_SEEN_MS)) {
        p->connected = false; p->have_data = false;
        if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) fail(p, now, PCAL_R_LOST);
    }
    if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) {
        if (older(now, p->t_start, PCAL_TOTAL_MS)) { fail(p, now, PCAL_R_TIMEOUT); return; }
    }
    if (p->state == PCAL_ST_SENDING && p->tx_out && older(now, p->t_tx, 3000)) p->tx_out = false;   /* transport nie odpowiedzial */
    if (p->state == PCAL_ST_WAIT && older(now, p->t_wait, PCAL_WAIT_MS)) {
        if (p->tries >= PCAL_TRIES) fail(p, now, PCAL_R_TIMEOUT);
        else { p->state = PCAL_ST_SENDING; p->t_next = now; }
    }
}

bool pcal_take_tx(pcal_t *p, uint32_t now, pcal_tx_t *tx)
{
    if (p->state != PCAL_ST_SENDING || p->tx_out) return false;
    if ((int32_t)(now - p->t_next) < 0) return false;
    if (p->kind == PCAL_TX_MANUAL && p->tries > 0 && p->moved) {      /* ponowna proba tylko przy dalej stojacej korbie */
        fail(p, now, PCAL_R_MOVED);
        return false;
    }
    p->tries++; p->tx_out = true; p->t_tx = now;
    tx->kind = p->kind; tx->link = p->link; tx->auto_on = p->auto_on;
    return true;
}

void pcal_tx_done(pcal_t *p, uint32_t now, bool delivered)
{
    if (!p->tx_out) return;
    p->tx_out = false;
    if (delivered) { p->state = PCAL_ST_WAIT; p->t_wait = now; }
    else if (p->tries >= PCAL_TRIES) fail(p, now, PCAL_R_NOACK);
    else p->t_next = now + PCAL_RETRY_GAP_MS;
}

void pcal_tx_busy(pcal_t *p, uint32_t now)
{
    if (!p->tx_out) return;
    p->tx_out = false;
    if (p->tries) p->tries--;
    p->t_next = now + 200u;
}

size_t pcal_encode_ant(const pcal_tx_t *tx, uint8_t out[8])
{
    memset(out, 0xFF, 8);
    out[0] = 0x01;
    if (tx->kind == PCAL_TX_AUTO) { out[1] = 0xAB; out[2] = tx->auto_on ? 1 : 0; }
    else out[1] = 0xAA;
    return 8;
}

size_t pcal_encode_ble(const pcal_tx_t *tx, uint8_t *out, size_t n)
{
    if (tx->kind != PCAL_TX_MANUAL || n < 1) return 0;
    out[0] = 0x0C;                                   /* Start Offset Compensation, bez parametrow */
    return 1;
}

/* wynik zerowania z miernika (ANT+ 0xAC / BLE sukces); off_known = false, gdy miernik nie podal offsetu */
static void got_ok(pcal_t *p, uint32_t now, bool off_known, int16_t off)
{
    bool mine = p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT;
    if (mine && p->kind == PCAL_TX_AUTO) {            /* potwierdzenie konfiguracji auto-zera: to nie jest nowe zerowanie */
        p->state = PCAL_ST_OK; p->tx_out = false; p->t_result = now; p->res_val = off_known; p->res_off = off; p->res_warn = 0;
        log_add(p, now, 1, 1, 0, 0, off_known ? off : 0);
        return;
    }
    /* Powtorzenie tej samej odpowiedzi (miernik wysyla strone 0xAC w kilku oknach: test) liczymy raz */
    if (!mine && off_known && p->have_last && off == p->last_off && now - p->t_last < 2000u) return;
    unsigned warn = 0;
    if (!off_known) warn |= PCAL_W_NOVAL;
    if (mine && p->moved) warn |= PCAL_W_MOVED;
    if (off_known && p->have_last) {
        int32_t d = (int32_t)off - p->last_off; if (d < 0) d = -d;
        int32_t base = p->last_off < 0 ? -(int32_t)p->last_off : p->last_off;
        int32_t lim = base * PCAL_JUMP_PCT / 100; if (lim < PCAL_JUMP_MIN) lim = PCAL_JUMP_MIN;
        bool tdiff = p->temp10 != PCAL_NO_TEMP && p->last_temp10 != PCAL_NO_TEMP &&
                     ((p->temp10 > p->last_temp10 ? p->temp10 - p->last_temp10 : p->last_temp10 - p->temp10) >= PCAL_TEMP_ADV10);
        if (d > lim && !tdiff) warn |= PCAL_W_JUMP;   /* przy duzej zmianie temperatury zmiana offsetu jest spodziewana */
    }
    if (off_known) { p->have_last = true; p->last_off = off; p->last_temp10 = p->temp10; p->t_last = now; }
    p->zeroed_session = true; p->n_zero++;
    p->res_val = off_known; p->res_off = off; p->res_warn = (uint8_t)warn;
    if (mine) { p->state = PCAL_ST_OK; p->tx_out = false; p->t_result = now; }
    log_add(p, now, mine ? PCAL_TX_MANUAL : 2, 1, 0, (uint8_t)warn, off_known ? off : 0);
}

static void got_fail(pcal_t *p, uint32_t now, uint8_t reason)
{
    if (p->state == PCAL_ST_SENDING || p->state == PCAL_ST_WAIT) fail(p, now, reason);
    else log_add(p, now, 2, 0, reason, 0, 0);
}

void pcal_rx_ant(pcal_t *p, uint32_t now, const uint8_t d[8])
{
    if (d[0] != 0x01) return;
    switch (d[1]) {
    case 0xAC:
    case 0xAF:
        if (d[2] == 0 || d[2] == 1 || d[2] == 0xFF) p->az = d[2];       /* status auto-zera: 0xFF brak obslugi, 0 wyl., 1 wl. */
        if (d[1] == 0xAC) got_ok(p, now, true, (int16_t)(uint16_t)(d[6] | (d[7] << 8)));
        else got_fail(p, now, PCAL_R_SENSOR);
        break;
    case 0x12:                                                         /* bit0: miernik obsluguje auto-zero, bit1: wlaczone */
        p->az = !(d[2] & 1) ? PCAL_AZ_NONE : (d[2] & 2) ? PCAL_AZ_ON : PCAL_AZ_OFF;
        break;
    default: break;                                                    /* 0x10 (CTF) i inne: poza zakresem */
    }
}

void pcal_rx_ble_cp(pcal_t *p, uint32_t now, const uint8_t *d, size_t n)
{
    if (n < 3 || d[0] != 0x20 || d[1] != 0x0C) return;
    switch (d[2]) {
    case 1:
        if (n >= 5) got_ok(p, now, true, (int16_t)(uint16_t)(d[3] | (d[4] << 8)));
        else got_ok(p, now, false, 0);
        break;
    case 2:
    case 3: got_fail(p, now, PCAL_R_UNSUPPORTED); break;
    default: got_fail(p, now, PCAL_R_SENSOR); break;
    }
}

pcal_state_t pcal_state(const pcal_t *p) { return (pcal_state_t)p->state; }
pcal_reason_t pcal_reason(const pcal_t *p) { return (pcal_reason_t)p->reason; }
unsigned pcal_warn(const pcal_t *p) { return p->res_warn; }
int pcal_autozero(const pcal_t *p) { return p->az; }

bool pcal_offset(const pcal_t *p, int16_t *off)
{
    if (!p->have_last) return false;
    *off = p->last_off;
    return true;
}

int pcal_temp_delta10(const pcal_t *p)
{
    if (p->temp10 == PCAL_NO_TEMP || p->last_temp10 == PCAL_NO_TEMP) return INT16_MIN;
    return p->temp10 - p->last_temp10;
}

unsigned pcal_advice(const pcal_t *p, uint32_t now)
{
    if (pcal_can_start(p, now) != PCAL_BLK_NONE) return 0;               /* radzimy tylko, gdy da sie zerowac od razu */
    if (p->later_set && (int32_t)(now - p->later_until) < 0) return 0;
    unsigned a = 0;
    if (!p->zeroed_session && older(now, p->t_connect, PCAL_START_ADV_MS)) a |= PCAL_ADV_START;
    int dt = pcal_temp_delta10(p);
    if (p->zeroed_session && dt != INT16_MIN && (dt >= PCAL_TEMP_ADV10 || dt <= -PCAL_TEMP_ADV10)) a |= PCAL_ADV_TEMP;
    if (p->zeroed_session && (p->res_warn & (PCAL_W_JUMP | PCAL_W_MOVED))) a |= PCAL_ADV_REPEAT;
    return a;
}

static const char *S_STATE[] = { "bezczynny", "wysylam", "czekam", "OK", "BLAD" };
static const char *S_BLK[] = { "mozna", "brak_miernika", "brak_danych", "korba_sie_kreci", "korba_dopiero_stanela", "zajety", "niedostepne" };
static const char *S_REASON[] = { "-", "miernik_odmowil", "brak_potwierdzenia", "brak_wyniku", "miernik_znikl", "korba_ruszyla", "nieobslugiwane" };

int pcal_format(const pcal_t *p, uint32_t now, char *b, int n)
{
    int k = 0;
    pcal_blk_t blk = pcal_can_start(p, now);
    k += snprintf(b + k, (size_t)(n - k), "zerowanie=%s powod=%s blokada=%s laczenie=%s nr=%u autozero=%s zerowan=%lu bledow=%lu\n",
                  S_STATE[p->state], S_REASON[p->reason], S_BLK[blk], p->link == PCAL_LINK_ANT ? "ANT+" : p->link == PCAL_LINK_BLE ? "BLE" : "-",
                  p->dev, p->az == PCAL_AZ_ON ? "wl" : p->az == PCAL_AZ_OFF ? "wyl" : "brak", (unsigned long)p->n_zero, (unsigned long)p->n_fail);
    if (k >= n) return n - 1;
    if (p->have_last)
        k += snprintf(b + k, (size_t)(n - k), "offset=%d wiek_s=%lu temp_wtedy=%d temp_teraz=%d ostrzezenia=0x%X porada=0x%X spokoj_ms=%lu\n",
                      p->last_off, (unsigned long)((uint32_t)(now - p->t_last) / 1000u),
                      p->last_temp10 == PCAL_NO_TEMP ? -999 : p->last_temp10, p->temp10 == PCAL_NO_TEMP ? -999 : p->temp10,
                      p->res_warn, pcal_advice(p, now), (unsigned long)pcal_still_left_ms(p, now));
    else
        k += snprintf(b + k, (size_t)(n - k), "offset=brak temp_teraz=%d porada=0x%X spokoj_ms=%lu\n",
                      p->temp10 == PCAL_NO_TEMP ? -999 : p->temp10, pcal_advice(p, now), (unsigned long)pcal_still_left_ms(p, now));
    for (unsigned i = 0; k < n && i < p->log_n; i++) {
        const pcal_log_t *e = pcal_log_get(p, i);
        k += snprintf(b + k, (size_t)(n - k), "dziennik %u: ms=%lu rodzaj=%u wynik=%u powod=%u ostrz=0x%X offset=%d temp=%d\n",
                      i, (unsigned long)e->ms, e->kind, e->result, e->reason, e->warn, e->offset,
                      e->temp10 == PCAL_NO_TEMP ? -999 : e->temp10);
    }
    return k >= n ? n - 1 : k;
}
