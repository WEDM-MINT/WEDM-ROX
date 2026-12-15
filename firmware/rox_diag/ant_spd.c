/* ant_spd.c - patrz ant_spd.h */
#include "ant_spd.h"

uint32_t spd_krok_spadku_ms = 500;   /* ustawia main.c z nastawy v_spadek */
uint32_t spd_okno_sr_ms = 1000;      /* ustawia main.c z nastawy v_srednia */

static void hist_zeruj(spd_t *s) { for (int i = 0; i < 8; i++) s->hv[i] = 0; }
/* Srednia z obrotow odebranych w ostatnim oknie (zawsze z ostatnim). Na jezdzie probnej
 * liczba na ekranie zawracala gora-dol w ciagu 1 s ok. 15 razy/min (surowo), 2/min z sama histereza 0,5/0,3,
 * 0,3/min ze srednia z obrotow z 1 s + histereza, przy tym samym bledzie. Srednia wazona czasem (co odczyt)
 * wypadla gorzej - przesuwa sie plynnie i czesciej przekracza progi. */
static uint16_t hist_sr(const spd_t *s)
{
    uint8_t ost = (uint8_t)((s->hi + 7) & 7);
    uint32_t suma = 0, n = 0, t0 = s->ht[ost];
    for (int i = 0; i < 8; i++)
        if (s->hv[i] && (i == ost || t0 - s->ht[i] < spd_okno_sr_ms)) { suma += s->hv[i]; n++; }
    return n ? (uint16_t)((suma + n / 2) / n) : s->kmh10;
}

void spd_update(spd_t *s, const uint8_t d[8], uint32_t now_ms, uint32_t wheel_mm)
{
    uint16_t t = (uint16_t)(d[4] | (d[5] << 8)), n = (uint16_t)(d[6] | (d[7] << 8));
    /* nowa baza (start albo przerwa w odbiorze > 5 s, have=false u wolajacego): nie wiemy, co bylo - od zera */
    if (!s->have) { s->moving = false; s->kmh10 = 0; }
    /* dawniej 0 po 3 s bez obrotu (2,5 km/h to nie 0). Zostaje tylko granica formatu: czas ma 16 bit
     * po 1/1024 s i po 64 s sie zawija - po 60 s bez obrotu roznicy czasu nie da sie juz policzyc.
     * Sprawdzane PRZED nowa para - inaczej obrot po dlugim postoju dawal predkosc z zawinietego czasu. */
    if (s->moving && now_ms - s->t_move > SPD_MAX_PRZERWA_MS) { s->kmh10 = 0; s->moving = false; }
    if (s->have && t != s->t) {
        uint16_t dn = (uint16_t)(n - s->n), dt = (uint16_t)(t - s->t);   /* zawijanie 16 bit */
        /* Pierwszy obrot po postoju: dt obejmuje czas stania (a po ponad 64 s
         * licznik czasu czujnika sie zawija), wiec predkosci z niego nie ma -
         * tylko punkt startu; wynik po drugim obrocie. */
        if (!s->moving) { s->total += dn < 50 ? dn : 0; s->t_move = now_ms; s->moving = true; s->kmh10 = 0; dn = 0; }
        /* (postoj ma wynikac z informacji czujnika albo GPS, nie z odczekania):
         * nowy czas bez nowego obrotu w trakcie jazdy = czujnik zglasza zatrzymanie (SPD70W tak robi przy STOP,
         * takze przez BLE CSC). Po postoju ten sam znak oznacza ruszenie - obsluguje go galaz wyzej. */
        else if (dn == 0) { s->kmh10 = 0; s->moving = false; }
        if (dt && dn && dn < 50) {
            /* liczone w 64 bitach: dn=1, dt=1 nie przepelnia */
            uint64_t v = (uint64_t)dn * wheel_mm * 1024u * 36u / ((uint64_t)dt * 1000u);
            if (v <= SPD_MAX_KMH10) {
                s->kmh10 = (uint16_t)v;
                s->hv[s->hi] = (uint16_t)v; s->ht[s->hi] = now_ms; s->hi = (uint8_t)((s->hi + 1) & 7);
                s->per_ms = (uint32_t)dt * 1000u / 1024u / dn;
                s->total += dn;
                s->t_move = now_ms;
                s->moving = true;
            }
        }
    }
    /* strona 5 ANT+ (bajt 1 bit 0 = stoi) - postoj zgloszony przez czujnik */
    if ((d[0] & 0x7Fu) == 5u && (d[1] & 1u) && s->moving) { s->kmh10 = 0; s->moving = false; }
    if (!s->moving) hist_zeruj(s);   /* postoj: srednia od nowa */
    s->t = t; s->n = n; s->have = true;
}

uint16_t spd_shown(const spd_t *s, uint32_t now_ms, uint32_t wheel_mm)
{
    uint32_t el = now_ms - s->t_move;              /* ms od ostatniego nowego obrotu */
    if (!s->moving || s->kmh10 == 0) return 0;
    if (el > SPD_MAX_PRZERWA_MS) return 0;           /* granica zawijania czasu (bez nowych stron) */
    /* el liczymy od ODEBRANIA strony, a strony
     * przychodza co ok. 250 ms (zgubiona: 500 ms). Przy 60 km/h obrot trwa 126 ms, wiec samo czekanie
     * na nastepna strone wygladalo jak hamowanie (pokazywalo 19-30 km/h). Ograniczenie dopiero, gdy
     * minal czas obrotu + odstep stron z zapasem na jedna zgubiona strone. */
    /* zapas 800 ms = dwie zgubione strony (3 x 248 ms).
     * Wczesniej 550 ms i zero po 1,5 okresu - to maskowalo wade czujnika SPD70, a przy poprawnym czujniku
     * dwie zgubione strony dawaly falszywe 0.0 w jezdzie (symulacja 10-70 km/h). Koszt: zero ok. 0,3-0,7 s pozniej. */
    const uint32_t ODSTEP = 800u;
    uint16_t v = spd_okno_sr_ms ? hist_sr(s) : s->kmh10;
    if (el <= s->per_ms + ODSTEP) return v;
    /*
     * granica liczona co spd_krok_spadku_ms, nie przy kazdym rysowaniu (co 60 ms) - spadek skokami jak coraz
     * rzadsze obroty. Pierwszy skok krok po koncu trzymania. */
    if (spd_krok_spadku_ms) { uint32_t h = s->per_ms + ODSTEP; el = h + (el - h) / spd_krok_spadku_ms * spd_krok_spadku_ms; }
    /* bez zerowania po 2 okresach i ponizej 2 km/h - predkosc maleje plynnie jako gorna
     * granica "obwod / czas bez obrotu" (najwyzej tyle moglo byc), az czujnik albo GPS zglosi postoj. */
    if (el <= ODSTEP) return v;                       /* per_ms = 0 - bez dzielenia przez 0 */
    uint32_t lim = wheel_mm * 36u / (el - ODSTEP);
    if (lim < 1u) lim = 1u;                           /* 0,1 km/h - 0 pokazuje dopiero zgloszony postoj */
    return (uint16_t)(lim < v ? lim : v);
}

int spd_ekran(int *pok, int v10, int krok, int prog)
{
    if (v10 <= 0 || krok < 2) { *pok = v10; return v10; }
    int r = (v10 + krok / 2) / krok * krok;
    if (*pok < 0) { *pok = r; return r; }
    int d = v10 - *pok;
    if (d < 0) d = -d;
    if (2 * d > krok + 2 * prog) *pok = r;   /* wyszla poza pol kroku + prog */
    return *pok;
}

int spd_gps_stoi(spd_gps_t *g, int v10, int gps10, uint32_t now_ms, int gps_prog, uint32_t gps_ms, int czujnik_max)
{
    if (v10 <= 0 || gps10 < 0 || gps10 >= gps_prog) { g->t_wolno = now_ms; g->wolno = gps10 >= 0 && gps10 < gps_prog; return v10; }
    if (!g->wolno) { g->wolno = true; g->t_wolno = now_ms; }
    if (v10 < czujnik_max && now_ms - g->t_wolno >= gps_ms) return 0;
    return v10;
}
