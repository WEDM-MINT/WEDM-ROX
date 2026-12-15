/* test_dod_ekran.c - testy grupy "ekran". Wartosci policzone recznie. */
#include "../dodatki.h"
#include "../rys.h"
#include "../krzyz.h"
#include <stdio.h>
#include <string.h>

static int bl;
#define CHK(c) do { if (!(c)) { printf("BLAD %d: %s\n", __LINE__, #c); bl++; } } while (0)
static staty_t st;
static uint32_t now;

static void nowy(void) { staty_init(&st); now = 0; dod_ekran.zeruj(); }
/* jedna sekunda (albo dt ms) jazdy z zadanymi odczytami */
static void tik(int v10, int hr, int pwr, int dt)
{
    staty_wej_t w = { .v10 = v10, .hr = hr, .pwr = pwr, .cad = -1, .alt = 100, .alt_ok = true };
    staty_krok(&st, &w, (uint32_t)dt);
    now += (uint32_t)dt;
    dod_wej_t d = { .now_ms = now, .dt_ms = (uint32_t)dt, .st = &st, .v10 = v10, .hr = hr, .pwr = pwr, .cad = -1, .alt_cm = 10000, .alt_ok = true,
                    .bat_pct = 80, .fix = 1, .sat = 9, .zegar_ok = true, .godz = 10, .min = 0, .kolo_czuj = true };
    dod_ekran.krok(&d);
}
static void jedz(int s, int v10, int hr, int pwr) { for (int i = 0; i < s; i++) tik(v10, hr, pwr, 1000); }
static fun_dane_t fd(int v10, int godz, int min)
{
    return (fun_dane_t){ .st = &st, .v10 = v10, .hr = -1, .pwr = -1, .cad = -1, .godz = godz, .min = min, .zegar_ok = true, .bat = 80 };
}
static bool pole(uint16_t id, int v10, char *b, int n) { fun_dane_t d = fd(v10, 10, 0); return dod_ekran.wartosc(id, &d, b, n); }
static bool ekr(uint16_t id) { return dod_ekran.rysuj(id); }
static char tb[160];
static const char *cmd2(const char *a, const char *c) { char *av[3] = { (char *)a, (char *)c, 0 }; dod_ekran.tekst(tb, sizeof tb, c ? 2 : 1, av); return tb; }
static const char *cmd(const char *a) { return cmd2(a, 0); }
static char al[8][32]; static int nal;
static void zbierz(void) { int dz; nal = 0; while (nal < 8 && dod_alarm_pop(al[nal], sizeof al[nal], &dz)) nal++; }
static bool ok_dlugo(void) { return dod_ekran.klawisz(KRZ_K_OK, KRZ_DLUGO); }

int main(void)
{
    char b[24];
    (void)pole; (void)b;
    /* ---- 1: podsumowanie ---- */
    nowy();
    CHK(ekr(1400));                 /* bez jazdy: same kreski, ale rysuje sie */
    CHK(!ekr(1499));
    jedz(3600, 300, 140, 200);      /* 1 h x 30 km/h = 30 km */
    CHK(ekr(1400));
    CHK(st.jazda.dyst_mm == 29998800u);   /* 300 x 1000 / 36 = 8333 mm na sekunde (obciecie jak w staty.c) */
    /* 30 km/h przez 1 h: dyst 29.99 (obciecie), czas 1:00:00, srednia 29.9, moc 200, tetno 140; podjazd 0 (stala wysokosc 100 m) */
    CHK(!strcmp(cmd("sum"), "dyst 29.99 czas 1:00:00 sr 29.9 podj 0 moc 200 hr 140\n"));
    nowy();
    CHK(!strcmp(cmd("sum"), "dyst -- czas -- sr -- podj -- moc -- hr --\n"));   /* po starcie licznika, bez jazdy */
    jedz(10, 250, -1, -1);          /* bez czujnikow mocy i tetna: kreski, nie zera */
    CHK(!strncmp(cmd("sum"), "dyst 0.06 czas 0:10 sr 24.9 podj 0 moc -- hr --", 46));
    for (int i = 0; i < 30000; i++) tik(500, 190, 400, 1000);   /* 8 h 20 min: bez przepelnien */
    CHK(st.jazda.dyst_mm > 416000000u && st.jazda.dyst_mm < 417000000u);
    cmd("sum"); CHK(strstr(tb, "dyst 416.7 czas 8:20:10 sr 49.9") != 0);
    CHK(ekr(1400));
    jedz(5, 300, 150, 200);         /* kroki z dt != 1000 */
    tik(300, 150, 200, 3000); tik(300, 150, 200, 950);
    CHK(ekr(1400));

    /* ---- 2: predkosc wzgledem sredniej ---- */
    nowy();
    CHK(!pole(2400, 300, b, sizeof b));                           /* przed jazda: false (szkielet wpisze "--") */
    jedz(100, 250, 140, 100);                                  /* srednia 24.9 (69444 mm w 10 s, obciecie) */
    CHK(pole(2400, 300, b, sizeof b));
    CHK(!strcmp(b, "+5.1"));                                   /* 300 - 249 */
    CHK(pole(2400, 200, b, sizeof b) && !strcmp(b, "-4.9"));   /* 200 - 249 */
    CHK(pole(2400, 249, b, sizeof b) && !strcmp(b, "+0.0"));
    CHK(!pole(2400, -1, b, sizeof b));                         /* brak predkosci */
    CHK(ekr(1401));
    tik(0, -1, -1, 1000);                                      /* postoj: pole = -sr, ekran sie rysuje */
    CHK(pole(2400, 0, b, sizeof b) && b[0] == '-');
    CHK(ekr(1401));
    nowy();
    CHK(ekr(1401));                                            /* bez jazdy: kreski */
    jedz(30000, 500, 140, 100);
    CHK(pole(2400, 800, b, sizeof b) && !strcmp(b, "+30.1")); /* 8 h 20 min, srednia 49.9 */
    CHK(ekr(1401));

    /* ---- 3: okrazenia ---- */
    nowy();
    CHK(ekr(1402));                                            /* brak okrazen */
    CHK(!strcmp(cmd("okr"), "okr 0:\n"));
    jedz(100, 300, 140, 200);                                  /* okr. 1: 100 s, 29.9 km/h, 200 W */
    CHK(!strcmp(cmd("okr"), "okr 0:\n"));                      /* jeszcze trwa */
    staty_okrazenie(&st);
    jedz(60, 360, 150, 300);                                   /* okr. 2: 60 s, 36 km/h (360x1000/36 = 10000 mm/s = 36.0), 300 W */
    CHK(!strcmp(cmd("okr"), "okr 1: #1 100s 29.9 200W\n"));
    staty_okrazenie(&st); staty_okrazenie(&st);                 /* dwa kliki w jednej sekundzie = jedno okrazenie wpisane */
    jedz(30, 200, -1, -1);                                     /* okr. 4: bez mocy */
    CHK(strstr(cmd("okr"), "okr 2: #2 60s 36.0 300W #1 100s 29.9 200W") != 0);
    staty_okrazenie(&st);
    tik(200, -1, -1, 1000);
    CHK(!strncmp(cmd("okr"), "okr 3: #4 30s 19.9 -1W #2", 25));
    for (int i = 0; i < 9; i++) { jedz(20, 250, 120, 150); staty_okrazenie(&st); }
    jedz(1, 250, 120, 150);
    cmd("okr"); CHK(strncmp(tb, "okr 5:", 6) == 0);            /* najwyzej 5, najnowsze pierwsze */
    CHK(ekr(1402));
    for (int i = 0; i < 4; i++) { tik(100, -1, -1, 1000); }
    jedz(4000, 100, 100, 50); staty_okrazenie(&st); jedz(2, 100, 100, 50);   /* okrazenie ponad godzine */
    CHK(ekr(1402));
    staty_koniec(&st);                                         /* koniec jazdy zeruje licznik okrazen */
    tik(0, -1, -1, 1000);
    nowy();
    CHK(!strcmp(cmd("okr"), "okr 0:\n"));
    tik(250, 100, 100, 1000); staty_okrazenie(&st); tik(250, 100, 100, 1000);   /* okrazenie 1 s */
    CHK(!strcmp(cmd("okr"), "okr 1: #1 1s 24.9 100W\n"));
    nowy(); tik(250, 100, 100, 1000); tik(250, 100, 100, 500); tik(250, 100, 100, 3000);   /* dt != 1000 */
    staty_okrazenie(&st); tik(250, 100, 100, 950);
    CHK(!strcmp(cmd("okr"), "okr 1: #1 4s 24.9 100W\n"));

    /* ---- 4: cel dystansu ---- */
    nowy();
    sj_w[SJ_EK_CEL_KM] = 0;
    jedz(100, 360, 140, 100);                                  /* 36 km/h x 100 s = 1000000 mm... (10000 mm/s) = 1 km */
    CHK(!pole(2401, 360, b, sizeof b) && !pole(2402, 360, b, sizeof b));   /* cel wylaczony */
    sj_w[SJ_EK_CEL_KM] = 10;
    CHK(pole(2401, 360, b, sizeof b) && !strcmp(b, "9.0"));  /* 10 km - 1.00 km */
    /* dojazd: zostalo 9 km przy sredniej 36.0 km/h = 900 s = 15 min; zegar 10:00:00 -> 10:15 */
    CHK(pole(2402, 360, b, sizeof b) && !strcmp(b, "10:15"));
    { fun_dane_t d = fd(360, 23, 50); d.sek = 59; CHK(dod_ekran.wartosc(2402, &d, b, sizeof b) && !strcmp(b, "00:05")); }   /* 23:50:59 + 15:00 = 00:05:59, pokazuje pelne minuty */
    { fun_dane_t d = fd(360, 10, 0); d.zegar_ok = false; CHK(!dod_ekran.wartosc(2402, &d, b, sizeof b)); }
    jedz(900, 360, 140, 100);                                  /* razem 1000 s = 10 km: cel osiagniety */
    CHK(pole(2401, 360, b, sizeof b) && !strcmp(b, "0.0"));
    CHK(pole(2402, 360, b, sizeof b) && !strcmp(b, "10:00"));  /* jestes na miejscu: godzina biezaca */
    jedz(100, 360, 140, 100);
    CHK(pole(2401, 360, b, sizeof b) && !strcmp(b, "0.0"));   /* po celu nie ma wartosci ujemnych */
    nowy();
    CHK(!pole(2401, 0, b, sizeof b));                          /* bez jazdy */
    sj_w[SJ_EK_CEL_KM] = 2000;
    jedz(30000, 500, 140, 100);                                /* 8 h 20 min x 50 km/h = 416 km */
    CHK(pole(2401, 500, b, sizeof b) && !strcmp(b, "1583"));
    CHK(pole(2402, 500, b, sizeof b));                         /* 31 h do celu: godzina jest dobowa, bez przepelnienia */
    sj_w[SJ_EK_CEL_KM] = 0;

    /* ---- 5: cel sredniej ---- */
    nowy();
    sj_w[SJ_EK_CEL_V] = 0;
    jedz(100, 360, 140, 100);                                  /* 1 000 000 mm w 100 s */
    CHK(!pole(2403, 360, b, sizeof b));                        /* cel wylaczony */
    sj_w[SJ_EK_CEL_V] = 300;                                   /* partner 30 km/h: 833333 mm, roznica 166667 mm = 20 s */
    CHK(pole(2403, 360, b, sizeof b) && !strcmp(b, "+0:20"));
    sj_w[SJ_EK_CEL_V] = 400;                                   /* partner 40 km/h: 1111111 mm, roznica -111111 mm przy 11111 mm/s = -10 s */
    CHK(pole(2403, 360, b, sizeof b) && !strcmp(b, "-0:10"));
    sj_w[SJ_EK_CEL_V] = 360;                                   /* srednia rowna celowi */
    CHK(pole(2403, 360, b, sizeof b) && !strcmp(b, "+0:00"));
    sj_w[SJ_EK_CEL_V] = 500;
    jedz(500, 0, -1, -1);                                      /* postoj (auto-pauza) nie dolicza czasu partnerowi */
    CHK(pole(2403, 0, b, sizeof b));
    tik(360, 140, 100, 3000); tik(360, 140, 100, 950);         /* dt != 1000 */
    CHK(pole(2403, 360, b, sizeof b));
    nowy();
    CHK(!pole(2403, 0, b, sizeof b));                          /* bez jazdy */
    sj_w[SJ_EK_CEL_V] = 10;                                    /* partner 1 km/h, jazda 8 h 20 min x 50 km/h: dlugo przed planem */
    jedz(30000, 500, 140, 100);
    CHK(pole(2403, 500, b, sizeof b) && !strcmp(b, "+99:59")); /* obciete do 99:59, bez przepelnienia */
    sj_w[SJ_EK_CEL_V] = 500;                                   /* 50 km/h: zero, trzeba sie zmiescic w zaokragleniu */
    CHK(pole(2403, 500, b, sizeof b) && b[1] == '0');   /* obciecie mm w staty daje ulamek sekundy: -0:00 albo +0:00 */
    sj_w[SJ_EK_CEL_V] = 0;

    /* ---- 6: wykres predkosci ---- */
    nowy();
    CHK(ekr(1403));                                            /* pusty */
    CHK(!strcmp(cmd("wyk"), "wyk 0:\n"));
    jedz(12, 300, 140, 100);                                   /* 2 pelne slupki po 5 s i niepelny 2 s */
    CHK(!strcmp(cmd("wyk"), "wyk 2: 300 300 300\n"));
    jedz(5, 100, 140, 100);                                    /* slupek 3: 3 s po 300 (reszta poprzedniego) + 2 s... nowe 5 s: 2 s 300 + 3 s 100 */
    CHK(!strcmp(cmd("wyk"), "wyk 3: 100 180 300 300\n"));
    CHK(ekr(1403));
    nowy();
    tik(200, 100, 100, 3000); tik(400, 100, 100, 3000);        /* dt != 1000: slupek zamyka sie po 6 s, srednia wazona czasem (200+400)/2 */
    CHK(!strcmp(cmd("wyk"), "wyk 1: 300\n"));
    tik(0, -1, -1, 1000);                                      /* brak odczytu nie psuje */
    tik(-1, -1, -1, 1000);
    CHK(ekr(1403));
    nowy();
    jedz(36000, 500, 140, 100);                                /* 10 h: nie wychodzi poza 120 slupkow */
    cmd("wyk"); CHK(strncmp(tb, "wyk 120: 500 500", 16) == 0);
    CHK(ekr(1403));
    jedz(20, 0, 0, 0);                                         /* postoj: auto-pauza, os czasu stoi */
    jedz(7, 3000, 0, 0);                                       /* v10 skrajne 300 km/h: bez przepelnienia uint16 */
    CHK(ekr(1403));

    /* ---- 7: odcinki co 5 km ---- */
    nowy();
    CHK(ekr(1404));
    jedz(499, 360, 140, 100);
    CHK(!strcmp(cmd("odc"), "odc 0:\n"));
    jedz(501, 360, 140, 100);                                  /* 36 km/h = 10000 mm/s: 5 km co 500 s, razem 10 km */
    CHK(!strcmp(cmd("odc"), "odc 2: #10 36.0 #5 36.0\n"));
    jedz(901, 200, 140, 100);                                  /* 5555 mm/s: 5 km w 900,09 s (interpolacja) = 199.98 -> 19.9 */
    CHK(!strncmp(cmd("odc"), "odc 3: #15 19.9 #10 36.0 #5 36.0", 32));
    CHK(ekr(1404));
    jedz(20, 0, -1, -1);                                       /* postoj nie zmienia odcinka */
    CHK(!strncmp(cmd("odc"), "odc 3: #15", 10));
    tik(3000, 150, 100, 1000);                                 /* skok: wiele granic naraz nie zawiesza petli */
    nowy();
    for (int i = 0; i < 18000; i++) tik(500, 140, 100, 3000);    /* dt = 3 s */
    cmd("odc"); CHK(strncmp(tb, "odc 6: #", 8) == 0);          /* 15 h x 50 km/h = 750 km -> 150 odcinkow, trzymamy 6 */
    CHK(ekr(1404));
    nowy();
    jedz(10, 300, -1, -1); staty_koniec(&st);                  /* koniec jazdy w srodku: stan sie zeruje */
    tik(100, -1, -1, 1000);
    jedz(40000, 1000, 140, 100);                               /* 100 km/h x 11 h = 1111 km */
    cmd("odc"); CHK(strncmp(tb, "odc 6: #1110 100.0 #1105", 24) == 0 || strncmp(tb, "odc 6: #1110 99.", 16) == 0);

    /* ---- 8: interwaly ---- */
    nowy(); zbierz();
    sj_w[SJ_EK_INT_PRACA] = 5; sj_w[SJ_EK_INT_ODP] = 3; sj_w[SJ_EK_INT_POWT] = 2;
    CHK(!ok_dlugo());                                          /* ekran nigdy nie byl widoczny: przycisk nie jest zjadany */
    CHK(ekr(1405));                                            /* ekran widoczny */
    CHK(!dod_ekran.klawisz(KRZ_K_OK, KRZ_KROTKO) && !dod_ekran.klawisz(KRZ_K_BK, KRZ_DLUGO) && !dod_ekran.klawisz(KRZ_K_PLUS, KRZ_DLUGO));   /* inne przyciski zostaja krzyzowce */
    CHK(ok_dlugo());                                           /* start */
    zbierz(); CHK(nal == 1 && !strcmp(al[0], ""));   /* ekran widoczny: sam dzwiek, bez napisu */
    CHK(strstr(cmd("int"), "faza 1 nr 1 zostalo 5000") != 0);
    CHK(ekr(1405));
    tik(0, -1, -1, 1000);                                      /* ekran 1405 widoczny, bo rysuj byl po poprzednim kroku */
    CHK(strstr(cmd("int"), "zostalo 4000") != 0);
    tik(0, -1, -1, 1000); tik(0, -1, -1, 1000); tik(0, -1, -1, 1000);
    zbierz(); CHK(strstr(cmd("int"), "zostalo 1000") != 0 && nal == 0);
    tik(0, -1, -1, 1000);                                      /* 5 s minelo: odpoczynek */
    zbierz(); CHK(nal == 1 && !strcmp(al[0], "Odpoczynek 1/2"));
    CHK(strstr(cmd("int"), "faza 2 nr 1 zostalo 3000") != 0);
    CHK(ekr(1405));
    tik(0, -1, -1, 3000);                                      /* dt = 3 s zamyka cala faze */
    zbierz(); CHK(nal == 1 && !strcmp(al[0], ""));
    tik(0, -1, -1, 5000);
    zbierz(); CHK(nal == 1 && !strcmp(al[0], "Koniec interwa\xC5\x82\xC3\xB3w"));   /* po ostatniej pracy bez odpoczynku */
    CHK(strstr(cmd("int"), "faza 3") != 0);
    CHK(ekr(1405)); tik(0, -1, -1, 1000);
    CHK(ok_dlugo());                                           /* po koncu: od nowa */
    zbierz(); CHK(nal == 1 && !strcmp(al[0], ""));
    tik(0, -1, -1, 1000);
    CHK(ekr(1405)); tik(0, -1, -1, 1000);
    CHK(ok_dlugo());                                           /* w trakcie: stop */
    CHK(strstr(cmd("int"), "faza 0 nr 0") != 0);
    zbierz(); CHK(nal == 1 && !strcmp(al[0], "Stop interwa\xC5\x82\xC3\xB3w"));
    CHK(ekr(1405));
    /* ekran zniknal: po dwoch krokach OK dlugo wraca do krzyzowki */
    tik(0, -1, -1, 1000); CHK(ok_dlugo()); zbierz();
    cmd2("int", "stop");
    tik(0, -1, -1, 1000); tik(0, -1, -1, 1000);
    CHK(!ok_dlugo());
    /* odpoczynek 0: praca od razu po pracy; skrajne 99 powtorzen x 3600 s, dt 600 s */
    sj_w[SJ_EK_INT_ODP] = 0; sj_w[SJ_EK_INT_POWT] = 3; sj_w[SJ_EK_INT_PRACA] = 1;
    cmd2("int", "start"); zbierz();
    tik(0, -1, -1, 2500);                                      /* 2,5 s = dwie prace po 1 s i pol trzeciej */
    zbierz(); CHK(nal == 2 && !strcmp(al[0], "Praca 2/3") && !strcmp(al[1], "Praca 3/3"));
    tik(0, -1, -1, 1000);
    zbierz(); CHK(nal == 1 && !strcmp(al[0], "Koniec interwa\xC5\x82\xC3\xB3w"));
    sj_w[SJ_EK_INT_PRACA] = 3600; sj_w[SJ_EK_INT_POWT] = 99; sj_w[SJ_EK_INT_ODP] = 3600;
    cmd2("int", "start"); zbierz();
    for (int i = 0; i < 2000; i++) { tik(0, -1, -1, 600000); zbierz(); }
    CHK(strstr(cmd("int"), "faza 3") != 0);                    /* 2000 x 10 min = 333 h > 99 x 2 h: skonczone, bez zawieszenia */
    CHK(ekr(1405));
    nowy(); CHK(strstr(cmd("int"), "faza 0") != 0);            /* nowa jazda po koncu zeruje stan koncowy */
    sj_w[SJ_EK_INT_PRACA] = 30; sj_w[SJ_EK_INT_ODP] = 30; sj_w[SJ_EK_INT_POWT] = 8;

    /* ---- 9: gotowosc do jazdy ---- */
    nowy();
    CHK(ekr(1406));
    jedz(2, 300, 140, 200);                                    /* tik(): fix 1, 9 sat., bateria 80 %, czujnik kola */
    CHK(!strcmp(cmd("got"), "got gps 2/9 bat 2/80 hr 2/140 moc 2/200 kolo 2\n"));
    { dod_wej_t d = { .now_ms = now + 1000, .dt_ms = 1000, .st = &st, .v10 = 0, .hr = -1, .pwr = -1, .cad = -1, .bat_pct = 20, .fix = 0, .sat = 3, .kolo_czuj = false };
      dod_ekran.krok(&d);
      CHK(!strcmp(cmd("got"), "got gps 0/3 bat 1/20 hr 0/-1 moc 0/-1 kolo 0\n")); CHK(ekr(1406));
      d.bat_pct = 14; d.pwr = 0; d.hr = 1; d.fix = 3; dod_ekran.krok(&d);
      CHK(!strcmp(cmd("got"), "got gps 2/3 bat 0/14 hr 2/1 moc 2/0 kolo 0\n"));   /* 0 W to jest czujnik; bateria 14 % czerwona */
      d.bat_pct = 30; d.sat = -1; dod_ekran.krok(&d);
      CHK(strstr(cmd("got"), "bat 2/30") != 0 && strstr(cmd("got"), "gps 2/-1") != 0); CHK(ekr(1406));
      d.bat_pct = -1; dod_ekran.krok(&d);
      CHK(strstr(cmd("got"), "bat 0/-1") != 0); CHK(ekr(1406));
      d.bat_pct = 100; d.hr = 255; d.pwr = 2999; dod_ekran.krok(&d); CHK(ekr(1406)); }

    /* ---- 10: czas w ruchu i postojow ---- */
    nowy();
    CHK(!pole(2404, 0, b, sizeof b) && !pole(2405, 0, b, sizeof b));   /* przed jazda */
    jedz(60, 300, 140, 100);                                   /* 60 s ruchu */
    CHK(pole(2404, 300, b, sizeof b) && !strcmp(b, "100"));
    CHK(pole(2405, 300, b, sizeof b) && !strcmp(b, "0:00"));
    jedz(20, 0, -1, -1);                                       /* auto-pauza po 3 s wolnej jazdy: czas jazdy stoi, calosc idzie */
    /* staty: auto-pauza wchodzi po 3 s wolnej jazdy (tych 3 s jeszcze liczy do jazdy): jazda 63 s, calosc 80 s, postoj 17 s ... sprawdzone liczbami z staty */
    CHK(pole(2404, 0, b, sizeof b));
    int jaz = (int)(st.jazda.czas_ms / 1000), cal = (int)(st.czas_calk_ms / 1000);
    CHK(cal == 80 && jaz >= 60 && jaz <= 63);
    { char e[16]; snprintf(e, sizeof e, "%d", (jaz * 100 * 2 + cal) / (2 * cal)); CHK(!strcmp(b, e)); }   /* zaokraglony procent */
    { char e[16]; snprintf(e, sizeof e, "0:%02d", cal - jaz); CHK(pole(2405, 0, b, sizeof b) && !strcmp(b, e)); }
    staty_start_pauza(&st); jedz(10, 0, -1, -1);               /* reczna pauza: tez postoj */
    CHK(st.stan == ST_PAUZA);
    CHK(pole(2405, 0, b, sizeof b));
    { char e[16]; snprintf(e, sizeof e, "0:%02d", 90 - jaz); CHK(!strcmp(b, e)); }
    nowy();
    jedz(30000, 500, 140, 100); jedz(7200, 0, -1, -1);         /* 8 h 20 min jazdy i 2 h postoju */
    CHK(pole(2404, 0, b, sizeof b) && !strcmp(b, "81"));       /* 30000 / 37200 = 80,6 % */
    { int j2 = (int)(st.jazda.czas_ms / 1000), c2 = (int)(st.czas_calk_ms / 1000), po = c2 - j2; char e[16];
      CHK(c2 == 37200 && j2 >= 30000 && j2 <= 30003);
      snprintf(e, sizeof e, "%d:%02d:%02d", po / 3600, po / 60 % 60, po % 60); CHK(pole(2405, 0, b, sizeof b) && !strcmp(b, e)); }
    tik(0, -1, -1, 3000); tik(0, -1, -1, 950);                 /* dt != 1000 */
    CHK(pole(2404, 0, b, sizeof b));

    printf("dod_ekran: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl ? 1 : 0;
}
