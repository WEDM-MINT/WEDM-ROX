/* przebieg rowerow */
#include "../dodatki.h"
#include "../dod_rower.h"
#include <stdio.h>
#include <string.h>
static int bl;
#define OK(w, ...) do { if (!(w)) { bl++; printf("BLAD: " __VA_ARGS__); printf("\n"); } } while (0)
static uint32_t fl[PRZ_MIEJSC * PRZ_SLOT];
static staty_t st;
static void jedz(int s, int v10)
{
    for (int i = 0; i < s; i++) {
        staty_wej_t w = { .v10 = v10, .hr = -1, .pwr = -1, .cad = -1 };
        staty_krok(&st, &w, 1000);
        dod_wej_t d = { .dt_ms = 1000, .st = &st, .v10 = v10 };
        dod_krok(&d);
    }
}
int main(void)
{
    memset(fl, 0xFF, sizeof fl);
    prz_t p; uint32_t nr = 0;
    OK(prz_najnowszy(fl, &p, &nr) < 0 && prz_wolne(fl) == 0 && prz_do_kasowania(fl) < 0, "pusty obszar");
    for (uint32_t k = 1; k <= 300; k++) {                 /* dlugie zycie: kasowanie tylko "przy starcie" co 30 zapisow (wpis 32 slowa) */
        prz_t z = { .m = { k * 1000, 2, 3, 0, 0, 0, 77 }, .s = { 4, 5, 6 }, .serw_m = { 7, 8, 9, 0, 0, 0, 10 } };
        int w = prz_wolne(fl);
        OK(w >= 0, "brak miejsca przy zapisie %u", k);
        if (w < 0) break;
        prz_spakuj(&z, k, fl + w * PRZ_SLOT);
        OK(prz_najnowszy(fl, &p, &nr) == w && nr == k && p.m[0] == k * 1000 && p.serw_m[2] == 9 && p.m[6] == 77 && p.serw_m[6] == 10, "odczyt %u", k);
        if (k % 30 == 0) { int s = prz_do_kasowania(fl); if (s >= 0) memset(fl + s * PRZ_NA_STR * PRZ_SLOT, 0xFF, PRZ_NA_STR * PRZ_SLOT * 4); OK(prz_najnowszy(fl, &p, &nr) >= 0 && nr == k, "kasowanie nie rusza najnowszego"); }
    }
    { int w = prz_najnowszy(fl, &p, &nr); uint32_t n0 = nr; fl[w * PRZ_SLOT + 2] ^= 4; OK(prz_najnowszy(fl, &p, &nr) >= 0 && nr == n0 - 1, "uszkodzony wpis -> poprzedni"); }

    {   /* prawdziwy uklad z v0.57 - 11 wpisow po 16 slow, 3 kola; potem nowe wpisy az do zmiany strony */
        memset(fl, 0xFF, sizeof fl);
        for (uint32_t k = 1; k <= 11; k++) {
            uint32_t *b = fl + (k - 1) * 16, h = 2166136261u; memset(b, 0, 64);
            b[0] = 0x31525A50u; b[1] = k; b[2] = k * 100; b[3] = 20; b[4] = 30; b[5] = 40; b[6] = 50; b[7] = 60; b[8] = 70; b[9] = 80; b[10] = 90;
            for (int i = 0; i < 15; i++) { h ^= b[i]; h *= 16777619u; }
            b[15] = h;
        }
        OK(prz_najnowszy(fl, &p, &nr) == 5 && nr == 11 && p.m[0] == 1100 && p.m[2] == 30 && p.s[0] == 40 && p.serw_m[2] == 90 && p.m[3] == 0 && p.serw_m[6] == 0, "stary zapis czytelny");
        OK(prz_wolne(fl) == 6 && prz_do_kasowania(fl) < 0, "nowy wpis za starymi, starych nie kasuje");
        p.m[6] = 5; for (uint32_t k = 12; k < 50; k++) { int w = prz_wolne(fl); prz_spakuj(&p, k, fl + w * PRZ_SLOT); }
        OK(prz_najnowszy(fl, &p, &nr) == 43 && nr == 49 && p.m[0] == 1100 && p.m[6] == 5 && prz_do_kasowania(fl) == 0, "przejscie na druga strone, przebieg zostaje");
        for (uint32_t k = 50; prz_wolne(fl) >= 0; k++) prz_spakuj(&p, k, fl + prz_wolne(fl) * PRZ_SLOT);
        uint32_t n2; OK(prz_do_kasowania(fl) == 0 && prz_najnowszy(fl, &p, &n2) == 63, "pelne strony: do kasowania ta bez najnowszego");
        memset(fl, 0xFF, PRZ_NA_STR * PRZ_SLOT * 4); OK(prz_wolne(fl) == 0 && prz_najnowszy(fl, &p, &nr) == 63 && nr == n2 && p.m[0] == 1100, "po kasowaniu (wylaczanie) jest miejsce, przebieg zostaje");
    }

    {   /* wpis z v0.58 (7 kol) */
        memset(fl, 0xFF, sizeof fl); uint32_t h = 2166136261u; memset(fl, 0, 128);
        fl[0] = 0x32525A50u; fl[1] = 4; for (int i = 0; i < 21; i++) fl[2 + i] = (uint32_t)i + 1;
        for (int i = 0; i < 31; i++) { h ^= fl[i]; h *= 16777619u; }
        fl[31] = h;
        OK(prz_najnowszy(fl, &p, &nr) == 0 && nr == 4 && p.m[6] == 7 && p.m[7] == 0 && p.s[0] == 8 && p.serw_m[6] == 21 && p.serw_m[8] == 0, "zapis 7 kol czytelny");
        p.m[8] = 99; p.serw_m[8] = 98; prz_spakuj(&p, 5, fl + 32); OK(prz_najnowszy(fl, &p, &nr) == 1 && p.m[8] == 99 && p.serw_m[8] == 98 && p.serw_m[6] == 21, "9 kol: zapis i odczyt");
    }

    staty_init(&st); st.auto_start = true; st.auto_pauza = true; dod_start();
    jedz(3601, 360);                                       /* 10 m/s */
    OK(prz.m[0] >= 35950 && prz.m[0] <= 36010, "36 km/h x 1 h = 36 km, jest %lu", (unsigned long)prz.m[0]);
    OK(prz.s[0] >= 3590 && prz.s[0] <= 3601, "czas %lu", (unsigned long)prz.s[0]);
    OK(prz_brudny, "zapis zlecony"); prz_brudny = false;
    sj_w[SJ_KOLO_ROZM] = 1; uint32_t m0 = prz.m[0]; jedz(100, 360);
    OK(prz.m[0] == m0 && prz.m[1] >= 990 && prz.m[1] <= 1010, "drugi rower osobno %lu", (unsigned long)prz.m[1]);
    dod_sym.wl = true; m0 = prz.m[1]; jedz(100, 360); dod_sym.wl = false; jedz(1, 360); OK(prz.m[1] == m0, "udawana jazda nie liczy");
    staty_koniec(&st); st.auto_start = true; jedz(101, 360); OK(prz.m[1] >= m0 + 970 && prz.m[1] <= m0 + 1010, "po koncu jazdy liczy dalej bez skoku %lu", (unsigned long)(prz.m[1] - m0));
    char b[900]; char *a[2] = { "km", "12000" };
    dod_rower.tekst(b, sizeof b, 2, a); OK(prz.m[1] == 12000000u, "ustawienie przebiegu");
    fun_dane_t fd = { 0 }; char v[16];
    dod_wartosc(2500, &fd, v, sizeof v); OK(!strcmp(v, "12000"), "pole %s", v);
    char t[28]; int dz; while (dod_alarm_pop(t, sizeof t, &dz)) { }
    sj_w[SJ_SERWIS_KM] = 1; staty_koniec(&st); st.auto_start = true; jedz(60, 360);
    int n = 0; while (dod_alarm_pop(t, sizeof t, &dz)) if (!strncmp(t, "Nasmaruj", 8)) n++;
    OK(n == 1, "przypomnienie raz (%d)", n);
    a[0] = "smar"; dod_rower.tekst(b, sizeof b, 1, a); staty_koniec(&st); st.auto_start = true; jedz(60, 360);
    n = 0; while (dod_alarm_pop(t, sizeof t, &dz)) n++;
    OK(n == 0, "po smarowaniu cisza");
    printf("dod_rower: OK (%d bledow)\n", bl);
    return bl != 0;
}
