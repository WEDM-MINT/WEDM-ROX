/* rysowanie na niby dla testow logiki: sprawdza tylko, czy ekran nie wychodzi poza 128 x 160 */
#include "../rys.h"
#include <assert.h>
#include <string.h>
void rys_prost(int x, int y, int w, int h, uint32_t rgb) { (void)rgb; assert(x >= 0 && y >= 0 && w >= 0 && h >= 0 && x + w <= 128 && y + h <= 160); }
int rys_szer(int k, const char *t) { return (int)strlen(t) * (k == RYS_80 ? 40 : k == RYS_40 ? 20 : k == RYS_20 ? 10 : 6); }
void rys_tekst(int k, int x, int y, const char *t, uint32_t rgb) { (void)k; (void)rgb; assert(t && x >= 0 && x < 128 && y >= 0 && y <= 160); }
void rys_prawo(int k, int x, int y, const char *t, uint32_t rgb) { (void)k; (void)rgb; assert(t && x <= 128 && y >= 0 && y <= 160); }
void rys_srodek(int k, int y, const char *t, uint32_t rgb) { (void)k; (void)rgb; assert(t && y >= 0 && y <= 160); }
void rys_ikona(const uint8_t *ik, int cx, int cy, uint32_t rgb) { (void)rgb; assert(ik && cx >= 0 && cx < 128 && cy >= 0 && cy < 160); }
