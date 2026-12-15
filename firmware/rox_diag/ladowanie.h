/* ladowanie.h - decyzja o ladowaniu baterii,
 * z dodanymi zabezpieczeniami (zimno, brak NTC, przepiecie). Logika bez sprzetu, testy na PC. */
#ifndef LADOWANIE_H
#define LADOWANIE_H
#include <stdint.h>
#include <stdbool.h>

enum { CHG_OFF = 0, CHG_NORMAL = 1, CHG_FAST = 2 };
/* powod ostatniej decyzji (do "rox stan"); CHG_P_RECZNIE ustawia main.c przy "ladowanie 0" */
enum { CHG_P_LADUJE = 0, CHG_P_BRAK_USB, CHG_P_PRZERWA, CHG_P_ZIMNO, CHG_P_GORACO, CHG_P_NTC,
       CHG_P_PELNA, CHG_P_PRZEPIECIE, CHG_P_BAT, CHG_P_RECZNIE };

typedef struct {
    int bat;          /* surowy ADC AIN0 (12 bit, 0,0010986 V/LSB) */
    int ntc;          /* surowy ADC AIN1 */
    int vbus;         /* surowy ADC AIN6 (gain 1/4) */
    bool usb;         /* P0.30 cyfrowo: USB obecne */
    bool stat_high;   /* P0.28: 1 = ladowarka nie ladowala / pelna */
} chg_we_t;

typedef struct {
    uint8_t tryb;     /* ostatnio wydana decyzja */
    uint8_t faza;     /* 0 = pomiar (ladowarka off), 1 = ladowanie */
    uint8_t powod;    /* CHG_P_* */
    uint32_t t_faza;
    bool usb_prev, pelna, gorace, zimno;
} chg_t;

int chg_krok(chg_t *s, const chg_we_t *w, uint32_t now_ms);   /* wolac co ok. 1 s; zwraca CHG_* */
int bat_procent(int adc, int poprzedni, bool usb);
/*
 * Pomiar z historii (rox bateria): bez kabla napiecie skacze o ok. 0,13 V przy zmianie obciazenia, a przy kablu
 * NIE jest zawyzone (4,05 V z kablem, 4,15 V bez). Dlatego:
 *  - bez kabla procent ze sredniej (ok. 16 s), tylko w dol - chwilowy spadek nie "przykleja" niskiego procentu;
 *  - po odlaczeniu 5 s na uspokojenie (po wlaczeniu licznika bez czekania), potem przez 16 pomiarow procent idzie za srednia
 *    w obie strony, dopiero dalej tylko w dol (po wlaczeniu bez kabla 5 % przy pelnej baterii -
 *    pierwszy pomiar zostawal na stale);
 *  - pojedynczy pomiar odstajacy od sredniej o > ok. 150 mV pomijany (rox bateria pokazala jeden
 *    pomiar 2, 92 V miedzy 4, 02 V - stary filtr "tylko w dol" przykleil go jako 5 %); 3 takie z rzedu = prawdziwa zmiana;
 *  - przy kablu: pomiar tylko, gdy ladowarka stoi (bez_pradu), procent tylko w gore. */
#define BAT_USPOKOJENIE_MS 5000
typedef struct { int pct; bool usb_prev, swiezy, start; uint32_t t_zmiana; int32_t sr; int n, odrzut; } bat_proc_t;   /* start: pct = -1, reszta 0 */
int bat_proc_krok(bat_proc_t *s, int adc, bool usb, bool bez_pradu, uint32_t now_ms);   /* wynik: procent albo -1 */
int bat_mv(int adc);
int ntc_etykieta(int adc);                                    /* "temperatura" z NTC: 0..75 co 5 (pasmo +-2,5 C) */
const char *chg_tryb_txt(int tryb);                           /* off / normal / fast */
const char *chg_powod_txt(int powod);
/* Stan ikony baterii w pasku. */
enum { BAT_IK_ZWYKLA = 0, BAT_IK_LADUJE, BAT_IK_PELNA, BAT_IK_WSTRZYMANE };
int chg_ikona(const chg_t *s, bool usb, int poprzednia);       /* poprzednia: ostatni wynik (przerwa 2,3 s go nie zmienia) */
#endif
