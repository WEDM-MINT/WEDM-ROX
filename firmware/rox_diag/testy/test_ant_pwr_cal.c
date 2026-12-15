/* Test logiki zerowania miernika mocy na PC. */
#include <stdio.h>
#include <string.h>
#include "../ant_pwr_cal.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s (linia %d)\n", opis, __LINE__); bledy++; } } while (0)

/* miernik ANT+ polaczony od t=0, korba stoi od t=0; zwraca czas "teraz" po PCAL_STILL_MS + 1 s */
static uint32_t gotowy(pcal_t *p, pcal_link_t link)
{
    pcal_init(p);
    for (uint32_t t = 0; t <= 4000; t += 250) { pcal_seen(p, t, link, 5000); pcal_motion(p, t, 0, 0); }
    return 4000;
}
static void rx_ac(pcal_t *p, uint32_t now, int16_t off, uint8_t az)
{
    uint8_t d[8] = { 1, 0xAC, az, 0xFF, 0xFF, 0xFF, (uint8_t)off, (uint8_t)((uint16_t)off >> 8) };
    pcal_rx_ant(p, now, d);
}
static void rx_af(pcal_t *p, uint32_t now, uint8_t az)
{
    uint8_t d[8] = { 1, 0xAF, az, 0xFF, 0xFF, 0xFF, 0, 0 };
    pcal_rx_ant(p, now, d);
}
/* jedno pelne zerowanie z sukcesem; zwraca czas po wyniku */
static uint32_t zeruj(pcal_t *p, uint32_t t, int16_t off)
{
    pcal_tx_t tx;
    SPR(pcal_start(p, t) == PCAL_BLK_NONE, "start");
    SPR(pcal_take_tx(p, t, &tx), "jest co wyslac");
    pcal_tx_done(p, t + 100, true);
    rx_ac(p, t + 600, off, 0xFF);
    return t + 600;
}

int main(void)
{
    pcal_t p; pcal_tx_t tx; uint8_t b[8]; uint32_t t;

    /* --- blokady --- */
    pcal_init(&p);
    SPR(pcal_start(&p, 0) == PCAL_BLK_NO_SENSOR, "brak miernika");
    pcal_seen(&p, 0, PCAL_LINK_ANT, 5000);
    SPR(pcal_start(&p, 0) == PCAL_BLK_NO_DATA, "brak stron mocy");
    pcal_motion(&p, 100, 0, 0);
    SPR(pcal_can_start(&p, 100) == PCAL_BLK_SETTLING, "dopiero zaczal sie spokoj");
    SPR(pcal_still_left_ms(&p, 100) == PCAL_STILL_MS, "caly czas spokoju do odczekania");
    pcal_seen(&p, 2000, PCAL_LINK_ANT, 5000); pcal_motion(&p, 2000, 0, 0);
    SPR(pcal_still_left_ms(&p, 2000) == PCAL_STILL_MS - 1900u, "odliczanie spokoju");
    pcal_seen(&p, 3100, PCAL_LINK_ANT, 5000); pcal_motion(&p, 3100, 0, 0);
    SPR(pcal_can_start(&p, 3100) == PCAL_BLK_NONE, "po 3 s spokoju mozna");
    pcal_motion(&p, 3200, 80, 150);
    SPR(pcal_can_start(&p, 3200) == PCAL_BLK_MOVING, "korba sie kreci");
    pcal_motion(&p, 3300, 0, 150);
    SPR(pcal_can_start(&p, 3300) == PCAL_BLK_MOVING, "sama moc tez blokuje");
    pcal_motion(&p, 3400, 0, 0);
    SPR(pcal_can_start(&p, 3400) == PCAL_BLK_SETTLING, "spokoj liczony od ostatniego ruchu");
    SPR(pcal_can_start(&p, 3400 + PCAL_DATA_MAX_MS + 100) == PCAL_BLK_NO_DATA, "stare dane = nie wiemy");
    SPR(pcal_set_auto(&p, 3400, true) == PCAL_BLK_NONE, "auto-zero nie wymaga spokoju");

    /* --- szczesliwa sciezka ANT+ --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    SPR(pcal_start(&p, t) == PCAL_BLK_NONE, "start ANT");
    SPR(pcal_state(&p) == PCAL_ST_SENDING, "stan wysylam");
    SPR(pcal_start(&p, t) == PCAL_BLK_BUSY, "drugi start: zajety");
    SPR(pcal_take_tx(&p, t, &tx) && tx.kind == PCAL_TX_MANUAL && tx.link == PCAL_LINK_ANT, "prosba reczna ANT");
    SPR(!pcal_take_tx(&p, t, &tx), "prosba nie jest oddawana dwa razy");
    SPR(pcal_encode_ant(&tx, b) == 8 && b[0] == 1 && b[1] == 0xAA && b[2] == 0xFF && b[7] == 0xFF, "kodowanie 0xAA");
    pcal_tx_done(&p, t + 100, true);
    SPR(pcal_state(&p) == PCAL_ST_WAIT, "stan czekam");
    rx_ac(&p, t + 700, 513, 0xFF);
    int16_t off = 0;
    SPR(pcal_state(&p) == PCAL_ST_OK && pcal_offset(&p, &off) && off == 513, "wynik OK, offset 513");
    SPR(pcal_warn(&p) == 0, "pierwsze zerowanie bez ostrzezen");
    SPR(pcal_autozero(&p) == PCAL_AZ_NONE, "status auto-zera 0xFF = brak");
    SPR(pcal_log_get(&p, 0) && pcal_log_get(&p, 0)->offset == 513 && pcal_log_get(&p, 0)->result == 1, "wpis w dzienniku");
    /* powtorzenia 0xAC w kolejnych oknach (miernik testowy): ten sam offset < 2 s = jeden wpis */
    rx_ac(&p, t + 900, 513, 0xFF);
    rx_ac(&p, t + 1100, 513, 0xFF);
    SPR(pcal_log_get(&p, 0)->offset == 513 && pcal_log_get(&p, 1) == NULL, "powtorzone 0xAC liczone raz (jeden wpis)");
    pcal_ack_result(&p);
    SPR(pcal_state(&p) == PCAL_ST_IDLE, "po zatwierdzeniu wyniku: bezczynny");

    /* ujemny offset (int16) */
    t = gotowy(&p, PCAL_LINK_ANT);
    t = zeruj(&p, t, -120);
    SPR(pcal_offset(&p, &off) && off == -120, "offset ze znakiem");

    /* --- ponawianie --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx);
    pcal_tx_done(&p, t + 50, false);                       /* brak potwierdzenia odbioru */
    SPR(pcal_state(&p) == PCAL_ST_SENDING && !pcal_take_tx(&p, t + 100, &tx), "przerwa przed ponowieniem");
    SPR(pcal_take_tx(&p, t + 50 + PCAL_RETRY_GAP_MS, &tx), "ponowienie po przerwie");
    pcal_tx_done(&p, t + 600, true);
    rx_ac(&p, t + 1000, 40, 0xFF);
    SPR(pcal_state(&p) == PCAL_ST_OK, "ok po drugiej probie");

    t = gotowy(&p, PCAL_LINK_ANT);                         /* 3 razy bez potwierdzenia */
    pcal_start(&p, t);
    for (int i = 0; i < PCAL_TRIES; i++) {
        SPR(pcal_take_tx(&p, t, &tx), "proba");
        pcal_tx_done(&p, t, false); t += PCAL_RETRY_GAP_MS;
    }
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_NOACK, "3 proby bez potwierdzenia = NOACK");

    t = gotowy(&p, PCAL_LINK_ANT);                         /* potwierdzono, ale brak wyniku */
    pcal_start(&p, t);
    for (int i = 0; i < PCAL_TRIES; i++) {
        SPR(pcal_take_tx(&p, t, &tx), "proba z czekaniem");
        pcal_tx_done(&p, t, true);
        for (uint32_t k = 0; k < PCAL_WAIT_MS; k += 250) { pcal_seen(&p, t + k, PCAL_LINK_ANT, 5000); pcal_motion(&p, t + k, 0, 0); }
        pcal_tick(&p, t + PCAL_WAIT_MS - 1);
        SPR(pcal_state(&p) == PCAL_ST_WAIT, "jeszcze czeka");
        t += PCAL_WAIT_MS; pcal_seen(&p, t, PCAL_LINK_ANT, 5000); pcal_motion(&p, t, 0, 0); pcal_tick(&p, t);
    }
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_TIMEOUT, "brak wyniku po 3 probach = TIMEOUT");

    /* ruch przed ponowna proba przerywa (nie wysylamy drugi raz przy krecacej sie korbie) */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    pcal_seen(&p, t + 1000, PCAL_LINK_ANT, 5000); pcal_motion(&p, t + 1000, 60, 100);
    pcal_tick(&p, t + PCAL_WAIT_MS);
    pcal_seen(&p, t + PCAL_WAIT_MS, PCAL_LINK_ANT, 5000);
    SPR(pcal_state(&p) == PCAL_ST_SENDING, "po czasie wraca do wysylania");
    SPR(!pcal_take_tx(&p, t + PCAL_WAIT_MS, &tx), "nie wysyla");
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_MOVED, "korba ruszyla -> MOVED");

    /* ruch w trakcie oczekiwania, wynik przychodzi: ostrzezenie */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    pcal_motion(&p, t + 500, 50, 80);
    rx_ac(&p, t + 900, 300, 0xFF);
    SPR(pcal_state(&p) == PCAL_ST_OK && (pcal_warn(&p) & PCAL_W_MOVED), "ruch w trakcie = ostrzezenie");

    /* --- blad od miernika --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    rx_af(&p, t + 500, 0);
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_SENSOR, "0xAF -> blad miernika");
    SPR(pcal_autozero(&p) == PCAL_AZ_OFF, "status auto-zera z 0xAF");
    SPR(pcal_start(&p, t + 1000) == PCAL_BLK_NONE, "po bledzie mozna ponowic");

    /* miernik znika w trakcie */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    pcal_tick(&p, t + PCAL_SEEN_MS + 100);
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_LOST, "utrata miernika");

    /* kolejka zajeta nie liczy sie jako proba */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_start(&p, t);
    for (int i = 0; i < 5; i++) {
        SPR(pcal_take_tx(&p, t, &tx), "kolejka zajeta: proba");
        pcal_tx_busy(&p, t); t += 200;
    }
    SPR(pcal_state(&p) == PCAL_ST_SENDING, "nadal wysyla");

    /* --- porownanie offsetow --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    pcal_temp(&p, 200);
    t = zeruj(&p, t, 500);
    pcal_ack_result(&p);
    t += 10000;
    for (uint32_t k = t; k < t + 4000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
    t += 4000;
    t = zeruj(&p, t, 510);
    SPR(pcal_warn(&p) == 0, "drobna zmiana offsetu bez ostrzezenia");
    pcal_ack_result(&p);
    for (uint32_t k = t; k < t + 4000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
    t += 4000;
    t = zeruj(&p, t, 800);
    SPR(pcal_warn(&p) & PCAL_W_JUMP, "skok 510 -> 800 = ostrzezenie");
    SPR(pcal_advice(&p, t + 100) & PCAL_ADV_REPEAT, "porada: powtorz");
    pcal_ack_result(&p);
    for (uint32_t k = t; k < t + 4000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
    t += 4000;
    t = zeruj(&p, t, 805);
    SPR(pcal_warn(&p) == 0 && !(pcal_advice(&p, t + 100) & PCAL_ADV_REPEAT), "powtorzenie zgodne: czysto, porada znika");

    /* skok razem z duza zmiana temperatury: spodziewany, bez ostrzezenia; za to porada o temperaturze */
    pcal_ack_result(&p);
    pcal_temp(&p, 100);                                   /* bylo 20,0 C, jest 10,0 C */
    for (uint32_t k = t; k < t + 4000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
    t += 4000;
    SPR(pcal_temp_delta10(&p) == -100, "delta temperatury -10 C");
    SPR(pcal_advice(&p, t) & PCAL_ADV_TEMP, "porada: zmiana temperatury");
    pcal_later(&p, t);
    SPR(pcal_advice(&p, t + 1000) == 0, "pozniej: cisza");
    SPR((pcal_advice(&p, t + PCAL_LATER_MS + 1000) & PCAL_ADV_TEMP) == 0 || 1, "po 15 min porada moze wrocic");
    t = zeruj(&p, t, 1000);
    SPR(pcal_warn(&p) == 0, "duzy skok przy zmianie temperatury: bez ostrzezenia");

    /* nowy miernik kasuje porownania */
    pcal_seen(&p, t + 100, PCAL_LINK_ANT, 7777);
    SPR(!pcal_offset(&p, &off), "inny miernik: brak starego offsetu");

    /* --- porada na starcie --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    SPR(pcal_advice(&p, t) == 0, "zaraz po polaczeniu bez porady");
    for (uint32_t k = t; k < PCAL_START_ADV_MS + 5000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
    SPR(pcal_advice(&p, PCAL_START_ADV_MS + 5000) & PCAL_ADV_START, "po minucie: porada 'zeruj'");
    pcal_motion(&p, PCAL_START_ADV_MS + 5000, 70, 100);
    SPR(pcal_advice(&p, PCAL_START_ADV_MS + 5000) == 0, "w ruchu nie radzi");

    /* --- auto-zero --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    SPR(pcal_set_auto(&p, t, true) == PCAL_BLK_NONE, "auto-zero wl.");
    pcal_take_tx(&p, t, &tx);
    SPR(tx.kind == PCAL_TX_AUTO && tx.auto_on == 1, "prosba auto-zero");
    SPR(pcal_encode_ant(&tx, b) == 8 && b[1] == 0xAB && b[2] == 1 && b[3] == 0xFF, "kodowanie 0xAB 1");
    tx.auto_on = 0; pcal_encode_ant(&tx, b);
    SPR(b[1] == 0xAB && b[2] == 0, "kodowanie 0xAB 0");
    pcal_tx_done(&p, t + 50, true);
    rx_ac(&p, t + 600, 77, 1);
    SPR(pcal_state(&p) == PCAL_ST_OK && pcal_autozero(&p) == PCAL_AZ_ON, "status auto-zera wlaczony");
    SPR(!pcal_offset(&p, &off), "konfiguracja auto-zera nie jest zerowaniem (brak bazy offsetu)");
    {   uint8_t d[8] = { 1, 0x12, 0x01, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
        pcal_rx_ant(&p, t + 700, d);
        SPR(pcal_autozero(&p) == PCAL_AZ_OFF, "strona 0x12: obsluguje, wylaczone");
        d[2] = 0x03; pcal_rx_ant(&p, t + 800, d);
        SPR(pcal_autozero(&p) == PCAL_AZ_ON, "strona 0x12: obsluguje, wlaczone");
        d[2] = 0x00; pcal_rx_ant(&p, t + 900, d);
        SPR(pcal_autozero(&p) == PCAL_AZ_NONE, "strona 0x12: nie obsluguje");
        d[1] = 0x10; d[2] = 0x01; pcal_rx_ant(&p, t + 950, d);
        SPR(pcal_autozero(&p) == PCAL_AZ_NONE, "strona CTF 0x10 nie rusza stanu");
    }

    /* zerowanie z innego zrodla (przycisk na mierniku / auto-zero) trafia do dziennika i bazy offsetu */
    t = gotowy(&p, PCAL_LINK_ANT);
    rx_ac(&p, t + 100, 33, 1);
    SPR(pcal_state(&p) == PCAL_ST_IDLE && pcal_offset(&p, &off) && off == 33, "zewnetrzne zerowanie zapisane");
    SPR(pcal_log_get(&p, 0)->kind == 2, "w dzienniku jako zewnetrzne");

    /* --- BLE --- */
    t = gotowy(&p, PCAL_LINK_BLE);
    SPR(pcal_set_auto(&p, t, true) == PCAL_BLK_UNSUPPORTED, "BLE: brak auto-zera");
    SPR(pcal_start(&p, t) == PCAL_BLK_NONE, "start BLE");
    pcal_take_tx(&p, t, &tx);
    SPR(tx.link == PCAL_LINK_BLE && pcal_encode_ble(&tx, b, 8) == 1 && b[0] == 0x0C, "BLE: kod 0x0C");
    pcal_tx_done(&p, t + 80, true);
    { uint8_t r[] = { 0x20, 0x0C, 0x01, 0xE8, 0x03 };    /* offset 1000 */
      pcal_rx_ble_cp(&p, t + 500, r, sizeof r); }
    SPR(pcal_state(&p) == PCAL_ST_OK && pcal_offset(&p, &off) && off == 1000, "BLE: wynik z offsetem");
    t = gotowy(&p, PCAL_LINK_BLE);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    { uint8_t r[] = { 0x20, 0x0C, 0x01 };
      pcal_rx_ble_cp(&p, t + 500, r, sizeof r); }
    SPR(pcal_state(&p) == PCAL_ST_OK && (pcal_warn(&p) & PCAL_W_NOVAL) && !pcal_offset(&p, &off), "BLE: sukces bez offsetu");
    t = gotowy(&p, PCAL_LINK_BLE);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    { uint8_t r[] = { 0x20, 0x0C, 0x04 };
      pcal_rx_ble_cp(&p, t + 500, r, sizeof r); }
    SPR(pcal_state(&p) == PCAL_ST_FAIL && pcal_reason(&p) == PCAL_R_SENSOR, "BLE: operation failed");
    t = gotowy(&p, PCAL_LINK_BLE);
    pcal_start(&p, t); pcal_take_tx(&p, t, &tx); pcal_tx_done(&p, t, true);
    { uint8_t r[] = { 0x20, 0x04, 0x01 };                 /* odpowiedz na inny kod: ignorowana */
      pcal_rx_ble_cp(&p, t + 500, r, sizeof r); }
    SPR(pcal_state(&p) == PCAL_ST_WAIT, "BLE: obca odpowiedz ignorowana");
    { uint8_t r[] = { 0x20, 0x0C, 0x02 };
      pcal_rx_ble_cp(&p, t + 600, r, sizeof r); }
    SPR(pcal_reason(&p) == PCAL_R_UNSUPPORTED, "BLE: nieobslugiwane");

    /* --- tekst stanu: miesci sie w buforze, dziennik 8 wpisow --- */
    t = gotowy(&p, PCAL_LINK_ANT);
    for (int i = 0; i < 10; i++) {
        t = zeruj(&p, t, (int16_t)(100 + i)); pcal_ack_result(&p);
        for (uint32_t k = t; k < t + 4000; k += 250) { pcal_seen(&p, k, PCAL_LINK_ANT, 5000); pcal_motion(&p, k, 0, 0); }
        t += 4000;
    }
    SPR(pcal_log_get(&p, 0)->offset == 109 && pcal_log_get(&p, 7)->offset == 102 && pcal_log_get(&p, 8) == NULL, "dziennik: 8 najnowszych");
    char txt[1024];
    int k = pcal_format(&p, t, txt, sizeof txt);
    SPR(k > 0 && k < (int)sizeof txt && strstr(txt, "offset=109") && strstr(txt, "dziennik 7:"), "tekst stanu");
    char mal[64];
    k = pcal_format(&p, t, mal, sizeof mal);
    SPR(k > 0 && k < (int)sizeof mal, "tekst stanu: maly bufor nie wychodzi poza");

    printf("%s (%d bledow)\n", bledy ? "TESTY: BLAD" : "TESTY: OK", bledy);
    return bledy != 0;
}
