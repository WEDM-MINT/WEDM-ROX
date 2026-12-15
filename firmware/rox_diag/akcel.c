/* akcel.c - logika akcelerometru, opis w akcel.h. Tylko liczby calkowite (bez libm). */
#include "akcel.h"
#include <stdio.h>
#include "strojenie.h"   /* progi startowe ze strojenia */

uint32_t akc_isqrt(uint64_t v)
{
    uint64_t r = 0, b = (uint64_t)1 << 62;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
        b >>= 2;
    }
    return (uint32_t)r;
}

/* atan2 w 0,1 stopnia; przyblizenie atan(t) ~ 45t + t(1-t)(14,02+3,80t) [st.] dla t 0..1, blad ok. 0,1 st. */
int akc_atan2_10(int32_t y, int32_t x)
{
    if (!x && !y) return 0;
    int32_t ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    bool sw = ay > ax;
    int64_t t = sw ? ((int64_t)ax << 16) / ay : ((int64_t)ay << 16) / ax;   /* 0..1 w Q16 */
    /* kat w 0,1 st. dla 0..1: 450t + t(1-t)(140,2+38t), Q16 */
    int64_t one = 1 << 16;
    int64_t a = 450 * t + ((t * (one - t) >> 16) * (1402 * one / 10 + 38 * t) >> 16);
    int32_t d = (int32_t)((a + (one >> 1)) >> 16);
    if (sw) d = 900 - d;
    if (x < 0) d = 1800 - d;
    if (y < 0) d = -d;
    return d;
}

void akc_init(akc_t *s)
{
    *s = (akc_t){0};
    s->prog_ruch = (uint16_t)SJ(RUCH_MG);
    s->prog_uderz = (uint16_t)SJ(WYP_MG);
    s->v10 = -1;
    s->prog_jazda = (uint16_t)SJ(WYP_V10);
    s->prog_stoi = (uint16_t)SJ(WYP_V10);
    s->prog_budz = (uint16_t)SJ(BUDZ_MG);
    s->budz_probek = (uint8_t)(SJ(BUDZ_MS) / 20 < 1 ? 1 : SJ(BUDZ_MS) / 20 > 255 ? 255 : SJ(BUDZ_MS) / 20);   /* 50 Hz */
}

static int32_t ab(int32_t v) { return v < 0 ? -v : v; }

void akc_update(akc_t *s, int16_t x, int16_t y, int16_t z, uint32_t now)
{
    s->px = s->have ? s->x : x; s->py = s->have ? s->y : y; s->pz = s->have ? s->z : z;
    s->x = x; s->y = y; s->z = z; s->have = true;
    s->a = (int32_t)akc_isqrt((uint64_t)((int64_t)x * x + (int64_t)y * y + (int64_t)z * z));
    if (s->a > s->a_max) s->a_max = s->a;
    int32_t d = ab(x - s->px) + ab(y - s->py) + ab(z - s->pz);
    if (d > s->prog_ruch) s->t_ruch = now ? now : 1;

    /* odchylenie od spoczynku utrzymane przez budz_probek probek = podniesienie */
    if (!s->bx && !s->by && !s->bz) { s->bx = x * 64; s->by = y * 64; s->bz = z * 64; }
    int32_t odch = ab(x - s->bx / 64) + ab(y - s->by / 64) + ab(z - s->bz / 64);
    if (odch > s->prog_budz) { if (s->budz_lic < 255) s->budz_lic++; } else s->budz_lic = 0;
    if (s->budz_lic >= s->budz_probek) s->t_budz = now ? now : 1;
    s->bx += x - s->bx / 64; s->by += y - s->by / 64; s->bz += z - s->bz / 64;
    s->filt += (s->a - s->filt) / 2;

    /* uderzenie tylko, gdy rower jechal w ostatnich 3 s - odlozenie licznika na stol nie alarmuje */
    bool jechal = s->t_jazda && now - s->t_jazda < 3000;
    if (s->filt >= s->prog_uderz && s->stan == AKC_SPOKOJ && jechal) {
        s->stan = AKC_UDERZENIE; s->t_uderz = now; s->sek = 0; s->wolne = 0; s->szczyt = s->filt;
        int i = s->dz_n % 6;
        s->dz[i].t = now; s->dz[i].v10 = s->v10; s->dz[i].wynik = 0; s->dz[i].wolne = 0; s->dz_n++;
    }
    if (s->stan == AKC_UDERZENIE) {
        int i = (s->dz_n - 1) % 6;
        if (s->filt > s->szczyt) s->szczyt = s->filt;
        s->dz[i].szczyt = (uint16_t)(s->szczyt > 65535 ? 65535 : s->szczyt);
        uint32_t sek = (now - s->t_uderz) / 1000;
        while (s->sek < sek && s->sek < 10) {      /* kazda pelna sekunda: 4..10 liczymy wolne */
            s->sek++;
            if (s->sek >= 4 && s->v10 < s->prog_stoi) s->wolne++;   /* -1 (brak predkosci) = wolno */
        }
        s->dz[i].wolne = s->wolne;
        if (s->sek >= 10) { s->stan = s->wolne >= SJ(WYP_WOLNE) ? AKC_ALARM : AKC_SPOKOJ; s->dz[i].wynik = s->stan == AKC_ALARM ? 2 : 1; }
    }
}

bool akc_ruch(const akc_t *s, uint32_t now) { return s->t_ruch && now - s->t_ruch < 3000; }
bool akc_budz(const akc_t *s, uint32_t now) { return s->t_budz && now - s->t_budz < 2000; }

int akc_pochylenie10(const akc_t *s)
{
    int64_t rx = s->ref ? s->rx : 0, ry = s->ref ? s->ry : 0, rz = s->ref ? s->rz : 1000;
    int64_t cx = (int64_t)s->y * rz - (int64_t)s->z * ry;
    int64_t cy = (int64_t)s->z * rx - (int64_t)s->x * rz;
    int64_t cz = (int64_t)s->x * ry - (int64_t)s->y * rx;
    int64_t dot = s->x * rx + s->y * ry + s->z * rz;
    uint32_t cr = akc_isqrt((uint64_t)(cx * cx + cy * cy + cz * cz));
    /* skala: oba argumenty dzielimy przez 1024, zeby zmiescily sie w int32 */
    return akc_atan2_10((int32_t)(cr >> 10), (int32_t)(dot / 1024));
}

void akc_zeruj(akc_t *s) { s->rx = s->x; s->ry = s->y; s->rz = s->z; s->ref = true; s->a_max = s->a; }
void akc_kasuj_alarm(akc_t *s) { s->stan = AKC_SPOKOJ; }
void akc_predkosc(akc_t *s, int v10, uint32_t now)
{
    s->v10 = (int16_t)(v10 < 0 ? -1 : v10 > 30000 ? 30000 : v10);
    if (v10 >= s->prog_jazda) s->t_jazda = now ? now : 1;
}

int akc_dziennik(const akc_t *s, char *b, int n, uint32_t now)
{
    int o = 0, ile = s->dz_n < 6 ? s->dz_n : 6;
    o += snprintf(b + o, (size_t)(n - o), "uderzenia (ostatnie %d z %u):\n", ile, (unsigned)s->dz_n);
    for (int k = 0; k < ile && o < n; k++) {
        int i = (s->dz_n - 1 - k) % 6;
        static const char *w[] = {"trwa", "jechal dalej", "ALARM"};
        o += snprintf(b + o, (size_t)(n - o), "  %lu s temu: szczyt %u mg, v=%d.%d km/h, wolne s=%u -> %s\n",
            (unsigned long)((now - s->dz[i].t) / 1000), s->dz[i].szczyt, s->dz[i].v10 / 10, s->dz[i].v10 < 0 ? 0 : s->dz[i].v10 % 10,
            s->dz[i].wolne, w[s->dz[i].wynik]);
    }
    return o;
}
