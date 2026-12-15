/* ble_cen.c - patrz ble_cen.h
 *
 * Dlaczego tak:
 *  - Jedna tablica polaczen (BLEC_MAX = 4) zamiast osobnych zmiennych na opaske: tetno, CSC i CPS maja ten sam tor
 *    odkrywania uslug (usluga -> charakterystyki -> deskryptor CCCD -> wlaczenie powiadomien).
 *  - CCCD szukamy deskryptorami, nie zakladamy "uchwyt wartosci + 1": w CPS po pomiarze moze byc jeszcze SCCD.
 *  - Laczymy jedno urzadzenie naraz (sd_ble_gap_connect w trakcie szukania blokuje skan).
 *  - Polaczenie z czujnikiem CSC bez znanych flag (przed pierwszym pomiarem) liczy sie jako spelniajace i predkosc, i kadencje:
 *    inaczej polaczylibysmy sie z drugim czujnikiem, zanim pierwszy powie, co podaje.
 *  - Zapamietany adres (ble polacz) laczy bez patrzenia na liste uslug w reklamie - wiele czujnikow jej nie ma.
 *  - Dane trafiaja do spd_t / cad_t jak z ANT+, wiec ekran nie wie, skad pochodza.
 *
 * Pilot Remote One: ten sam tor co czujniki (CT_REMOTE, "czujnik" CZJ_PILOT), ale
 *  - rozpoznawany po nazwie reklamy ("Remote One...", ADV_REMOTE), nie po liscie uslug;
 *  - usluga 128-bit z wlasna baza UUID rejestrowana raz po sd_ble_enable (blec_uuid_init); charakterystyka uuid16 = 3 (NOTIFY);
 *  - ramki powiadomien ida do pilot.c (czysta logika, testy na PC), a main.c bierze zdarzenia kolejka (radio_pilot_pop).
 *  - Droga ANT+ Controls (licznik = master kanalu, pilot = slave) jest w ant_ctrl.c + radio.c; obie drogi wpisuja do jednej kolejki (g_pilot).
 */
#include "moje_czujniki.h"
#include <string.h>
#include <stdio.h>
#include "nrf_soc.h"
#include "ble.h"
#include "ble_gap.h"
#include "ble_gattc.h"
#include "rox.h"
#include "czujnik.h"
#include "ble_csc.h"
#include "spd_wlasny.h"
#include "lista_czuj.h"
#include "strojenie.h"
#include "ble_rola.h"
#include "pilot.h"
#include "ble_cps.h"
#include "bat.h"
#include "ant_pwr_cal.h"
#include "ant_cp.h"
#include "ble_cen.h"

enum { CT_NONE = ROLA_NIC, CT_HR = ROLA_HR, CT_CSC = ROLA_CSC, CT_CPS = ROLA_CPS, CT_REMOTE = ROLA_REMOTE };
/* Po wlaczeniu powiadomien pomiaru (ST_B_SVC i dalej) dane juz plyna; reszta to odkrywanie Battery Service 0x180F (dodatek) */
enum { ST_FREE = 0, ST_SVC, ST_CHR, ST_DESC_M, ST_DESC_C, ST_EN_C, ST_EN_M, ST_B_SVC, ST_B_CHR, ST_B_DESC, ST_B_RD, ST_B_EN, ST_DONE };

typedef struct {
    uint16_t h;                  /* uchwyt polaczenia, BLE_CONN_HANDLE_INVALID = wolne */
    uint8_t type, step;
    ble_gap_addr_t addr;
    char name[20];
    int8_t rssi;
    uint16_t svc_e, meas, meas_end, meas_cccd, cp, cp_end, cp_cccd;
    uint16_t bsvc_e, bat_h, bat_cccd;     /* Battery Service: koniec uslugi, wartosc 0x2A19, CCCD */
    bat_t bat;
    uint8_t last_t;              /* przy odkrywaniu: ktora docelowa charakterystyka byla ostatnia (1 pomiar, 2 CP) */
    bool cp_ok, cp_wr_out, closing;
    uint8_t en[2];               /* bufor zapisu CCCD (SoftDevice moze czytac go pozniej) */
    uint8_t cpw[2];              /* bufor zapisu do Control Point */
    uint32_t count, t_last;
    uint16_t bpm;
    ble_csc_t csc;
    ble_cps_t cps;
    spdw_t spw;                  /* wlasny protokol SPD70W (0xFF70); wl = czujnik go ma i licznik zapisal CCCD tylko na nim */
    bool wl, upd;                /* upd: trzeba jeszcze poprosic o parametry polaczenia (slave latency) */
} cen_t;

typedef struct { ble_gap_addr_t a; int8_t rssi; unsigned mask; char name[20]; uint32_t t; } seen_t;
#define SEEN_N 8

static cen_t cs[BLEC_MAX];
static struct { bool has; ble_gap_addr_t a; } want[CZJ_N];   /* zapamietany adres czujnika (ble polacz) */
static bool want_moj[CZJ_N];                 /* want[] ustawione przez blec_moje, nie przez uzytkownika */
static seen_t seen[SEEN_N];
static bool scanning, connecting, ble_off;
static unsigned pend_type;
static ble_gap_addr_t pend_addr;
static uint32_t t_retry, skan_until, adv_seen, n_conn, n_disc, last_err;
static unsigned ant_live_mask;
static bool pwr_sel;
#define pilot g_pilot                /* stan i kolejka zdarzen pilota - wspolne z ANT+ Controls (pilot.c) */
static uint8_t rem_type;             /* typ UUID z sd_ble_uuid_vs_add dla uslugi Remote One; 0 = baza niezarejestrowana (pilot wylaczony) */
/* Baza UUID uslugi Remote One 00000000-2a34-2161-42d0-26db90fd0846, little-endian; bajty 12-13 = uuid16 */
static const ble_uuid128_t rem_base = {{0x46, 0x08, 0xfd, 0x90, 0xdb, 0x26, 0xd0, 0x42, 0x61, 0x21, 0x34, 0x2a, 0x00, 0x00, 0x00, 0x00}};
static uint8_t scan_buf[BLE_GAP_SCAN_BUFFER_MAX];
static ble_data_t scan_data = {scan_buf, sizeof(scan_buf)};

static const ble_gap_scan_params_t scan_p = {
    .active = 1, .interval = 160, .window = 80, .timeout = 0, .scan_phys = BLE_GAP_PHY_1MBPS,
};
/* Laczenie z limitem 5 s: gdy czujnik zniknie, BLE_GAP_EVT_TIMEOUT wraca do skanowania
 * (wczesniej "laczy" moglo wisiec). */
static const ble_gap_scan_params_t conn_scan_p = {
    .active = 1, .interval = 160, .window = 80, .timeout = 500, .scan_phys = BLE_GAP_PHY_1MBPS,
};
static const ble_gap_conn_params_t conn_p = {
    .min_conn_interval = 24, .max_conn_interval = 36,    .slave_latency = 0, .conn_sup_timeout = 400,
};

/* ----- pomocnicze ----- */
static bool addr_eq(const ble_gap_addr_t *a, const ble_gap_addr_t *b) { return !memcmp(a->addr, b->addr, 6); }   /* typ adresu pomijamy: uzytkownik go nie zna */
static bool in_use(const cen_t *c) { return c->h != BLE_CONN_HANDLE_INVALID; }
static bool ready(const cen_t *c) { return in_use(c) && c->step >= ST_B_SVC; }
static bool ant_live(int s) { return (ant_live_mask >> s) & 1u; }
static bool wants_ble(int s) { return !ble_off && czj_wants_ble(czj_mode(s), ant_live(s)); }
static bool role_addr_ok(int s, const ble_gap_addr_t *a) { return !want[s].has || addr_eq(&want[s].a, a); }

static int free_slot(void)
{
    for (int i = 0; i < BLEC_MAX; i++) if (!in_use(&cs[i])) return i;
    return -1;
}

static cen_t *find(uint16_t h)
{
    for (int i = 0; i < BLEC_MAX; i++) if (cs[i].h == h && in_use(&cs[i])) return &cs[i];
    return 0;
}

/* Czy polaczenie c obsluguje role s (czujnik): typ, flagi z pomiaru i zapamietany adres. */
static bool serves(const cen_t *c, int s)
{
    if (!in_use(c) || c->closing || !role_addr_ok(s, &c->addr)) return false;
    switch (s) {
    case CZJ_TETNO: return c->type == CT_HR;
    case CZJ_PREDKOSC:
        if (c->type == CT_CSC) return !c->csc.known || c->csc.has_wheel;
        return c->type == CT_CPS && c->cps.known && c->cps.has_wheel;
    case CZJ_KADENCJA:
        if (c->type == CT_CSC) return !c->csc.known || c->csc.has_crank;
        return c->type == CT_CPS && c->cps.known && c->cps.has_crank;
    case CZJ_PILOT: return c->type == CT_REMOTE;
    default: return c->type == CT_CPS;
    }
}

static bool role_sat(int s)
{
    for (int i = 0; i < BLEC_MAX; i++) if (serves(&cs[i], s)) return true;
    return false;
}

static bool role_open(int s)
{
    if (s == CZJ_PILOT && !rem_type) return false;         /* bez zarejestrowanej bazy UUID nie odkryjemy uslugi */
    return wants_ble(s) && !role_sat(s);
}

/* Raz po sd_ble_enable (radio.c): baza UUID pilota. Blad nie zatrzymuje radia - pilot tylko nie dziala (widac w "ble stan": blad=). */
uint32_t blec_uuid_init(void)
{
    uint32_t e = sd_ble_uuid_vs_add(&rem_base, &rem_type);
    if (e) { rem_type = 0; last_err = e; }
    return e;
}

/* Dla reklamy (adres, uslugi) wybiera rodzaj polaczenia dla roli, ktorej brakuje czujnika; CT_NONE = nic nie pasuje.
 *  sama decyzja w ble_rola.c (test na PC) - miernik mocy pod adresem kadencji laczy sie jako CPS. */
static int pick_role(const ble_gap_addr_t *a, unsigned mask)
{
    rola_wej_t w[CZJ_N];
    for (int s = 0; s < CZJ_N; s++) { w[s].otwarta = role_open(s); w[s].ma_adres = want[s].has; w[s].adres_zgodny = want[s].has && addr_eq(&want[s].a, a); }
    return rola_wybierz(w, mask);
}

static bool addr_connected(const ble_gap_addr_t *a)
{
    for (int i = 0; i < BLEC_MAX; i++) if (in_use(&cs[i]) && addr_eq(&cs[i].addr, a)) return true;
    return false;
}

static bool want_scan(uint32_t now)
{
    if (ble_off) return false;
    /* skan ekranu listy czujnikow dziala tez, gdy wszystkie miejsca polaczen sa zajete (skan nie potrzebuje miejsca;
     * lacza sie tylko z urzadzeniami, ktore pick_role przyznaje roli - nieznane zostaja na liscie "Znalezione") */
    if ((int32_t)(skan_until - now) > 0) return true;
    if (free_slot() < 0) return false;
    for (int s = 0; s < CZJ_N; s++) if (role_open(s)) return true;
    return false;
}

/* ----- skanowanie ----- */
static void scan_begin(void)
{
    uint32_t e = sd_ble_gap_scan_start(&scan_p, &scan_data);
    scanning = (e == NRF_SUCCESS || e == NRF_ERROR_INVALID_STATE);   /* INVALID_STATE = skan juz idzie */
    if (e) last_err = e;
}

static void scan_resume(void)
{
    uint32_t e = sd_ble_gap_scan_start(NULL, &scan_data);
    if (e != NRF_SUCCESS && e != NRF_ERROR_INVALID_STATE) { scanning = false; last_err = e; }
}

static void seen_note(const ble_gap_addr_t *a, int8_t rssi, unsigned mask, const char *nm, uint32_t now)
{
    int idx = -1, old = 0;
    for (int i = 0; i < SEEN_N; i++) {
        if (seen[i].t && addr_eq(&seen[i].a, a)) { idx = i; break; }
        if (seen[i].t < seen[old].t) old = i;
    }
    if (idx < 0) {
        if (!mask) return;                                 /* na liste trafiaja tylko czujniki z naszymi uslugami */
        idx = old;
        memset(&seen[idx], 0, sizeof seen[idx]);
        seen[idx].a = *a;
    }
    seen[idx].rssi = rssi; seen[idx].mask |= mask; seen[idx].t = now ? now : 1;
    if (nm[0]) {
        strcpy(seen[idx].name, nm);
        for (int i = 0; i < BLEC_MAX; i++)                 /* nazwa (odpowiedz skanera) bywa odebrana dopiero po polaczeniu - Polar H10 */
            if (addr_eq(&cs[i].addr, a) && cs[i].name[0] == '?') strcpy(cs[i].name, nm);
    }
}

void blec_adv(const ble_gap_evt_adv_report_t *r)
{
    adv_seen++;
    if (!scanning) return;                                 /* spozniony raport po zatrzymaniu skanu */
    char nm[20] = "";
    unsigned mask = adv_parse(r->data.p_data, r->data.len, nm, sizeof nm);
    seen_note(&r->peer_addr, r->rssi, mask, nm, rox_millis());
    /* lista "Znalezione" - WSZYSTKIE czujniki z naszymi uslugami, takze gdy ich rola jest juz zajeta; odpowiedz skanera
     * bez uslug (mask 0) tylko dopisuje nazwe znanego urzadzenia */
    /* tylko w czasie szukania - licznik skanuje tez sam, zeby polaczyc sie z dodanymi, i wtedy lista ma zostac bez zmian */
    if ((int32_t)(skan_until - rox_millis()) > 0)
        lcz_znaleziono(&g_lcz, LCZ_BLE, mask & ADV_REMOTE ? LCZ_PILOT : mask & ADV_SVC_HR ? LCZ_TETNO : mask & ADV_SVC_CPS ? LCZ_MOC :
                   mask & ADV_SVC_CSC ? LCZ_PREDKOSC : LCZ_RODZ_BRAK, 0, r->peer_addr.addr, nm, rox_millis());
    if (!connecting && free_slot() >= 0 && !addr_connected(&r->peer_addr)) {
        int t = pick_role(&r->peer_addr, mask);
        if (t != CT_NONE) {
            pend_addr = r->peer_addr;
            pend_type = (unsigned)t;
            connecting = true; scanning = false;
            if (sd_ble_gap_connect(&pend_addr, &conn_scan_p, &conn_p, BLEC_CONN_TAG)) { connecting = false; scan_begin(); }
            return;
        }
    }
    scan_resume();
}

void blec_gap_timeout(const ble_gap_evt_t *g)
{
    if (g->params.timeout.src == BLE_GAP_TIMEOUT_SRC_CONN) connecting = false;
    else if (g->params.timeout.src == BLE_GAP_TIMEOUT_SRC_SCAN) scanning = false;
}

/* ----- polaczenie i odkrywanie uslug ----- */
static ble_uuid_t svc_uuid(unsigned t)
{
    ble_uuid_t u = {.uuid = t == CT_HR ? 0x180D : t == CT_CSC ? 0x1816 : 0x1818, .type = BLE_UUID_TYPE_BLE};
    if (t == CT_REMOTE) { u.uuid = 0; u.type = rem_type; }      /* 128-bit: typ z sd_ble_uuid_vs_add, uuid16 bazy = 0 */
    return u;
}
static uint16_t meas_uuid(unsigned t) { return t == CT_HR ? 0x2A37 : t == CT_CSC ? 0x2A5B : t == CT_REMOTE ? 0x0003 : 0x2A63; }
/* Charakterystyka pomiaru (pilot: zdarzenia, uuid16 = 3 w bazie Remote One - jedyna, ktorej uzywa licznik) */
static bool is_meas(const cen_t *c, const ble_gattc_char_t *ch)
{
    return ch->uuid.uuid == meas_uuid(c->type) && ch->uuid.type == (c->type == CT_REMOTE ? rem_type : BLE_UUID_TYPE_BLE);
}

/* (dodatek koordynatora): lacze z czujnikiem 0xFF70 prosi o slave latency 4 (odstep jak dotad 24-36,
 * timeout 4 s): czujnik i tak nadaje w kazdym odstepie, a przy stalej predkosci mniej sie budzi. Tylko to lacze.
 * BUSY i inne bledy: ponowienie z blec_poll, bez rozlaczania. */
static void wl_upd(cen_t *c)
{
    static const ble_gap_conn_params_t p = { .min_conn_interval = 24, .max_conn_interval = 36, .slave_latency = 4, .conn_sup_timeout = 400 };
    c->upd = sd_ble_gap_conn_param_update(c->h, &p) != NRF_SUCCESS;
}

static void drop(cen_t *c) { sd_ble_gap_disconnect(c->h, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION); c->closing = true; }

void blec_connected(const ble_gap_evt_t *g)
{
    connecting = false;
    int i = free_slot();
    if (i < 0) { sd_ble_gap_disconnect(g->conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION); return; }
    cen_t *c = &cs[i];
    memset(c, 0, sizeof *c);
    c->h = g->conn_handle;
    c->type = (uint8_t)(pend_type ? pend_type : CT_HR);
    c->addr = g->params.connected.peer_addr;
    c->t_last = rox_millis();
    strcpy(c->name, "?");
    for (int k = 0; k < SEEN_N; k++) if (seen[k].t && addr_eq(&seen[k].a, &c->addr) && seen[k].name[0]) strcpy(c->name, seen[k].name);
    for (int k = 0; k < SEEN_N; k++) if (seen[k].t && addr_eq(&seen[k].a, &c->addr)) c->rssi = seen[k].rssi;
    ble_csc_init(&c->csc);
    ble_cps_init(&c->cps);
    bat_init(&c->bat);
    c->step = ST_SVC;
    n_conn++;
    if (c->type == CT_REMOTE) pilot.S = 0;                  /* nowe polaczenie BLE: stan dlugiego nacisniecia od zera (kolejka wspolna z ANT zostaje) */
    ble_uuid_t u = svc_uuid(c->type);
    if (sd_ble_gattc_primary_services_discover(c->h, 1, &u)) drop(c);
}

bool blec_disconnected(uint16_t h)
{
    cen_t *c = find(h);
    if (!c) return false;
    c->h = BLE_CONN_HANDLE_INVALID; c->step = ST_FREE;
    n_disc++;
    return true;
}

static void write_cccd(cen_t *c, uint16_t handle, uint8_t v)
{
    c->en[0] = v; c->en[1] = 0;
    ble_gattc_write_params_t w = {.write_op = BLE_GATT_OP_WRITE_REQ, .handle = handle, .len = 2, .p_value = c->en};
    if (sd_ble_gattc_write(c->h, &w)) drop(c);
}

static void enable_start(cen_t *c)
{
    /* wskazania Control Point przed pierwszym zapisem do niego (6.7 pkt 1) */
    if (c->type == CT_CPS && c->cp && c->cp_cccd) { c->step = ST_EN_C; write_cccd(c, c->cp_cccd, 2); }
    else { c->step = ST_EN_M; write_cccd(c, c->meas_cccd, 1); }
}

static void on_chr(cen_t *c, const ble_gattc_evt_t *g)
{
    const ble_gattc_evt_char_disc_rsp_t *p = &g->params.char_disc_rsp;
    bool done = g->gatt_status != BLE_GATT_STATUS_SUCCESS || !p->count;
    uint16_t last = 0;
    for (int i = 0; !done && i < p->count; i++) {
        const ble_gattc_char_t *ch = &p->chars[i];
        if (c->last_t == 1 && !c->meas_end) c->meas_end = (uint16_t)(ch->handle_decl - 1);
        if (c->last_t == 2 && !c->cp_end) c->cp_end = (uint16_t)(ch->handle_decl - 1);
        c->last_t = 0;
        if (is_meas(c, ch) && !c->meas) { c->meas = ch->handle_value; c->last_t = 1; }
        else if (c->type == CT_CPS && ch->uuid.type == BLE_UUID_TYPE_BLE && ch->uuid.uuid == 0x2A66 && !c->cp) { c->cp = ch->handle_value; c->last_t = 2; }
        /* w CSC szukamy tez wlasnej charakterystyki 0xFF70; trzymamy ja w polach cp (CSC nie ma Control Point) */
        else if (c->type == CT_CSC && ch->uuid.type == BLE_UUID_TYPE_BLE && ch->uuid.uuid == SPDW_UUID && !c->cp) { c->cp = ch->handle_value; c->last_t = 2; }
        last = ch->handle_value;
    }
    if (!done && last && last < c->svc_e) {                /* dalsze charakterystyki uslugi */
        ble_gattc_handle_range_t r = {(uint16_t)(last + 1), c->svc_e};
        if (sd_ble_gattc_characteristics_discover(c->h, &r)) drop(c);
        return;
    }
    if (c->last_t == 1 && !c->meas_end) c->meas_end = c->svc_e;
    if (c->last_t == 2 && !c->cp_end) c->cp_end = c->svc_e;
    if (c->type == CT_CSC && spdw_wybierz(c->meas != 0, c->cp != 0) == 2 && c->cp_end > c->cp) {
        /* czujnik ma 0xFF70 - CCCD zapisujemy TYLKO na niej (standardowe 0x2A5B zostaje dla telefonu). Bez FF70 dziala po staremu. */
        c->meas = c->cp; c->meas_end = c->cp_end; c->cp = 0; c->cp_end = 0;
        c->wl = true;
        spdw_init(&c->spw);
        c->csc.known = true; c->csc.has_wheel = true;      /* predkosc po kole; serves() ma od razu wiedziec, co to za czujnik */
    }
    if (!c->meas || c->meas_end <= c->meas) { drop(c); return; }
    c->step = ST_DESC_M;
    ble_gattc_handle_range_t r = {(uint16_t)(c->meas + 1), c->meas_end};
    if (sd_ble_gattc_descriptors_discover(c->h, &r)) drop(c);
}

static void on_desc(cen_t *c, const ble_gattc_evt_t *g)
{
    const ble_gattc_evt_desc_disc_rsp_t *p = &g->params.desc_disc_rsp;
    uint16_t cccd = 0;
    if (g->gatt_status == BLE_GATT_STATUS_SUCCESS)
        for (int i = 0; i < p->count; i++)
            if (p->descs[i].uuid.type == BLE_UUID_TYPE_BLE && p->descs[i].uuid.uuid == 0x2902) cccd = p->descs[i].handle;
    if (c->step == ST_DESC_M) {
        if (!cccd) { drop(c); return; }                    /* bez CCCD nie ma powiadomien */
        c->meas_cccd = cccd;
        if (c->type == CT_CPS && c->cp && c->cp_end > c->cp) {
            c->step = ST_DESC_C;
            ble_gattc_handle_range_t r = {(uint16_t)(c->cp + 1), c->cp_end};
            if (sd_ble_gattc_descriptors_discover(c->h, &r)) { c->cp_cccd = 0; enable_start(c); }
            return;
        }
        enable_start(c);
    } else {
        c->cp_cccd = cccd;                                 /* 0 = Control Point bez wskazan: zerowanie niedostepne */
        enable_start(c);
    }
}

/* Bateria (0x180F / 0x2A19) po wlaczeniu pomiaru: usluga -> charakterystyka -> CCCD -> odczyt -> powiadomienia.
 * Brak uslugi lub blad na ktoryms kroku konczy sie ST_DONE bez rozlaczania: pomiary dzialaja dalej. */
static void bat_start(cen_t *c)
{
    c->step = ST_B_SVC;
    ble_uuid_t u = {.uuid = 0x180F, .type = BLE_UUID_TYPE_BLE};
    if (sd_ble_gattc_primary_services_discover(c->h, 1, &u)) c->step = ST_DONE;
}

static void bat_read(cen_t *c)
{
    c->step = ST_B_RD;
    if (sd_ble_gattc_read(c->h, c->bat_h, 0)) c->step = ST_DONE;
}

static void on_bat(cen_t *c, const ble_evt_t *e)
{
    const ble_gattc_evt_t *g = &e->evt.gattc_evt;
    switch (e->header.evt_id) {
    case BLE_GATTC_EVT_PRIM_SRVC_DISC_RSP: {
        const ble_gattc_evt_prim_srvc_disc_rsp_t *p = &g->params.prim_srvc_disc_rsp;
        if (g->gatt_status || !p->count) { c->step = ST_DONE; break; }
        c->bsvc_e = p->services[0].handle_range.end_handle;
        c->step = ST_B_CHR;
        ble_gattc_handle_range_t r = p->services[0].handle_range;
        if (sd_ble_gattc_characteristics_discover(c->h, &r)) c->step = ST_DONE;
        break;
    }
    case BLE_GATTC_EVT_CHAR_DISC_RSP: {
        const ble_gattc_evt_char_disc_rsp_t *p = &g->params.char_disc_rsp;
        uint16_t last = 0;
        if (g->gatt_status == BLE_GATT_STATUS_SUCCESS)
            for (int i = 0; i < p->count; i++) {
                if (p->chars[i].uuid.type == BLE_UUID_TYPE_BLE && p->chars[i].uuid.uuid == 0x2A19 && !c->bat_h) c->bat_h = p->chars[i].handle_value;
                last = p->chars[i].handle_value;
            }
        if (!c->bat_h && last && last < c->bsvc_e) {
            ble_gattc_handle_range_t r = {(uint16_t)(last + 1), c->bsvc_e};
            if (sd_ble_gattc_characteristics_discover(c->h, &r)) c->step = ST_DONE;
            break;
        }
        if (!c->bat_h) { c->step = ST_DONE; break; }
        if (c->bsvc_e <= c->bat_h) { bat_read(c); break; }
        c->step = ST_B_DESC;
        ble_gattc_handle_range_t r = {(uint16_t)(c->bat_h + 1), c->bsvc_e};
        if (sd_ble_gattc_descriptors_discover(c->h, &r)) bat_read(c);
        break;
    }
    case BLE_GATTC_EVT_DESC_DISC_RSP: {
        const ble_gattc_evt_desc_disc_rsp_t *p = &g->params.desc_disc_rsp;
        if (g->gatt_status == BLE_GATT_STATUS_SUCCESS)
            for (int i = 0; i < p->count; i++)
                if (p->descs[i].uuid.type == BLE_UUID_TYPE_BLE && p->descs[i].uuid.uuid == 0x2902) c->bat_cccd = p->descs[i].handle;
        bat_read(c);
        break;
    }
    case BLE_GATTC_EVT_READ_RSP: {
        const ble_gattc_evt_read_rsp_t *p = &g->params.read_rsp;
        if (g->gatt_status == BLE_GATT_STATUS_SUCCESS) bat_ble_level(&c->bat, p->data, p->len, rox_millis());
        if (c->bat_cccd) { c->step = ST_B_EN; write_cccd(c, c->bat_cccd, 1); }
        else c->step = ST_DONE;
        break;
    }
    default: break;
    }
}

static void on_hvx(cen_t *c, const ble_gattc_evt_hvx_t *h)
{
    uint32_t now = rox_millis();
    if (h->handle == c->meas) {
        c->count++; c->t_last = now;
        if (c->type == CT_REMOTE) {
            pilot_frame(&pilot, h->data, h->len, NULL);    /* zdarzenie trafia do kolejki; main.c wola je jak przycisk (radio_pilot_pop) */
        } else if (c->type == CT_HR) {
            if (h->len >= 2) c->bpm = (h->data[0] & 1) && h->len >= 3 ? (uint16_t)(h->data[1] | (h->data[2] << 8)) : h->data[1];
        } else if (c->type == CT_CSC && c->wl) {
            spdw_wiad(&c->spw, h->data, h->len, now);      /* wlasny protokol, predkosc gotowa z czujnika */
        } else if (c->type == CT_CSC) {
            ble_csc_update(&c->csc, h->data, h->len, now, KOLO_MM());
        } else if (ble_cps_update(&c->cps, h->data, h->len, now, KOLO_MM()) && pwr_sel) {
            pcal_t *cal = antcp_cal();
            pcal_seen(cal, now, PCAL_LINK_BLE, (uint16_t)(c->addr.addr[0] | (c->addr.addr[1] << 8)));
            pcal_motion(cal, now, c->cps.has_crank ? ble_cps_rpm(&c->cps, now) : 0, c->cps.watts);
        }
    } else if (c->bat_h && h->handle == c->bat_h) {
        bat_ble_level(&c->bat, h->data, h->len, now);
    } else if (c->type == CT_CPS && h->handle == c->cp) {
        if (h->type == BLE_GATT_HVX_INDICATION) sd_ble_gattc_hv_confirm(c->h, h->handle);
        pcal_rx_ble_cp(antcp_cal(), now, h->data, h->len);
    }
}

bool blec_gattc(const ble_evt_t *e)
{
    const ble_gattc_evt_t *g = &e->evt.gattc_evt;
    cen_t *c = find(g->conn_handle);
    if (!c) return false;
    if (c->step >= ST_B_SVC && c->step <= ST_B_RD && e->header.evt_id != BLE_GATTC_EVT_HVX) { on_bat(c, e); return true; }
    switch (e->header.evt_id) {
    case BLE_GATTC_EVT_PRIM_SRVC_DISC_RSP: {
        const ble_gattc_evt_prim_srvc_disc_rsp_t *p = &g->params.prim_srvc_disc_rsp;
        if (g->gatt_status || !p->count) { drop(c); break; }
        c->svc_e = p->services[0].handle_range.end_handle;
        c->step = ST_CHR;
        ble_gattc_handle_range_t r = p->services[0].handle_range;
        if (sd_ble_gattc_characteristics_discover(c->h, &r)) drop(c);
        break;
    }
    case BLE_GATTC_EVT_CHAR_DISC_RSP: if (c->step == ST_CHR) on_chr(c, g); break;
    case BLE_GATTC_EVT_DESC_DISC_RSP: if (c->step == ST_DESC_M || c->step == ST_DESC_C) on_desc(c, g); break;
    case BLE_GATTC_EVT_WRITE_RSP:
        if (c->step == ST_EN_C) {
            c->cp_ok = g->gatt_status == BLE_GATT_STATUS_SUCCESS;     /* odmowa (np. wymagane parowanie) = bez zerowania, pomiary dalej */
            c->step = ST_EN_M;
            write_cccd(c, c->meas_cccd, 1);
        } else if (c->step == ST_EN_M) {
            if (g->gatt_status == BLE_GATT_STATUS_SUCCESS) { c->t_last = rox_millis(); if (c->wl) wl_upd(c); bat_start(c); }
            else drop(c);
        } else if (c->step == ST_B_EN) {
            c->step = ST_DONE;                             /* powiadomienia baterii sa dodatkiem - odmowa nic nie psuje */
        } else if (c->step == ST_DONE && c->cp_wr_out) {
            c->cp_wr_out = false;
            pcal_tx_done(antcp_cal(), rox_millis(), g->gatt_status == BLE_GATT_STATUS_SUCCESS);
        }
        break;
    case BLE_GATTC_EVT_HVX: if (ready(c)) on_hvx(c, &g->params.hvx); break;
    default: return false;
    }
    return true;
}

/* ----- petla ----- */
/* Czy polaczenie jest jeszcze potrzebne: jakas rola, ktora obsluguje, nie ma trybu "ant" i adres sie zgadza. */
static bool needed(const cen_t *c)
{
    for (int s = 0; s < CZJ_N; s++) {
        if (czj_mode(s) == CZJM_ANT) continue;
        if (!role_addr_ok(s, &c->addr)) continue;
        bool uses = c->type == CT_HR ? s == CZJ_TETNO : c->type == CT_CSC ? (s == CZJ_PREDKOSC || s == CZJ_KADENCJA)
                  : c->type == CT_REMOTE ? s == CZJ_PILOT
                  : (s == CZJ_MOC || s == CZJ_PREDKOSC || s == CZJ_KADENCJA);
        if (uses) return true;
    }
    return false;
}

static void cal_tx(uint32_t now)
{
    pcal_t *cal = antcp_cal();
    if (!pwr_sel || cal->link != PCAL_LINK_BLE) return;
    pcal_tx_t tx;
    if (!pcal_take_tx(cal, now, &tx)) return;
    cen_t *pc = 0;
    for (int i = 0; i < BLEC_MAX; i++) if (ready(&cs[i]) && cs[i].type == CT_CPS) pc = &cs[i];
    if (!pc) { pcal_tx_busy(cal, now); return; }
    if (pc->step != ST_DONE) { pcal_tx_busy(cal, now); return; }   /* trwa odkrywanie baterii: jedna procedura GATT naraz */
    if (!pc->cp_ok) {                                      /* brak Control Point albo wskazan: miernik tego nie umie */
        static const uint8_t no[3] = {0x20, 0x0C, 0x02};
        pcal_tx_done(cal, now, true);
        pcal_rx_ble_cp(cal, now, no, sizeof no);
        return;
    }
    size_t n = pcal_encode_ble(&tx, pc->cpw, sizeof pc->cpw);
    if (!n) { pcal_tx_done(cal, now, false); return; }
    ble_gattc_write_params_t w = {.write_op = BLE_GATT_OP_WRITE_REQ, .handle = pc->cp, .len = (uint16_t)n, .p_value = pc->cpw};
    uint32_t e = sd_ble_gattc_write(pc->h, &w);
    if (e == NRF_SUCCESS) pc->cp_wr_out = true;
    else if (e == NRF_ERROR_BUSY) pcal_tx_busy(cal, now);
    else pcal_tx_done(cal, now, false);
}

void blec_poll(uint32_t now, unsigned ant, bool pwr_ble)
{
    ant_live_mask = ant;
    pwr_sel = pwr_ble;
    for (int i = 0; i < BLEC_MAX; i++)
        if (in_use(&cs[i]) && !cs[i].closing && !needed(&cs[i])) drop(&cs[i]);     /* tryb "ant" albo inny adres: zwolnij miejsce */
    for (int i = 0; i < BLEC_MAX; i++) if (cs[i].upd && in_use(&cs[i]) && !cs[i].closing) wl_upd(&cs[i]);   /* ponowienie po BUSY */
    cal_tx(now);
    if ((int32_t)(now - t_retry) < 0) return;
    t_retry = now + 300u;
    bool w = want_scan(now);
    if (scanning && !w) { sd_ble_gap_scan_stop(); scanning = false; }
    else if (!scanning && !connecting && w) scan_begin();
}

/* adresy rol z listy "Dodane" (lista_czuj.c). moje = lista obowiazuje (czujniki moje), inaczej dowolne (testy z symulatorem).
 * Adres 00:..:00 nigdy nie pasuje = ten czujnik BLE wylaczony (takze pilot bez wpisu).
 * Kadencja idzie z miernika mocy, a gdy nie ma go na liscie - z czujnika predkosci (CSC: predkosc i kadencja w jednym albo sama kadencja). Adres wskazany recznie zostaje. */
void blec_moje(bool moje)
{
    static const uint8_t rodz[CZJ_N] = { [CZJ_TETNO] = LCZ_TETNO, [CZJ_PREDKOSC] = LCZ_PREDKOSC, [CZJ_KADENCJA] = LCZ_MOC, [CZJ_MOC] = LCZ_MOC, [CZJ_PILOT] = LCZ_PILOT };
    for (int s = 0; s < CZJ_N; s++) {
        if (want[s].has && !want_moj[s]) continue;
        memset(&want[s].a, 0, sizeof want[s].a);
        if (moje && !lcz_ble_adres(&g_lcz, rodz[s], want[s].a.addr) && s == CZJ_KADENCJA && !lcz_radia(&g_lcz, LCZ_MOC))
            lcz_ble_adres(&g_lcz, LCZ_PREDKOSC, want[s].a.addr);   /* brak wpisu: adres zostaje 00:..:00 */
        /* pilot tez tylko z listy. Wczesniej brak wpisu = "kazdy Remote One", wiec usuniety pilot laczyl
         * sie sam z powrotem. Teraz brak wpisu = adres 00:..:00 (nic nie pasuje); pilota dodaje sie z listy "Znalezione". */
        want[s].has = moje;
        want_moj[s] = want[s].has;
    }
}
/* skan dla ekranu listy: odnawiany co ok. 1 s przez main.c, wygasa 4 s po zamknieciu ekranu */
void blec_skan_zadaj(uint32_t now)
{
    skan_until = now + 4000u;
    if (!scanning) t_retry = 0;
}
/* stan dodanego urzadzenia BLE: true = polaczone i odbiera (zielony znaczek); bateria z Battery Service, nazwa z reklamy */
bool blec_urz_stan(const uint8_t addr[6], int *bat, char *name)
{
    for (int i = 0; i < BLEC_MAX; i++)
        if (ready(&cs[i]) && !cs[i].closing && !memcmp(cs[i].addr.addr, addr, 6)) {
            *bat = cs[i].bat.known && cs[i].bat.pct >= 0 ? cs[i].bat.pct : -1;
            if (name) lcz_nazwa_skroc(name, cs[i].name);
            return true;
        }
    return false;
}
void blec_reset(void)
{
    memset(cs, 0, sizeof cs);
    for (int i = 0; i < BLEC_MAX; i++) cs[i].h = BLE_CONN_HANDLE_INVALID;
    memset(seen, 0, sizeof seen);
    scanning = connecting = false;
    skan_until = 0; t_retry = 0; adv_seen = 0; last_err = 0;
}

void blec_enable(bool on)
{
    ble_off = !on;
    if (on) return;
    if (scanning) { sd_ble_gap_scan_stop(); scanning = false; }
    for (int i = 0; i < BLEC_MAX; i++) if (in_use(&cs[i]) && !cs[i].closing) drop(&cs[i]);
}

bool blec_wyl(void) { return ble_off; }

/* ----- odczyt wynikow ----- */
#define FRESH(c) (rox_millis() - (c)->t_last < 5000u)

int blec_hr(void)
{
    for (int i = 0; i < BLEC_MAX; i++)
        if (ready(&cs[i]) && cs[i].type == CT_HR && serves(&cs[i], CZJ_TETNO) && FRESH(&cs[i]) && cs[i].bpm) return cs[i].bpm;
    return -1;
}

int blec_speed10(uint32_t wmm)
{
    uint32_t now = rox_millis();
    for (int i = 0; i < BLEC_MAX; i++) {
        const cen_t *c = &cs[i];
        if (!ready(c) || !serves(c, CZJ_PREDKOSC)) continue;
        int v = c->type == CT_CSC ? (c->wl ? spdw_speed10(&c->spw, now, wmm) : ble_csc_speed10(&c->csc, now, wmm)) : ble_cps_speed10(&c->cps, now, wmm);
        if (v >= 0) return v;
    }
    return -1;
}

/* true = predkosc, ktora zwroci blec_speed10, jest GOTOWA z czujnika (0xFF70) - main.c nie stosuje wtedy
 * progu postoju, sredniej ani postoju z GPS (czujnik liczy, licznik tylko pokazuje). */
bool blec_speed_wlasny(void)
{
    uint32_t now = rox_millis();
    for (int i = 0; i < BLEC_MAX; i++) {
        const cen_t *c = &cs[i];
        if (!ready(c) || !serves(c, CZJ_PREDKOSC)) continue;
        if (c->type == CT_CSC && c->wl && spdw_zywy(&c->spw, now)) return true;
    }
    return false;
}

int blec_cadence(void)
{
    uint32_t now = rox_millis();
    for (int i = 0; i < BLEC_MAX; i++) {
        const cen_t *c = &cs[i];
        if (!ready(c) || !serves(c, CZJ_KADENCJA)) continue;
        int v = c->type == CT_CSC ? ble_csc_rpm(&c->csc, now) : ble_cps_rpm(&c->cps, now);
        if (v >= 0) return v;
    }
    return -1;
}

int blec_balans(void)
{
    uint32_t now = rox_millis();
    for (int i = 0; i < BLEC_MAX; i++)
        if (ready(&cs[i]) && serves(&cs[i], CZJ_MOC) && ble_cps_power(&cs[i].cps, now) >= 0) return cs[i].cps.right_pct;
    return -1;
}

int blec_power(void)
{
    uint32_t now = rox_millis();
    for (int i = 0; i < BLEC_MAX; i++)
        if (ready(&cs[i]) && serves(&cs[i], CZJ_MOC)) { int v = ble_cps_power(&cs[i].cps, now); if (v >= 0) return v; }
    return -1;
}

int blec_hr_state(void)
{
    if (ble_off) return 0;
    for (int i = 0; i < BLEC_MAX; i++)
        if (in_use(&cs[i]) && cs[i].type == CT_HR) return ready(&cs[i]) ? 4 : 3;
    if (connecting && pend_type == CT_HR) return 2;
    return scanning || connecting ? 1 : 0;
}

uint32_t blec_hr_info(char *name, int8_t *rssi, uint8_t addr[6], uint32_t *count)
{
    for (int i = 0; i < BLEC_MAX; i++)
        if (in_use(&cs[i]) && cs[i].type == CT_HR) {
            strcpy(name, cs[i].name); *rssi = cs[i].rssi; memcpy(addr, cs[i].addr.addr, 6); *count = cs[i].count;
            return adv_seen;
        }
    name[0] = 0; *rssi = 0; memset(addr, 0, 6); *count = 0;
    return adv_seen;
}

/* ----- pilot: kolejka zdarzen i status ----- */
bool blec_pilot_pop(int *key, bool *dlugi)
{
    pilot_ev_t e;
    if (!pilot_pop(&pilot, &e)) return false;
    *key = e.key; *dlugi = e.dlugi;
    return true;
}

/* Fragment linii pilota po stronie BLE (bez "pilot:" i bez konca linii; calosc sklada radio.c razem z czescia ANT):
 * polaczony / liczniki ramek / ostatnia ramka. przeniesiony prefiks i "\n" do radio.c. */
int blec_pilot_status(char *b, int n)
{
    bool con = false;
    for (int i = 0; i < BLEC_MAX; i++) if (ready(&cs[i]) && cs[i].type == CT_REMOTE) con = true;
    int k = snprintf(b, (size_t)n, "ble=%s uuid=%s ramki=%lu zle=%lu zdarzenia=%lu utracone=%lu",
                     con ? "polaczony" : "brak", rem_type ? "ok" : "BRAK", (unsigned long)pilot.ramki, (unsigned long)pilot.zle,
                     (unsigned long)pilot.zdarzenia, (unsigned long)pilot.utracone);
    if (k < n && pilot.ramki - pilot.zle > 0)
        k += snprintf(b + k, (size_t)(n - k), " ostatnia=wejscie%u/%s S=%u", pilot.id, pilot_typ_name(pilot.typ), pilot.S);
    return k < n ? k : n - 1;
}

/* ----- status i polecenia konsoli ----- */
static const char *stepname(int s)
{
    static const char *const n[] = {"wolne", "usluga", "charakterystyki", "deskryptor", "deskryptor_cp", "wskazania_cp", "powiadomienia"};
    return s >= 0 && s <= ST_EN_M ? n[s] : "odbiera";
}
static const char *typename_(int t) { return t == CT_HR ? "tetno" : t == CT_CSC ? "csc" : t == CT_CPS ? "cps" : t == CT_REMOTE ? "pilot" : "?"; }

int blec_status(char *b, int n)
{
    int k = snprintf(b, (size_t)n, "ble_czujniki: skan=%s laczenie=%s reklamy=%lu polaczen=%lu rozlaczen=%lu blad=0x%lX%s\n",
                     scanning ? "tak" : "nie", connecting ? "tak" : "nie", (unsigned long)adv_seen, (unsigned long)n_conn,
                     (unsigned long)n_disc, (unsigned long)last_err, ble_off ? " (ble wylaczone: hr ble 1)" : "");
    for (int i = 0; i < BLEC_MAX && k < n; i++) {
        const cen_t *c = &cs[i];
        if (!in_use(c)) continue;
        char as[18]; czj_fmt_addr(c->addr.addr, as);
        k += snprintf(b + k, (size_t)(n - k), " [%d] %s %s \"%s\" rssi=%d etap=%s odczyty=%lu", i, typename_(c->type), as, c->name, c->rssi,
                      stepname(c->step), (unsigned long)c->count);
        if (c->type == CT_CSC && c->wl) k += spdw_status(&c->spw, rox_millis(), b + k, n - k);
        else if (c->type == CT_CSC && c->csc.known)
            k += snprintf(b + k, (size_t)(n - k), " kolo=%d korba=%d zle=%lu", c->csc.has_wheel, c->csc.has_crank, (unsigned long)c->csc.n_bad);
        if (c->type == CT_CPS)
            k += snprintf(b + k, (size_t)(n - k), " moc=%uW kolo=%d korba=%d cp=%s zle=%lu", c->cps.watts, c->cps.has_wheel, c->cps.has_crank,
                          c->cp_ok ? "tak" : "nie", (unsigned long)c->cps.n_bad);
        if (c->type == CT_REMOTE) k += snprintf(b + k, (size_t)(n - k), " ramki=%lu zle=%lu", (unsigned long)pilot.ramki, (unsigned long)pilot.zle);
        if (c->bat.known) k += snprintf(b + k, (size_t)(n - k), " bat=%d%%/%s", c->bat.pct, bat_status_name(c->bat.status));
        if (k < n) k += snprintf(b + k, (size_t)(n - k), "\n");
    }
    for (int s = 0; s < CZJ_N && k < n; s++)
        if (want[s].has) {
            char as[18]; czj_fmt_addr(want[s].a.addr, as);
            k += snprintf(b + k, (size_t)(n - k), " zapamietany %s: %s\n", czj_name(s), as);
        }
    return k < n ? k : n - 1;
}

static int skan_list(char *b, int n, uint32_t now)
{
    int k = snprintf(b, (size_t)n, "skan: %s (jeszcze %lu s), urzadzenia z usluga 180D (tetno) / 1816 (CSC) / 1818 (moc) / nazwa Remote One (pilot):\n",
                     (int32_t)(skan_until - now) > 0 ? "trwa" : "zakonczony", (unsigned long)(((int32_t)(skan_until - now) > 0 ? skan_until - now : 0) / 1000u));
    int cnt = 0;
    for (int i = 0; i < SEEN_N && k < n; i++) {
        if (!seen[i].t) continue;
        char as[18]; czj_fmt_addr(seen[i].a.addr, as);
        k += snprintf(b + k, (size_t)(n - k), " %s rssi=%d uslugi=%s%s%s%s nazwa=\"%s\"%s\n", as, seen[i].rssi,
                      seen[i].mask & ADV_SVC_HR ? "tetno " : "", seen[i].mask & ADV_SVC_CSC ? "csc " : "", seen[i].mask & ADV_SVC_CPS ? "moc " : "", seen[i].mask & ADV_REMOTE ? "pilot " : "",
                      seen[i].name[0] ? seen[i].name : "?", addr_connected(&seen[i].a) ? " (polaczony)" : "");
        cnt++;
    }
    if (!cnt && k < n) k += snprintf(b + k, (size_t)(n - k), " (nic - wywolaj ponownie za kilka sekund)\n");
    return k < n ? k : n - 1;
}

/* ble skan | ble stan | ble polacz CZUJNIK ADRES|- */
int blec_cmd(char *b, int n, int argc, char **argv)
{
    uint32_t now = rox_millis();
    if (argc >= 1 && !strcmp(argv[0], "skan")) {
        if ((int32_t)(skan_until - now) <= 0) {            /* nowy skan: 15 s, lista od zera */
            if (ble_off) return snprintf(b, (size_t)n, "BLE wylaczone (hr ble 1)\n");
            memset(seen, 0, sizeof seen);
            skan_until = now + 15000u;
            t_retry = 0;
            return snprintf(b, (size_t)n, "skan 15 s ruszyl - wywolaj \"ble skan\" ponownie, zeby zobaczyc liste\n");
        }
        return skan_list(b, n, now);
    }
    if (argc >= 1 && !strcmp(argv[0], "lista")) return skan_list(b, n, now);
    if (argc >= 1 && !strcmp(argv[0], "stan")) return blec_status(b, n);
    if (argc >= 3 && !strcmp(argv[0], "polacz")) {
        int s = czj_find(argv[1]);
        if (s < 0) return snprintf(b, (size_t)n, "BLAD czujnik: tetno|predkosc|kadencja|moc|pilot\n");
        want_moj[s] = false;                               /* adres od uzytkownika - blec_moje go nie nadpisze */
        if (!strcmp(argv[2], "-")) {
            want[s].has = false;
            return snprintf(b, (size_t)n, "%s: adres zapomniany (laczy z pierwszym czujnikiem z ta usluga)\n", czj_name(s));
        }
        uint8_t a[6];
        if (!czj_parse_addr(argv[2], a)) return snprintf(b, (size_t)n, "BLAD adres w postaci AA:BB:CC:DD:EE:FF\n");
        memset(&want[s].a, 0, sizeof want[s].a);
        memcpy(want[s].a.addr, a, 6);
        want[s].has = true;
        czj_mode_set(s, CZJM_BLE);                         /* wskazanie urzadzenia oznacza, ze ten czujnik ma isc przez BLE */
        t_retry = 0;
        return snprintf(b, (size_t)n, "%s: BLE z urzadzeniem %s (tryb ble); polaczy przy najblizszej reklamie\n", czj_name(s), argv[2]);
    }
    return snprintf(b, (size_t)n, "ble skan | ble stan | ble polacz tetno|predkosc|kadencja|moc|pilot ADRES (albo -)\n");
}

/* Polaczenie BLE obslugujace czujnik s (tetno/predkosc/kadencja/moc): adres, nazwa, bateria. false = brak. */
bool blec_sensor(int s, uint8_t addr[6], const char **name, const bat_t **bat)
{
    for (int i = 0; i < BLEC_MAX; i++)
        if (ready(&cs[i]) && serves(&cs[i], s)) {
            memcpy(addr, cs[i].addr.addr, 6);
            *name = cs[i].name;
            *bat = &cs[i].bat;
            return true;
        }
    return false;
}
