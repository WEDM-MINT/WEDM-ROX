"""Paczka aktualizacji (kontener GS): odczyt wpisow i numer wersji. Czysta logika, testy: rox_diag/testy/test_paczka.py.

Wpis: naglowek 0x13 B (0x02 id, 0x04 adres, 0x08 CRC-32 danych, 0x0C dlugosc, 0x10 dlugosc nazwy, 0x12 typ), nazwa, dane.
Numer wersji (app_version) to cyfry RRMMDDNN zapisane szesnastkowo, np. 0x25050901 = 2025-05-09, nr 01.
"""
import datetime
import struct

HDR_FIXED = 0x13


def parse(data):
    ents = []
    off = 0
    while off < len(data):
        ver, target, crc, length, namelen = struct.unpack_from("<HIIIH", data, off + 2)
        p_off = off + HDR_FIXED + namelen
        name = bytes(data[off + HDR_FIXED:p_off - 1]).decode("ascii")
        ents.append(dict(off=off, hdr=off, name=name, ver=ver, target=target, crc=crc, length=length,
                         namelen=namelen, type=data[off + 0x12], p_off=p_off, p_end=p_off + length))
        off = p_off + length
    return ents


def wersja_paczki(data):
    e = next(x for x in parse(data) if x["name"] == "app_dfu_settings.bin")
    return struct.unpack_from("<I", data, e["p_off"] + 8)[0]


def _rozbij(ver):
    t = "%08X" % ver
    if not t.isdigit() or not 1 <= int(t[6:]) <= 9:
        raise ValueError("numer wersji musi miec postac 0xRRMMDDNN, NN od 01 do 09: 0x" + t)
    return datetime.date(2000 + int(t[:2]), int(t[2:4]), int(t[4:6])), int(t[6:])


def nastepna_wersja(ver):
    """Numer o jeden wyzszy; po 09 przechodzi na kolejny dzien, bo nazwa pliku ma miejsce na jedna cyfre."""
    d, n = _rozbij(ver)
    if n < 9:
        n += 1
    else:
        d, n = d + datetime.timedelta(days=1), 1
    return int(d.strftime("%y%m%d") + "%02d" % n, 16)


def nazwa_pliku(ver):
    d, n = _rozbij(ver)
    return "F-0GB-23-%s%d.bin" % (d.strftime("%y%m%d"), n)
