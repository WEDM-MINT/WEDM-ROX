/* Test wyboru radia i tekstow BLE na PC. */
#include <stdio.h>
#include <string.h>
#include "../czujnik.h"

static int bledy;
#define SPR(w, opis) do { if (!(w)) { printf("BLAD: %s\n", opis); bledy++; } } while (0)

int main(void)
{
    SPR(czj_find("tetno") == CZJ_TETNO && czj_find("predkosc") == CZJ_PREDKOSC && czj_find("kadencja") == CZJ_KADENCJA && czj_find("moc") == CZJ_MOC, "nazwy czujnikow");
    SPR(czj_find("xx") == -1 && czj_find(NULL) == -1, "nieznany czujnik");
    SPR(czj_mode_find("auto") == CZJM_AUTO && czj_mode_find("ant") == CZJM_ANT && czj_mode_find("ble") == CZJM_BLE && czj_mode_find("") == -1, "tryby");
    SPR(czj_mode(CZJ_MOC) == CZJM_AUTO, "domyslnie auto");
    SPR(czj_mode(CZJ_PREDKOSC) == CZJM_AUTO, "predkosc od startu: auto (zwykly czujnik ANT+ albo BLE)");
    czj_mode_set(CZJ_MOC, CZJM_BLE);
    SPR(czj_mode(CZJ_MOC) == CZJM_BLE && czj_mode(CZJ_TETNO) == CZJM_AUTO, "zapis trybu dotyczy jednego czujnika");
    czj_mode_set(CZJ_MOC, 9); czj_mode_set(7, CZJM_ANT);
    SPR(czj_mode(CZJ_MOC) == CZJM_BLE, "zly tryb ignorowany");

    /* wybor zrodla */
    SPR(czj_pick(CZJM_AUTO, true, true) == CZJS_ANT, "auto: oba -> ANT+");
    SPR(czj_pick(CZJM_AUTO, false, true) == CZJS_BLE, "auto: tylko BLE");
    SPR(czj_pick(CZJM_AUTO, true, false) == CZJS_ANT, "auto: tylko ANT+");
    SPR(czj_pick(CZJM_AUTO, false, false) == CZJS_NONE, "auto: nic");
    SPR(czj_pick(CZJM_ANT, false, true) == CZJS_NONE, "ant: BLE ignorowane");
    SPR(czj_pick(CZJM_ANT, true, true) == CZJS_ANT, "ant");
    SPR(czj_pick(CZJM_BLE, true, false) == CZJS_NONE, "ble: ANT+ ignorowane");
    SPR(czj_pick(CZJM_BLE, true, true) == CZJS_BLE, "ble: oba -> BLE");
    SPR(czj_wants_ble(CZJM_BLE, true) && czj_wants_ble(CZJM_BLE, false), "ble: zawsze laczy");
    SPR(!czj_wants_ble(CZJM_ANT, false), "ant: nie laczy BLE");
    SPR(!czj_wants_ble(CZJM_AUTO, true) && czj_wants_ble(CZJM_AUTO, false), "auto: laczy BLE tylko bez ANT+");

    /* adres */
    uint8_t a[6]; char s[18];
    SPR(czj_parse_addr("AA:BB:CC:DD:EE:01", a) && a[0] == 0x01 && a[5] == 0xAA && a[2] == 0xDD, "adres, kolejnosc SoftDevice");
    SPR(czj_parse_addr("aa:bb:cc:dd:ee:ff", a) && a[0] == 0xFF, "male litery");
    czj_fmt_addr(a, s);
    SPR(!strcmp(s, "AA:BB:CC:DD:EE:FF"), "zapis adresu tam i z powrotem");
    SPR(!czj_parse_addr("AA:BB:CC:DD:EE", a) && !czj_parse_addr("AA-BB-CC-DD-EE-01", a) && !czj_parse_addr("AA:BB:CC:DD:EE:0G", a)
        && !czj_parse_addr("", a) && !czj_parse_addr(NULL, a) && !czj_parse_addr("AA:BB:CC:DD:EE:011", a), "zle adresy");

    /* reklama: flagi, lista uslug 16 bit (niepelna i pelna), nazwa */
    const uint8_t adv[] = {2, 0x01, 0x06, 5, 0x03, 0x16, 0x18, 0x0D, 0x18, 4, 0x09, 'H', 'R', 'M'};
    char nm[8] = "";
    unsigned m = adv_parse(adv, sizeof adv, nm, sizeof nm);
    SPR(m == (ADV_SVC_CSC | ADV_SVC_HR) && !strcmp(nm, "HRM"), "lista uslug i nazwa");
    const uint8_t adv2[] = {3, 0x02, 0x18, 0x18, 9, 0x08, 'P', 'o', 'w', 'e', 'r', 'M', 'e', 't'};
    m = adv_parse(adv2, sizeof adv2, nm, sizeof nm);
    SPR(m == ADV_SVC_CPS && !strcmp(nm, "PowerMe"), "moc, nazwa obcieta do bufora");
    const uint8_t zly[] = {2, 0x01, 0x06, 9, 0x03, 0x16};                      /* struktura dluzsza niz dane */
    SPR(adv_parse(zly, sizeof zly, nm, sizeof nm) == 0, "urwana reklama");
    const uint8_t zero[] = {0, 0, 0, 0};
    SPR(adv_parse(zero, sizeof zero, NULL, 0) == 0, "zerowa dlugosc nie zapetla");
    SPR(adv_parse(NULL, 0, NULL, 0) == 0, "pusta reklama");
    /* pilot Remote One: rozpoznanie po nazwie */
    const uint8_t rem[] = {2, 0x01, 0x06, 11, 0x09, 'R', 'e', 'm', 'o', 't', 'e', ' ', 'O', 'n', 'e'};
    SPR(adv_parse(rem, sizeof rem, nm, sizeof nm) == ADV_REMOTE, "Remote One po nazwie");
    const uint8_t rem2[] = {13, 0x08, 'R', 'e', 'm', 'o', 't', 'e', ' ', 'O', 'n', 'e', ' ', '7'};
    SPR(adv_parse(rem2, sizeof rem2, nm, sizeof nm) == ADV_REMOTE, "Remote One z doklejonym numerem");
    const uint8_t nie[] = {10, 0x09, 'R', 'e', 'm', 'o', 't', 'e', ' ', 'O', 'x'};
    SPR(adv_parse(nie, sizeof nie, nm, sizeof nm) == 0, "inna nazwa to nie pilot");
    SPR(czj_find("pilot") == CZJ_PILOT && !strcmp(czj_name(CZJ_PILOT), "pilot"), "pilot jako czujnik");

    printf("czujnik: %s (%d bledow)\n", bledy ? "BLAD" : "OK", bledy);
    return bledy != 0;
}
