/* bat.c - patrz bat.h
 * Zrodla formatu: ANT+ Common Data Pages (strona 82 Battery Status), ANT+ Heart Rate Device Profile (strona 7),
 * Bluetooth Battery Service 1.1 (0x2A19, uint8 0-100). Do potwierdzenia na sprzecie. */
#include <string.h>
#include "bat.h"

void bat_init(bat_t *b) { memset(b, 0, sizeof *b); b->pct = -1; }

static void put_mv(bat_t *b, uint8_t frac, uint8_t desc)
{
    uint8_t coarse = desc & 0x0Fu;
    if (coarse != 0x0F) b->mv = (uint16_t)(coarse * 1000u + (uint32_t)frac * 1000u / 256u);
}

static void put_status(bat_t *b, uint8_t st)
{
    if (st >= BAT_ST_NEW && st <= BAT_ST_CRIT) b->status = st;      /* 0, 6, 7 = zarezerwowane / nieprawidlowe */
}

bool bat_ant_common(bat_t *b, const uint8_t d[8], uint32_t now_ms)
{
    if ((d[0] & 0x7Fu) != 0x52) return false;
    put_mv(b, d[6], d[7]);
    put_status(b, (uint8_t)((d[7] >> 4) & 7u));
    b->known = true; b->t_ms = now_ms;
    return true;
}

bool bat_ant_hrm(bat_t *b, const uint8_t d[8], uint32_t now_ms)
{
    if ((d[0] & 0x7Fu) != 7) return false;
    if (d[1] <= 100) { b->pct = (int8_t)d[1]; if (!b->status) b->status = bat_status_from_pct(d[1]); }
    put_mv(b, d[2], d[3]);
    put_status(b, (uint8_t)((d[3] >> 4) & 7u));
    b->known = true; b->t_ms = now_ms;
    return true;
}

bool bat_ble_level(bat_t *b, const uint8_t *d, uint16_t len, uint32_t now_ms)
{
    if (len < 1 || d[0] > 100) return false;
    b->pct = (int8_t)d[0];
    b->status = bat_status_from_pct(d[0]);
    b->known = true; b->t_ms = now_ms;
    return true;
}

uint8_t bat_status_from_pct(int pct)
{
    if (pct >= 60) return BAT_ST_GOOD;
    if (pct >= 30) return BAT_ST_OK;
    if (pct >= 15) return BAT_ST_LOW;
    return BAT_ST_CRIT;
}

const char *bat_status_name(int s)
{
    static const char *const n[] = {"?", "nowa", "dobra", "ok", "niska", "krytyczna"};
    return s >= 0 && s <= BAT_ST_CRIT ? n[s] : "?";
}

bool bat_warn(const bat_t *b)
{
    return b->known && (b->status >= BAT_ST_LOW || (b->pct >= 0 && b->pct <= 15));
}

uint32_t bat_age_ms(const bat_t *b, uint32_t now_ms) { return b->known ? now_ms - b->t_ms : 0xFFFFFFFFu; }
