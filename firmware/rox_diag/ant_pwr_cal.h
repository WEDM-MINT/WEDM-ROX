/* ant_pwr_cal.h - zerowanie (kalibracja offsetu) miernika mocy. Czysta logika bez sprzetu i bez
 * rejestrow, testowana na PC (testy/test_ant_pwr_cal.c).
 *
 * Wspolna dla dwoch transportow (kazde urzadzenie przez ANT+ albo BLE):
 *  - ANT+: strona 0x01, 0xAA (reczne zerowanie), 0xAB (auto-zero 0/1), odpowiedzi 0xAC / 0xAF, strona 0x12 (obsluga auto-zera)
 *  - BLE: Cycling Power Control Point 0x2A66, kod 0x0C "Start Offset Compensation", odpowiedz 0x20 0x0C wynik [offset]
 * Logika (warunki, ostrzezenia, ponawianie, dziennik) jest jedna; transport tylko koduje wiadomosc
 * (pcal_encode_*) i oddaje wyniki (pcal_rx_*, pcal_tx_done). Opis i uzasadnienie.
 *
 * Zasada pracy: czas podaje wolajacy (ms, zawijanie 32 bit jest bezpieczne), tu nie ma zegara ani zapisu do flash.
 * Wazne: miernik stosuje nowy offset od razu (ANT+ nie ma "cofnij"), wiec blokady dzialaja PRZED wyslaniem,
 * a ostrzezenia po fakcie tylko radza powtorzyc. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define PCAL_STILL_MS      3000u    /* korba ma stac tyle ms (brak kadencji i mocy), zanim wolno zerowac */
#define PCAL_DATA_MAX_MS   2000u    /* dane miernika starsze niz to = nie wiemy, czy korba stoi */
#define PCAL_SEEN_MS       5000u    /* brak wiadomosci tak dlugo = miernik rozlaczony */
#define PCAL_WAIT_MS       5000u    /* czekanie na wynik po wyslaniu (jak display w SDK Nordic: 5 s) */
#define PCAL_TRIES         3        /* ile razy wysylamy prosbe */
#define PCAL_RETRY_GAP_MS  500u     /* przerwa po nieudanym wyslaniu */
#define PCAL_TOTAL_MS      20000u   /* calosc zerowania nie trwa dluzej */
#define PCAL_START_ADV_MS  60000u   /* porada "zeruj" na starcie dopiero po tylu ms od polaczenia miernika */
#define PCAL_LATER_MS      900000u  /* "pozniej" = 15 min bez porad */
#define PCAL_TEMP_ADV10    80       /* zmiana temperatury (x0,1 C) od ostatniego zerowania, od ktorej radzimy powtorzyc */
#define PCAL_JUMP_MIN      30       /* skok offsetu ponizej tylu jednostek nie jest ostrzezeniem */
#define PCAL_JUMP_PCT      25       /* ...a powyzej: wiecej niz tyle % poprzedniego offsetu */
#define PCAL_NO_TEMP       INT16_MIN
#define PCAL_LOG_N         8

typedef enum { PCAL_LINK_NONE = 0, PCAL_LINK_ANT = 1, PCAL_LINK_BLE = 2 } pcal_link_t;

typedef enum {                      /* stan zerowania; wynik zostaje do pcal_ack_result() albo nastepnego startu */
    PCAL_ST_IDLE = 0,               /* nic sie nie dzieje */
    PCAL_ST_SENDING,                /* trzeba (ponownie) wyslac prosbe */
    PCAL_ST_WAIT,                   /* wyslane, czekamy na wynik z miernika */
    PCAL_ST_OK,                     /* miernik potwierdzil, jest offset */
    PCAL_ST_FAIL                    /* niepowodzenie, powod w pcal_reason() */
} pcal_state_t;

typedef enum {                      /* dlaczego nie mozna zerowac teraz (0 = mozna) */
    PCAL_BLK_NONE = 0,
    PCAL_BLK_NO_SENSOR,             /* brak polaczonego miernika mocy */
    PCAL_BLK_NO_DATA,               /* miernik nie przysyla stron mocy - nie wiemy, czy korba stoi */
    PCAL_BLK_MOVING,                /* korba sie kreci albo jest moc */
    PCAL_BLK_SETTLING,              /* korba stanela, ale jeszcze nie PCAL_STILL_MS */
    PCAL_BLK_BUSY,                  /* poprzednie zerowanie trwa */
    PCAL_BLK_UNSUPPORTED            /* ta operacja nie istnieje w tym transporcie (np. auto-zero po BLE) */
} pcal_blk_t;

typedef enum {                      /* powod niepowodzenia */
    PCAL_R_NONE = 0,
    PCAL_R_SENSOR,                  /* miernik odpowiedzial "blad" (ANT+ 0xAF / BLE operation failed) */
    PCAL_R_NOACK,                   /* miernik nie potwierdzil odbioru prosby (3 proby) */
    PCAL_R_TIMEOUT,                 /* prosba dotarla, ale brak wyniku w czasie */
    PCAL_R_LOST,                    /* miernik zniknal w trakcie */
    PCAL_R_MOVED,                   /* korba ruszyla przed ponowna proba */
    PCAL_R_UNSUPPORTED              /* miernik nie obsluguje tej operacji (BLE: kod 2 / 3) */
} pcal_reason_t;

#define PCAL_W_JUMP   0x01u         /* offset zmienil sie bardziej niz zwykle (bez zmiany temperatury): zla pozycja korby / noga na pedale? */
#define PCAL_W_MOVED  0x02u         /* korba ruszyla w trakcie zerowania - wynik watpliwy */
#define PCAL_W_NOVAL  0x04u         /* miernik nie podal offsetu (BLE bez parametru) - porownania pominiete */

#define PCAL_ADV_START  0x01u       /* nie zerowano od polaczenia miernika */
#define PCAL_ADV_TEMP   0x02u       /* temperatura zmienila sie o >= PCAL_TEMP_ADV10 od ostatniego zerowania */
#define PCAL_ADV_REPEAT 0x04u       /* ostatnie zerowanie z ostrzezeniem - powtorz */

#define PCAL_AZ_NONE   0xFF         /* miernik nie obsluguje auto-zera (albo nie wiemy) */
#define PCAL_AZ_OFF    0
#define PCAL_AZ_ON     1

typedef enum { PCAL_TX_MANUAL = 0, PCAL_TX_AUTO = 1 } pcal_tx_kind_t;
typedef struct { uint8_t kind; uint8_t link; uint8_t auto_on; } pcal_tx_t;

typedef struct {
    uint32_t ms;                    /* czas zakonczenia wpisu (z zegara wolajacego) */
    uint8_t kind;                   /* 0 reczne, 1 konfiguracja auto-zera, 2 zerowanie z innego zrodla (przycisk na mierniku, auto-zero) */
    uint8_t result;                 /* 1 ok, 0 niepowodzenie */
    uint8_t reason, warn, link, az;
    int16_t offset;                 /* 0 gdy brak */
    int16_t temp10;                 /* temperatura licznika x0,1 C albo PCAL_NO_TEMP */
} pcal_log_t;

typedef struct {
    /* miernik */
    bool connected; uint8_t link; uint16_t dev; bool have_dev;
    uint32_t t_seen, t_connect;
    uint8_t az;                     /* status auto-zera podany przez miernik */
    /* ruch korby */
    bool have_data, moving_now; uint32_t t_data, t_motion;
    /* temperatura licznika */
    int16_t temp10;
    /* zerowanie */
    uint8_t state, kind, auto_on, tries, reason;
    bool tx_out, moved;
    uint32_t t_start, t_tx, t_wait, t_next, t_result;
    /* ostatni udany zero (reczny lub z zewnatrz) */
    bool have_last; int16_t last_off; int16_t last_temp10; uint32_t t_last;
    bool zeroed_session;            /* od polaczenia tego miernika zerowano przynajmniej raz */
    bool res_val; int16_t res_off; uint8_t res_warn; /* wynik biezacego / ostatniego zerowania */
    uint32_t n_zero, n_fail;
    uint32_t later_until; bool later_set;
    /* dziennik */
    pcal_log_t log[PCAL_LOG_N]; uint8_t log_w, log_n;
} pcal_t;

void pcal_init(pcal_t *p);

/* --- dane z miernika (wolac przy kazdej odebranej wiadomosci kanalu mocy) --- */
/* "widzimy miernika": ustawia polaczenie; zmiana numeru (dev) = nowy miernik, kasuje porownania i sesje */
void pcal_seen(pcal_t *p, uint32_t now, pcal_link_t link, uint16_t dev);
/* kadencja (obr/min) i moc (W) z ostatniej strony mocy; wolac przy stronach mocy 0x10/0x11/0x12 (BLE: przy kazdym pomiarze) */
void pcal_motion(pcal_t *p, uint32_t now, int cad, int watts);
/* temperatura licznika x0,1 C (PCAL_NO_TEMP = brak); wolac np. raz na sekunde */
void pcal_temp(pcal_t *p, int16_t temp10);

/* --- polecenia z interfejsu --- */
pcal_blk_t pcal_can_start(const pcal_t *p, uint32_t now);          /* PCAL_BLK_NONE = mozna zerowac */
uint32_t pcal_still_left_ms(const pcal_t *p, uint32_t now);        /* ile ms do konca czasu spokoju korby (0 = juz) */
pcal_blk_t pcal_start(pcal_t *p, uint32_t now);                    /* reczne zerowanie; BLK_NONE = ruszylo */
pcal_blk_t pcal_set_auto(pcal_t *p, uint32_t now, bool on);        /* auto-zero 0/1 (tylko ANT+; bez warunku spokoju korby) */
void pcal_later(pcal_t *p, uint32_t now);                          /* "pozniej": 15 min bez porad */
void pcal_ack_result(pcal_t *p);                                   /* interfejs pokazal wynik: stan -> IDLE */

/* --- transport --- */
/* wolac co kilkaset ms i po zdarzeniach: czasy, ponowienia, utrata miernika */
void pcal_tick(pcal_t *p, uint32_t now);
/* true = transport ma teraz wyslac prosbe opisana w *tx (po wyslaniu: pcal_tx_done, a gdy kolejka zajeta: pcal_tx_busy) */
bool pcal_take_tx(pcal_t *p, uint32_t now, pcal_tx_t *tx);
void pcal_tx_done(pcal_t *p, uint32_t now, bool delivered);        /* ANT: EVENT_TRANSFER_TX_COMPLETE/FAILED; BLE: wynik zapisu GATT */
void pcal_tx_busy(pcal_t *p, uint32_t now);                        /* nie udalo sie nawet zakolejkowac - nie liczy sie jako proba */
size_t pcal_encode_ant(const pcal_tx_t *tx, uint8_t out[8]);       /* 8 bajtow strony 0x01 */
size_t pcal_encode_ble(const pcal_tx_t *tx, uint8_t *out, size_t n); /* bajty zapisu do 0x2A66 (0 = brak odpowiednika w BLE) */
void pcal_rx_ant(pcal_t *p, uint32_t now, const uint8_t d[8]);     /* strona 0x01 odebrana od miernika (d[0] == 1) */
void pcal_rx_ble_cp(pcal_t *p, uint32_t now, const uint8_t *d, size_t n); /* wskazanie z 0x2A66: 0x20 kod wynik [offset LE] */

/* --- odczyt stanu (dla ekranu i konsoli) --- */
pcal_state_t pcal_state(const pcal_t *p);
pcal_reason_t pcal_reason(const pcal_t *p);
bool pcal_offset(const pcal_t *p, int16_t *off);                   /* ostatni offset z miernika (z zerowania) */
unsigned pcal_warn(const pcal_t *p);                               /* PCAL_W_* ostatniego wyniku */
unsigned pcal_advice(const pcal_t *p, uint32_t now);               /* PCAL_ADV_* (0 = nic nie radz); tylko gdy mozna zerowac teraz */
int pcal_autozero(const pcal_t *p);                                /* PCAL_AZ_* */
int pcal_temp_delta10(const pcal_t *p);                            /* zmiana temp od ostatniego zerowania x0,1 C; INT16_MIN = nieznana */
const pcal_log_t *pcal_log_get(const pcal_t *p, unsigned i);       /* i = 0 najnowszy; NULL poza zakresem */
int pcal_format(const pcal_t *p, uint32_t now, char *b, int n);    /* tekst dla "moc stan" */
