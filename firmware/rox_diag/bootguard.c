#include "bootguard.h"

bg_wynik_t bg_start(uint32_t resetreas, uint32_t gpregret2)
{
    bg_wynik_t w = {false, gpregret2 | BG_TRY};
    if ((resetreas & BG_RESET_CRASH) && (gpregret2 & BG_TRY)) {
        w.dfu = true;
        w.gpregret2 = gpregret2 & ~BG_TRY;
    }
    return w;
}

uint32_t bg_ok(uint32_t gpregret2) { return gpregret2 & ~BG_TRY; }
