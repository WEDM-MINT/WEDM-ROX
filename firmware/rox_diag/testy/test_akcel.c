/* Testy logiki akcelerometru na PC. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../akcel.h"
#include <string.h>
static int bl;
#define OK(w, ...) do { if (!(w)) { printf("BLAD %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); bl++; } } while (0)

int main(void)
{
    /* atan2 wobec libm */
    int maxe = 0;
    for (int i = -180; i <= 180; i += 3) {
        double r = i * M_PI / 180;
        int y = (int)lround(1000 * sin(r)), x = (int)lround(1000 * cos(r));
        int e = abs(akc_atan2_10(y, x) - (int)lround(atan2(y, x) * 1800 / M_PI));
        if (e > 1800) e = 3600 - e;
        if (e > maxe) maxe = e;
    }
    OK(maxe <= 2, "atan2 blad %d (0,1 st.)", maxe);
    OK(akc_isqrt(1000000) == 1000, "isqrt");

    akc_t s; akc_init(&s);
    uint32_t t = 1000;
    /* lezy plasko */
    for (int i = 0; i < 50; i++, t += 20) akc_update(&s, 0, 0, 1000, t);
    OK(!akc_ruch(&s, t + 3000), "bezruch");
    OK(akc_pochylenie10(&s) == 0, "pochylenie plasko %d", akc_pochylenie10(&s));
    akc_zeruj(&s);
    /* pochylenie o 30 st. wzgledem zera */
    akc_update(&s, 500, 0, 866, t); t += 20;
    OK(abs(akc_pochylenie10(&s) - 300) <= 3, "pochylenie 30 st.: %d", akc_pochylenie10(&s));
    OK(akc_ruch(&s, t), "skok wektora = ruch");

    /* filtr 12 g, sekundy 4..10 z predkoscia < 2,2 km/h */
    #define UDERZ(S, T) do { for (int u_ = 0; u_ < 3; u_++) { akc_update(S, 12000, 8000, 10000, T); T += 20; } } while (0)
    /* odlozenie na stol bez jazdy -> bez alarmu */
    akc_init(&s); t = 50000;
    UDERZ(&s, t);
    for (int i = 0; i < 700; i++, t += 20) akc_update(&s, 24, 12, 1000, t);
    OK(s.stan == AKC_SPOKOJ, "stol bez jazdy: bez alarmu (stan %d)", s.stan);
    /* jazda, upadek 4,6 g (stare progi) -> za slabo, bez alarmu */
    akc_init(&s); t = 60000; akc_predkosc(&s, 200, t);
    akc_update(&s, 300, 200, 4577, t); t += 20; akc_update(&s, 300, 200, 4577, t); t += 20;
    OK(s.stan == AKC_SPOKOJ, "4,6 g w jezdzie: nie uderzenie (stan %d)", s.stan);
    /* pojedynczy krotki pik 15 g (jedna probka) -> filtr daje 7,5 g, bez uderzenia */
    akc_init(&s); t = 65000; akc_predkosc(&s, 200, t);
    for (int i = 0; i < 10; i++, t += 20) akc_update(&s, 0, 0, 1000, t);
    akc_update(&s, 0, 0, 15000, t); t += 20; akc_update(&s, 0, 0, 1000, t); t += 20;
    OK(s.stan == AKC_SPOKOJ, "pojedynczy pik: bez uderzenia (stan %d)", s.stan);
    /* jazda skonczona 10 s temu, potem uderzenie -> bez alarmu */
    akc_init(&s); t = 70000; akc_predkosc(&s, 200, t); t += 10000; akc_predkosc(&s, 0, t);
    UDERZ(&s, t);
    OK(s.stan == AKC_SPOKOJ, "uderzenie 10 s po jezdzie: nic (stan %d)", s.stan);

    /* dziura: uderzenie w jezdzie, jedzie dalej 20 km/h -> po 10 s spokoj */
    akc_init(&s); t = 100000; akc_predkosc(&s, 200, t);
    UDERZ(&s, t);
    OK(s.stan == AKC_UDERZENIE, "uderzenie wykryte (stan %d)", s.stan);
    for (int i = 0; i < 600; i++, t += 20) { akc_predkosc(&s, 200, t); akc_update(&s, (i & 1) ? 80 : -80, 0, 1000, t); }
    OK(s.stan == AKC_SPOKOJ, "dziura w jezdzie: bez alarmu (stan %d)", s.stan);
    OK(s.dz_n == 1 && s.dz[0].wynik == 1, "dziennik: jechal dalej (n %d wynik %d)", s.dz_n, s.dz[0].wynik);

    /* wypadek: uderzenie, potem 0 km/h -> alarm dopiero po 10 s */
    akc_init(&s); t = 200000; akc_predkosc(&s, 250, t);
    UDERZ(&s, t);
    akc_predkosc(&s, 0, t);
    for (int i = 0; i < 450; i++, t += 20) akc_update(&s, 980, 0, 150, t);
    OK(s.stan == AKC_UDERZENIE, "przed 10 s jeszcze bez alarmu (stan %d)", s.stan);
    for (int i = 0; i < 60; i++, t += 20) akc_update(&s, 980, 0, 150, t);
    OK(s.stan == AKC_ALARM, "alarm po 10 s (stan %d, wolne %d)", s.stan, s.wolne);
    OK(s.dz[0].wynik == 2 && s.dz[0].szczyt >= 12000, "dziennik: alarm, szczyt %u", s.dz[0].szczyt);
    akc_kasuj_alarm(&s);
    OK(s.stan == AKC_SPOKOJ, "kasowanie");
    /* upadek, a potem wstaje i jedzie dalej od 5. s (tylko 1-2 wolne sekundy) -> bez alarmu */
    akc_init(&s); t = 300000; akc_predkosc(&s, 200, t);
    UDERZ(&s, t);
    akc_predkosc(&s, 0, t);
    for (int i = 0; i < 260; i++, t += 20) akc_update(&s, 0, 0, 1000, t);
    akc_predkosc(&s, 150, t);
    for (int i = 0; i < 400; i++, t += 20) { akc_predkosc(&s, 150, t); akc_update(&s, 0, 0, 1000, t); }
    OK(s.stan == AKC_SPOKOJ, "szybki powrot do jazdy: bez alarmu (stan %d wolne %d)", s.stan, s.wolne);
    /* upadek przy zgubionej predkosci -> alarm */
    akc_init(&s); t = 400000; akc_predkosc(&s, 200, t);
    UDERZ(&s, t); akc_predkosc(&s, -1, t);
    for (int i = 0; i < 600; i++, t += 20) akc_update(&s, 980, 0, 150, t);
    OK(s.stan == AKC_ALARM, "upadek przy zgubionej predkosci: alarm (stan %d)", s.stan);
    char bufd[600]; akc_dziennik(&s, bufd, sizeof bufd, t);
    OK(strstr(bufd, "ALARM") != 0, "tekst dziennika: %s", bufd);

    /* stukniecie nie budzi, podniesienie i przechylenie budzi */
    akc_init(&s); t = 900000;
    for (int i = 0; i < 200; i++, t += 20) akc_update(&s, 0, 0, 1000, t);
    akc_update(&s, 400, 300, 1500, t); t += 20; akc_update(&s, 100, 0, 1100, t); t += 20;   /* stukniecie: 2 probki */
    for (int i = 0; i < 20; i++, t += 20) akc_update(&s, 0, 0, 1000, t);
    OK(akc_ruch(&s, t), "stukniecie to ruch (trzyma wlaczony)");
    OK(!akc_budz(&s, t), "stukniecie nie budzi");
    for (int i = 0; i < 100; i++, t += 20) akc_update(&s, (i & 1) ? 40 : -40, 0, 1000, t);   /* drgania stolu */
    OK(!akc_budz(&s, t), "drgania nie budza");
    for (int i = 0; i < 30; i++, t += 20) akc_update(&s, 500, 0, 866, t);   /* podniesienie i przechylenie 30 st. */
    OK(akc_budz(&s, t), "podniesienie budzi");
    printf("akcel: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl ? 1 : 0;
}
