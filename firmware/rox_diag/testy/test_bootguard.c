/* Testy strazy startu na PC. */
#include <stdio.h>
#include "../bootguard.h"
static int bl;
#define OK(w, ...) do { if (!(w)) { printf("BLAD %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); bl++; } } while (0)
int main(void)
{
    bg_wynik_t w = bg_start(0, 0);                       /* zwykle wlaczenie */
    OK(!w.dfu && w.gpregret2 == BG_TRY, "start: znacznik");
    w = bg_start(0x10000, BG_TRY);                       /* wybudzenie z OFF ze starym znacznikiem: nie crash */
    OK(!w.dfu && (w.gpregret2 & BG_TRY), "OFF nie jest awaria");
    w = bg_start(BG_RESET_CRASH & 2u, 0);                /* pierwszy WDT: tylko znacznik */
    OK(!w.dfu && w.gpregret2 == BG_TRY, "pierwszy WDT");
    w = bg_start(2u, BG_TRY);                            /* drugi WDT z rzedu */
    OK(w.dfu && !(w.gpregret2 & BG_TRY), "drugi WDT -> DFU");
    w = bg_start(8u, BG_TRY | 0x02);                     /* LOCKUP, inne bity zostaja */
    OK(w.dfu && w.gpregret2 == 0x02, "LOCKUP -> DFU, inne bity bez zmian");
    w = bg_start(4u, BG_TRY);                            /* reset programowy (np. HardFault -> restart) nie liczy sie tu */
    OK(!w.dfu, "SREQ nie wchodzi do DFU (HardFault obsluguje sam)");
    OK(bg_ok(BG_TRY | 0x02) == 0x02, "bg_ok czyści tylko znacznik");
    printf("bootguard: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl ? 1 : 0;
}
