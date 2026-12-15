/*
 * rox11_board.h - mapa sprzetu Sigma ROX 11.1 EVO (GB-983, nRF52840 aQFN73 AAD0)
 *
 * Numer pinu w konwencji nRF5 SDK / nrfx:
 * NRF_GPIO_PIN_MAP(port, pin) = port*32 + pin.
 *
 * Nie zmieniaj wartosci bez pomiaru na plytce - to opis
 * plytki, nie ustawienia.
 */
#ifndef ROX11_BOARD_H
#define ROX11_BOARD_H

#ifndef NRF_GPIO_PIN_MAP
#define NRF_GPIO_PIN_MAP(port, pin) (((port) << 5) | ((pin) & 0x1F))
#endif

/* ---------- Wyswietlacz ST7735 128x160 RGB565, SPIM3 ---------- */
#define LCD_SPIM_INSTANCE      3
#define LCD_SPI_FREQ_HZ        16000000u
#define LCD_PIN_SCK            NRF_GPIO_PIN_MAP(0, 15)
#define LCD_PIN_MOSI           NRF_GPIO_PIN_MAP(0, 14)
#define LCD_PIN_SS             NRF_GPIO_PIN_MAP(1, 1)   /* sprzetowe SS SPIM3 */
#define LCD_PIN_DC             NRF_GPIO_PIN_MAP(1, 2)   /* 0 = komenda, 1 = dane */
#define LCD_PIN_CS             NRF_GPIO_PIN_MAP(0, 13)  /* CS / latch */
#define LCD_PIN_BL_EN          NRF_GPIO_PIN_MAP(0, 31)  /* 1 = podswietlenie wlaczone */
#define LCD_PIN_BL_PWM         NRF_GPIO_PIN_MAP(1, 9)   /* jasnosc, PWM kanal 3, 0-100 % */
#define LCD_WIDTH              128
#define LCD_HEIGHT             160
#define LCD_PIN_CNF_DRIVE      0x303u                   /* wyjscie, high drive H0H1 */

/* ---------- Przyciski (GPIOTE, zbocza obu kierunkow) ---------- */
#define BTN_PIN_POWER          NRF_GPIO_PIN_MAP(1, 5)   /* AKTYWNY 1, bez podciagania */
#define BTN_PIN_OK             NRF_GPIO_PIN_MAP(1, 4)   /* aktywny 0, pull-up */
#define BTN_PIN_BACK           NRF_GPIO_PIN_MAP(1, 12)  /* aktywny 0, pull-up */
#define BTN_PIN_DOWN           NRF_GPIO_PIN_MAP(1, 3)   /* aktywny 0, pull-up */
#define BTN_PIN_UP             NRF_GPIO_PIN_MAP(1, 13)  /* aktywny 0, pull-up */
#define BTN_POWER_ACTIVE_LEVEL 1
#define BTN_OTHER_ACTIVE_LEVEL 0

/* ---------- Brzeczyk piezo ---------- */
#define BUZZER_PIN             NRF_GPIO_PIN_MAP(0, 6)   /* PWM, sygnal odwrocony */
#define BUZZER_PWM_INVERTED    1

/* ---------- Diody LED (PWM, aktywne 0; od v0.4 PWM 25 kHz jak podswietlenie) ---------- */
#define LED_PIN_CH0            NRF_GPIO_PIN_MAP(1, 8)
#define LED_PIN_CH1            NRF_GPIO_PIN_MAP(0, 7)
#define LED_PIN_CH2            NRF_GPIO_PIN_MAP(0, 8)
/* Kolory przyjete jako RGB w kolejnosci kanalow PWM 0-1-2 (bez sprawdzenia w LED Test). Gdy okaze sie BGR, zamien tylko te trzy linie. */
#define LED_PIN_RED            LED_PIN_CH0
#define LED_PIN_GREEN          LED_PIN_CH1
#define LED_PIN_BLUE           LED_PIN_CH2
#define LED_PWM_TOP            640u                     /* base clock 16 MHz -> 25 kHz (v0.4: 120 Hz brzeczalo) */
#define LED_PWM_INVERTED       1

/* ---------- GPS MediaTek MT3333, UARTE0 ---------- */
#define GPS_UART_INSTANCE      0
#define GPS_UART_BAUD          115200u
#define GPS_PIN_TX             NRF_GPIO_PIN_MAP(0, 24)  /* nRF -> modul */
#define GPS_PIN_RX             NRF_GPIO_PIN_MAP(0, 25)  /* modul -> nRF, pull-up */
#define GPS_PIN_POWER_EN       NRF_GPIO_PIN_MAP(1, 7)   /* 1 = modul zasilony */

/* ---------- I2C czujnikow, TWIM0 ok. 400 kHz ---------- */
#define I2C_TWIM_INSTANCE      0
#define I2C_PIN_SCL            NRF_GPIO_PIN_MAP(0, 20)
#define I2C_PIN_SDA            NRF_GPIO_PIN_MAP(0, 17)
#define I2C_ADDR_DPS310        0x77u  /* barometr + temperatura */
#define I2C_ADDR_LTR390        0x53u  /* swiatlo / UV */
#define I2C_ADDR_S35390A       0x30u  /* RTC, adresy 0x30-0x37 = rozkaz */
#define I2C_ADDR_ACCEL         0x19u  /* akcelerometr LIS2DH12/LIS3DH: JEST, WHO_AM_I (0x0F) = 0x33 */

/* ---------- Flash 2 MB MX25U1635, QSPI (zasoby XIP) ---------- */
#define QSPI_PIN_SCK           NRF_GPIO_PIN_MAP(0, 19)
#define QSPI_PIN_CSN           NRF_GPIO_PIN_MAP(0, 16)
#define QSPI_PIN_IO0           NRF_GPIO_PIN_MAP(0, 22)
#define QSPI_PIN_IO1           NRF_GPIO_PIN_MAP(1, 0)
#define QSPI_PIN_IO2           NRF_GPIO_PIN_MAP(0, 23)
#define QSPI_PIN_IO3           NRF_GPIO_PIN_MAP(0, 21)
#define QSPI_XIP_BASE          0x12000000u
#define QSPI_FLASH_SIZE        (2u * 1024u * 1024u)

/* ---------- Flash 16 MB MX25U128, SPIM2 (FatFs dysk 0:, USB MSC) ---------- */
#define EXTFLASH_SPIM_INSTANCE 2
#define EXTFLASH_SPI_FREQ_HZ   8000000u                 /* tryb 0, ORC 0xFF */
#define EXTFLASH_PIN_SCK       NRF_GPIO_PIN_MAP(0, 27)
#define EXTFLASH_PIN_MOSI      NRF_GPIO_PIN_MAP(0, 26)
#define EXTFLASH_PIN_MISO      NRF_GPIO_PIN_MAP(0, 5)
#define EXTFLASH_PIN_CS        NRF_GPIO_PIN_MAP(0, 4)
#define EXTFLASH_SIZE          (16u * 1024u * 1024u)
#define EXTFLASH_BLOCK_SIZE    512u
#define EXTFLASH_JEDEC_ID      0xC22538u                /* polecenie 0x9F */

/* ---------- Zasilanie, ladowarka, SAADC ---------- */
#define ADC_PIN_BATT           NRF_GPIO_PIN_MAP(0, 2)   /* AIN0, gain 1/3 */
#define ADC_PIN_NTC            NRF_GPIO_PIN_MAP(0, 3)   /* AIN1, gain 1/3 */
#define ADC_PIN_VBUS           NRF_GPIO_PIN_MAP(0, 30)  /* AIN6, gain 1/4; tez wejscie cyfrowe */
#define ADC_PIN_DIV_EN         NRF_GPIO_PIN_MAP(1, 14)  /* 1 na czas pomiaru */
#define VBUS_PIN_PRESENT       NRF_GPIO_PIN_MAP(0, 30)  /* odczyt cyfrowy: 1 = zasilanie z USB */
#define CHG_PIN_ENABLE         NRF_GPIO_PIN_MAP(0, 29)  /* 1 = ladowanie (Normal/Fast) */
#define CHG_PIN_FAST           NRF_GPIO_PIN_MAP(1, 15)  /* 1 = prad szybki */
#define CHG_PIN_FULL           NRF_GPIO_PIN_MAP(0, 28)  /* status "HW Full Pin", wejscie bez podciagania */

/* ---------- Piny wolne: ----------
 * Nieuzywane, wiec zostaja w stanie po resecie
 * (wejscie odlaczone, bez podciagania - najnizszy pobor). Nasz firmware
 * tez ich nie rusza. P0.09/P0.10 = NFC, P0.18 = nRESET. */
#define BOARD_UNUSED_PINS { NRF_GPIO_PIN_MAP(0, 9), NRF_GPIO_PIN_MAP(0, 10), \
                            NRF_GPIO_PIN_MAP(0, 11), NRF_GPIO_PIN_MAP(0, 12), \
                            NRF_GPIO_PIN_MAP(1, 6), NRF_GPIO_PIN_MAP(1, 10), \
                            NRF_GPIO_PIN_MAP(1, 11) }

/* ---------- Pozostale ---------- */
#define WDT_TIMEOUT_MS         7000u   /* dziala tez w uspieniu */
#define APP_START_ADDR         0x31000u /* za SoftDevice S340 6.1.1 */
/* Bootloader */
#define BL_GPREGRET2_SKIPCRC   0xA9u    /* GPREGRET2: pomin CRC aplikacji raz */
#define BL_GPREGRET_DFU        0xB1u    /* GPREGRET: tryb Firmware Update */
#define USB_VID                0x1D9Du
#define USB_PID                0x1058u

#endif /* ROX11_BOARD_H */
