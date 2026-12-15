/* czujnik.c - patrz czujnik.h */
#include <string.h>
#include "czujnik.h"

/* w RAM, do restartu. Wszystkie czujniki od startu w trybie auto: dziala zwykly czujnik ANT+ albo BLE. */
static uint8_t mode[CZJ_N];

static const char *const names[CZJ_N] = {"tetno", "predkosc", "kadencja", "moc", "pilot"};
static const char *const modes[3] = {"auto", "ant", "ble"};

const char *czj_name(int s) { return s >= 0 && s < CZJ_N ? names[s] : "?"; }
int czj_find(const char *n)
{
    for (int i = 0; n && i < CZJ_N; i++) if (!strcmp(n, names[i])) return i;
    return -1;
}
const char *czj_mode_name(int m) { return m >= 0 && m < 3 ? modes[m] : "?"; }
int czj_mode_find(const char *n)
{
    for (int i = 0; n && i < 3; i++) if (!strcmp(n, modes[i])) return i;
    return -1;
}
void czj_mode_set(int s, int m) { if (s >= 0 && s < CZJ_N && m >= 0 && m < 3) mode[s] = (uint8_t)m; }
int czj_mode(int s)
{
#ifdef BEZ_ANT
    (void)s; return CZJM_BLE;                 /* wersja tylko na Bluetooth: inne tryby nie maja skad wziac danych */
#endif
    return s >= 0 && s < CZJ_N ? mode[s] : CZJM_AUTO;
}

czj_src_t czj_pick(int m, bool ant_live, bool ble_live)
{
    if (m == CZJM_ANT) return ant_live ? CZJS_ANT : CZJS_NONE;
    if (m == CZJM_BLE) return ble_live ? CZJS_BLE : CZJS_NONE;
    if (ant_live) return CZJS_ANT;            /* auto: ANT+ ma pierwszenstwo (stabilniejsze) */
    return ble_live ? CZJS_BLE : CZJS_NONE;
}

bool czj_wants_ble(int m, bool ant_live)
{
    if (m == CZJM_BLE) return true;
    return m == CZJM_AUTO && !ant_live;
}

static int hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool czj_parse_addr(const char *s, uint8_t addr[6])
{
    if (!s || strlen(s) != 17) return false;
    uint8_t t[6];
    for (int i = 0; i < 6; i++) {
        int h = hexv(s[i * 3]), l = hexv(s[i * 3 + 1]);
        if (h < 0 || l < 0) return false;
        if (i < 5 && s[i * 3 + 2] != ':') return false;
        t[5 - i] = (uint8_t)(h * 16 + l);
    }
    memcpy(addr, t, 6);
    return true;
}

void czj_fmt_addr(const uint8_t a[6], char out[18])
{
    static const char hx[] = "0123456789ABCDEF";
    for (int i = 0; i < 6; i++) {
        uint8_t b = a[5 - i];
        out[i * 3] = hx[b >> 4]; out[i * 3 + 1] = hx[b & 15];
        out[i * 3 + 2] = i < 5 ? ':' : 0;
    }
}

unsigned adv_parse(const uint8_t *d, uint16_t n, char *name, size_t name_n)
{
    unsigned mask = 0;
    for (uint16_t i = 0; i + 1 < n;) {
        uint8_t len = d[i], t = d[i + 1];
        if (!len || (uint32_t)i + 1u + len > n) break;           /* urwana struktura */
        if (t == 0x02 || t == 0x03)
            for (int k = 2; k + 1 <= len; k += 2) {
                unsigned u = (unsigned)(d[i + k] | (d[i + k + 1] << 8));
                if (u == 0x180D) mask |= ADV_SVC_HR;
                else if (u == 0x1816) mask |= ADV_SVC_CSC;
                else if (u == 0x1818) mask |= ADV_SVC_CPS;
            }
        if ((t == 0x08 || t == 0x09) && len >= 11 && !memcmp(&d[i + 2], "Remote One", 10)) mask |= ADV_REMOTE;
        if ((t == 0x08 || t == 0x09) && name && name_n) {
            size_t m = (size_t)len - 1 < name_n - 1 ? (size_t)len - 1 : name_n - 1;
            memcpy(name, &d[i + 2], m);
            name[m] = 0;
        }
        i = (uint16_t)(i + len + 1);
    }
    return mask;
}
