/* ladowanie.c - patrz ladowanie.h. */
#include "ladowanie.h"

#define T_POMIAR_MS   2300     /* przerwa na pomiar baterii */
#define T_CYKL_MS     30000    /* czas ladowania miedzy pomiarami */
#define BAT_FAST_MIN  0xD29    /* 3,70 V */
#define BAT_FAST_MAX  0xE9D    /* 4,11 V */
#define BAT_PELNA     0xE38    /* 4,00 V: ponizej nie uznajemy "pelna" */
#define BAT_MAX       3860     /* 4,24 V - nasze zabezpieczenie */
#define BAT_BRAK      1000     /* ok. 1,1 V: pomiar nie dziala / bateria odlaczona - nie ladujemy w ciemno */
#define VBUS_FAST_MIN 0xA33    /* skala do sprawdzenia na zywo */
#define NTC_GORACO    0x7D7    /* ponizej: >= 45 -> stop */
#define NTC_GORACO_OK 0x886    /* wznowienie dopiero od pasma 40 i chlodniej */
#define NTC_FAST_MIN  0x937    /* pasmo 30 i chlodniej -> szybkie dozwolone */
#define NTC_ZIMNO     0xCFC    /* pasmo 0 (ok. < 2,5 C) -> stop */
#define NTC_ZIMNO_OK  0xC73    /* wznowienie od pasma 10 i cieplej */
#define NTC_BRAK_MIN  200      /* NTC zwarty/odlaczony -> stop */
#define NTC_BRAK_MAX  3900

int bat_mv(int adc) { return (int)((int32_t)adc * 4500 / 4095); }

/* tablica schodkowa, duze ADC = zimno; adc <= 0 -> 20 */
int ntc_etykieta(int adc)
{
    static const struct { uint16_t lim; uint8_t t; } tab[] = {
        {0x462, 75}, {0x4DC, 70}, {0x562, 65}, {0x5F2, 60}, {0x68C, 55}, {0x72E, 50}, {0x7D7, 45},
        {0x886, 40}, {0x937, 35}, {0x9E8, 30}, {0xA96, 25}, {0xB3E, 20}, {0xBDE, 15}, {0xC73, 10}, {0xCFC, 5}};
    if (adc <= 0) return 20;
    for (unsigned i = 0; i < sizeof tab / sizeof tab[0]; i++)
        if (adc < tab[i].lim) return tab[i].t;
    return 0;
}

const char *chg_tryb_txt(int t) { return t == CHG_FAST ? "fast" : t == CHG_NORMAL ? "normal" : "off"; }

const char *chg_powod_txt(int p)
{
    switch (p) {
    case CHG_P_LADUJE: return "laduje";
    case CHG_P_BRAK_USB: return "brak_usb";
    case CHG_P_PRZERWA: return "przerwa";
    case CHG_P_ZIMNO: return "zimno";
    case CHG_P_GORACO: return "goraco";
    case CHG_P_NTC: return "ntc";
    case CHG_P_PELNA: return "pelna";
    case CHG_P_PRZEPIECIE: return "przepiecie";
    case CHG_P_BAT: return "bat_brak";
    case CHG_P_RECZNIE: return "recznie";
    default: return "?";
    }
}

int chg_krok(chg_t *s, const chg_we_t *w, uint32_t now)
{
    if (!w->usb) {                       /* bez USB zawsze off */
        s->tryb = CHG_OFF; s->faza = 0; s->t_faza = now; s->usb_prev = false;
        s->pelna = false; s->powod = CHG_P_BRAK_USB;
        return CHG_OFF;
    }
    if (!s->usb_prev) { s->usb_prev = true; s->faza = 0; s->t_faza = now; s->pelna = false; }

    /* histereza temperatury liczona zawsze, tez w fazie pomiaru */
    if (w->ntc < NTC_GORACO) s->gorace = true; else if (w->ntc >= NTC_GORACO_OK) s->gorace = false;
    if (w->ntc >= NTC_ZIMNO) s->zimno = true; else if (w->ntc < NTC_ZIMNO_OK) s->zimno = false;

    if (s->faza == 0) {                  /* 2,3 s przerwy: bateria bez pradu ladowania */
        s->tryb = CHG_OFF; s->powod = CHG_P_PRZERWA;
        if (now - s->t_faza > T_POMIAR_MS) { s->faza = 1; s->t_faza = now; }
        return CHG_OFF;
    }
    int t = CHG_NORMAL;
    if (w->bat <= BAT_FAST_MAX && w->bat >= BAT_FAST_MIN && w->vbus >= VBUS_FAST_MIN &&
        w->ntc >= NTC_FAST_MIN && w->ntc < NTC_ZIMNO_OK) t = CHG_FAST;   /* szybkie dopiero od ok. 7,5 C */
    if (s->tryb != CHG_OFF && w->bat > BAT_PELNA && w->stat_high) s->pelna = true;
    int p = CHG_P_LADUJE;                /* kolejnosc = waznosc powodu */
    if (w->ntc < NTC_BRAK_MIN || w->ntc > NTC_BRAK_MAX) p = CHG_P_NTC;
    else if (s->gorace) p = CHG_P_GORACO;
    else if (s->zimno) p = CHG_P_ZIMNO;
    else if (w->bat >= BAT_MAX) p = CHG_P_PRZEPIECIE;
    else if (w->bat < BAT_BRAK) p = CHG_P_BAT;
    else if (s->pelna) p = CHG_P_PELNA;
    if (p != CHG_P_LADUJE) t = CHG_OFF;
    s->tryb = (uint8_t)t; s->powod = (uint8_t)p;
    if (now - s->t_faza >= T_CYKL_MS) {  /* koniec cyklu 30 s: przerwa na pomiar, zatrzask "pelna" zwolniony */
        s->tryb = CHG_OFF; s->faza = 0; s->t_faza = now; s->pelna = false; s->powod = CHG_P_PRZERWA;
    }
    return s->tryb;
}

int bat_procent(int adc, int poprz, bool usb)
{
    static const uint16_t tab[11] = {0xCFF, 0xD0B, 0xD28, 0xD48, 0xD5A, 0xD71, 0xD8C, 0xDC5, 0xDFE, 0xE39, 0xE5B};
    int p = 100;
    if (adc <= 0xE5A) {
        for (int i = 0; i < 11; i++)
            if (adc <= tab[i]) { p = i == 0 ? 5 : i * 10; break; }
    }
    if (poprz < 0) return p;
    /* przy rozladowaniu tylko w dol, przy USB tylko w gore */
    if (!usb) return p <= poprz ? p : poprz;
    return p >= poprz ? p : poprz;
}

/* co pokazac w ikonie baterii. Przerwa na pomiar (2,3 s co 30 s) zostawia poprzedni stan,
 * inaczej ikona migalaby co pol minuty (np. pelna -> laduje -> pelna). Po wpieciu USB przerwa = "laduje". */
int chg_ikona(const chg_t *s, bool usb, int poprzednia)
{
    if (!usb) return BAT_IK_ZWYKLA;
    switch (s->powod) {
    case CHG_P_LADUJE: return BAT_IK_LADUJE;
    case CHG_P_PELNA: return BAT_IK_PELNA;
    case CHG_P_PRZERWA: return poprzednia == BAT_IK_ZWYKLA ? BAT_IK_LADUJE : poprzednia;
    case CHG_P_BRAK_USB: return BAT_IK_ZWYKLA;
    default: return BAT_IK_WSTRZYMANE;     /* zimno, goraco, NTC, przepiecie, bateria, recznie: USB jest, ale nie ladujemy */
    }
}

/* procent na ekran (opis w ladowanie.h). Wolac raz na 1 s. */
int bat_proc_krok(bat_proc_t *s, int adc, bool usb, bool bez_pradu, uint32_t now)
{
    if (usb) {
        if (!s->usb_prev) { s->usb_prev = true; s->start = true; s->t_zmiana = now; s->sr = 0; }
        if (bez_pradu) {
            int p = bat_procent(adc, -1, true);
            if (s->pct < 0 || p > s->pct) s->pct = p;
        }
        return s->pct;
    }
    if (s->usb_prev || !s->start) {      /* odlaczenie kabla albo pierwsze wywolanie po wlaczeniu */
        /* 5 s czekania tylko po odlaczeniu kabla (napiecie jeszcze opada); po wlaczeniu wystarczy rozbieg */
        s->swiezy = s->usb_prev;
        s->usb_prev = false; s->start = true; s->t_zmiana = now; s->sr = 0; s->n = 0; s->odrzut = 0;
    }
    if (s->swiezy && now - s->t_zmiana < BAT_USPOKOJENIE_MS) return s->pct;
    s->swiezy = false;
    if (s->sr != 0) {                    /* zly pojedynczy pomiar ADC (opis w ladowanie.h) */
        int d = adc - s->sr / 16;
        if ((d > 136 || d < -136) && ++s->odrzut < 3) return s->pct;
        if (s->odrzut >= 3) s->sr = adc * 16;   /* trwala zmiana: srednia od nowa */
    }
    s->odrzut = 0;
    s->sr = s->sr == 0 ? adc * 16 : s->sr + adc - s->sr / 16;   /* srednia wykladnicza, ok. 16 pomiarow */
    int p = bat_procent(s->sr / 16, -1, false);
    if (s->n < 16) { s->n++; s->pct = p; }                      /* rozbieg: srednia sie ustala, wolno w obie strony */
    else if (s->pct < 0 || p < s->pct) s->pct = p;
    return s->pct;
}
