/* pamiec.h - zapis ustawien w wewnetrznym flashu.
 * Strona 0xE3000 = ostatnia wolna przed bootloaderem. Program zajmuje ok. 104 kB od 0x31000 (do ok. 0x4A600), CRC
 * bootloadera liczy tylko image_size od 0x31000, a ACL chroni tylko 0xFE000/0xFF000 - wiec ta strona
 * jest wolna i nie psuje utrwalenia programu. Na razie jedna rzecz: uklad krzyzowki (krz_zapis.h).
 * Gdy SoftDevice dziala (radio_on), flash wolno ruszac tylko przez sd_flash_*; wynik przychodzi zdarzeniem
 * (radio_poll -> pamiec_sd_evt). Bez radia - NVMC wprost. */
#ifndef PAMIEC_H
#define PAMIEC_H
#include <stdint.h>
#include <stdbool.h>

#define PAM_STRONA 0xE3000u

const uint32_t *pamiec_odczyt(void);              /* zawartosc strony (do krz_rozpakuj) */
/* zleca zapis slow b od slowa "od" strony; kasuj = najpierw skasuj strone. Max 256 slow. */
void pamiec_zapisz(const uint32_t *b, int slow, int od, bool kasuj);
void pamiec_zapisz_str(uint32_t strona, const uint32_t *b, int slow, int od, bool kasuj);   /* inna strona */
void pamiec_kasuj_teraz(uint32_t strona);         /* kasowanie od razu, tylko bez radia */
bool pamiec_wolna(void);                          /* nic nie czeka na zapis */
void pamiec_wymus(void);                          /* radio wylaczone: dokoncz zapis od razu (NVMC) - start, wylaczanie */
void pamiec_task(void);                           /* w petli glownej */
void pamiec_sd_evt(bool ok);                      /* NRF_EVT_FLASH_OPERATION_SUCCESS / _ERROR */
int pamiec_stan(char *b, int n);                  /* do "rox stan": zapisy, bledy */
#endif
