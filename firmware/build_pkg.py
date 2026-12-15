#!/usr/bin/env python3
"""Paczka aktualizacji F-0GB-23-*.bin z wlasnym programem albo z oryginalnym programem producenta.

Skrypt podmienia program w oryginalnej paczce 2.44, zwieksza numer wersji i przelicza wszystkie sumy CRC-32,
bo bootloader odrzuca paczke z numerem nie wyzszym od wgranego albo z niezgodna suma. Reszta paczki
(SoftDevice + bootloader, zasoby XIP, bl_settings) zostaje bajt w bajt.

Uzycie (z glownego folderu repozytorium):
  python3 firmware/build_pkg.py --app firmware/rox_diag/build/rox_diag.bin wlasny program
  python3 firmware/build_pkg.py --orig powrot do oryginalu 2.44
Numer wersji: o jeden wyzszy od najwyzszego w paczkach z bin/ i test_out/. Wlasny numer: --ver 0x25051204.
Skrypt nie zna numeru wgranego w liczniku - gdy paczki budowano na innym komputerze, podaj --ver.
"""
import argparse
import glob
import os
import re
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paczka_gs import nastepna_wersja, nazwa_pliku, parse, wersja_paczki  # noqa: E402
import utrwal  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
BASE = os.path.join(ROOT, "bin", "F-0GB-23-2505091_2_44.bin")
OUT_DIR = os.path.join(ROOT, "test_out")
APP_BASE = 0x31000
APP_MAX = 0xE4000 - APP_BASE     # do bootloadera
NEW_TYPE = 246
WZOR_KLUCZA = b"WPISZ-KLUCZ-ANT-NARZEDZIEM-BUILD-PKG-00"   # puste miejsce w gotowym programie z wydania


def wstaw_klucz(app, klucz):
    """Klucz licencyjny ANT w miejsce wzoru. Bez niego SoftDevice S340 nie uruchomi radia, takze Bluetooth."""
    if WZOR_KLUCZA not in app:
        if klucz:
            raise ValueError("w tym programie nie ma pustego miejsca na klucz")
        return app
    if not klucz:
        raise ValueError("program z wydania wymaga klucza licencyjnego ANT: --klucz (opis w INSTRUKCJA.txt)")
    if not re.fullmatch(r"[0-9a-f]{4}(-[0-9a-f]{4}){7}", klucz):
        raise ValueError("klucz musi miec postac 8 grup po 4 znaki: xxxx-xxxx-xxxx-xxxx-xxxx-xxxx-xxxx-xxxx")
    return app.replace(WZOR_KLUCZA, klucz.encode())


def check_app(app):
    msp, reset = struct.unpack_from("<II", app, 0)
    assert 0x20000000 < msp <= 0x20040000, "MSP poza RAM: 0x%08X" % msp
    assert APP_BASE < reset < APP_BASE + len(app) and reset & 1, "Reset_Handler zly: 0x%08X" % reset
    assert len(app) <= APP_MAX, "za duza aplikacja"
    return msp, reset


def najwyzsza_wersja():
    pliki = [BASE] + glob.glob(os.path.join(ROOT, "bin", "F-0GB-23-*.bin")) + glob.glob(os.path.join(OUT_DIR, "F-0GB-23-*.bin"))
    return max(wersja_paczki(open(p, "rb").read()) for p in pliki)


def build(app_bytes, ver, out):
    data = bytearray(open(BASE, "rb").read())
    ents = {e["name"]: e for e in parse(data)}
    am = ents["gb983_app_main_new.bin"]
    orig_app = bytes(data[am["p_off"]:am["p_end"]])
    app = bytes(app_bytes) if app_bytes is not None else orig_app
    # wyrownanie do 4 B (strony flasha pisane slowami)
    if len(app) % 4:
        app += b"\xFF" * (4 - len(app) % 4)
    msp, reset = check_app(app)
    crc = zlib.crc32(app) & 0xFFFFFFFF

    # 1) aplikacja: payload + naglowek GS (CRC @0x08, dlugosc @0x0C, type @0x12)
    hdr = bytearray(data[am["hdr"]:am["p_off"]])
    struct.pack_into("<I", hdr, 0x08, crc)
    struct.pack_into("<I", hdr, 0x0C, len(app))
    hdr[0x12] = NEW_TYPE
    data = data[:am["hdr"]] + hdr + app + data[am["p_end"]:]

    # 2) app_dfu_settings: wersja, rozmiar, CRC, wewn. CRC, CRC naglowka GS
    ents = {e["name"]: e for e in parse(data)}
    ds = ents["app_dfu_settings.bin"]
    s0 = bytes(data[ds["p_off"]:ds["p_end"]])
    assert struct.unpack_from("<I", s0, 8 * 4)[0] == 0x01, "bank_code != VALID_APP"
    s = bytearray(utrwal.settings_with_image(s0, len(app), crc, ver))   # wspolna funkcja, z testem
    data[ds["p_off"]:ds["p_end"]] = s
    struct.pack_into("<I", data, ds["hdr"] + 0x08, zlib.crc32(bytes(s)) & 0xFFFFFFFF)

    # 3) kontrola: parsuje sie do konca, CRC kazdego wpisu zgodne
    ents2 = parse(data)
    assert sum(e["p_end"] - e["off"] for e in ents2) == len(data)
    for e in ents2:
        assert zlib.crc32(bytes(data[e["p_off"]:e["p_end"]])) & 0xFFFFFFFF == \
            struct.unpack_from("<I", data, e["hdr"] + 8)[0], e["name"]
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    open(out, "wb").write(data)
    print("%s: app %d B, CRC 0x%08X, MSP 0x%08X, Reset 0x%08X, app_version 0x%08X, %d wpisow OK"
          % (out, len(app), crc, msp, reset, ver, len(ents2)))


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--app")
    g.add_argument("--orig", action="store_true")
    ap.add_argument("--klucz", help="klucz licencyjny ANT, tylko do gotowego programu z wydania")
    ap.add_argument("--ver", type=lambda x: int(x, 0), help="numer 0xRRMMDDNN; domyslnie kolejny")
    ap.add_argument("--out", help="plik wynikowy; domyslnie test_out/F-0GB-23-RRMMDDN.bin")
    a = ap.parse_args()
    if not os.path.exists(BASE):
        sys.exit("BLAD: brak oryginalnej paczki 2.44: bin/" + os.path.basename(BASE) + " (opis w README.md)")
    ver = a.ver if a.ver is not None else nastepna_wersja(najwyzsza_wersja())
    try:
        nazwa = nazwa_pliku(ver)
    except ValueError as e:
        sys.exit("BLAD: %s" % e)
    if ver <= wersja_paczki(open(BASE, "rb").read()):
        sys.exit("BLAD: numer 0x%08X nie jest wyzszy od oryginalu - bootloader odrzuci paczke" % ver)
    out = a.out or os.path.join(OUT_DIR, nazwa)
    if os.path.exists(out):
        sys.exit("BLAD: plik juz istnieje: " + out)
    try:
        app = None if a.orig else wstaw_klucz(open(a.app, "rb").read(), a.klucz and a.klucz.strip().lower())
    except ValueError as e:
        sys.exit("BLAD: %s" % e)
    build(app, ver, out)


if __name__ == "__main__":
    sys.exit(main())
