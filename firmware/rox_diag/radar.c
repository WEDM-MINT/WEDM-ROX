/* radar.c - patrz radar.h. */
#include <stdio.h>
#include <string.h>
#include "radar.h"

/* Wlasne bitmapy, narysowane dla tego projektu */
static const uint8_t spr_bike[63] = {  /* 19x21, 1 bit, wiersze po 3 bajty, MSB = lewy piksel */
    0x01, 0xF0, 0x00,
    0x03, 0xF8, 0x00,
    0x03, 0xF8, 0x00,
    0x03, 0xF8, 0x00,
    0x01, 0xF0, 0x00,
    0x00, 0x00, 0x00,
    0x07, 0xFC, 0x00,
    0x0F, 0xFE, 0x00,
    0x1F, 0xFF, 0x00,
    0x1B, 0xFB, 0x00,
    0x1B, 0xFB, 0x00,
    0x33, 0xF9, 0x80,
    0x33, 0xF9, 0x80,
    0x03, 0xB8, 0x00,
    0x07, 0x5C, 0x00,
    0x06, 0xEC, 0x00,
    0x06, 0xEC, 0x00,
    0x06, 0xEC, 0x00,
    0x00, 0xE0, 0x00,
    0x00, 0xE0, 0x00,
    0x00, 0x40, 0x00,
};
static const uint8_t spr_car[57] = {  /* 19x19, 1 bit, wiersze po 3 bajty, MSB = lewy piksel */
    0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,
    0x07, 0xFC, 0x00,
    0x0C, 0x06, 0x00,
    0x08, 0x02, 0x00,
    0x18, 0x03, 0x00,
    0x10, 0x01, 0x00,
    0x3F, 0xFF, 0x80,
    0x7F, 0xFF, 0xC0,
    0x67, 0xFC, 0xC0,
    0x67, 0xFC, 0xC0,
    0x7F, 0xFF, 0xC0,
    0x78, 0x03, 0xC0,
    0x7F, 0xFF, 0xC0,
    0x3C, 0x07, 0x80,
    0x3C, 0x07, 0x80,
    0x3C, 0x07, 0x80,
    0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,
};

void radar_init(radar_t *r)
{
    memset(r, 0, sizeof *r);
    r->active = true;                   /* ustawiany przy polaczeniu */
}

/* Cztery cele ze strony 0x30 (first = 0) albo 0x31 (first = 4).
 * Bajt 1: poziom zagrozenia 2 bity na cel, bajt 2: strona 2 bity na cel, bajty 3-5: odleglosc 6 bitow
 * na cel (24 bity, mlodszy bajt pierwszy), bajty 6-7: predkosc 4 bity na cel. */
static void page_targets(radar_t *r, const uint8_t d[8], int first)
{
    uint32_t rng = (uint32_t)d[3] | ((uint32_t)d[4] << 8) | ((uint32_t)d[5] << 16);
    uint16_t spd = (uint16_t)(d[6] | (d[7] << 8));
    for (int i = 0; i < 4; i++) {
        radar_target_t *t = &r->t[first + i];
        uint32_t rr = (rng >> (6 * i)) & 0x3Fu;
        uint32_t sr = (spd >> (4 * i)) & 0xFu;
        t->threat = (uint8_t)((d[1] >> (2 * i)) & 3);
        t->side = (uint8_t)((d[2] >> (2 * i)) & 3);
        t->id = (uint8_t)(first + i);
        t->dist_m = (uint16_t)((rr * 25u + 4u) / 8u);               /* 3,125 m na jednostke */
        t->speed_kmh = (uint16_t)((sr * 10944u + 500u) / 1000u);     /* 3,04 m/s = 10,944 km/h na jednostke */
    }
}

bool radar_ant_rx(radar_t *r, const uint8_t d[8], uint32_t now_ms)
{
    r->ble = false;
    if (d[0] == 0x30 || d[0] == 0x31) {
        int h = d[0] - 0x30;
        page_targets(r, d, h * 4);
        r->t_half[h] = now_ms; r->have_half[h] = true;
        if (h) r->n31++; else r->n30++;
        return true;
    }
    if (d[0] == 0x01) {
        /* "radar dziala" = bity 0-1 bajtu 1 rowne 0 i bit 0 bajtu 7 ustawiony */
        r->active = (d[1] & 3) == 0 && (d[7] & 1);
        memcpy(r->pg1, d, 8);
        r->n01++;
        return true;
    }
    r->n_other++;
    return false;
}

bool radar_ble_rx(radar_t *r, const uint8_t *d, unsigned len, uint32_t now_ms)
{
    if (len < 1 || (len - 1) % 3 || (len - 1) / 3 > RADAR_MAX) { r->n_ble_bad++; return false; }
    unsigned n = (len - 1) / 3;
    memset(r->t, 0, sizeof r->t);
    for (unsigned i = 0; i < n; i++) {
        radar_target_t *t = &r->t[i];
        t->id = d[1 + 3 * i];
        t->dist_m = d[2 + 3 * i];
        t->speed_kmh = d[3 + 3 * i];
        t->threat = t->speed_kmh >= RADAR_BLE_FAST_KMH ? RADAR_FAST : RADAR_APPROACH;
        t->side = RADAR_SIDE_BEHIND;
    }
    r->t_half[0] = now_ms; r->have_half[0] = true; r->have_half[1] = false;
    r->ble = true; r->active = true;
    r->n_ble++;
    return true;
}

void radar_view(const radar_t *r, uint32_t now_ms, radar_view_t *v)
{
    memset(v, 0, sizeof *v);
    v->active = r->active;
    if (!r->active) return;
    /* bierzemy cele po kolei, az do pierwszego z poziomem 0 */
    radar_target_t tmp[RADAR_MAX];
    unsigned n = 0;
    for (int h = 0; h < 2; h++) {
        if (!r->have_half[h] || now_ms - r->t_half[h] > RADAR_STALE_MS) break;
        int stop = 0;
        for (int i = 0; i < 4; i++) {
            const radar_target_t *t = &r->t[h * 4 + i];
            if (!t->threat) { stop = 1; break; }
            tmp[n++] = *t;
        }
        if (stop) break;
    }
    /* od najblizszego (proste wstawianie, n <= 8) */
    for (unsigned i = 1; i < n; i++) {
        radar_target_t k = tmp[i];
        unsigned j = i;
        while (j > 0 && tmp[j - 1].dist_m > k.dist_m) { tmp[j] = tmp[j - 1]; j--; }
        tmp[j] = k;
    }
    for (unsigned i = 0; i < n; i++) {
        v->t[i] = tmp[i];
        if (tmp[i].threat <= RADAR_FAST && tmp[i].threat > v->max_level) v->max_level = tmp[i].threat;
    }
    v->n = (uint8_t)n;
    v->nearest_m = n ? tmp[0].dist_m : 0;
}

int radar_alert(radar_t *r, const radar_view_t *v)
{
    int res = RADAR_ALERT_NONE;
    if (v->max_level > r->last_level) res = RADAR_ALERT_LEVEL;       /* nowy wyzszy poziom -> sygnal */
    else if (v->n > r->last_count) res = RADAR_ALERT_NEW;
    r->last_level = v->max_level;
    r->last_count = v->n;
    return res;
}

int radar_text(const radar_t *r, uint32_t now_ms, char *b, int n)
{
    radar_view_t v;
    radar_view(r, now_ms, &v);
    int k = snprintf(b, (size_t)n, "aktywny=%d cele=%u max=%u najblizszy_m=%u zrodlo=%s strony30=%lu strony31=%lu strony01=%lu inne=%lu ble=%lu zle=%lu pg1=%02X%02X%02X%02X%02X%02X%02X%02X",
                     v.active, v.n, v.max_level, v.nearest_m, r->ble ? "ble" : "ant",
                     (unsigned long)r->n30, (unsigned long)r->n31, (unsigned long)r->n01, (unsigned long)r->n_other,
                     (unsigned long)r->n_ble, (unsigned long)r->n_ble_bad,
                     r->pg1[0], r->pg1[1], r->pg1[2], r->pg1[3], r->pg1[4], r->pg1[5], r->pg1[6], r->pg1[7]);
    for (unsigned i = 0; i < v.n && k > 0 && k < n; i++)
        k += snprintf(b + k, (size_t)(n - k), " [%u:%um %ukmh P%u %c]", v.t[i].id, v.t[i].dist_m, v.t[i].speed_kmh, v.t[i].threat,
                      v.t[i].side == RADAR_SIDE_RIGHT ? 'R' : v.t[i].side == RADAR_SIDE_LEFT ? 'L' : 'T');
    return k > n - 1 ? n - 1 : k;
}

int radar_car_y(unsigned dist_m, int fb_h)
{
    int y = 21 + (int)((dist_m * 706u + 500u) / 1000u);
    int max = fb_h - 19;
    return y > max ? max : y;
}

uint8_t radar_strip_level(const radar_view_t *v)
{
    if (v->n == 0) return 0;
    return v->max_level ? v->max_level : 1;
}

static void blit1(uint16_t *fb, int stride, int fb_h, const uint8_t *s, int w, int h, int x0, int y0, uint16_t c)
{
    int rb = (w + 7) / 8;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int px = x0 + x, py = y0 + y;
        if ((s[y * rb + x / 8] & (0x80 >> (x % 8))) && px >= 0 && px < stride && py >= 0 && py < fb_h) fb[py * stride + px] = c;
    }
}

void radar_draw(uint16_t *fb, int stride, int fb_h, const radar_view_t *v)
{
    static const uint16_t col[3] = { RADAR_C_GREEN, RADAR_C_ORANGE, RADAR_C_RED };
    uint16_t c = col[radar_strip_level(v)];
    for (int y = 0; y < fb_h; y++) for (unsigned x = 0; x < RADAR_STRIP_W; x++) fb[y * stride + x] = c;
    for (int y = 0; y < 20; y++) for (int x = 0; x < 16; x++) fb[y * stride + x] = RADAR_C_WHITE;   /* plytka pod rowerem */
    blit1(fb, stride, fb_h, spr_bike, 19, 21, 0, 0, RADAR_C_BLACK);
    for (int i = (int)v->n - 1; i >= 0; i--)        /* najdalsze pierwsze, blizsze na wierzchu */
        blit1(fb, stride, fb_h, spr_car, 19, 19, 0, radar_car_y(v->t[i].dist_m, fb_h), RADAR_C_BLACK);
}

void radar_sim_fill(radar_t *r, unsigned n, const uint16_t *d0, uint32_t elapsed_ms, uint32_t now_ms)
{
    radar_init(r);
    if (n > RADAR_MAX) n = RADAR_MAX;
    for (unsigned i = 0; i < n; i++) {
        uint32_t gone = elapsed_ms / 250u;          /* 4 m/s */
        uint16_t d = d0[i] > gone + 3u ? (uint16_t)(d0[i] - gone) : 3u;
        radar_target_t *t = &r->t[i];
        t->threat = d <= 60 ? RADAR_FAST : RADAR_APPROACH;
        t->id = (uint8_t)i; t->dist_m = d; t->speed_kmh = 14; t->side = RADAR_SIDE_BEHIND;
    }
    r->t_half[0] = now_ms; r->have_half[0] = true;
    if (n > 4) { r->t_half[1] = now_ms; r->have_half[1] = true; }
}
