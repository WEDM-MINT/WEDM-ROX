#!/usr/bin/env python3
"""glos.py - mowa przez piezo licznika ROX (firmware v0.20+).
Tekst -> piper (glos polski) -> filtr pod piezo -> 8 kHz 8 bit -> polecenie "glos" przez USB.
Uzycie: glos.py "tekst" [--glos gosia|darkman|mc_speech] [--gl 100] [--plik nagranie.wav]"""
import sys, os, subprocess, zlib, argparse, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rox import Rox

PIPER = os.environ.get("PIPER", "piper")           # program piper (synteza mowy)
GLOSY = os.environ.get("PIPER_GLOSY", "piper-glosy")  # folder z glosami

def przygotuj(wav, filtr, rate=8000, wyzej=1.0):
    # piezo slabo gra ponizej ~1 kHz: wycinamy basy, podbijamy 1-4 kHz, kompresja dynamiki
    af = "highpass=f=400,lowpass=f=%d,acompressor=threshold=-24dB:ratio=6:attack=5:release=80,dynaudnorm=p=0.95" if filtr else "dynaudnorm"
    af = af.replace("%d", str(min(3800, rate // 2 - 300)) if rate < 12000 else "5000")
    if wyzej != 1.0:   # podniesienie glosu w strone rezonansu piezo (2-4 kHz), tempo bez zmian
        af = "asetrate=22050*%.3f,aresample=22050,atempo=%.3f," % (wyzej, 1 / wyzej) + af
    return subprocess.run(["ffmpeg", "-v", "error", "-i", wav, "-af", af, "-ar", str(rate), "-ac", "1",
                           "-f", "u8", "-"], check=True, capture_output=True).stdout

def wyslij(dane, gl, top=250, rate=8000):
    crc = zlib.crc32(dane) & 0xFFFFFFFF
    r = Rox()
    r.write(("glos %d %08X %d %d %d\n" % (len(dane), crc, gl, top, rate)).encode())
    ln = r.readline()
    if ln != "GOTOWY": sys.exit("BLAD: " + ln)
    r.write(dane)
    while True:
        ln = r.readline(20)
        if ln == ".": break
        print(ln)
    r.close()

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("tekst", nargs="?")
    p.add_argument("--glos", default="gosia")
    p.add_argument("--gl", type=int, default=300)
    p.add_argument("--plik")
    p.add_argument("--bez-filtra", action="store_true")
    p.add_argument("--nosna", type=int, default=32, help="kHz nosnej PWM: 64, 32, 16")
    p.add_argument("--probki", type=int, default=16000, help="probek/s: 8000 lub 16000")
    p.add_argument("--twardy", action="store_true", help="glos 1-bit: piezo tylko wl/wyl (najglosniej)")
    p.add_argument("--wyzej", type=float, default=1.5, help="podniesienie glosu, np. 1.5")
    p.add_argument("--ton", type=int, help="zamiast mowy czysty ton HZ przez 1,5 s (test)")
    a = p.parse_args()
    top = 16000 // a.nosna
    if a.ton:
        import math
        wyslij(bytes(int(128 + 127 * math.sin(2 * math.pi * a.ton * i / 8000)) for i in range(12000)), a.gl, top)
        sys.exit()
    with tempfile.TemporaryDirectory() as t:
        wav = a.plik
        if not wav:
            wav = os.path.join(t, "m.wav")
            subprocess.run([PIPER, "-m", os.path.join(GLOSY, "pl_PL-%s-medium.onnx" % a.glos), "-f", wav],
                           input=a.tekst.encode(), check=True, capture_output=True)
        d = przygotuj(wav, not a.bez_filtra, a.probki, a.wyzej)
    if a.twardy:   # obciecie do znaku sygnalu (cisza zostaje cisza, prog 6)
        d = bytes(255 if v > 134 else 0 if v < 122 else 128 for v in d)
    if len(d) > 128 * 1024: sys.exit("BLAD: za dlugie (max 128 kB)")
    wyslij(d, a.gl, top, a.probki)
