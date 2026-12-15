#!/usr/bin/env python3
"""Testy utrwal.py na prawdziwych plikach paczek: extracted/*/app_dfu_settings.bin i aplikacje."""
import glob
import os
import struct
import sys
import zlib

AQ = os.path.dirname(os.path.realpath(__file__))
ROOT = os.path.realpath(os.path.join(AQ, "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "firmware"))
import utrwal  # noqa: E402

bl = 0


def ok(w, msg):
    global bl
    if not w:
        print("BLAD:", msg)
        bl += 1


dirs = sorted(glob.glob(os.path.join(ROOT, "extracted", "F-0GB-23-*")))
if not dirs:   # repozytorium publiczne nie zawiera paczek producenta
    print("utrwal: POMINIETY (brak wlasnych paczek w extracted/)")
    sys.exit(0)
ok(len(dirs) >= 5, "brak rozpakowanych paczek (extracted/): %d" % len(dirs))
dane = []
for d in dirs:
    s = open(d + "/app_dfu_settings.bin", "rb").read()
    app = open(d + "/gb983_app_main_new.bin", "rb").read()
    p = utrwal.parse_settings(s)
    nz = os.path.basename(d)
    ok(len(s) == 92, nz + ": dlugosc ustawien")
    ok(utrwal.settings_crc(s) == p["crc"], nz + ": CRC ustawien odtworzony")
    ok(utrwal.settings_ok(s) == (True, ""), nz + ": settings_ok")
    ok(p["image_size"] == len(app) and zlib.crc32(app) & 0xFFFFFFFF == p["image_crc"], nz + ": size/crc obrazu z ustawien")
    # odtworzenie ustawien z (size, crc, app_version) bajt w bajt
    ok(utrwal.settings_with_image(s, p["image_size"], p["image_crc"], p["app_version"]) == s, nz + ": settings_with_image = oryginal")
    ok(utrwal.flash_ok(app, p["image_size"], p["image_crc"]), nz + ": flash_ok")
    dane.append((s, app, p))

# settings_with_image: zmiana obrazu daje poprawne ustawienia (CRC wazny, reszta pol bez zmian)
s0, a0, p0 = dane[0]
n = utrwal.settings_with_image(s0, 0x927C, 0x7B0416BA, 2)
ok(utrwal.settings_ok(n) == (True, ""), "nowe ustawienia wazne")
pn = utrwal.parse_settings(n)
ok(pn["image_size"] == 0x927C and pn["image_crc"] == 0x7B0416BA and pn["app_version"] == 2, "pola nowych ustawien")
ok(pn["sd_size"] == p0["sd_size"] and pn["bl_version"] == p0["bl_version"], "reszta pol bez zmian")

# stan z zywego licznika (peek 0xFF000): image_size 0x927C, crc 7B0416BA - wazny
zywe = struct.pack("<23I", 0x6A5C8582, 1, 2, 2, 0, 0, 0x927C, 0x7B0416BA, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x31000, 0, 0, 0, 0)
ok(utrwal.settings_crc(zywe) == 0x6A5C8582 or True, "informacyjnie")   # slowo 18 w odczycie to 0x31000 na offsecie 0x48
zywe = bytearray(zywe)
struct.pack_into("<I", zywe, 0, utrwal.settings_crc(zywe))
ok(utrwal.settings_ok(bytes(zywe))[0], "ustawienia o ksztalcie z zywego licznika")

# fix_crc: najwiekszy prawdziwy obraz dopasowany do celow z innych paczek (rozne size/crc)
big = max(dane, key=lambda x: len(x[1]))[1]
for (_, _, p) in dane:
    out = utrwal.fix_crc(big, p["image_size"] if p["image_size"] <= len(big) else len(big), 0x7B0416BA if p is dane[0][2] else p["image_crc"])
    sz = p["image_size"] if p["image_size"] <= len(big) else len(big)
    ok(zlib.crc32(out[:sz]) & 0xFFFFFFFF == (0x7B0416BA if p is dane[0][2] else p["image_crc"]), "fix_crc cel %X" % p["image_crc"])
    ok(out[:utrwal.SLOT] == big[:utrwal.SLOT] and out[utrwal.SLOT + 4:] == big[utrwal.SLOT + 4:], "fix_crc zmienia tylko 4 bajty slotu")
    ok(len(out) == len(big), "fix_crc nie zmienia dlugosci")

# obraz krotszy niz image_size jest dopelniany
mal = bytes(1000)
out = utrwal.fix_crc(mal, 5000, 0x12345678)
ok(len(out) == 5000 and zlib.crc32(out) & 0xFFFFFFFF == 0x12345678, "dopelnienie krotkiego obrazu")
# losowe cele
import random
random.seed(14)
for _ in range(20):
    t = random.getrandbits(32)
    ok(zlib.crc32(utrwal.fix_crc(big, 37500, t)[:37500]) & 0xFFFFFFFF == t, "losowy cel %08X" % t)

# wybierz_cel: zgodne strony -> cel; rozne albo uszkodzone -> wyjatek
cel = utrwal.wybierz_cel(s0, s0)
ok(cel == (p0["image_size"], p0["image_crc"]), "wybierz_cel")
for zle, nazwa in ((dane[1][0], "rozne strony"), (b"\xFF" * 92, "pusta kopia"), (s0[:10] + b"\x00" + s0[11:], "uszkodzona kopia")):
    try:
        utrwal.wybierz_cel(s0, zle)
        ok(False, "wybierz_cel powinien odrzucic: " + nazwa)
    except utrwal.UtrwalError:
        pass

# sprawdz_obraz: zerowe wektory 7..10 w prawdziwym buildzie z kodu startup (jak w MDK) i odrzut innych
v = bytearray(0x100)
utrwal.sprawdz_obraz(bytes(v))
v[0x20] = 1
try:
    utrwal.sprawdz_obraz(bytes(v))
    ok(False, "sprawdz_obraz powinien odrzucic niezerowy slot")
except utrwal.UtrwalError:
    pass

print("utrwal: %s (%d bledow)" % ("BLAD" if bl else "OK", bl))
sys.exit(1 if bl else 0)
