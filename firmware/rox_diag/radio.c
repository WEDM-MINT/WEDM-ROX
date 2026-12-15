/*
 * radio.c - BLE przez SoftDevice S340 (wgrany razem z bootloaderem, 0x1000).
 *  odbior tetna z opaski BLE (Heart Rate Service 0x180D).
 *
 * Dlaczego tak:
 *  - SoftDevice wlaczany tylko poleceniem "hr start" (nie przy starcie): gdy
 *    cos sie wywroci, WDT restartuje licznik do zwyklej pracy bez radia.
 *  - Przerwania musza isc lancuchem MBR -> SoftDevice -> aplikacja, wiec
 *    przed pierwszym sd_* VTOR wraca na 0 (MBR); SoftDevice przekazuje USBD
 *    i reszte do naszej tablicy pod 0x31000.
 *  - Po wlaczeniu POWER i CLOCK sa chronione (MWU): zdarzenia USB biora sie
 *    z sd_evt_get, GPREGRET przez sd_power_gpregret_set, wylaczanie przez
 *    sd_power_system_off. Przed zapisem flasha  SoftDevice jest
 *    wylaczany (radio_stop).
 *  - Zdarzenia BLE odpytywane w petli glownej (sd_ble_evt_get), bez SWI2.
 *  - Klucz ANT: ewaluacyjny z nrf_sdm.h - dozwolony do uzytku niekomercyjnego
 *    (warunki w README). BLE go nie potrzebuje, ale S340 wymaga
 *    klucza w sd_softdevice_enable.
 */
#include "radar_ant.h"
#include "moje_czujniki.h"
#include <string.h>
#include <stdio.h>
#include "nrf.h"
#include "nrf_sdm.h"
#include "nrf_soc.h"
#include "ble.h"
#include "ble_gap.h"
#include "ble_gattc.h"
#include "ble_gatts.h"
#include "tel.h"
#include "pamiec.h"
#include "rox.h"
#include "ant_spd.h"
#include "ant_cp.h"
#include "ant_ctrl.h"
#include "pilot.h"
#include "czujnik.h"
#include "ble_cen.h"
#include "lista_czuj.h"
#include "strojenie.h"
#include "bat.h"
#include "ant_interface.h"
#include "ant_parameters.h"
#include "bez_ant.h"
#ifndef BEZ_ANT
#include "klucz_antplus.h"     /* wlasny plik, wzor: klucz_antplus.wzor.h */
#else
#define ANT_PLUS_NETWORK_KEY {0}
#endif

#define APP_RAM_BASE 0x20008000u


bool radio_on;
static uint32_t ram_need;
static uint32_t last_err, last_err_line;
static uint8_t evt_buf[BLE_EVT_LEN_MAX(247)] __attribute__((aligned(4)));
#define CHK(x) do { uint32_t _e = (x); if (_e) { last_err = _e; last_err_line = __LINE__; return _e; } } while (0)

/* ANT+ HRM: kanal 0 slave, dowolne urzadzenie typu 120, okres 8070, 2457 MHz */
#define ANT_CH 0
/* Kanaly ANT: 0 tetno, 1 predkosc, 2-4 kadencja/CSC/moc (ant_cp.c), 5 = pilot ANT+ Controls (master).
 * Szosty kanal kosztuje kilkaset bajtow RAM SoftDevice - zapas do 0x20008000 jest rzedu 17 kB (v0.25). */
#define PIL_CH (2 + ANTCP_CHANNELS)
#define ANT_CHANNELS_N (3 + ANTCP_CHANNELS + RADAR_ANT_CHANNELS)   /* radar na kanale 3 + ANTCP_CHANNELS */
#ifndef BEZ_ANT
static uint8_t ant_mem[ANT_ENABLE_GET_REQUIRED_SPACE(ANT_CHANNELS_N, 0, 128, 32)] __attribute__((aligned(4)));
#endif
static ANT_MESSAGE ant_msg;
static uint16_t ant_bpm, ant_dev;
static uint32_t ant_count, ant_t_last;
static uint8_t ant_state;      /* 0 wyl, 1 szuka, 2 odbiera */
static actl_t pil_a;                /* pilot ANT+ Controls: logika w ant_ctrl.c */
static uint8_t pil_state;           /* 0 zamkniety, 1 otwarty (licznik nadaje strony), 2 zamykanie (zmiana trybu na ble) */
static uint32_t pil_err, pil_tx, pil_tx_err;
static bat_t bat_pil_a;             /* pilot nie nadaje baterii w tej wersji; pusta, zeby wiersz "czujniki" mial co pokazac */
static bat_t bat_hr_a, bat_spd_a;   /* bateria czujnikow ANT+ tetna (strona 7) i predkosci (strona 0x52) */

/* ANT+ predkosc.
 * Strona: bajty 4-5 czas ostatniego obrotu (1/1024 s), 6-7 licznik obrotow.
 * Obwod kola: z menu (Menu > Kolo), nastawa strojenie.h; dawniej stale 2105 mm. */
#define SPD_CH 1
#define WHEEL_MM KOLO_MM()
static spd_t spd;
/* Dziennik stron predkosci do pomiaru opoznien. */
typedef struct { uint32_t ms; uint16_t t, n, shown; uint8_t rx; } spd_log_t;
#define SPD_LOG_N 64   /* dziennik tylko do diagnozy ANT+; 64 ostatnie strony wystarcza do pomiaru opoznienia */
static spd_log_t spd_log[SPD_LOG_N];
static uint16_t spd_log_w;
static uint32_t spd_log_cnt, ant_fail_cnt;
static uint16_t spd_filter;          /* numer czujnika predkosci, 0 = dowolny (hr czujnik N) */
static bool spd_reopen;
static uint16_t spd_dev;
static uint32_t spd_count, spd_t_last;
static uint8_t spd_state;

/* numer czujnika dla kanalu - moje (moje_czujniki.h) albo 0 = dowolny ("czujniki dowolne", do testow) */
static bool ant_moje = true;
/* numery z listy "Dodane" (lista_czuj.c), nie ze stalych moje_czujniki.h. Rodzaj bez wpisu = 0xFFFF: numer, ktory
 * nie nadaje (ANT+ nie ma "wylaczonego" kanalu bez zamykania - 0 oznaczalby dowolne urzadzenie, a nie chcemy lapac cudzych). */
uint16_t radio_ant_nr(uint8_t typ)
{
    if (!ant_moje) return 0;
    int r = typ == 120 ? LCZ_TETNO : typ == 123 ? LCZ_PREDKOSC : typ == 11 ? LCZ_MOC : -1;
    if (r < 0) return 0;
    uint16_t nr = lcz_ant_nr(&g_lcz, r);
    return nr ? nr : 0xFFFFu;
}
void radio_ant_moje(bool moje) { ant_moje = moje; blec_moje(moje); }
bool radio_ant_czy_moje(void) { return ant_moje; }

/* ----- lista czujnikow w radiu -----
 * Kanaly ANT+ roli (tetno 0, predkosc 1, moc 4) maja numer z listy; gdy lista sie zmieni, kanal jest zamykany, a po
 * EVENT_CHANNEL_CLOSED dostaje nowy numer i otwiera sie ponownie (istniejace obslugi zdarzen otwieraja go same). */
static const struct { uint8_t ch, typ; } ant_rola[3] = { { ANT_CH, 120 }, { 1, 123 }, { ANTCP_CH_PWR, 11 } };
static uint16_t ant_hr(void);
static uint16_t ant_cfg[3];
static uint16_t ant_cel(int i) { return ant_rola[i].ch == 1 && spd_filter ? spd_filter : radio_ant_nr(ant_rola[i].typ); }
static void ant_cfg_sync(void) { for (int i = 0; i < 3; i++) ant_cfg[i] = ant_cel(i); }
static void ant_retarget(void)
{
    for (int i = 0; i < 3; i++) if (ant_cfg[i] != ant_cel(i)) sd_ant_channel_close(ant_rola[i].ch);   /* blad (kanal juz zamykany) - ponowi sie w nastepnym obrocie */
}
static void ant_zamkniety(uint8_t ch)
{
    for (int i = 0; i < 3; i++)
        if (ant_rola[i].ch == ch && ant_cfg[i] != ant_cel(i)) { sd_ant_channel_id_set(ch, ant_cel(i), ant_rola[i].typ, 0); ant_cfg[i] = ant_cel(i); }
}

/* Szukanie obcych urzadzen ANT+ dla listy: kanal 3 (ANTCP_CH_CSC) jest w trybie "moje czujniki" nieuzywany (osobne kanaly kadencji
 * zamkniete, ant_cp.c), a pamiec SoftDevice na 7 kanalow juz jest przydzielona (ANT_CHANNELS_N) - wiec bez dodatkowego RAM.
 * Kanal z numerem 0 (dowolny) obraca sie po typach 120 / 123 / 11 co ASK_DWELL_MS, tylko gdy ekran listy jest otwarty.
 * Polaczone kanaly roli nie sa ruszane. Typow 121/122 (osobna kadencja) nie szukamy - kadencja idzie z miernika mocy. */
#define ASK_CH ANTCP_CH_CSC
#define ASK_DWELL_MS 3500u
static const struct { uint8_t typ, rodzaj; uint16_t okres; } ask_typ[3] = { { 120, LCZ_TETNO, 8070 }, { 123, LCZ_PREDKOSC, 8118 }, { 11, LCZ_MOC, 8182 } };
static struct { uint8_t st, idx; bool przyp; uint32_t t0, do_; } ask;   /* st: 0 stoi, 1 otwarty, 2 zamykanie */
static bool ask_chce(uint32_t now) { return ant_moje && (int32_t)(ask.do_ - now) > 0; }
static void ask_otworz(uint32_t now)
{
    if (!ask.przyp) {
        if (sd_ant_channel_assign(ASK_CH, CHANNEL_TYPE_SLAVE, 0, 0)) return;
        sd_ant_channel_radio_freq_set(ASK_CH, 57);
        ask.przyp = true;
    }
    sd_ant_channel_id_set(ASK_CH, 0, ask_typ[ask.idx].typ, 0);
    sd_ant_channel_period_set(ASK_CH, ask_typ[ask.idx].okres);
    sd_ant_channel_rx_search_timeout_set(ASK_CH, 0);
    sd_ant_channel_low_priority_rx_search_timeout_set(ASK_CH, 0xFF);
    if (sd_ant_channel_open(ASK_CH) == NRF_SUCCESS) { ask.st = 1; ask.t0 = now; }
}
static void ask_poll(uint32_t now)
{
    if (ask.st == 0 && ask_chce(now)) ask_otworz(now);
    else if (ask.st == 1 && (!ask_chce(now) || now - ask.t0 > ASK_DWELL_MS) && sd_ant_channel_close(ASK_CH) == NRF_SUCCESS) ask.st = 2;
}
static bool ask_event(uint8_t ev, const ANT_MESSAGE *m)
{
    if (ev == EVENT_CHANNEL_CLOSED) {
        ask.st = 0;
        ask.idx = (uint8_t)((ask.idx + 1) % 3);          /* nastepny typ przy nastepnym otwarciu */
    } else if (ev == EVENT_RX && (m->ANT_MESSAGE_ucExtMesgBF & MSG_EXT_ID_MASK)) {
        uint16_t nr = (uint16_t)(m->ANT_MESSAGE_aucExtData[0] | (m->ANT_MESSAGE_aucExtData[1] << 8));
        for (int i = 0; i < 3; i++)
            if (ask_typ[i].typ == m->ANT_MESSAGE_aucExtData[2] && radio_lista_szuka())
                lcz_znaleziono(&g_lcz, LCZ_ANT, ask_typ[i].rodzaj, nr, 0, 0, rox_millis());
    }
    return true;
}
void radio_lista_skan(uint32_t ms)
{
    uint32_t now = rox_millis();
    ask.do_ = now + ms;
    blec_skan_zadaj(now + ms - 4000u);                   /* blec_skan_zadaj wydluza o 4 s */
}
bool radio_lista_szuka(void) { return (int32_t)(ask.do_ - rox_millis()) > 0; }
/* Tryb radia kazdego rodzaju wynika z listy: tylko BLE -> ble, tylko ANT+ -> ant, oba -> auto. Brak wpisu: tryb bez zmian. */
/* tryby z listy ustawiamy przy pierwszym starcie radia i przy kazdej zmianie listy (wymus), NIE przy kazdym
 * starcie radia - wczesniej "rox hr stop; rox hr start" albo wyjscie z uspienia nadpisywalo reczne "rox czujnik ... ant|ble". */
static void lista_tryby(bool wymus)
{
    static const uint8_t rola[3] = { CZJ_TETNO, CZJ_PREDKOSC, CZJ_MOC }, rodz[3] = { LCZ_TETNO, LCZ_PREDKOSC, LCZ_MOC };
    static bool ustawione;
    if (!ant_moje || (ustawione && !wymus)) return;
    ustawione = true;
    for (int i = 0; i < 3; i++) {
        unsigned m = lcz_radia(&g_lcz, rodz[i]);
        if (m) czj_mode_set(rola[i], m == 3u ? CZJM_AUTO : m == 1u ? CZJM_BLE : CZJM_ANT);
    }
}
void radio_lista_zastosuj(void)                          /* po dodaniu / usunieciu urzadzenia */
{
    lista_tryby(true);
    blec_moje(ant_moje);
    if (radio_on) ant_retarget();
}
/* Stan dodanego urzadzenia: true = polaczone (dane swieze); bat = % albo -1; brakujaca nazwe dopisuje z reklamy */
bool radio_urz_stan(lcz_urz_t *u, int *bat)
{
    *bat = -1;
    if (!radio_on) return false;
    if (u->radio == LCZ_BLE) {
        char nm[LCZ_NAZWA];
        if (!blec_urz_stan(u->addr, bat, nm)) return false;
        /* nazwa z polaczenia poprawia tez dawna, zle ucieta  - tylko na ekranie, zapis listy bez zmian */
        if (nm[0] && nm[0] != '?' && strcmp(u->nazwa, nm)) strcpy(u->nazwa, nm);
        return true;
    }
    uint32_t now = rox_millis();
    const bat_t *b = 0; bool ok = false;
    if (u->rodzaj == LCZ_TETNO) { ok = ant_hr() > 0 && ant_dev == u->nr; b = &bat_hr_a; }
    else if (u->rodzaj == LCZ_PREDKOSC) { ok = spd_state == 2 && now - spd_t_last < 5000 && spd_dev == u->nr; b = &bat_spd_a; }
    else { uint16_t dev; ok = antcp_info(CZJ_MOC, &dev, &b) && dev == u->nr; }
    if (ok && b && b->known && b->pct >= 0) *bat = b->pct;
    return ok;
}
/* polecenie "lista": to samo, co ekran listy czujnikow */
int radio_lista_tekst(char *b, int n)
{
    int k = snprintf(b, (size_t)n, "dodane (%d):\n", g_lcz.n_d);
    for (int i = 0; i < g_lcz.n_d && k < n; i++) {
        lcz_urz_t *u = &g_lcz.d[i]; int bat; bool pol = radio_urz_stan(u, &bat); char o[24]; lcz_opis(u, o, sizeof o);
        k += snprintf(b + k, (size_t)(n - k), " [%d] %s %s %s: %s", i, u->radio == LCZ_ANT ? "ANT+" : "BLE", lcz_rodzaj_nazwa(u->rodzaj), o, pol ? "polaczony" : "brak");
        if (pol && bat >= 0 && k < n) k += snprintf(b + k, (size_t)(n - k), " bateria %d%%", bat);
        if (k < n) k += snprintf(b + k, (size_t)(n - k), "\n");
    }
    if (k < n) k += snprintf(b + k, (size_t)(n - k), "znalezione (%d)%s:\n", g_lcz.n_z, (int32_t)(ask.do_ - rox_millis()) > 0 ? ", skan trwa" : "");
    for (int i = 0; i < g_lcz.n_z && k < n; i++) {
        const lcz_urz_t *u = &g_lcz.z[i]; char o[24]; lcz_opis(u, o, sizeof o);
        k += snprintf(b + k, (size_t)(n - k), " [%d] %s %s %s (%lu s temu)\n", i, u->radio == LCZ_ANT ? "ANT+" : "BLE", lcz_rodzaj_nazwa(u->rodzaj), o,
                      (unsigned long)((rox_millis() - g_lcz.z_t[i]) / 1000u));
    }
    return k < n ? k : n - 1;
}
__attribute__((unused)) static uint32_t ant_chan(uint8_t ch, uint8_t type, uint16_t period)
{
    CHK(sd_ant_channel_assign(ch, CHANNEL_TYPE_SLAVE, 0, 0));
    CHK(sd_ant_channel_id_set(ch, ch == SPD_CH && spd_filter ? spd_filter : radio_ant_nr(type), type, 0));
    CHK(sd_ant_channel_radio_freq_set(ch, 57));
    CHK(sd_ant_channel_period_set(ch, period));
    /* Szukanie wysokiego priorytetu 0, czyli tylko
     * niskiego priorytetu - nie zabiera czasu radia BLE. Bez konca (0xFF). */
    CHK(sd_ant_channel_rx_search_timeout_set(ch, 0));
    CHK(sd_ant_channel_low_priority_rx_search_timeout_set(ch, 0xFF));
    CHK(sd_ant_channel_open(ch));
    return 0;
}

/* Pilot ANT+ Controls: licznik jest MASTEREM kanalu typu 16 (urzadzenie sterowane), pilot slave wysyla
 * strone 0x49 jako acknowledged. Parametry i uzasadnienie: ant_ctrl.h / ant_ctrl.c. Kanal jest przypisany zawsze, a otwarty tylko
 * gdy tryb pilota to ant albo auto (pil_ant_poll) - w trybie ble licznik nie nadaje nic na tym kanale. */
static uint32_t pil_ant_assign(void)
{
    actl_init(&pil_a, (uint16_t)(NRF_FICR->DEVICEID[0] & 0xFFFFu));   /* numer urzadzenia z ID ukladu; actl_init zamienia 0 na 1 */
    bat_init(&bat_pil_a);
    pil_state = 0;
    CHK(sd_ant_channel_assign(PIL_CH, CHANNEL_TYPE_MASTER, 0, 0));
    CHK(sd_ant_channel_id_set(PIL_CH, pil_a.dev, ACTL_DEV_TYPE, ACTL_TT));
    CHK(sd_ant_channel_radio_freq_set(PIL_CH, ACTL_RF));
    CHK(sd_ant_channel_period_set(PIL_CH, ACTL_PERIOD));
    return 0;
}

static void pil_ant_tx(void)
{
    uint8_t pg[8];
    actl_tx(&pil_a, pg);
    if (sd_ant_broadcast_message_tx(PIL_CH, 8, pg) == NRF_SUCCESS) pil_tx++; else pil_tx_err++;
}

/* Wolane z petli radio_poll: otwiera/zamyka kanal wg trybu (zmiana w locie przez "rox czujnik pilot ..."). */
static void pil_ant_poll(void)
{
    bool want = czj_mode(CZJ_PILOT) != CZJM_BLE;
    if (want && pil_state == 0) {
        uint32_t e = sd_ant_channel_open(PIL_CH);
        if (e == NRF_SUCCESS) { pil_state = 1; pil_ant_tx(); } else pil_err = e;
    } else if (!want && pil_state == 1) {
        if (sd_ant_channel_close(PIL_CH) == NRF_SUCCESS) pil_state = 2;
    }
}

static void pil_ant_event(uint8_t ev, const ANT_MESSAGE *m)
{
    if (ev == EVENT_TX) {
        if (pil_state == 1) pil_ant_tx();
    } else if (ev == EVENT_RX) {
        uint8_t mid = m->ANT_MESSAGE_ucMesgID;
        if (mid == MESG_ACKNOWLEDGED_DATA_ID || mid == MESG_BROADCAST_DATA_ID)   /* pilot moze nadac tez bez potwierdzenia */
            actl_rx(&pil_a, &g_pilot, m->ANT_MESSAGE_aucPayload, rox_millis());
    } else if (ev == EVENT_CHANNEL_CLOSED) {
        pil_state = 0;                  /* pil_ant_poll otworzy ponownie, jesli tryb tego chce */
    }
}

__attribute__((unused)) static uint32_t ant_open(void)
{
    static const uint8_t key[8] = ANT_PLUS_NETWORK_KEY;
    CHK(sd_ant_network_address_set(0, key));
    CHK(sd_ant_lib_config_set(ANT_LIB_CONFIG_MESG_OUT_INC_DEVICE_ID | ANT_LIB_CONFIG_MESG_OUT_INC_RSSI));   /* 0xC0 */
    CHK(ant_chan(ANT_CH, 120, 8070));
    ant_state = 1;
    CHK(ant_chan(SPD_CH, 123, 8118));   /* numer (spd_filter albo moj) ustawiony juz w ant_chan */
    spd_state = 1;
    CHK(antcp_open());                 /* kadencja, predkosc+kadencja, moc (ant_cp.c) */
    CHK(pil_ant_assign());
    CHK(radar_ant_open());             /* radar rowerowy ANT+ typ 40 (radar_ant.c) */
    ant_cfg_sync();                    /* numery kanalow roli zgodne z lista */
    memset(&ask, 0, sizeof ask);       /* kanal szukania nieprzypisany po swiezym sd_ant_enable */
    return 0;
}


/* ---------------------------------------------------------------- telefon
 *  Licznik jako peryferium BLE z ta sama usluga co licznik AMOLED
 * (6c1f0001-8d5a-4e2b-9c3a-2f7d1a4b5e60), zeby aplikacja licznika AMOLED
 * znalazla ja bez zmian. RX = zapis komend, STATUS = odczyt (zawsze swiezy:
 * odczyt z autoryzacja, tekst sklada tel_status w chwili odczytu).
 * Jedno polaczenie z telefonem obok polaczenia z opaska (central). */
#define CONN_TAG 1
#define TEL_MTU 247
static uint16_t tel_conn = BLE_CONN_HANDLE_INVALID;
static uint16_t tel_rx, tel_st, tel_kons;
/* Konsola przez BLE: odpowiedz na polecenie 0x30 czytana kawalkami z 0x0006.
 * Kawalek = 1 bajt naglowka (bit 0: bedzie dalej, bity 1-7: numer polecenia mod 128)
 * + do 199 B tekstu. 200 B < MTU-1, wiec Android nie robi "long read" z przesunieciem
 * i kolejny odczyt to po prostu nastepny kawalek. */
#define KONS_MAX 8192                      /* "stroj" ma ok. 5 KB, przez BLE ucinalo koniec listy */
#define KONS_KAW 199
static char kons_out[KONS_MAX];
static uint32_t kons_len, kons_pos;
static uint8_t kons_nr;
static uint8_t tel_adv_h = BLE_GAP_ADV_SET_HANDLE_NOT_SET;
static uint8_t tel_adv[31], tel_sr[31];
static uint32_t tel_n_conn, tel_n_cmd;
/* UUID bazowe little-endian, bajty 12-13 = 16-bitowa czesc (0x0001 usluga, 0x0002 RX, 0x0003 STATUS) */
static const ble_uuid128_t tel_base = {{0x60, 0x5e, 0x4b, 0x1a, 0x7d, 0x2f, 0x3a, 0x9c,
                                         0x2b, 0x4e, 0x5a, 0x8d, 0x00, 0x00, 0x1f, 0x6c}};

static uint32_t tel_adv_start(void)
{
    if (tel_conn != BLE_CONN_HANDLE_INVALID) return 0;
    return sd_ble_gap_adv_start(tel_adv_h, CONN_TAG);
}

static uint32_t tel_init(void)
{
    uint8_t ut;
    CHK(sd_ble_uuid_vs_add(&tel_base, &ut));
    ble_uuid_t su = {.uuid = 0x0001, .type = ut};
    uint16_t svc;
    CHK(sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &su, &svc));

    ble_gatts_char_md_t md;
    ble_gatts_attr_md_t am;
    ble_gatts_attr_t a;
    ble_gatts_char_handles_t h;
    static uint8_t rx_init[1];
    /* RX: zapis z odpowiedzia, do 199 B (bajt komendy + dane); tez bez odpowiedzi - kawalki programu
     * (z odpowiedzia szedl jeden kawalek na sekunde, 105 kB w ok. 9 min) */
    memset(&md, 0, sizeof md); memset(&am, 0, sizeof am); memset(&a, 0, sizeof a);
    md.char_props.write = 1;
    md.char_props.write_wo_resp = 1;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&am.write_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&am.read_perm);
    am.vloc = BLE_GATTS_VLOC_STACK; am.vlen = 1;
    ble_uuid_t u = {.uuid = 0x0002, .type = ut};
    a.p_uuid = &u; a.p_attr_md = &am; a.init_len = 1; a.max_len = 199; a.p_value = rx_init;
    CHK(sd_ble_gatts_characteristic_add(svc, &md, &a, &h));
    tel_rx = h.value_handle;
    /* STATUS: odczyt z autoryzacja (tekst skladany przy odczycie), do 64 B */
    memset(&md, 0, sizeof md); memset(&am, 0, sizeof am); memset(&a, 0, sizeof a);
    md.char_props.read = 1;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&am.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&am.write_perm);
    am.vloc = BLE_GATTS_VLOC_STACK; am.vlen = 1; am.rd_auth = 1;
    u.uuid = 0x0003;
    a.p_uuid = &u; a.p_attr_md = &am; a.init_len = 1; a.max_len = 64; a.p_value = rx_init;
    CHK(sd_ble_gatts_characteristic_add(svc, &md, &a, &h));
    tel_st = h.value_handle;
    /* KONS: odpowiedz konsoli, odczyt z autoryzacja, kawalki do 200 B */
    memset(&md, 0, sizeof md); memset(&am, 0, sizeof am); memset(&a, 0, sizeof a);
    md.char_props.read = 1;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&am.read_perm);
    BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&am.write_perm);
    am.vloc = BLE_GATTS_VLOC_STACK; am.vlen = 1; am.rd_auth = 1;
    u.uuid = 0x0006;
    a.p_uuid = &u; a.p_attr_md = &am; a.init_len = 1; a.max_len = KONS_KAW + 1; a.p_value = rx_init;
    CHK(sd_ble_gatts_characteristic_add(svc, &md, &a, &h));
    tel_kons = h.value_handle;

    ble_gap_conn_sec_mode_t sm;
    BLE_GAP_CONN_SEC_MODE_SET_OPEN(&sm);
    CHK(sd_ble_gap_device_name_set(&sm, (const uint8_t *)"ROX WEDM", 8));

    /* reklama: flagi + pelne UUID 128 uslugi; nazwa w odpowiedzi na skan */
    uint8_t *p = tel_adv;
    *p++ = 2; *p++ = 0x01; *p++ = 0x06;
    *p++ = 17; *p++ = 0x07;
    memcpy(p, tel_base.uuid128, 16); p[12] = 0x01; p += 16;
    uint8_t *q = tel_sr;
    *q++ = 9; *q++ = 0x09; memcpy(q, "ROX WEDM", 8); q += 8;
    ble_gap_adv_data_t ad = {.adv_data = {tel_adv, (uint16_t)(p - tel_adv)}, .scan_rsp_data = {tel_sr, (uint16_t)(q - tel_sr)}};
    ble_gap_adv_params_t ap;
    memset(&ap, 0, sizeof ap);
    ap.properties.type = BLE_GAP_ADV_TYPE_CONNECTABLE_SCANNABLE_UNDIRECTED;
    ap.interval = 320;                  /* 200 ms - telefon znajduje w ok. 1 s, malo pradu */
    ap.duration = 0;
    ap.primary_phy = BLE_GAP_PHY_1MBPS;
    CHK(sd_ble_gap_adv_set_configure(&tel_adv_h, &ad, &ap));
    CHK(tel_adv_start());
    return 0;
}

static void tel_status_reply(uint16_t ch)
{
    static uint8_t b[65];
    int n = tel_status((char *)b, sizeof b);
    if (n < 0) n = 0;
    if (n > 64) n = 64;
    ble_gatts_rw_authorize_reply_params_t r;
    memset(&r, 0, sizeof r);
    r.type = BLE_GATTS_AUTHORIZE_TYPE_READ;
    r.params.read.gatt_status = BLE_GATT_STATUS_SUCCESS;
    r.params.read.update = 1;
    r.params.read.len = (uint16_t)n;
    r.params.read.p_data = b;
    sd_ble_gatts_rw_authorize_reply(ch, &r);
}

static void kons_cmd(const uint8_t *d, uint16_t n)
{
    int k = konsola_ble((const char *)d, n, kons_out, KONS_MAX);
    kons_len = k > 0 ? (uint32_t)k : 0;
    kons_pos = 0;
    kons_nr = (uint8_t)((kons_nr + 1) & 0x7F);
}

static void kons_reply(uint16_t ch)
{
    static uint8_t b[KONS_KAW + 1];
    uint32_t k = kons_len - kons_pos;
    if (k > KONS_KAW) k = KONS_KAW;
    memcpy(b + 1, kons_out + kons_pos, k);
    kons_pos += k;
    b[0] = (uint8_t)((kons_nr << 1) | (kons_pos < kons_len ? 1 : 0));
    ble_gatts_rw_authorize_reply_params_t r;
    memset(&r, 0, sizeof r);
    r.type = BLE_GATTS_AUTHORIZE_TYPE_READ;
    r.params.read.gatt_status = BLE_GATT_STATUS_SUCCESS;
    r.params.read.update = 1;
    r.params.read.len = (uint16_t)(k + 1);
    r.params.read.p_data = b;
    sd_ble_gatts_rw_authorize_reply(ch, &r);
}

static void fault(uint32_t id, uint32_t pc, uint32_t info)
{
    (void)id; (void)pc; (void)info;
    NVIC_SystemReset();
}

uint32_t radio_start(void)
{
    if (radio_on || konsola_wgrywa()) return 0;      /* przy wgrywaniu kablem flash pisany wprost, radio musi stac */
    /* przerwania aplikacji nie moga miec priorytetow SoftDevice (0, 1, 4) */
    /* VTOR = 0 i priorytet USBD 6 ustawia start programu (main.c, konsola_init) */
    /* kwarc 32 kHz, 250 ppm.
     * Gdyby kwarc nie ruszyl, SD wisi -> WDT -> restart bez radia. */
    nrf_clock_lf_cfg_t lf = {.source = NRF_CLOCK_LF_SRC_XTAL, .accuracy = NRF_CLOCK_LF_ACCURACY_250_PPM};
#ifdef BEZ_ANT
    CHK(sd_softdevice_enable(&lf, fault, ANT_LICENSE_KEY));
    radio_on = true;
#else
    CHK(sd_softdevice_enable(&lf, fault, ANT_LICENSE_KEY));
    radio_on = true;
    ANT_ENABLE ae = {.ucTotalNumberOfChannels = ANT_CHANNELS_N, .ucNumberOfEncryptedChannels = 0, .usNumberOfEvents = 32,
                     .pucMemoryBlockStartLocation = ant_mem, .usMemoryBlockByteSize = sizeof(ant_mem)};
    CHK(sd_ant_enable(&ae));                       /* zaraz po sd_softdevice_enable (ant_interface.h) */
#endif
    sd_power_usbdetected_enable(1);
    sd_power_usbremoved_enable(1);
    sd_power_usbpwrrdy_enable(1);

    ble_cfg_t c;
    memset(&c, 0, sizeof c);
    c.gap_cfg.role_count_cfg.periph_role_count = 1;        /* telefon */
    c.gap_cfg.role_count_cfg.central_role_count = BLEC_MAX; /* czujniki BLE: tetno, predkosc, kadencja, moc */
    c.gap_cfg.role_count_cfg.central_sec_count = 0;
    c.gap_cfg.role_count_cfg.adv_set_count = 1;
    CHK(sd_ble_cfg_set(BLE_GAP_CFG_ROLE_COUNT, &c, APP_RAM_BASE));
    /* Telefon: 1 polaczenie z MTU 247 - aplikacja pisze do 199 B na raz. Czujniki: osobny tag,
     * BLEC_MAX polaczen z domyslnym MTU 23 - czujniki wysylaja po kilka bajtow, a MTU 247 x 4 zjadloby RAM SoftDevice. */
    memset(&c, 0, sizeof c);
    c.conn_cfg.conn_cfg_tag = CONN_TAG;
    c.conn_cfg.params.gap_conn_cfg.conn_count = 1;
    c.conn_cfg.params.gap_conn_cfg.event_length = BLE_GAP_EVENT_LENGTH_DEFAULT;
    CHK(sd_ble_cfg_set(BLE_CONN_CFG_GAP, &c, APP_RAM_BASE));
    memset(&c, 0, sizeof c);
    c.conn_cfg.conn_cfg_tag = BLEC_CONN_TAG;
    c.conn_cfg.params.gap_conn_cfg.conn_count = BLEC_MAX;
    c.conn_cfg.params.gap_conn_cfg.event_length = BLE_GAP_EVENT_LENGTH_DEFAULT;
    CHK(sd_ble_cfg_set(BLE_CONN_CFG_GAP, &c, APP_RAM_BASE));
    memset(&c, 0, sizeof c);
    c.conn_cfg.conn_cfg_tag = CONN_TAG;
    c.conn_cfg.params.gatt_conn_cfg.att_mtu = TEL_MTU;
    CHK(sd_ble_cfg_set(BLE_CONN_CFG_GATT, &c, APP_RAM_BASE));
    uint32_t base = APP_RAM_BASE;
    uint32_t e = sd_ble_enable(&base);
    ram_need = base;
    CHK(e);
    CHK(tel_init());
    blec_uuid_init();                   /* baza UUID pilota Remote One; blad tylko wylacza pilota */
    blec_reset();
    lista_tryby(false);                 /* tryb radia z listy dodanych (tylko za pierwszym razem) */
    blec_moje(ant_moje);                /* adresy BLE z listy dodanych */
#ifndef BEZ_ANT
    CHK(ant_open());
#endif
    return 0;
}

void radio_stop(void)
{
    if (!radio_on) return;
    sd_softdevice_disable();
    radio_on = false;
    blec_reset();
    ant_state = 0;
    spd_state = 0;
    pil_state = 0;
    bat_init(&bat_hr_a); bat_init(&bat_spd_a);
    spd.have = false;
    antcp_reset();
    radar_ant_reset();
    tel_conn = BLE_CONN_HANDLE_INVALID;
    tel_adv_h = BLE_GAP_ADV_SET_HANDLE_NOT_SET;
    rox_hfclk_start();      /* USB potrzebuje kwarcu HF, a SoftDevice go juz nie trzyma */
}

static void on_ble(const ble_evt_t *e)
{
    switch (e->header.evt_id) {
    case BLE_GAP_EVT_ADV_REPORT:
        blec_adv(&e->evt.gap_evt.params.adv_report);
        break;
    case BLE_GAP_EVT_CONNECTED:
        if (e->evt.gap_evt.params.connected.role == BLE_GAP_ROLE_PERIPH) {   /* telefon */
            tel_conn = e->evt.gap_evt.conn_handle;
            tel_n_conn++;
            break;
        }
        blec_connected(&e->evt.gap_evt);                                      /* czujnik BLE */
        break;
    case BLE_GAP_EVT_DISCONNECTED:
        if (e->evt.gap_evt.conn_handle == tel_conn) {
            tel_conn = BLE_CONN_HANDLE_INVALID;
            tel_adv_start();
            break;
        }
        blec_disconnected(e->evt.gap_evt.conn_handle);
        break;
    case BLE_GAP_EVT_TIMEOUT:
        blec_gap_timeout(&e->evt.gap_evt);
        break;
    case BLE_GATTC_EVT_PRIM_SRVC_DISC_RSP:
    case BLE_GATTC_EVT_CHAR_DISC_RSP:
    case BLE_GATTC_EVT_DESC_DISC_RSP:
    case BLE_GATTC_EVT_WRITE_RSP:
    case BLE_GATTC_EVT_READ_RSP:
    case BLE_GATTC_EVT_HVX:
        blec_gattc(e);
        break;
    case BLE_GAP_EVT_SEC_PARAMS_REQUEST:
        sd_ble_gap_sec_params_reply(e->evt.gap_evt.conn_handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
        break;
    case BLE_GAP_EVT_PHY_UPDATE_REQUEST: {
        ble_gap_phys_t ph = {BLE_GAP_PHY_AUTO, BLE_GAP_PHY_AUTO};
        sd_ble_gap_phy_update(e->evt.gap_evt.conn_handle, &ph);
        break;
    }
    case BLE_GAP_EVT_CONN_PARAM_UPDATE_REQUEST:
        sd_ble_gap_conn_param_update(e->evt.gap_evt.conn_handle, &e->evt.gap_evt.params.conn_param_update_request.conn_params);
        break;
    case BLE_GAP_EVT_DATA_LENGTH_UPDATE_REQUEST:
        sd_ble_gap_data_length_update(e->evt.gap_evt.conn_handle, NULL, NULL);
        break;
    case BLE_GATTS_EVT_EXCHANGE_MTU_REQUEST:      /* A6: inaczej rozlaczenie po 30 s */
        /* telefon: 247; czujniki maja w konfiguracji domyslne MTU 23 */
        sd_ble_gatts_exchange_mtu_reply(e->evt.gatts_evt.conn_handle, e->evt.gatts_evt.conn_handle == tel_conn ? TEL_MTU : BLE_GATT_ATT_MTU_DEFAULT);
        break;
    case BLE_GATTS_EVT_WRITE: {
        const ble_gatts_evt_write_t *w = &e->evt.gatts_evt.params.write;
        if (w->handle == tel_rx) {
            tel_n_cmd++;
            if (w->len >= 1 && w->data[0] == 0x30) kons_cmd(w->data + 1, (uint16_t)(w->len - 1));
            else if (w->len >= 1 && w->data[0] == 0x31) konsola_obraz_kawalek(w->data + 1, w->len - 1u);
            else tel_cmd(w->data, w->len);
        }
        break;
    }
    case BLE_GATTS_EVT_RW_AUTHORIZE_REQUEST: {
        const ble_gatts_evt_rw_authorize_request_t *r = &e->evt.gatts_evt.params.authorize_request;
        if (r->type == BLE_GATTS_AUTHORIZE_TYPE_READ && r->request.read.handle == tel_st)
            tel_status_reply(e->evt.gatts_evt.conn_handle);
        else if (r->type == BLE_GATTS_AUTHORIZE_TYPE_READ && r->request.read.handle == tel_kons)
            kons_reply(e->evt.gatts_evt.conn_handle);
        break;
    }
    case BLE_GATTS_EVT_SYS_ATTR_MISSING:
        sd_ble_gatts_sys_attr_set(e->evt.gatts_evt.conn_handle, NULL, 0, 0);
        break;
    case BLE_GATTC_EVT_TIMEOUT:
        sd_ble_gap_disconnect(e->evt.gattc_evt.conn_handle, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
        break;
    default:
        break;
    }
}

static uint16_t ant_hr(void);
static int ant_speed10(void);

void radio_poll(void)
{
    if (!radio_on) return;
    uint32_t id;
    while (sd_evt_get(&id) == NRF_SUCCESS) {
        if (id == NRF_EVT_POWER_USB_DETECTED) tusb_hal_nrf_power_event(0);
        else if (id == NRF_EVT_POWER_USB_REMOVED) tusb_hal_nrf_power_event(1);
        else if (id == NRF_EVT_POWER_USB_POWER_READY) tusb_hal_nrf_power_event(2);
        else if (id == NRF_EVT_FLASH_OPERATION_SUCCESS) pamiec_sd_evt(true);
        else if (id == NRF_EVT_FLASH_OPERATION_ERROR) pamiec_sd_evt(false);
    }
    uint8_t ch, ev;
    for (int k = 0; k < 8 && sd_ant_event_get(&ch, &ev, (uint8_t *)&ant_msg) == NRF_SUCCESS; k++) {
        ANT_MESSAGE *m = &ant_msg;
        if (ant_moje && ch == ASK_CH) { ask_event(ev, m); continue; }   /* kanal szukania listy (w trybie "moje" kanal 3 nie jest kadencja) */
        if (ev == EVENT_CHANNEL_CLOSED) ant_zamkniety(ch);              /* kanal roli zamkniety po zmianie listy - nowy numer, dalej obsluga jak zawsze */
        if (antcp_event(ch, ev, m, WHEEL_MM)) continue;
        if (radar_ant_event(ch, ev, m)) continue;
        if (ch == PIL_CH) { pil_ant_event(ev, m); continue; }
        if (ch == SPD_CH) {
            if (ev == EVENT_RX) {
                uint8_t mid = m->ANT_MESSAGE_ucMesgID;
                if (mid == MESG_BROADCAST_DATA_ID || mid == MESG_ACKNOWLEDGED_DATA_ID) {
                    uint32_t now = rox_millis();
                    if (now - spd_t_last > 5000) spd.have = false;   /* po przerwie zawiniety licznik czasu (A2b) */
                    uint8_t pg = m->ANT_MESSAGE_aucPayload[0] & 0x7Fu;
                    if (pg == 0x52) bat_ant_common(&bat_spd_a, m->ANT_MESSAGE_aucPayload, now);
                    if (pg >= 0x50 && pg <= 0x52) { spd_count++; spd_t_last = rox_millis(); spd_state = 2; continue; }   /* strony wspolne: bajty 4-7 to nie pomiar */
                    spd_update(&spd, m->ANT_MESSAGE_aucPayload, now, WHEEL_MM);
                    spd_log_t *L = &spd_log[spd_log_w];
                    L->ms = now; L->t = spd.t; L->n = spd.n; L->shown = spd_shown(&spd, now, WHEEL_MM);
                    L->rx = (uint8_t)m->ANT_MESSAGE_aucPayload[0];
                    spd_log_w = (uint16_t)((spd_log_w + 1) % SPD_LOG_N); spd_log_cnt++;
                    if (m->ANT_MESSAGE_ucExtMesgBF & MSG_EXT_ID_MASK)
                        spd_dev = (uint16_t)(m->ANT_MESSAGE_aucExtData[0] | (m->ANT_MESSAGE_aucExtData[1] << 8));
                    spd_count++; spd_t_last = rox_millis(); spd_state = 2;
                }
            } else if (ev == EVENT_RX_FAIL) { ant_fail_cnt++;
            } else if (ev == EVENT_CHANNEL_CLOSED) {
                if (spd_reopen) {             /* zmiana czujnika: nowy numer na zamknietym kanale */
                    sd_ant_channel_id_set(SPD_CH, spd_filter ? spd_filter : radio_ant_nr(123), 123, 0);
                    spd_reopen = false;
                    memset(&spd, 0, sizeof spd); spd_log_cnt = 0; spd_log_w = 0; spd_dev = 0;
                }
                sd_ant_channel_open(SPD_CH); spd_state = 1; spd.have = false;
            }
            else if (ev == EVENT_RX_SEARCH_TIMEOUT || ev == EVENT_RX_FAIL_GO_TO_SEARCH) { spd_state = 1; spd.have = false; }
            continue;
        }
        if (ch != ANT_CH) continue;
        if (ev == EVENT_RX) {
            uint8_t mid = m->ANT_MESSAGE_ucMesgID;
            if (mid == MESG_BROADCAST_DATA_ID || mid == MESG_ACKNOWLEDGED_DATA_ID || mid == MESG_BURST_DATA_ID) {
                bat_ant_hrm(&bat_hr_a, m->ANT_MESSAGE_aucPayload, rox_millis());   /* strona 7: bateria */
                ant_bpm = m->ANT_MESSAGE_aucPayload[7];     /* ANT+ HRM: bajt 7 = tetno (kazda strona) */
                if (m->ANT_MESSAGE_ucExtMesgBF & MSG_EXT_ID_MASK)
                    ant_dev = (uint16_t)(m->ANT_MESSAGE_aucExtData[0] | (m->ANT_MESSAGE_aucExtData[1] << 8));
                ant_count++;
                ant_t_last = rox_millis();
                ant_state = 2;
            }
        } else if (ev == EVENT_CHANNEL_CLOSED) {
            sd_ant_channel_open(ANT_CH);                 /* zgubiona opaska -> szukaj dalej */
            ant_state = 1;
        } else if (ev == EVENT_RX_SEARCH_TIMEOUT) {
            ant_state = 1;
        }
    }
    ask_poll(rox_millis());
    if (ant_moje) ant_retarget();
    pil_ant_poll();
    antcp_poll();                                        /* zerowanie miernika mocy: czasy, ponowienia, wysylka */
    for (int k = 0; k < 8; k++) {
        uint16_t n = sizeof(evt_buf);
        if (sd_ble_evt_get(evt_buf, &n) != NRF_SUCCESS) break;
        on_ble((const ble_evt_t *)evt_buf);
    }
    /* Wybor radia na czujnik: ANT+ "zywe" dla trybu auto, zrodlo mocy dla zerowania */
    antcp_cal_allow(czj_mode(CZJ_MOC) != CZJM_BLE);
    unsigned live = (ant_hr() > 0 ? 1u << CZJ_TETNO : 0) | (ant_speed10() >= 0 ? 1u << CZJ_PREDKOSC : 0) |
                    (antcp_cadence() >= 0 ? 1u << CZJ_KADENCJA : 0) | (antcp_power() >= 0 ? 1u << CZJ_MOC : 0);
    bool pwr_ble = czj_pick(czj_mode(CZJ_MOC), antcp_power() >= 0, blec_power() >= 0) == CZJS_BLE;
    blec_poll(rox_millis(), live, pwr_ble);
}

static uint16_t ant_hr(void) { return (radio_on && ant_state == 2 && rox_millis() - ant_t_last < 5000) ? ant_bpm : 0; }
static int ant_speed10(void)
{
    if (!radio_on) return -1;
    if (spd_state == 2 && rox_millis() - spd_t_last < 5000) return (int)spd_shown(&spd, rox_millis(), WHEEL_MM);
    return antcp_speed10(WHEEL_MM);                      /* czujnik predkosc+kadencja jako zapas */
}
/* Zrodlo wartosci wg ustawienia czujnika (czujnik.c): ant / ble / auto (ANT+ ma pierwszenstwo). -1 = brak. */
static int by_mode(int s, int ant, int ble)
{
    switch (czj_pick(czj_mode(s), ant >= 0, ble >= 0)) {
    case CZJS_ANT: return ant;
    case CZJS_BLE: return ble;
    default: return -1;
    }
}
/* na czas wgrywania krotki odstep polaczenia z telefonem/PC (7,5-15 ms), potem z powrotem 30-45 ms */
void radio_tel_szybko(bool szybko)
{
    if (!radio_on || tel_conn == BLE_CONN_HANDLE_INVALID) return;
    ble_gap_conn_params_t p = { .min_conn_interval = szybko ? 6 : 24, .max_conn_interval = szybko ? 12 : 36,
                                .slave_latency = 0, .conn_sup_timeout = 400 };
    sd_ble_gap_conn_param_update(tel_conn, &p);
}

int radio_speed10(void) { return radio_on ? by_mode(CZJ_PREDKOSC, ant_speed10(), blec_speed10(WHEEL_MM)) : -1; }
/* predkosc kola co 0,01 km/h do pomiaru obwodu. Gotowa z SPD70W liczona z 10 x wiekszym obwodem, z innych czujnikow tylko co 0,1 */
int radio_speed100(void)
{
    if (radio_on && radio_speed_wlasny()) return blec_speed10(WHEEL_MM * 10u);
    int v = radio_speed10();
    return v < 0 ? -1 : v * 10;
}
/* predkosc z radio_speed10 idzie z BLE i jest gotowa z czujnika (0xFF70) */
bool radio_speed_wlasny(void) { return radio_on && blec_speed_wlasny() && czj_pick(czj_mode(CZJ_PREDKOSC), ant_speed10() >= 0, true) == CZJS_BLE; }
int radio_cadence(void) { return radio_on ? by_mode(CZJ_KADENCJA, antcp_cadence(), blec_cadence()) : -1; }
int radio_balans(void) { return radio_on ? by_mode(CZJ_MOC, antcp_balans(), blec_balans()) : -1; }
int radio_power(void) { return radio_on ? by_mode(CZJ_MOC, antcp_power(), blec_power()) : -1; }
int radio_pcal_start(void) { return radio_on ? antcp_pcal_start() : -1; }
void radio_pcal_later(void) { if (radio_on) antcp_pcal_later(); }
void radio_pcal_ack(void) { if (radio_on) antcp_pcal_ack(); }
int radio_pcal_state(void) { return radio_on ? antcp_pcal_state() : -1; }
int radio_pcal_reason(void) { return radio_on ? antcp_pcal_reason() : 0; }
int radio_pcal_blocked(void) { return radio_on ? antcp_pcal_blocked() : 1; }
unsigned radio_pcal_advice(void) { return radio_on ? antcp_pcal_advice() : 0; }
unsigned radio_pcal_warn(void) { return radio_on ? antcp_pcal_warn() : 0; }
int radio_pcal_still_ms(void) { return radio_on ? antcp_pcal_still_ms() : 0; }
bool radio_pcal_offset(int *off) { return radio_on && antcp_pcal_offset(off); }
int radio_pcal_cmd(char *b, int n, const char *cmd, int arg)
{
    if (!radio_on) return snprintf(b, (size_t)n, "radio wylaczone (rox hr start)\n");
    return antcp_pcal_cmd(b, n, cmd, arg);
}
uint16_t radio_hr(void)
{
    if (!radio_on) return 0;
    int v = by_mode(CZJ_TETNO, ant_hr() ? (int)ant_hr() : -1, blec_hr());
    return v > 0 ? (uint16_t)v : 0;
}

int radio_zrodla(char *b, int n);

/* Skad idzie wartosc czujnika teraz (do "hr stan"): ant / ble / brak */
static const char *src_name(int s)
{
    if (s == CZJ_PILOT) {                  /* pilot: zrodlo = radio, z ktorego jest polaczony pilot */
        czj_info_t i;
        return radio_czujnik_info(s, &i) ? (i.src == CZJS_ANT ? "ant" : "ble") : "brak";
    }
    int a = s == CZJ_TETNO ? (ant_hr() ? 1 : -1) : s == CZJ_PREDKOSC ? ant_speed10() : s == CZJ_KADENCJA ? antcp_cadence() : antcp_power();
    int b = s == CZJ_TETNO ? blec_hr() : s == CZJ_PREDKOSC ? blec_speed10(WHEEL_MM) : s == CZJ_KADENCJA ? blec_cadence() : blec_power();
    switch (czj_pick(czj_mode(s), a >= 0, b >= 0)) {
    case CZJS_ANT: return "ant";
    case CZJS_BLE: return "ble";
    default: return "brak";
    }
}

int radio_status(char *b, int n)
{
    static const char *st[] = {"wylaczone", "szuka", "laczy", "odkrywa", "odbiera"};
    char hr_name[20]; int8_t hr_rssi; uint8_t ha[6]; uint32_t hr_count;
    uint32_t adv_seen = blec_hr_info(hr_name, &hr_rssi, ha, &hr_count);
    int hb = blec_hr();
    int k = snprintf(b, (size_t)n,
                    "radio=%d ble=%s tetno_ble=%u odczyty=%lu reklamy=%lu opaska=%s rssi=%d adres=%02X:%02X:%02X:%02X:%02X:%02X\n"
                    "ant=%s tetno_ant=%u odczyty_ant=%lu nr_urzadzenia=%u\n"
                    "predkosc=%s kmh=%d.%d odczyty_spd=%lu nr_czujnika=%u obroty=%lu dystans_m=%lu\n"
                    "telefon=%s polaczen=%lu komend=%lu\n"
                    "blad=0x%lX linia=%lu ram_potrzebny=0x%08lX\n",
                    radio_on, st[blec_hr_state()], hb > 0 ? (unsigned)hb : 0u, (unsigned long)hr_count, (unsigned long)adv_seen, hr_name, hr_rssi,
                    ha[5], ha[4], ha[3], ha[2], ha[1], ha[0],
                    ant_state == 2 ? "odbiera" : ant_state == 1 ? "szuka" : "wylaczone", ant_hr(),
                    (unsigned long)ant_count, ant_dev,
                    spd_state == 2 ? "odbiera" : spd_state == 1 ? "szuka" : "wylaczone", spd.kmh10 / 10, spd.kmh10 % 10,
                    (unsigned long)spd_count, spd_dev, (unsigned long)spd.total,
                    (unsigned long)(spd.total * WHEEL_MM / 1000u),
                    tel_conn != BLE_CONN_HANDLE_INVALID ? "polaczony" : radio_on ? "reklama" : "wylaczone",
                    (unsigned long)tel_n_conn, (unsigned long)tel_n_cmd,
                    (unsigned long)last_err, (unsigned long)last_err_line, (unsigned long)ram_need);
    if (k > n - 1) k = n - 1;
    if (k > 0 && k < n) { k += antcp_status(b + k, n - k, WHEEL_MM); if (k > n - 1) k = n - 1; }
    if (radio_on && k < n) { k += radio_czujniki(b + k, n - k); if (k > n - 1) k = n - 1; }
    if (radio_on && k < n) { k += blec_status(b + k, n - k); if (k > n - 1) k = n - 1; }
    return k;
}

/* Wybor radia na czujnik: tryb i zrodlo, z ktorego idzie wartosc w tej chwili ("czujnik" bez argumentow, "hr stan") */
int radio_zrodla(char *b, int n)
{
    int k = snprintf(b, (size_t)n, "zrodla:");
    for (int s = 0; s < CZJ_N && k < n; s++)
        k += snprintf(b + k, (size_t)(n - k), " %s=%s/%s", czj_name(s), czj_mode_name(czj_mode(s)), src_name(s));
    if (k < n) k += snprintf(b + k, (size_t)(n - k), "\n");
    return k < n ? k : n - 1;
}

/* Stan jednego czujnika: skad idzie (ant/ble/brak), numer ANT+ albo adres BLE, bateria. Dla ekranu "Czujniki" i polecenia "czujniki". */
bool radio_czujnik_info(int s, czj_info_t *i)
{
    memset(i, 0, sizeof *i);
    bat_init(&i->bat);
    i->mode = (uint8_t)czj_mode(s);
    if (!radio_on || s < 0 || s >= CZJ_N) return false;
    uint16_t dev = 0; const bat_t *ab = 0; bool a = false;
    if (s == CZJ_TETNO) { a = ant_hr() > 0; dev = ant_dev; ab = &bat_hr_a; }
    else if (s == CZJ_PREDKOSC && spd_state == 2 && rox_millis() - spd_t_last < 5000) { a = true; dev = spd_dev; ab = &bat_spd_a; }
    else if (s == CZJ_PILOT) { a = pil_state == 1 && actl_zywy(&pil_a, rox_millis()); dev = pil_a.serial; ab = &bat_pil_a; }   /* ANT+ Controls: nr = numer seryjny pilota z strony 0x49 */
    else a = antcp_info(s, &dev, &ab) != 0;
    uint8_t ba[6]; const char *bn = 0; const bat_t *bb = 0;
    bool b = blec_sensor(s, ba, &bn, &bb);
    switch (czj_pick(czj_mode(s), a, b)) {
    case CZJS_ANT: i->src = CZJS_ANT; i->dev = dev; i->bat = *ab; break;
    case CZJS_BLE: i->src = CZJS_BLE; memcpy(i->addr, ba, 6); strncpy(i->name, bn, sizeof i->name - 1); i->bat = *bb; break;
    default: return false;
    }
    return true;
}

/* tekst jednego czujnika do konsoli */
static int czj_line(char *b, int n, int s)
{
    czj_info_t i;
    bool ok = radio_czujnik_info(s, &i);
    int k = snprintf(b, (size_t)n, "%s: ", czj_name(s));
    if (!ok) return k + snprintf(b + k, (size_t)(n - k), "brak (tryb %s)\n", czj_mode_name(i.mode));
    if (i.src == CZJS_ANT) k += snprintf(b + k, (size_t)(n - k), "ant nr %u", i.dev);
    else { char as[18]; czj_fmt_addr(i.addr, as); k += snprintf(b + k, (size_t)(n - k), "ble %s \"%s\"", as, i.name); }
    k += snprintf(b + k, (size_t)(n - k), " (tryb %s) bateria: ", czj_mode_name(i.mode));
    if (!i.bat.known) k += snprintf(b + k, (size_t)(n - k), "nieznana\n");
    else {
        if (i.bat.pct >= 0) k += snprintf(b + k, (size_t)(n - k), "%d%% ", i.bat.pct);
        k += snprintf(b + k, (size_t)(n - k), "%s", bat_status_name(i.bat.status));
        if (i.bat.mv) k += snprintf(b + k, (size_t)(n - k), " %u.%02uV", i.bat.mv / 1000u, (i.bat.mv % 1000u) / 10u);
        k += snprintf(b + k, (size_t)(n - k), " (%lu s temu)\n", (unsigned long)(bat_age_ms(&i.bat, rox_millis()) / 1000u));
    }
    return k < n ? k : n - 1;
}

/* polecenie "czujniki": jedna linia na czujnik */
int radio_czujniki(char *b, int n)
{
    int k = 0;
    for (int s = 0; s < CZJ_N && k < n - 1; s++) k += czj_line(b + k, n - k, s);
    if (k < n - 1) k += radio_pilot_status(b + k, n - k);
    return k < n ? k : n - 1;
}

bool radio_bat_warn(void)
{
    czj_info_t i;
    for (int s = 0; s < CZJ_N; s++) if (radio_czujnik_info(s, &i) && bat_warn(&i.bat)) return true;
    return false;
}

/* czujnik <tetno|predkosc|kadencja|moc|pilot> <ant|ble|auto>; bez argumentow: lista */
int radio_czujnik_cmd(char *b, int n, int argc, char **argv)
{
    if (argc >= 2) {
        int s = czj_find(argv[0]), m = czj_mode_find(argv[1]);
        if (s < 0 || m < 0) return snprintf(b, (size_t)n, "BLAD: czujnik <tetno|predkosc|kadencja|moc|pilot> <ant|ble|auto>\n");
        czj_mode_set(s, m);
    }
    if (!radio_on) {
        int k = snprintf(b, (size_t)n, "radio wylaczone (rox hr start); ustawienia:");
        for (int s = 0; s < CZJ_N && k < n; s++) k += snprintf(b + k, (size_t)(n - k), " %s=%s", czj_name(s), czj_mode_name(czj_mode(s)));
        if (k < n) k += snprintf(b + k, (size_t)(n - k), "\n");
        return k < n ? k : n - 1;
    }
    return radio_zrodla(b, n);
}

int radio_ble_cmd(char *b, int n, int argc, char **argv)
{
    if (!radio_on) return snprintf(b, (size_t)n, "radio wylaczone (rox hr start)\n");
    return blec_cmd(b, n, argc, argv);
}

/* Wypisuje dziennik stron predkosci: ms_odbioru czas_obrotu(1/1024 s) obroty pokazana(km/h x10) bajt0 */
int radio_spd_log(char *b, int n, int i)
{
    uint32_t have = spd_log_cnt < SPD_LOG_N ? spd_log_cnt : SPD_LOG_N;
    if ((uint32_t)i >= have) return 0;
    const spd_log_t *L = &spd_log[(spd_log_w + SPD_LOG_N - have + (uint32_t)i) % SPD_LOG_N];
    return snprintf(b, (size_t)n, "%lu %u %u %u %02X\n", (unsigned long)L->ms, L->t, L->n, L->shown, L->rx);
}
uint32_t radio_ant_fails(void) { return ant_fail_cnt; }

/* Wybor czujnika predkosci (np. symulator w sondzie nRF), 0 = dowolny. */
void radio_spd_select(uint16_t dev)
{
    spd_filter = dev;
    if (radio_on && sd_ant_channel_close(SPD_CH) == NRF_SUCCESS) spd_reopen = true;
}
void radio_spd_log_clear(void) { spd_log_cnt = 0; spd_log_w = 0; ant_fail_cnt = 0; }

/* Pilot Remote One: zdarzenie jako przycisk nav.h; false = kolejka pusta (albo radio wylaczone) */
bool radio_pilot_pop(int *key, bool *dlugi) { return radio_on && blec_pilot_pop(key, dlugi); }
/* Linia pilota (rox stan, rox czujniki): tryb, radio z ktorego pilot jest teraz, radio ostatniego zdarzenia, czesc BLE i czesc ANT.
 * ant: kanal = stan kanalu mastera, nr_licznika = numer urzadzenia kanalu (z tym numerem pilot parowal), nr_pilota = numer seryjny
 * pilota z ostatniej strony 0x49 (0 = nie bylo), polecenia = przyjete strony 0x49, powt = odrzucone powtorzenia acknowledged. */
int radio_pilot_status(char *b, int n)
{
    if (!radio_on) return snprintf(b, (size_t)n, "pilot: radio wylaczone\n");
    czj_info_t i;
    bool ok = radio_czujnik_info(CZJ_PILOT, &i);
    static const char *const zr[] = {"brak", "ble", "ant"};
    int k = snprintf(b, (size_t)n, "pilot: tryb=%s radio=%s ostatnie=%s | ", czj_mode_name(czj_mode(CZJ_PILOT)),
                     ok ? (i.src == CZJS_ANT ? "ant" : "ble") : "brak", zr[g_pilot.zrodlo < 3 ? g_pilot.zrodlo : 0]);
    if (k < n) k += blec_pilot_status(b + k, n - k);
    if (k < n) k += snprintf(b + k, (size_t)(n - k), " | ant=%s nr_licznika=%u nr_pilota=%u polecenia=%lu zdarzenia=%lu powt=%lu nieobsl=%lu zle=%lu tx=%lu txerr=%lu",
                             pil_state == 1 ? "nadaje" : pil_state == 2 ? "zamyka" : "wylaczony", pil_a.dev, pil_a.have ? pil_a.serial : 0u,
                             (unsigned long)pil_a.ramki, (unsigned long)pil_a.zdarzenia, (unsigned long)pil_a.powt,
                             (unsigned long)pil_a.nieobsl, (unsigned long)pil_a.zle, (unsigned long)pil_tx, (unsigned long)pil_tx_err);
    if (k < n && pil_a.have)
        k += snprintf(b + k, (size_t)(n - k), " ostatnie_polecenie=%s/%u nr=%u", actl_cmd_name(pil_a.cmd), pil_a.cmd, pil_a.sek);
    if (k < n && pil_err) k += snprintf(b + k, (size_t)(n - k), " blad_otwarcia=0x%lX", (unsigned long)pil_err);
    if (k < n) k += snprintf(b + k, (size_t)(n - k), "\n");
    return k < n ? k : n - 1;
}

void radio_ble_enable(bool on)
{
    blec_enable(on);
}
bool radio_ble_wyl(void) { return blec_wyl(); }
