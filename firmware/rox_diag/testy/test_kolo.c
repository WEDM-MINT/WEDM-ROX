/* testy kolo.c */
#include "../kolo.h"
#include "../strojenie.h"
#include <stdio.h>
#include <string.h>
static int bl;
#define OK(w, t) do { if (!(w)) { bl++; printf("BLAD %d: %s\n", __LINE__, t); } } while (0)
static uint32_t t;
static void jedz(kp_t *p, int s, int mmps, double prawdziwy, bool fix, int sat)
{
    for (int i = 0; i < s; i++) { t += 1000; kp_krok(p, t, fix, sat, mmps + (i % 3 - 1) * 60, (int)(mmps * 2105 / prawdziwy + .5)); }
}
int main(void)
{
    OK(kolo_opona_mm(0, KO_SZOSA, 7) == 2111 && !strcmp(kolo_opona_nazwa(0, KO_SZOSA, 7), "25") && !strcmp(kolo_opona_nazwa(0, KO_SZOSA, 0), "18"), "700x25");
    OK(kolo_opona_mm(1, KO_MTB, 1) == 2289 && !strcmp(kolo_opona_nazwa(1, KO_MTB, 1), "2.1\""), "29 x 2.1");
    OK(kolo_opona_mm(2, KO_MTB, 4) == 1928, "24 x 2.1");
    OK(KOLO_ILE == KOLO_N, "tyle kol co nastaw");
    static const char *const nt[KOLO_N] = { "kolo_700", "kolo_29", "kolo_24", "kolo_275", "kolo_26", "kolo_20", "kolo_32", "kolo_18", "kolo_16" };
    for (int r = 0; r < KOLO_N; r++) {
        OK(kolo_na_liscie(kolo_miejsce(r)) == r, "kazde kolo na liscie raz");
        OK(!strcmp(sj_def[SJ_KOLO_NR(r)].nazwa, nt[r]), "numer kola -> nastawa");
        OK(kolo_rodzajow(r) >= 1, "kazde kolo ma opony");
        int naj = 1 << 30;
        for (int k = 0; k < kolo_rodzajow(r); k++) {
            int t = kolo_rodzaj(r, k), d;
            kolo_opona_szukaj(r, t, sj_def[SJ_KOLO_NR(r)].dom, &d); if (d < naj) naj = d;
            for (int i = 0; i < kolo_opon(r, t); i++) {
                OK(kolo_opona_mm(r, t, i) >= KOLO_MIN && kolo_opona_mm(r, t, i) <= KOLO_MAX, "w zakresie nastawy");
                OK(!i || kolo_opona_mm(r, t, i) > kolo_opona_mm(r, t, i - 1), "rosnaco");
                OK(kolo_opona_szukaj(r, t, kolo_opona_mm(r, t, i), 0) == i, "szukanie po obwodzie");
            }
        }
        OK(naj <= 6, "fabryczny obwod odpowiada jakiejs oponie");
    }
    OK(kolo_opona_szukaj(0, KO_SZOSA, 2105, 0) == 6 && kolo_opona_szukaj(0, KO_SZOSA, 1, 0) == 0, "najblizsza");
    OK(kolo_opona_mm(0, 0, 99) == 0 && kolo_opona_mm(9, 0, 0) == 0 && kolo_opona_mm(0, 0, -1) == 0 && kolo_opona_mm(0, KO_MTB, 0) == 0, "poza tabela");

    kp_t p;
    kp_start(&p, 2105);
    jedz(&p, 20, 7000, 2150, false, 0); OK(p.st == KP_GPS && !kp_metry(&p), "bez fixu nic");
    jedz(&p, 20, 7000, 2150, true, 4); OK(p.st == KP_GPS && !kp_metry(&p), "za malo satelitow");
    jedz(&p, 20, 2000, 2150, true, 9); OK(p.st == KP_WOLNO && !kp_metry(&p), "za wolno");
    t += 1000; kp_krok(&p, t, true, 9, 7000, -1); OK(p.st == KP_CZUJNIK, "brak czujnika");
    jedz(&p, 72, 7000, 2150, true, 9); OK(p.st == KP_LICZE && kp_metry(&p) > 480 && kp_metry(&p) < 505, "polowa drogi");
    t += 60000; int m = kp_metry(&p); kp_krok(&p, t, true, 9, 7000, 7000); OK(kp_metry(&p) == m, "przerwa 60 s nie dolicza drogi");
    kp_krok(&p, t += 1000, true, 9, 7000, 8000); OK(kp_metry(&p) == m, "nagle przyspieszenie pominiete");
    jedz(&p, 90, 7000, 2150, true, 9);
    OK(p.st == KP_GOTOWE && p.wynik >= 2147 && p.wynik <= 2153, "wynik 2150 +/- 3 mm");
    m = p.wynik; jedz(&p, 50, 7000, 1900, true, 9); OK(p.wynik == m, "po koncu wynik stoi");
    printf("kolo: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
