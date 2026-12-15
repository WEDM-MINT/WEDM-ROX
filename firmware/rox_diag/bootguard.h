/* bootguard.h - straz startu: zastepuje dawna siatke bezpieczenstwa "zly CRC -> ekran Firmware Update".
 *
 * Dlaczego: od utrwalenia obrazu (firmware/utrwal.py) CRC obrazu zawsze zgadza sie
 * z ustawieniami DFU, wiec bootloader nie zatrzyma juz wadliwej wersji, ktora wiesza sie albo
 * restartuje przed 10 s pracy. Straz robi to sama: bit BG_TRY w GPREGRET2 (bootloader zostawia bity
 * 0x56) oznacza "poprzedni start nie dotrwal do 10 s". Drugi taki start z rzedu po resecie od
 * WDT/LOCKUP -> wejscie w tryb aktualizacji (GPREGRET 0xB1), czyli to samo, co robil niezgodny CRC. */
#ifndef BOOTGUARD_H
#define BOOTGUARD_H
#include <stdint.h>
#include <stdbool.h>

#define BG_TRY        0x04u           /* GPREGRET2: start w toku, jeszcze nie "sprawdzony" */
/* "po starcie wlacz radio" - ustawia wgrywanie (kabel i BLE). Bootloader: tst 0xA9 = pomin CRC, potem
 * zostawia bity & 0x56, wiec 0x10 przetrwa. Bez tego po wgraniu (reset programowy) radio
 * stalo wylaczone i telefon nie mogl sie polaczyc. */
#define BG_RADIO      0x10u
#define BG_RESET_CRASH ((1u << 1) | (1u << 3))   /* RESETREAS: DOG (bit 1) | LOCKUP (bit 3) */

typedef struct {
    bool dfu;                         /* true: wejdz w tryb aktualizacji (GPREGRET = 0xB1) i zrestartuj */
    uint32_t gpregret2;               /* wartosc GPREGRET2 do zapisania */
} bg_wynik_t;

/* Wolane raz na poczatku main. resetreas = RESETREAS z chwili startu, gpregret2 = odczyt. */
bg_wynik_t bg_start(uint32_t resetreas, uint32_t gpregret2);
/* Po 10 s stabilnej pracy lub swiadomym wylaczeniu: wartosc GPREGRET2 bez znacznika. */
uint32_t bg_ok(uint32_t gpregret2);
#endif
