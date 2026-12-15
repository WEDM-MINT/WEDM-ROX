# WEDM-ROX

Nieoficjalny, własny program (firmware) do licznika rowerowego Sigma ROX 11.1 EVO (nRF52840). Generowany przez agenta AI. 

## Uwaga

- Repozytorium nie zawiera oryginalnego firmware, kluczy ANT+ ani SDK. Można je wgrać samodzielnie. 

- Gotowy plik do pobrania działa tylko z czujnikami Bluetooth. Wersji z ANT+ nie mogę udostępnić z powodu licencji, nawet niekomercyjnie. Wyjaśnienie i sposób na własną wersję z ANT+: rozdział "Licencje ANT i ANT+".

## Jak to wygląda

Ekrany jazdy (zrzuty z licznika; kreski oznaczają, że czujnik nie był podłączony):

![Ekrany jazdy](docs/ekrany_jazdy.png)

Menu i ustawienia:

![Menu i ustawienia](docs/ekrany_menu.png)

Pojedyncze obrazki są w folderze `docs/ekrany`.

## Co jest w środku

| Folder                                | Zawartość                                                        |
| ------------------------------------- | ---------------------------------------------------------------- |
| `firmware/rox_diag`                   | program licznika i testy logiki uruchamiane na komputerze        |
| `firmware/board`                      | opis wyprowadzeń płytki                                          |
| `firmware/czcionki`, `firmware/ikony` | czcionki i ikony z generatorami                                  |
| `firmware/makiety`                    | podglądy ekranów na komputerze                                   |
| `firmware/rox.py`                     | obsługa licznika z komputera: wgrywanie, zrzut ekranu, polecenia |
| `firmware/build_pkg.py`               | budowanie paczki aktualizacji                                    |
| `firmware/lib/tinyusb`                | biblioteka USB                                                   |
| `docs`                                | zrzuty ekranów                                                   |

Program obsługuje między innymi czujniki ANT+ i BLE (tętno, prędkość, kadencja, moc, radar), GPS, barometr i połączenie z telefonem.

## Gotowy program (bez budowania)

W dziale Releases jest plik `ROX_WEDM_v0.73_BLE.zip`: zbudowany program w wersji tylko na Bluetooth, skrypt do złożenia paczki i instrukcja. Nie ma w nim żadnego klucza. Swój klucz licencyjny ANT dokłada się jednym poleceniem (następny rozdział, klucz nr 1).

## Licencje ANT i ANT+

Radio w liczniku obsługuje SoftDevice S340: gotowy, zamknięty program firm Nordic i Garmin, który robi naraz Bluetooth i ANT. Jest już w liczniku i WEDM-ROX go nie zmienia. Są z nim związane **dwa różne klucze**.

| | 1. Klucz licencyjny ANT | 2. Klucz sieci ANT+ |
| --- | --- | --- |
| Jak wygląda | 8 grup po 4 znaki: `xxxx-xxxx-...` | 8 bajtów |
| Do czego służy | uruchamia SoftDevice S340 | pozwala odbierać czujniki ANT+ |
| Wersja z ANT+ | potrzebny | potrzebny |
| Wersja tylko Bluetooth | **też potrzebny**, bez niego radio nie wystartuje | niepotrzebny |
| Skąd | plik `nrf_sdm.h` w paczce S340 | Garmin, na warunkach umowy ANT+ Adopter |
| Gdzie wpisać | `lokalne.mk` albo opcja `--klucz` | `klucz_antplus.h` |

### Dlaczego w gotowym pliku nie ma ANT+

Program, który odbiera czujniki ANT+, musi mieć w sobie klucz sieci ANT+. Warunki Garmin zabraniają publikowania tego klucza, a licencja dołączona do nRF5 SDK zabrania rozpowszechniania kodu, który go zawiera. Nie ma wyjątku dla projektów darmowych i hobbystycznych, dlatego **nie mogę udostępnić wersji z ANT+ nawet niekomercyjnie**. Kod obsługi ANT+ jest w repozytorium, brakuje w nim tylko klucza. Wersję z ANT+ możesz zbudować sam, dla siebie, z własnym kluczem.

Klucza licencyjnego też nie dołączam: każdy pobiera go sam i sam akceptuje warunki.

### Klucz nr 1: licencyjny ANT (zawsze potrzebny)

1. Wejdź na stronę [ANT nRF5 SDK](https://developer.garmin.com/ant-program/nrf5-sdk/) i przeczytaj warunki. Pobranie oznacza ich przyjęcie.
2. W części "SoftDevice" pobierz paczkę z najnowszymi SoftDevice (S2XX/3XX, 7.0.1 i 6.1.1). Rozpakuj z niej `S340-SD-v6.1.1`, bo ta wersja jest w liczniku.
3. Otwórz plik `nrf_sdm.h` z folderu z nagłówkami i znajdź wiersz `#define ANT_LICENSE_KEY "..."` z dopiskiem "EVALUATION license key". To klucz próbny.
4. Podłącz go:
   - gotowy program z Releases: dopisz `--klucz` przy składaniu paczki
     ```bash
     python3 firmware/build_pkg.py --app ROX_WEDM_v0.73_BLE_bez_klucza.bin --klucz xxxx-xxxx-xxxx-xxxx-xxxx-xxxx-xxxx-xxxx
     ```
   - własna budowa: wpisz go w `firmware/rox_diag/lokalne.mk` w wierszu `ANT_KLUCZ :=`.

Klucz próbny jest bezpłatny i służy do oceny, bez celów komercyjnych i zarobkowych. Do użytku komercyjnego potrzebna jest płatna licencja, warunki są na tej samej stronie. Paczki z wpisanym kluczem nie przekazuj dalej.

### Klucz nr 2: sieci ANT+ (tylko do czujników ANT+)

1. Przeczytaj i zaakceptuj [umowę ANT+ Adopter](https://developer.garmin.com/ant-program/licensing/adopter-agreement/).
2. Klucz i zasady jego użycia opisuje strona [Network Keys](https://developer.garmin.com/ant-program/ant-ant-plus/network-keys/).
3. Skopiuj `firmware/rox_diag/klucz_antplus.wzor.h` jako `klucz_antplus.h` i wpisz 8 bajtów w miejsce zer.
4. Zbuduj program zwykłym `make`, bez `BEZ_ANT=1`.

Garmin podaje, że program członkowski i certyfikacja ANT+ skończyły się 30 czerwca 2025. Umowa i opis klucza były dostępne w grudniu 2026, ale sprawdź aktualne warunki na ich stronie.

Pliki `klucz_antplus.h`, `lokalne.mk` i `moje_czujniki.h` są w `.gitignore`. **Nie publikuj ich ani programu zbudowanego z kluczami.**

Strony Garmin: [licencje](https://developer.garmin.com/ant-program/licensing/), [pliki do pobrania](https://developer.garmin.com/ant-program/downloads/). To mój opis warunków, nie porada prawna. Obowiązuje treść umów na tych stronach.

## Budowanie (Linux)

Potrzebne: `arm-none-eabi-gcc` z biblioteką newlib, `make`, `gcc`, Python 3, nRF5 SDK 15.3.0 oraz nagłówki SoftDevice S340 w wersji 6.1.1 (do folderu `components/softdevice/s340/headers` w SDK).

```bash
cd firmware/rox_diag
cp klucz_antplus.wzor.h klucz_antplus.h     # klucz sieci ANT+; do wersji Bluetooth zostaw zera
cp moje_czujniki.wzor.h moje_czujniki.h     # można zostawić zera
cp lokalne.wzor.mk lokalne.mk               # folder SDK i klucz licencyjny ANT
cd ../..
./testy.sh                                  # testy i budowanie
```

Wynik: `firmware/rox_diag/build/rox_diag.bin`. Samo budowanie w `firmware/rox_diag`:

```bash
make clean && make                          # ANT+ i Bluetooth
make clean && make BEZ_ANT=1                # tylko Bluetooth
```

Bez klucza licencyjnego program się zbuduje, ale radio nie wystartuje. Bez klucza sieci ANT+ nie odbierze czujników ANT+.

## Czujniki

Program korzysta ze standardowych profili, więc jest przeznaczony do zwykłych czujników, bez przeróbek (takich jak w moim drugim projekcie - czujnik prędkości):

- ANT+: tętno, prędkość, kadencja, prędkość i kadencja w jednym, moc, radar,
- BLE: tętno, prędkość i kadencja (CSC), moc (CPS).

Czujniki dodaje się w liczniku: Menu, Czujniki, Szukaj. Zakręć kołem lub korbą, żeby obudzić czujnik, wybierz go z listy i dodaj. Z każdego rodzaju jest jeden czujnik Bluetooth i jeden ANT+, następny zastępuje poprzedni. Numery wpisane w `moje_czujniki.h` są na liście od pierwszego uruchomienia.

Kadencja:

- gdy na liście jest miernik mocy, kadencja pochodzi z niego,
- czujnik kadencji Bluetooth dodaje się tak samo, ale na liście widać go jako prędkość. Dwóch osobnych czujników Bluetooth, prędkości i kadencji, licznik jeszcze nie obsłuży naraz,
- czujnika kadencji ANT+ nie ma na liście. Bez miernika mocy licznik bierze pierwszy, który usłyszy, więc w grupie może złapać cudzy.

Prędkość poniżej 2,5 km/h z czujnika jest traktowana jako postój, bo zwykły czujnik nie zgłasza zatrzymania. Zmiana: `python3 firmware/rox.py stroj v_min 25` (jednostka 0,1 km/h). Rozmiar koła ustawia się w Menu, Koło: z listy kół i opon, w milimetrach albo pomiarem z GPS.

## Wgranie na licznik

### Dlaczego numer wersji i CRC

Bootloader licznika przyjmuje paczkę tylko wtedy, gdy:

1. jej numer wersji jest **wyższy** od numeru już wgranego,
2. zgadzają się sumy CRC-32.

`firmware/build_pkg.py` robi to sam: podmienia program w oryginalnej paczce, zwiększa numer wersji i przelicza sumy CRC. Numer ma postać `0xRRMMDDNN`, np. oryginał 2.44 to `0x25050901`. Skrypt bierze numer o jeden wyższy od najwyższego w folderach `bin/` i `test_out/`, dlatego **nie usuwaj zbudowanych paczek**. Numeru zapisanego w liczniku skrypt nie zna. Gdy paczki powstawały na innym komputerze, podaj numer sam: `--ver 0x25051204`. To tylko numer dla bootloadera (ten pozostaje orginalny) , na ekranie licznika go nie widać.

### Pierwszy raz

1. Zgraj z licznika swoje treningi i ustawienia. Naładuj baterię.

2. Zdobądź ze strony Sigmy oryginalną paczkę aktualizacji 2.44 i zapisz ją jako `bin/F-0GB-23-2505091_2_44.bin`. może być potrzebna do powrotu. i jest w niej wiele ciekawych informacji (Ghidra) - również dane do ANT

3. Zbuduj paczkę (z głównego folderu):
   
   ```bash
   python3 firmware/build_pkg.py --app firmware/rox_diag/build/rox_diag.bin
   ```

   Przy gotowym programie z Releases użyj polecenia z `--klucz` z rozdziału "Licencje ANT i ANT+".

4. Możesz od razu paczkę powrotną (rozdział niżej) jeżeli zechcesz wrócić do orginału.

5. Podłącz licznik kablem USB i skopiuj nowy plik `test_out/F-0GB-23-*.bin` do głównego folderu dysku licznika. Ma tam leżeć tylko jedna paczka.

6. Odmontuj dysk, odłącz kabel i potwierdź aktualizację na ekranie.

### Kolejne wersje

Klejne wersje można wgrywać przez kabel, bez paczki i bez zmiany numeru wersji:

```bash
python3 firmware/rox.py wgraj
```

Skrypt sam dopasowuje sumę CRC programu do tej zapisanej w liczniku, dlatego program zostaje także po całkowitym rozładowaniu baterii. Przez Bluetooth: `python3 firmware/rox.py --ble wgraj` (wymaga biblioteki `bleak`).

## Powrót do oryginalnego programu

Zwykła paczka producenta zostanie odrzucona, bo ma niższy numer wersji niż wgrany. Trzeba zbudować oryginał z wyższym numerem:

```bash
python3 firmware/build_pkg.py --orig
```

Skrypt bierze oryginalny program 2.44 bez zmian, zwiększa tylko numer wersji i przelicza sumy CRC. Gdy paczka powrotna ma numer niższy lub równy wgranemu, zbuduj ją ponownie albo podaj wyższy numer, np. `--orig --ver 0x25060101`.

Wgranie:

1. Wyłącz licznik. Przytrzymaj cztery przyciski i włącz go przyciskiem zasilania. Pojawi się ekran Firmware Update. Przy działającym WEDM-ROX można też użyć `python3 firmware/rox.py bootloader`.
2. Podłącz kabel USB. Usuń z dysku licznika starą paczkę `F-0GB-23-*.bin` i skopiuj paczkę powrotną.
3. Odmontuj dysk i odłącz kabel. Licznik wgra oryginał.

Co sprawdzono: licznik przyjął oryginalny program z podniesionym numerem i przeliczonym CRC, gdy działał na nim jeszcze program producenta. Pełny powrót z WEDM-ROX do oryginału nie był próbowany na urządzeniu.

Co jest przeliczane, gdy chcesz zrobić to ręcznie (wszystkie liczby little endian):

| Miejsce                                             | Co zmienić                                           |
| --------------------------------------------------- | ---------------------------------------------------- |
| dane `app_dfu_settings.bin`, offset `0x08`          | numer wersji, wyższy od wgranego                     |
| dane `app_dfu_settings.bin`, offset `0x18` i `0x1C` | długość i CRC-32 programu (przy oryginale bez zmian) |
| dane `app_dfu_settings.bin`, offset `0x00`          | CRC-32 bajtów od `0x04` do końca (88 bajtów)         |
| nagłówek każdego zmienionego wpisu, offset `0x08`   | CRC-32 danych tego wpisu                             |

CRC-32 to zwykły `zlib.crc32` z Pythona.

## Licencja projektu

Kod WEDM-ROX jest na licencji MIT (plik `LICENSE`): wolno go używać, zmieniać i rozpowszechniać, z zachowaniem informacji o autorze i bez gwarancji. Licencja MIT nie obejmuje cudzych części:

- `firmware/lib/tinyusb` - TinyUSB, osobna licencja MIT w tym folderze,
- nRF5 SDK i SoftDevice S340 - licencje Nordic i Garmin, nie ma ich w repozytorium,
- klucze ANT i ANT+ - rozdział "Licencje ANT i ANT+",
- oryginalny program licznika - należy do producenta, nie ma go w repozytorium.

Projekt nie jest związany z firmami SIGMA, Garmin i Nordic Semiconductor.
