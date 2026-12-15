/* rox_font.c - renderer czcionek ROX, Czyta dane bajt po bajcie (little endian),
 * wiec blok moze lezec pod dowolnym adresem (bez wyrownania), np. w QSPI. */
#include "rox_font.h"

static inline unsigned rd8(const uint8_t *p) { return p[0]; }
static inline unsigned rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static inline int rds16(const uint8_t *p) { return (int16_t)rd16(p); }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

#define H_KIND(f) rd8((f) + 0)
#define H_TILE(f) rd8((f) + 1)
#define H_N(f)    rd16((f) + 8)

int rf_size(const uint8_t *f)    { return (int)rd16(f + 2); }
int rf_ascent(const uint8_t *f)  { return (int)rd16(f + 4); }
int rf_descent(const uint8_t *f) { return (int)rd16(f + 6); }

/* zwraca wskaznik na 12-bajtowy glif albo 0 */
static const uint8_t *find(const uint8_t *f, uint32_t code)
{
    const uint8_t *tab = f + rd32(f + 12);
    int lo = 0, hi = (int)H_N(f) - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const uint8_t *g = tab + mid * 12;
        uint32_t c = rd16(g);
        if (c == code) return g;
        if (c < code) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

/* dekoder UTF-8 (1-3 bajty); zwraca kod i przesuwa wskaznik */
static uint32_t next_code(const char **ps)
{
    const uint8_t *s = (const uint8_t *)*ps;
    uint32_t c = s[0];
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { *ps += 2; return ((c & 0x1F) << 6) | (s[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *ps += 3; return ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    }
    *ps += 1; return 0xFFFF;
}

int rf_width(const uint8_t *f, const char *s)
{
    int w = 0;
    while (*s) {
        const uint8_t *g = find(f, next_code(&s));
        if (g) w += (int)rd16(g + 8);
    }
    return w;
}

/* mieszanie dwoch kolorow RGB565 po polach: out = (bg*(3-a) + fg*a) / 3, a = 1 lub 2 */
static inline uint16_t mix(uint16_t bg, uint16_t fg, int a)
{
    int b = 3 - a;
    unsigned r = (((bg >> 11) & 31) * b + ((fg >> 11) & 31) * a) / 3;
    unsigned g = (((bg >> 5) & 63) * b + ((fg >> 5) & 63) * a) / 3;
    unsigned bl = ((bg & 31) * b + (fg & 31) * a) / 3;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static inline void put(uint16_t *fb, int fb_w, int fb_h, int x, int y, int a, uint16_t fg)
{
    if (a == 0 || x < 0 || y < 0 || x >= fb_w || y >= fb_h) return;
    uint16_t *p = &fb[y * fb_w + x];
    *p = (a == 3) ? fg : mix(*p, fg, a);
}

/* jeden wiersz bitmapy 2bpp o szerokosci w px, od x,y */
static void row2(uint16_t *fb, int fb_w, int fb_h, const uint8_t *r, int w, int x, int y, uint16_t fg)
{
    if (y < 0 || y >= fb_h) return;
    for (int i = 0; i < w; i++) {
        int a = (r[i >> 2] >> (6 - 2 * (i & 3))) & 3;
        put(fb, fb_w, fb_h, x + i, y, a, fg);
    }
}

int rf_draw(uint16_t *fb, int fb_w, int fb_h, const uint8_t *f, int x, int base, const char *s, uint16_t fg)
{
    const int kind = (int)H_KIND(f), t = (int)H_TILE(f);
    const uint8_t *tiles = f + rd32(f + 16), *data = f + rd32(f + 20);
    const int tbpr = (t + 3) / 4;
    while (*s) {
        const uint8_t *g = find(f, next_code(&s));
        if (!g) continue;
        int gw = (int)rd8(g + 2), gh = (int)rd8(g + 3);
        int xo = rds16(g + 4), yo = rds16(g + 6), adv = (int)rd16(g + 8);
        const uint8_t *d = data + rd16(g + 10);
        if (gw && gh) {
            if (kind == 1) {
                int bpr = (gw + 3) / 4, top = base - yo - gh;
                for (int r = 0; r < gh; r++) row2(fb, fb_w, fb_h, d + r * bpr, gw, x + xo, top + r, fg);
            } else {
                int top = base - yo - gh * t;
                for (int ty = 0; ty < gh; ty++)
                    for (int tx = 0; tx < gw; tx++) {
                        unsigned id = d[ty * gw + tx];
                        if (!id) continue;              /* kafel 0 = pusty */
                        const uint8_t *tp = tiles + id * t * tbpr;
                        for (int r = 0; r < t; r++)
                            row2(fb, fb_w, fb_h, tp + r * tbpr, t, x + xo + tx * t, top + ty * t + r, fg);
                    }
            }
        }
        x += adv;
    }
    return x;
}
