#!/usr/bin/env python3
"""Testy build_pkg.py i paczka_gs.py na sztucznej paczce (bez plikow producenta)."""
import os
import struct
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.realpath(os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "..")))
import build_pkg as B  # noqa: E402
import paczka_gs as P  # noqa: E402


def wpis(nazwa, dane, typ=244):
    n = nazwa.encode() + b"\0"
    return b"GS" + struct.pack("<HIIIHB", 1, 0x31000, zlib.crc32(dane), len(dane), len(n), typ) + n + dane


def aplikacja(n, znak):
    return struct.pack("<II", 0x20010000, 0x31000 + 0x41) + bytes([znak]) * (n - 8)


def wersja_app(d):
    e = {x["name"]: x for x in P.parse(d)}["gb983_app_main_new.bin"]
    return bytes(d[e["p_off"]:e["p_end"]])


assert P.nastepna_wersja(0x25050901) == 0x25050902
assert P.nastepna_wersja(0x25050909) == 0x25051001
assert P.nastepna_wersja(0x25123109) == 0x26010101
assert P.nazwa_pliku(0x25051204) == "F-0GB-23-2505124.bin"
for zla in (0x2505090A, 0x25050910, 0x25133101):
    try:
        P.nazwa_pliku(zla)
    except ValueError:
        continue
    raise AssertionError("przyjety zly numer 0x%08X" % zla)

KL = "-".join(["12ab"] * 8)
prog = b"AA" + B.WZOR_KLUCZA + b"\0BB"
assert B.wstaw_klucz(prog, KL) == b"AA" + KL.encode() + b"\0BB" and B.wstaw_klucz(b"bez wzoru", None) == b"bez wzoru"
for p_, k_ in ((prog, None), (prog, "12ab"), (b"bez wzoru", KL)):
    try:
        B.wstaw_klucz(p_, k_)
    except ValueError:
        continue
    raise AssertionError("przyjety zly klucz")

orig = aplikacja(400, 0x55)
w = [0] * 23
w[1], w[2], w[6], w[7], w[8] = 1, 0x25050901, len(orig), zlib.crc32(orig), 1
w[0] = zlib.crc32(struct.pack("<22I", *w[1:]))
baza = (wpis("SD_BL.bin", b"sd" * 50) + wpis("gb983_app_main_new.bin", orig) + wpis("gb983_app_xip.bin", b"x" * 99)
        + wpis("bl_settings.bin", b"b" * 92) + wpis("app_dfu_settings.bin", struct.pack("<23I", *w)))
with tempfile.TemporaryDirectory() as t:
    B.BASE, out = os.path.join(t, "baza.bin"), os.path.join(t, "wynik.bin")
    open(B.BASE, "wb").write(baza)
    for app, ver in ((aplikacja(202, 0x66), 0x25050902), (None, 0x25050903)):
        B.build(app, ver, out)
        d = open(out, "rb").read()
        e = {x["name"]: x for x in P.parse(d)}
        s = struct.unpack_from("<23I", d, e["app_dfu_settings.bin"]["p_off"])
        a = wersja_app(d)
        assert all(zlib.crc32(d[x["p_off"]:x["p_end"]]) == x["crc"] for x in e.values())
        assert (s[2], s[6], s[7]) == (ver, len(a), zlib.crc32(a)) and s[0] == zlib.crc32(struct.pack("<22I", *s[1:]))
        assert a == orig if app is None else a[:202] == app and len(a) == 204
print("paczka: OK (numer wersji, CRC, wlasny program, powrot do oryginalu)")
