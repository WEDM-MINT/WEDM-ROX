/* Testy samoczynnego uspienia i wylaczenia (od nowe zasady). */
#include <stdio.h>
#include "../autowyl.h"

static int bl;
#define OK(w, m) do { if (!(w)) { printf("BLAD %d: %s\n", __LINE__, m); bl++; } } while (0)

int main(void)
{
    aw_t a; aw_init(&a, 1000);
    aw_wej_t lezy = { .trening = AW_TR_STOP, .usb = false, .akc_ok = true, .ruch = false };
    OK(a.czas_ms == 5 * 60 * 1000 && a.wyl_ms == 5 * 60 * 1000, "domyslnie 5 + 5 min");
    OK(aw_krok(&a, &lezy, 1000 + 299000) == AW_NIC, "przed 5 min nic");
    OK(aw_krok(&a, &lezy, 1000 + 300000) == AW_USPIJ, "5 min spoczynku -> uspienie");
    OK(aw_krok(&a, &lezy, 1000 + 599000) == AW_USPIJ, "uspiony dalej");
    OK(aw_krok(&a, &lezy, 1000 + 600000) == AW_WYLACZ, "kolejne 5 min -> wylaczenie");
    /* pauza na przejezdzie: drobne ruchy co chwile - nie usypia */
    aw_init(&a, 0);
    aw_wej_t pauza = lezy; pauza.trening = AW_TR_PAUZA;
    aw_wej_t drga = pauza; drga.ruch = true;
    uint32_t t = 0;
    for (int i = 0; i < 20; i++) { t += 60000; OK(aw_krok(&a, (i % 2) ? &drga : &pauza, t) == AW_NIC, "drobne ruchy w pauzie: nie usypia"); }
    OK(aw_krok(&a, &pauza, t + 299000) == AW_NIC && aw_krok(&a, &pauza, t + 300000) == AW_USPIJ, "liczy od ostatniego ruchu");
    OK(aw_krok(&a, &pauza, t + 600000) == AW_WYLACZ, "pauza tez sie wylacza (trening zapisany)");
    /* przycisk = uzywanie */
    aw_init(&a, 0);
    aw_krok(&a, &lezy, 250000); aw_aktywnosc(&a, 250000);
    OK(aw_krok(&a, &lezy, 540000) == AW_NIC && aw_krok(&a, &lezy, 550000) == AW_USPIJ, "przycisk liczy od nowa");
    /* jazda - nigdy */
    aw_init(&a, 0);
    aw_wej_t jazda = lezy; jazda.trening = AW_TR_JAZDA;
    OK(aw_krok(&a, &jazda, 3600000) == AW_NIC, "jazda - nic");
    OK(aw_krok(&a, &lezy, 3600000 + 1000) == AW_NIC, "po jezdzie liczy od nowa");
    /* kabel USB - te same zasady */
    aw_init(&a, 0);
    aw_wej_t usb = lezy; usb.usb = true;
    OK(aw_krok(&a, &usb, 300000) == AW_USPIJ && aw_krok(&a, &usb, 600000) == AW_WYLACZ, "z kablem: uspienie i wylaczenie (ciemny, laduje)");
    /* budzenie */
    aw_wej_t podn = lezy; podn.budz = true;
    OK(!aw_budz(&lezy) && !aw_budz(&drga) && aw_budz(&podn) && aw_budz(&jazda), "budzi podniesienie albo jazda, nie drobny ruch");
    aw_wej_t bez_akc = lezy; bez_akc.akc_ok = false;
    aw_init(&a, 0);
    OK(aw_krok(&a, &bez_akc, 7200000) == AW_NIC, "bez akcelerometru nic");
    aw_init(&a, 0); a.czas_ms = 0;
    OK(aw_krok(&a, &lezy, 7200000) == AW_NIC, "czas 0 = wylaczone");
    aw_init(&a, 0); a.wyl_ms = 0;
    OK(aw_krok(&a, &lezy, 7200000) == AW_USPIJ, "wylacz 0 = tylko uspienie");
    aw_init(&a, 0xFFFFF000u);
    OK(aw_krok(&a, &lezy, 0x00001000u) == AW_NIC, "przejscie przez zero millis");
    { aw_t p; aw_init(&p, 1000);
      OK(!aw_przyciemnij(&p, 1000 + 239000), "4 min bez przyciemnienia");
      OK(aw_przyciemnij(&p, 1000 + 240000), "ostatnia minuta przyciemniona");
      aw_aktywnosc(&p, 1000 + 250000);
      OK(!aw_przyciemnij(&p, 1000 + 251000), "aktywnosc rozjasnia");
      p.czas_ms = 20000; OK(aw_przyciemnij(&p, 1000 + 250000 + 10000), "krotki czas: polowa");
      p.czas_ms = 0; OK(!aw_przyciemnij(&p, 1000 + 999999), "funkcja wylaczona"); }
    printf("autowyl: %s (%d bledow)\n", bl ? "BLAD" : "OK", bl);
    return bl != 0;
}
