#!/usr/bin/env python3
"""melodie.py - pokaz mozliwosci glosnika ROX.
Wysyla kolejke nut poleceniem "nuty HZ,MS,GLOSNOSC" (firmware v0.19+).
Uzycie: melodie.py [nazwa ...] bez nazw = caly pokaz; lista: melodie.py lista"""
import sys, time, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rox import Rox

NAZWY = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "H"]
def hz(nuta):                     # "A5" -> 880, "C#6"; "-" = pauza
    if nuta == "-": return 0
    n, o = nuta[:-1], int(nuta[-1])
    return round(440 * 2 ** ((NAZWY.index(n) - 9) / 12 + (o - 4)))

def melodia(tekst, tempo=120, gl=100, legato=0.85, okt=0):
    """tekst: 'E5:1 E5:1 F5:1 ...' (dlugosc w cwierciach), tempo w cwierciach/min"""
    q = 60000 / tempo
    out = []
    for t in tekst.split():
        n, d = t.split(":")
        ms = int(q * float(d))
        f = hz(n)
        if f and okt: f = round(f * 2 ** okt)
        out.append((f, int(ms * legato), gl))
        out.append((0, ms - int(ms * legato), 0))
    return out

def graj(r, nuty):
    for i in range(0, len(nuty), 5):
        kaw = " ".join("%d,%d,%d" % (h, max(1, m), v) for h, m, v in nuty[i:i + 5] if m > 0)
        while True:
            wolne = int(r.cmd("nuty " + kaw)[0]) if kaw else 511
            break
        while wolne < 40:
            time.sleep(0.2); wolne = int(r.cmd("nuty")[0])
    while int(r.cmd("nuty")[0]) < 511: time.sleep(0.1)

ODA = "E5:1 E5:1 F5:1 G5:1 G5:1 F5:1 E5:1 D5:1 C5:1 C5:1 D5:1 E5:1 E5:1.5 D5:0.5 D5:2 " \
      "E5:1 E5:1 F5:1 G5:1 G5:1 F5:1 E5:1 D5:1 C5:1 C5:1 D5:1 E5:1 D5:1.5 C5:0.5 C5:2"
KOTEK = "G5:1 E5:1 E5:1 F5:1 D5:1 D5:1 C5:0.5 E5:0.5 G5:2 G5:1 E5:1 E5:1 F5:1 D5:1 D5:1 C5:0.5 E5:0.5 C5:2"
JANIE = "C5:1 D5:1 E5:1 C5:1 C5:1 D5:1 E5:1 C5:1 E5:1 F5:1 G5:2 E5:1 F5:1 G5:2 " \
        "G5:0.5 A5:0.5 G5:0.5 F5:0.5 E5:1 C5:1 G5:0.5 A5:0.5 G5:0.5 F5:0.5 E5:1 C5:1 C5:1 G4:1 C5:2 C5:1 G4:1 C5:2"
STOLAT = "G5:1 E5:0.5 G5:0.5 E5:1 G5:1 A5:0.5 G5:0.5 F5:0.5 E5:0.5 F5:2 F5:1 D5:0.5 F5:0.5 D5:1 F5:1 G5:0.5 F5:0.5 E5:0.5 D5:0.5 E5:2"

def glosy(teksty, tempo, wejscia, krok=25, legato=0.85, okt=1, gl=(100, 100)):
    """Kilka glosow na jednym piezo: co `krok` ms przelacza miedzy dzwiekami,
    ktore graja naraz - ucho sklada to w wspolbrzmienie. wejscia: opoznienie glosu w cwierciach."""
    q = 60000 / tempo
    zd = []                                    # (start_ms, koniec_ms, hz, glosnosc) dla kazdego glosu
    for g, (t, w) in enumerate(zip(teksty, wejscia)):
        p = w * q; lst = []
        for tok in t.split():
            n, d = tok.split(":"); ms = q * float(d); f = hz(n)
            if f: lst.append((p, p + ms * legato, round(f * 2 ** okt), gl[g]))
            p += ms
        zd.append(lst)
    koniec = max(l[-1][1] for l in zd)
    out = []; t = 0; i = 0
    while t < koniec:
        akt = [next(((f, v) for a, b, f, v in l if a <= t < b), None) for l in zd]
        akt = [x for x in akt if x]
        f, v = akt[i % len(akt)] if akt else (0, 0)
        if out and out[-1][0] == f and out[-1][2] == v: out[-1] = (f, out[-1][1] + krok, v)
        else: out.append((f, krok, v))
        t += krok; i += 1
    return out

def pokazy():
    P = {}
    P["skala"] = ("Skala C-dur w gore i w dol", melodia("C6:0.5 D6:0.5 E6:0.5 F6:0.5 G6:0.5 A6:0.5 H6:0.5 C7:1 H6:0.5 A6:0.5 G6:0.5 F6:0.5 E6:0.5 D6:0.5 C6:1", 160))
    P["glosnosc"] = ("Glosnosc: ten sam ton od szeptu do pelnej i z powrotem",
        [(2700, 120, v) for v in (3, 6, 10, 15, 22, 30, 40, 55, 70, 85, 100)] + [(0, 200, 0)] +
        [(2700, 120, v) for v in (100, 70, 45, 30, 20, 12, 7, 3)])
    P["zakres"] = ("Zakres tonow: od 200 Hz do 10 kHz (glissando)",
        [(round(200 * (50 ** (i / 150))), 15, 100) for i in range(151)])
    P["syrena"] = ("Syrena", [(round(1500 + 1200 * ((i % 60) / 30 if i % 60 < 30 else (60 - i % 60) / 30)), 15, 100) for i in range(240)])
    P["wibrato"] = ("Wibrato i tryl", [(round(2000 * 2 ** (0.03 * (1 if (i // 3) % 2 else -1))), 20, 90) for i in range(60)] +
        [(0, 200, 0)] + [(f, 50, 90) for f in (hz("C7"), hz("D7")) * 12])
    P["efekty"] = ("Dzwieki licznika: start, sukces, blad, uwaga (zakret), alarm",
        melodia("C6:0.5 E6:0.5 G6:0.5 C7:1", 200) + [(0, 400, 0)] +
        melodia("G6:0.5 C7:1.5", 200) + [(0, 400, 0)] +
        [(400, 250, 100), (0, 80, 0), (300, 400, 100)] + [(0, 400, 0)] +
        [(3200, 60, 100), (0, 60, 0), (3200, 60, 100)] + [(0, 400, 0)] +
        [(3000, 150, 100), (2000, 150, 100)] * 4)
    P["echo"] = ("Echo: motyw coraz ciszej", sum((melodia("G6:0.5 E6:0.5 C7:1", 200, gl=g) + [(0, 150, 0)] for g in (100, 50, 25, 12, 6)), []))
    P["oda"] = ("Oda do radosci (Beethoven)", melodia(ODA, 140, okt=1))
    P["kotek"] = ("Wlazl kotek na plotek", melodia(KOTEK, 130, okt=1))
    P["janie"] = ("Panie Janie (kanon na jeden glos)", melodia(JANIE, 150, okt=1))
    P["kanon"] = ("Panie Janie - kanon na dwa glosy (drugi wchodzi po 2 taktach)", glosy([JANIE, JANIE], 120, [0, 8], gl=(35, 30)))
    P["stolat"] = ("Sto lat", melodia(STOLAT, 110, okt=1))
    return P

if __name__ == "__main__":
    P = pokazy()
    wyb = sys.argv[1:] or list(P)
    if wyb == ["lista"]:
        for k, (o, _) in P.items(): print("%-9s %s" % (k, o))
        sys.exit()
    r = Rox()
    try:
        for k in wyb:
            o, n = P[k]
            print(time.strftime("%H:%M:%S"), "->", o, flush=True)
            graj(r, n)
            time.sleep(1.2)
    except KeyboardInterrupt:
        r.cmd("nuty stop")
    r.close()
