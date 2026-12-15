/* Wymyslone czujniki do testow listy; w testy.sh dolaczane przez -include zamiast prawdziwego moje_czujniki.h. */
#ifndef MOJE_CZUJNIKI_H
#define MOJE_CZUJNIKI_H
#define MOJ_TETNO        1001u
#define MOJ_PREDKOSC     0u
#define MOJ_MOC          1003u
#define MOJ_TETNO_BLE    { 0x01, 0x02, 0x03, 0x04, 0x05, 0xC1 }
#define MOJ_MOC_BLE      { 0x11, 0x12, 0x13, 0x14, 0x15, 0xC2 }
#define MOJ_PREDKOSC_BLE { 0x21, 0x22, 0x23, 0x24, 0x25, 0xC3 }
#endif
