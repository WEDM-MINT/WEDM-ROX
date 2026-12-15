#!/usr/bin/env python3
"""Podglad ekranu listy czujnikow: buduje lista_podglad.c (ten sam kod rysowania co licznik), zapisuje PNG x3
oraz plansze zbiorcza. Uzycie: python3 lista_podglad.py KATALOG_WYJSCIOWY"""
import os, subprocess, sys, tempfile
from PIL import Image
TU = os.path.dirname(os.path.abspath(__file__)); FW = os.path.dirname(TU)
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(FW, "..", "docs")
os.makedirs(out, exist_ok=True)
tmp = tempfile.mkdtemp(prefix="rox_lista_")
exe = os.path.join(tmp, "lista_podglad")
rd = os.path.join(FW, "rox_diag")
subprocess.run(["gcc", "-O1", "-Wall", "-I" + os.path.join(FW, "czcionki"), "-I" + rd, "-include", os.path.join(rd, "testy/czujniki_testowe.h"), "-o", exe, os.path.join(TU, "lista_podglad.c"),
                os.path.join(rd, "lista_rys.c"), os.path.join(rd, "lista_czuj.c"), os.path.join(FW, "czcionki/rox_font.c"),
                os.path.join(FW, "czcionki/rox_fonts_data.c"), os.path.join(rd, "ikona.c"), os.path.join(rd, "ikony.c"), os.path.join(rd, "nav.c"), os.path.join(rd, "kolo.c")], check=True)
subprocess.run([exe, os.path.join(tmp, "p")], check=True)
pliki = sorted(f for f in os.listdir(tmp) if f.endswith(".ppm"))
obr = []
for f in pliki:
    im = Image.open(os.path.join(tmp, f)).resize((128 * 3, 160 * 3), Image.NEAREST)
    kolo = f[2:].startswith(("kolo_", "menu_"))                       # ekran Kolo osobno, nie w planszy listy
    nazwa = (f[2:-4] if kolo else "lista_" + f[2:-4]) + ".png"
    im.save(os.path.join(out, nazwa)); print(os.path.join(out, nazwa))
    if not kolo: obr.append(im)
pl = Image.new("RGB", (len(obr) * (128 * 3 + 10), 160 * 3), (40, 40, 40))
for i, im in enumerate(obr): pl.paste(im, (i * (128 * 3 + 10), 0))
pl.save(os.path.join(out, "lista_plansza.png")); print(os.path.join(out, "lista_plansza.png"))
