#!/usr/bin/env python3
"""Podglad ekranow dodatkow: PNG x3 i plansza zbiorcza. Uzycie: python3 dod_podglad.py KATALOG_WYJSCIOWY"""
import os, subprocess, sys, tempfile
from PIL import Image
TU = os.path.dirname(os.path.abspath(__file__)); FW = os.path.dirname(TU); rd = os.path.join(FW, "rox_diag")
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp(prefix="rox_dod_"); exe = os.path.join(tmp, "x")
src = [os.path.join(rd, f + ".c") for f in "dodatki dod_moc dod_teren dod_asyst dod_ekran dod_rower funkcje staty strojenie strefy ikona ikony".split()]
subprocess.run(["gcc", "-O1", "-Wall", "-I" + FW + "/czcionki", "-I" + rd, "-o", exe, TU + "/dod_podglad.c", *src, FW + "/czcionki/rox_font.c", FW + "/czcionki/rox_fonts_data.c", "-lm"], check=True)
subprocess.run([exe, os.path.join(tmp, "p")], check=True)
obr = []
for f in sorted(f for f in os.listdir(tmp) if f.endswith(".ppm")):
    im = Image.open(os.path.join(tmp, f)).resize((384, 480), Image.NEAREST); im.save(os.path.join(out, f[2:-4] + ".png")); obr.append(im)
if obr:
    k = min(6, len(obr)); pl = Image.new("RGB", (k * 394, (len(obr) + k - 1) // k * 490), (40, 40, 40))
    for i, im in enumerate(obr): pl.paste(im, (i % k * 394, i // k * 490))
    pl.save(os.path.join(out, "plansza.png"))
print(out, len(obr), "ekranow")
