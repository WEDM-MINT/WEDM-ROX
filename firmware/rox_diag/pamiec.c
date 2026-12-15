/* pamiec.c - patrz pamiec.h. */
#include "pamiec.h"
#include "rox.h"
#include "nrf.h"
#include "nrf_soc.h"
#include "nrf_error.h"
#include <string.h>
#include <stdio.h>

enum { P_NIC, P_KASUJ, P_CZEKA_KAS, P_PISZ, P_CZEKA_PIS };
static uint32_t bufor[256];       /* 1 kB: uklad krzyzowki to ok. 130 slow */
static int slow, od, st, proby;
static uint32_t strona = PAM_STRONA;   /* strona biezacego zlecenia (uklad albo zapis treningu) */
static uint32_t t_proby;            /* kasowanie przy radiu: kolejna proba nie czesciej niz co 0,5 s */
static volatile int sd_wynik;        /* -1 czeka, 0 ok, 1 blad */
static void nvmc_tryb(uint32_t t);
static uint32_t n_zapisow, n_bledow, bl_kas, bl_pis, bl_cmp;   /* bl_*: ktory krok zawiodl (diagnoza) */

const uint32_t *pamiec_odczyt(void) { return (const uint32_t *)PAM_STRONA; }

void pamiec_zapisz_str(uint32_t str, const uint32_t *b, int n, int o, bool kasuj)
{
    if (n > 256) n = 256;
    if (o < 0 || o + n > 1024) return;
    memcpy(bufor, b, (size_t)n * 4);
    strona = str; slow = n; od = o; st = kasuj ? P_KASUJ : P_PISZ; proby = 0;
}
void pamiec_zapisz(const uint32_t *b, int n, int o, bool kasuj) { pamiec_zapisz_str(PAM_STRONA, b, n, o, kasuj); }

void pamiec_kasuj_teraz(uint32_t str)   /* tylko przy wylaczonym radiu (start, wylaczanie) */
{
    if (radio_on) return;
    nvmc_tryb(2); NRF_NVMC->ERASEPAGE = str; while (!NRF_NVMC->READY) { } nvmc_tryb(0);
}

bool pamiec_wolna(void) { return st == P_NIC; }

void pamiec_wymus(void)
{
    for (int i = 0; i < 20 && st != P_NIC && !radio_on; i++) pamiec_task();
}

void pamiec_sd_evt(bool ok) { sd_wynik = ok ? 0 : 1; }

static void nvmc_tryb(uint32_t t) { NRF_NVMC->CONFIG = t; while (!NRF_NVMC->READY) { } }

static void ponow(int krok)          /* dlaczego ponawiamy: SoftDevice odrzuca operacje, gdy radio nie ma przerwy */
{
    n_bledow++;
    if (krok == P_KASUJ) { st = P_KASUJ; t_proby = rox_millis(); return; }   /* kasowanie: az sie uda albo do wylaczenia (pamiec_wymus) */
    st = ++proby < 5 ? krok : P_NIC;
}

void pamiec_task(void)
{
    switch (st) {
    case P_KASUJ:
        if (radio_on && rox_millis() - t_proby < 500) break;
        if (radio_on) {
            sd_wynik = -1;
            if (sd_flash_page_erase(strona / 0x1000u) == NRF_SUCCESS) st = P_CZEKA_KAS;   /* BUSY -> nastepny obrot */
        } else {
            nvmc_tryb(2); NRF_NVMC->ERASEPAGE = strona; while (!NRF_NVMC->READY) { } nvmc_tryb(0);
            st = P_PISZ;
        }
        break;
    case P_CZEKA_KAS:
        if (!radio_on) st = P_KASUJ;                 /* radio wylaczone w trakcie: zdarzenie nie przyjdzie */
        else if (sd_wynik == 0) st = P_PISZ;
        else if (sd_wynik == 1) { bl_kas++; ponow(P_KASUJ); }
        break;
    case P_PISZ:
        if (radio_on) {
            sd_wynik = -1;
            if (sd_flash_write((uint32_t *)strona + od, bufor, (uint32_t)slow) == NRF_SUCCESS) st = P_CZEKA_PIS;
        } else {
            nvmc_tryb(1);
            for (int i = 0; i < slow; i++) { ((volatile uint32_t *)strona)[od + i] = bufor[i]; while (!NRF_NVMC->READY) { } }
            nvmc_tryb(0);
            st = P_CZEKA_PIS; sd_wynik = 0;
        }
        break;
    case P_CZEKA_PIS:
        if (!radio_on && sd_wynik < 0) st = P_PISZ;   /* radio wylaczone w trakcie: zdarzenie nie przyjdzie */
        else if (sd_wynik == 1) { bl_pis++; ponow(P_PISZ); }
        else if (sd_wynik == 0) {
            if (memcmp((const uint32_t *)strona + od, bufor, (size_t)slow * 4)) { bl_cmp++; n_bledow++; st = P_NIC; }
            /* zly zapis NIE kasuje strony (kasowanie przy radiu blokowalo kolejke, a udane gubilo
             * wszystkie wpisy). Miejsce zostaje zuzyte, nastepny zapis idzie do kolejnego wolnego. */
            else { n_zapisow++; st = P_NIC; }
        }
        break;
    default: break;
    }
}

int pamiec_stan(char *b, int n)
{
    return snprintf(b, (size_t)n, "pamiec: zapisy=%lu bledy=%lu (kas=%lu pis=%lu cmp=%lu) %s\n", (unsigned long)n_zapisow,
                    (unsigned long)n_bledow, (unsigned long)bl_kas, (unsigned long)bl_pis, (unsigned long)bl_cmp, st == P_NIC ? "bezczynna" : "w toku");
}
