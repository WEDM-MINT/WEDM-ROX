/* Testy logiki ladowania baterii na PC. */
#include <stdio.h>
#include <string.h>
#include "../ladowanie.h"
static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)
/* chg w fazie ladowania (po 2,3 s przerwy) przy czasie t0 = 0 */
static void do_ladowania(chg_t *s, chg_we_t *w) { memset(s, 0, sizeof *s); chg_krok(s, w, 0); chg_krok(s, w, 2400); }
int main(void)
{
    chg_t s = {0}; chg_we_t w = {3800, 2400, 3400, true, true};
    OK(chg_krok(&s, &w, 0) == CHG_OFF && s.powod == CHG_P_PRZERWA, "start: pomiar");
    OK(chg_krok(&s, &w, 2000) == CHG_OFF, "pomiar trwa");
    w.bat = 3500; w.stat_high = false;
    chg_krok(&s, &w, 2400);
    OK(chg_krok(&s, &w, 3400) == CHG_FAST && s.powod == CHG_P_LADUJE, "po 2,3 s szybkie");
    w.ntc = 3400; OK(chg_krok(&s, &w, 3500) == CHG_OFF && s.powod == CHG_P_ZIMNO, "zimno");
    w.ntc = 3250; OK(chg_krok(&s, &w, 4400) == CHG_OFF, "histereza zimna");
    w.ntc = 3000; OK(chg_krok(&s, &w, 5400) == CHG_NORMAL || s.tryb == CHG_FAST, "wznowienie");
    w.ntc = 2000; OK(chg_krok(&s, &w, 6400) == CHG_OFF && s.powod == CHG_P_GORACO, "goraco");
    w.ntc = 2100; OK(chg_krok(&s, &w, 7400) == CHG_OFF, "histereza goraca");
    w.ntc = 2300; OK(chg_krok(&s, &w, 8400) != CHG_OFF, "ostygl");
    w.ntc = 100; OK(chg_krok(&s, &w, 9400) == CHG_OFF && s.powod == CHG_P_NTC, "NTC zwarty");
    w.ntc = 4000; OK(chg_krok(&s, &w, 9500) == CHG_OFF && s.powod == CHG_P_NTC, "NTC odlaczony");
    w.ntc = 2400; w.bat = 3813; chg_krok(&s, &w, 10400); w.stat_high = true;
    OK(chg_krok(&s, &w, 11400) == CHG_OFF, "pelna");
    OK(chg_krok(&s, &w, 12400) == CHG_OFF && s.powod == CHG_P_PELNA, "pelna trzyma, bez migania");
    w.usb = false; OK(chg_krok(&s, &w, 13000) == CHG_OFF && s.powod == CHG_P_BRAK_USB, "bez USB off");
    w.usb = true; w.bat = 3500; w.stat_high = false; chg_krok(&s, &w, 14000); chg_krok(&s, &w, 16400);
    OK(chg_krok(&s, &w, 17400) == CHG_FAST, "nowy cykl po USB");
    OK(chg_krok(&s, &w, 47500) == CHG_OFF && s.faza == 0, "po 30 s przerwa");

    /* zabezpieczenia dodane */
    w = (chg_we_t){3500, 2400, 3400, true, false};
    do_ladowania(&s, &w);
    w.bat = 3860; OK(chg_krok(&s, &w, 3400) == CHG_OFF && s.powod == CHG_P_PRZEPIECIE, "przepiecie 3860");
    w.bat = 3859; OK(chg_krok(&s, &w, 4400) != CHG_OFF, "3859 jeszcze laduje");
    w.bat = 0; OK(chg_krok(&s, &w, 5400) == CHG_OFF && s.powod == CHG_P_BAT, "brak pomiaru baterii");
    w.bat = 3500; w.ntc = 0xCFB; do_ladowania(&s, &w); OK(chg_krok(&s, &w, 3400) != CHG_OFF, "tuz przed zimnem laduje (normal)");
    OK(s.tryb == CHG_NORMAL, "przy zimnie nie ma fast");
    w.ntc = 0xCFC; do_ladowania(&s, &w); OK(chg_krok(&s, &w, 3400) == CHG_OFF && s.powod == CHG_P_ZIMNO, "zimno od 0xCFC");
    w.ntc = 0x7D7; do_ladowania(&s, &w); OK(chg_krok(&s, &w, 3400) != CHG_OFF, "0x7D7 nie jest jeszcze goraco");
    w.ntc = 0x7D6; do_ladowania(&s, &w); OK(chg_krok(&s, &w, 3400) == CHG_OFF && s.powod == CHG_P_GORACO, "goraco od 0x7D6");
    w.ntc = 0x885; OK(chg_krok(&s, &w, 4400) == CHG_OFF, "0x885 nadal za cieplo (histereza)");
    w.ntc = 0x886; OK(chg_krok(&s, &w, 5400) != CHG_OFF, "0x886 wznawia");
    /* zatrzask pelna: trzyma do konca cyklu 30 s, potem zwolniony */
    w = (chg_we_t){3813, 2400, 3400, true, false};
    do_ladowania(&s, &w);
    chg_krok(&s, &w, 3400); w.stat_high = true;
    OK(chg_krok(&s, &w, 4400) == CHG_OFF && s.pelna, "pelna zatrzask");
    w.stat_high = false; OK(chg_krok(&s, &w, 5400) == CHG_OFF, "pelna trzyma mimo zmiany pinu");
    OK(chg_krok(&s, &w, 32500) == CHG_OFF && !s.pelna && s.faza == 0, "koniec cyklu zwalnia zatrzask");
    /* USB wypiete w trakcie ladowania: natychmiast off */
    w = (chg_we_t){3500, 2400, 3400, true, false};
    do_ladowania(&s, &w); chg_krok(&s, &w, 3400); w.usb = false;
    OK(chg_krok(&s, &w, 4400) == CHG_OFF, "USB wypiete");
    /* Fast tylko w oknie baterii i przy vbus */
    w = (chg_we_t){3500, 2400, 3400, true, false};
    do_ladowania(&s, &w); OK(chg_krok(&s, &w, 3400) == CHG_FAST, "fast w oknie");
    w.vbus = 2000; OK(chg_krok(&s, &w, 4400) == CHG_NORMAL, "vbus niskie -> normal");
    w.vbus = 3400; w.bat = 0xD28; OK(chg_krok(&s, &w, 5400) == CHG_NORMAL, "bat <3,70 V -> normal");
    w.bat = 0xE9E; OK(chg_krok(&s, &w, 6400) == CHG_NORMAL, "bat >4,11 V -> normal");

    OK(ntc_etykieta(2402) == 30, "NTC 2402 = 30");
    OK(ntc_etykieta(0) == 20 && ntc_etykieta(0xA96) == 20 && ntc_etykieta(0xB3D) == 20 && ntc_etykieta(0xB3E) == 15, "NTC granice");
    OK(ntc_etykieta(4000) == 0 && ntc_etykieta(0xCFC) == 0 && ntc_etykieta(0xCFB) == 5 && ntc_etykieta(100) == 75, "NTC skraje");
    OK(!strcmp(chg_tryb_txt(CHG_FAST), "fast") && !strcmp(chg_powod_txt(CHG_P_PELNA), "pelna"), "teksty");
    OK(bat_procent(3803, -1, false) == 100 && bat_procent(3300, -1, false) == 5, "krzywa");
    OK(bat_procent(3441, -1, false) == 50 && bat_procent(3400, -1, false) == 30, "krzywa 2");
    OK(bat_procent(3700, 50, false) == 50 && bat_procent(3300, 50, false) == 5, "tylko w dol");
    OK(bat_procent(3300, 50, true) == 50 && bat_procent(3600, 50, true) == 90, "tylko w gore");
    OK(bat_mv(3803) > 4170 && bat_mv(3803) < 4190, "mV");
    printf("ladowanie: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    {   /* ikona ladowania */
        chg_t c = {0};
        OK(chg_ikona(&c, false, BAT_IK_LADUJE) == BAT_IK_ZWYKLA, "ikona: bez USB zwykla");
        c.powod = CHG_P_PRZERWA; OK(chg_ikona(&c, true, BAT_IK_ZWYKLA) == BAT_IK_LADUJE, "ikona: po wpieciu laduje");
        OK(chg_ikona(&c, true, BAT_IK_PELNA) == BAT_IK_PELNA, "ikona: przerwa nie zmienia pelnej");
        c.powod = CHG_P_LADUJE; OK(chg_ikona(&c, true, BAT_IK_PELNA) == BAT_IK_LADUJE, "ikona: laduje");
        c.powod = CHG_P_PELNA; OK(chg_ikona(&c, true, BAT_IK_LADUJE) == BAT_IK_PELNA, "ikona: pelna");
        c.powod = CHG_P_GORACO; OK(chg_ikona(&c, true, BAT_IK_LADUJE) == BAT_IK_WSTRZYMANE, "ikona: goraco");
        c.powod = CHG_P_RECZNIE; OK(chg_ikona(&c, true, BAT_IK_ZWYKLA) == BAT_IK_WSTRZYMANE, "ikona: recznie off");
    }
    {   /* procent przy kablu i po odlaczeniu */
        bat_proc_t b = { .pct = -1 };
        OK(bat_proc_krok(&b, 3700, true, false, 0) == -1, "start z kablem przy ladowaniu: nieznany");
        OK(bat_proc_krok(&b, 3600, true, true, 1000) == 90, "kabel, ladowarka stoi: pomiar");
        OK(bat_proc_krok(&b, 3500, true, true, 2000) == 90, "kabel: tylko w gore");
        OK(bat_proc_krok(&b, 3800, true, false, 3000) == 90, "kabel, laduje: bez pomiaru");
        OK(bat_proc_krok(&b, 3660, true, true, 4000) == 100, "kabel: rosnie");
        OK(bat_proc_krok(&b, 3300, false, false, 5000) == 100, "po odlaczeniu: czeka 5 s");
        OK(bat_proc_krok(&b, 3500, false, false, 10100) == 70, "po 5 s liczony od nowa");
        for (int t = 0; t < 16; t++) bat_proc_krok(&b, 3500, false, false, 10200 + t * 10);
        int p = 0; for (int t = 0; t < 3; t++) p = bat_proc_krok(&b, 3380, false, false, 11100 + t * 1000);
        OK(p == 70, "krotki spadek napiecia nie zbija procentu");
        for (int t = 0; t < 60; t++) p = bat_proc_krok(&b, 3300, false, false, 20000 + t * 1000);
        OK(p == 5, "trwaly spadek: procent schodzi");
        bat_proc_t c = { .pct = -1 };
        OK(bat_proc_krok(&c, 0, false, false, 0) == 5, "start bez kabla: od razu (tu zly pierwszy pomiar)");
        for (int t = 0; t < 20; t++) p = bat_proc_krok(&c, 3780, false, false, 6000 + t * 1000);
        OK(p == 100, "po wlaczeniu zly pierwszy pomiar sie nie przykleja");
        for (int t = 0; t < 3; t++) p = bat_proc_krok(&c, 3700, false, false, 30000 + t * 1000);
        OK(p == 100, "po rozbiegu krotki spadek nie zbija");
        OK(bat_proc_krok(&c, 2657, false, false, 40000) == 100, "pojedynczy zly pomiar (2,92 V) pominiety");
        for (int t = 0; t < 30; t++) p = bat_proc_krok(&c, 3780, false, false, 41000 + t * 1000);
        OK(p == 100, "po zlym pomiarze dalej 100");
        for (int t = 0; t < 3; t++) p = bat_proc_krok(&c, 3300, false, false, 80000 + t * 1000);
        OK(p == 5, "3 odstajace z rzedu = prawdziwy spadek");
    }
    return bl != 0;
}
