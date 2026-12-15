/* ROX diag: aplikacja za SoftDevice S340 (0x31000), przed bootloaderem (0xE4000).
 * RAM od 0x20008000: zapas na zmienne MBR/SoftDevice, ktory jest wgrany,
 * ale nie wlaczany. */
SEARCH_DIR(.)
GROUP(-lgcc -lc -lnosys)
/* program konczy sie przed 0x84000 - dalej bank na nowa wersje (konsola.c BANK_OD) */
MEMORY
{
  FLASH (rx) : ORIGIN = 0x31000, LENGTH = 0x53000
  RAM (rwx) :  ORIGIN = 0x20008000, LENGTH = 0x38000
}
INCLUDE "nrf_common.ld"
