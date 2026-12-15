# ROX diag - budowanie: make; paczka: python3 ../build_pkg.py (opis w pliku)
-include lokalne.mk
SDK   ?= $(HOME)/nRF5_SDK_15.3.0/nRF5_SDK_15.3.0_59ac345
ANT_KLUCZ ?= WPISZ_WLASNY
MDK   := $(SDK)/modules/nrfx/mdk
CC    := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
CFLAGS := -mcpu=cortex-m4 -mthumb -mabi=aapcs -mfloat-abi=soft -Os -g3 \
          -ffunction-sections -fdata-sections -fno-common -Wall -Wextra -Werror \
          -Wno-unused-parameter -DNRF52840_XXAA \
          -I. -I../board -I$(MDK) -I$(SDK)/components/toolchain/cmsis/include
TUSB  := ../lib/tinyusb/src
SDH   := $(SDK)/components/softdevice/s340/headers
# SoftDevice S340: naglowki API (radio.c) i tryb SD w sterowniku USB (zegar HF przez sd_*)
# klucz licencyjny ANT podaje sie w lokalne.mk (wzor: lokalne.wzor.mk)
SDFLAGS := -DANT_LICENSE_KEY=\"$(ANT_KLUCZ)\" -DSOFTDEVICE_PRESENT -DS340 -DNRF_SD_BLE_API_VERSION=6 -I$(SDH) -I$(SDH)/nrf52
# make BEZ_ANT=1: wersja tylko na Bluetooth, bez klucza sieci ANT+ i bez listy wlasnych czujnikow
ifeq ($(BEZ_ANT),1)
SDFLAGS += -DBEZ_ANT
endif
# TinyUSB bez -Werror/-Wextra: to cudzy kod, ostrzezenia nie sa naszym bledem
LIBCFLAGS := $(filter-out -Werror -Wextra,$(CFLAGS)) -Ishim -I$(TUSB) $(SDFLAGS)
CFLAGS += -Ishim -I$(TUSB) $(SDFLAGS) -I../czcionki
TUSB_SRC := $(TUSB)/tusb.c $(TUSB)/common/tusb_fifo.c $(TUSB)/device/usbd.c $(TUSB)/device/usbd_control.c \
            $(TUSB)/class/cdc/cdc_device.c $(TUSB)/portable/nordic/nrf5x/dcd_nrf5x.c
TUSB_OBJ := $(patsubst $(TUSB)/%.c,build/tusb/%.o,$(TUSB_SRC))
ASFLAGS := -mcpu=cortex-m4 -mthumb -D__STARTUP_CLEAR_BSS -D__STACK_SIZE=8192 -D__HEAP_SIZE=2048
LDFLAGS := -mcpu=cortex-m4 -mthumb -mfloat-abi=soft --specs=nano.specs -Wl,--gc-sections \
           -L$(MDK) -Trox_diag.ld -Wl,-Map=build/rox_diag.map

all: build/rox_diag.bin

build:
	mkdir -p build

# font8x16.h jest gotowy w repozytorium; przebudowa tylko na zadanie: make czcionka
czcionka:
	python3 gen_font.py
.PHONY: all clean czcionka

build/tusb/%.o: $(TUSB)/%.c tusb_config.h $(wildcard shim/*.h) | build
	mkdir -p $(dir $@)
	$(CC) $(LIBCFLAGS) -c $< -o $@

build/rox_diag.elf: strojenie.c strojenie.h akcel.c akcel.h autowyl.c autowyl.h tren_zap.c tren_zap.h jasnosc.c jasnosc.h ladowanie.c ladowanie.h nav.c nav.h kolo.c kolo.h krzyz.c krzyz.h ikona.c ikona.h ikony.c ikony.h fun_wyglad.c fun_wyglad.h strefy.c strefy.h wskaznik.c wskaznik.h radar.c radar.h radar_ant.c radar_ant.h krz_tekst.c krz_tekst.h krz_zapis.c krz_zapis.h pamiec.c pamiec.h obraz_ble.c obraz_ble.h funkcje.c funkcje.h dodatki.c dod_moc.c dod_teren.c dod_asyst.c dod_ekran.c dod_rower.c dod_rower.h sj_rower.h sj_kolo.h sj_dzwiek.h dodatki.h rys.h sj_moc.h sj_teren.h sj_asyst.h sj_ekran.h staty.c staty.h bootguard.c bootguard.h pilot.c pilot.h ant_ctrl.c ant_ctrl.h ../czcionki/rox_font.c ../czcionki/rox_fonts_data.c main.c konsola.c radio.c tel.c tel.h czas.c czas.h ant_spd.c ant_spd.h bat.c bat.h ble_csc.c ble_csc.h ble_cps.c ble_cps.h czujnik.c czujnik.h ble_cen.c ble_cen.h ble_rola.c ble_rola.h lista_czuj.c lista_czuj.h lista_rys.c lista_rys.h spd_wlasny.c spd_wlasny.h ant_cad.c ant_cad.h ant_pwr.c ant_pwr.h ant_pwr_cal.c ant_pwr_cal.h ant_cp.c ant_cp.h klucz_antplus.h usb_desc.c rox.h tusb_config.h $(wildcard shim/*.h) font8x16.h ../board/rox11_board.h rox_diag.ld $(TUSB_OBJ) | build
	$(CC) $(CFLAGS) -c main.c -o build/main.o
	$(CC) $(CFLAGS) -c konsola.c -o build/konsola.o
	$(CC) $(CFLAGS) -c usb_desc.c -o build/usb_desc.o
	$(CC) $(CFLAGS) -c radio.c -o build/radio.o
	$(CC) $(CFLAGS) -c ant_spd.c -o build/ant_spd.o
	$(CC) $(CFLAGS) -c bat.c -o build/bat.o
	$(CC) $(CFLAGS) -c ble_csc.c -o build/ble_csc.o
	$(CC) $(CFLAGS) -c ble_cps.c -o build/ble_cps.o
	$(CC) $(CFLAGS) -c czujnik.c -o build/czujnik.o
	$(CC) $(CFLAGS) -c pilot.c -o build/pilot.o
	$(CC) $(CFLAGS) -c ant_ctrl.c -o build/ant_ctrl.o
	$(CC) $(CFLAGS) -c ble_cen.c -o build/ble_cen.o
	$(CC) $(CFLAGS) -c ble_rola.c -o build/ble_rola.o
	$(CC) $(CFLAGS) -c spd_wlasny.c -o build/spd_wlasny.o
	$(CC) $(CFLAGS) -c lista_czuj.c -o build/lista_czuj.o
	$(CC) $(CFLAGS) -c lista_rys.c -o build/lista_rys.o
	$(CC) $(CFLAGS) -c ant_cad.c -o build/ant_cad.o
	$(CC) $(CFLAGS) -c ant_pwr.c -o build/ant_pwr.o
	$(CC) $(CFLAGS) -c ant_pwr_cal.c -o build/ant_pwr_cal.o
	$(CC) $(CFLAGS) -c ant_cp.c -o build/ant_cp.o
	$(CC) $(CFLAGS) -c tel.c -o build/tel.o
	$(CC) $(CFLAGS) -c czas.c -o build/czas.o
	$(CC) $(CFLAGS) -c akcel.c -o build/akcel.o
	$(CC) $(CFLAGS) -c jasnosc.c -o build/jasnosc.o
	$(CC) $(CFLAGS) -c ladowanie.c -o build/ladowanie.o
	$(CC) $(CFLAGS) -c nav.c -o build/nav.o
	$(CC) $(CFLAGS) -c kolo.c -o build/kolo.o
	$(CC) $(CFLAGS) -c krzyz.c -o build/krzyz.o
	$(CC) $(CFLAGS) -c ikona.c -o build/ikona.o
	$(CC) $(CFLAGS) -c ikony.c -o build/ikony.o
	$(CC) $(CFLAGS) -c fun_wyglad.c -o build/fun_wyglad.o
	$(CC) $(CFLAGS) -c strefy.c -o build/strefy.o
	$(CC) $(CFLAGS) -c wskaznik.c -o build/wskaznik.o
	$(CC) $(CFLAGS) -c autowyl.c -o build/autowyl.o
	$(CC) $(CFLAGS) -c strojenie.c -o build/strojenie.o
	$(CC) $(CFLAGS) -c tren_zap.c -o build/tren_zap.o
	$(CC) $(CFLAGS) -c radar.c -o build/radar.o
	$(CC) $(CFLAGS) -c radar_ant.c -o build/radar_ant.o
	$(CC) $(CFLAGS) -c krz_tekst.c -o build/krz_tekst.o
	$(CC) $(CFLAGS) -c krz_zapis.c -o build/krz_zapis.o
	$(CC) $(CFLAGS) -c pamiec.c -o build/pamiec.o
	$(CC) $(CFLAGS) -c obraz_ble.c -o build/obraz_ble.o
	$(CC) $(CFLAGS) -c funkcje.c -o build/funkcje.o
	$(CC) $(CFLAGS) -c staty.c -o build/staty.o
	$(CC) $(CFLAGS) -c dodatki.c -o build/dodatki.o
	$(CC) $(CFLAGS) -c dod_moc.c -o build/dod_moc.o
	$(CC) $(CFLAGS) -c dod_teren.c -o build/dod_teren.o
	$(CC) $(CFLAGS) -c dod_asyst.c -o build/dod_asyst.o
	$(CC) $(CFLAGS) -c dod_ekran.c -o build/dod_ekran.o
	$(CC) $(CFLAGS) -c dod_rower.c -o build/dod_rower.o
	$(CC) $(CFLAGS) -c bootguard.c -o build/bootguard.o
	$(CC) $(CFLAGS) -c ../czcionki/rox_font.c -o build/rox_font.o
	$(CC) $(CFLAGS) -c ../czcionki/rox_fonts_data.c -o build/rox_fonts_data.o
	$(CC) $(CFLAGS) -c $(MDK)/system_nrf52840.c -o build/system.o
	$(CC) $(ASFLAGS) -c $(MDK)/gcc_startup_nrf52840.S -o build/startup.o
	$(CC) $(LDFLAGS) build/startup.o build/system.o build/main.o build/konsola.o build/usb_desc.o build/radio.o build/tel.o build/czas.o build/ant_spd.o build/bat.o build/ble_csc.o build/ble_cps.o build/czujnik.o build/ble_cen.o build/ble_rola.o build/spd_wlasny.o build/lista_czuj.o build/lista_rys.o build/ant_cad.o build/ant_pwr.o build/ant_pwr_cal.o build/ant_cp.o build/akcel.o build/jasnosc.o build/ladowanie.o build/nav.o build/kolo.o build/krzyz.o build/ikona.o build/ikony.o build/fun_wyglad.o build/strefy.o build/wskaznik.o build/autowyl.o build/strojenie.o build/tren_zap.o build/radar.o build/radar_ant.o build/krz_tekst.o build/krz_zapis.o build/pamiec.o build/obraz_ble.o build/funkcje.o build/staty.o build/dodatki.o build/dod_moc.o build/dod_teren.o build/dod_asyst.o build/dod_ekran.o build/dod_rower.o build/bootguard.o build/pilot.o build/ant_ctrl.o build/rox_font.o build/rox_fonts_data.o $(TUSB_OBJ) -o $@
	arm-none-eabi-size $@

build/rox_diag.bin: build/rox_diag.elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf build
