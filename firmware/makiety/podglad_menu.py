#!/usr/bin/env python3
"""Klikany podglad menu ROX WEDM.

Okno z ekranem licznika (128x160 powiekszony x3) i 5 przyciskami. Ekran rysuje menu_podglad.c (te same czcionki
i ikony co licznik); program buduje sie sam przy starcie (gcc). Klawisze: strzalki gora/dol = +/-,
Enter = OK/START, Esc lub Backspace = BACK/STOP, m = MENU, s = menu szybkie, 1/2/3 = styl menu A/B/C.
"""
import os, subprocess, sys, tempfile, tkinter as tk
from PIL import Image, ImageTk

TU = os.path.dirname(os.path.abspath(__file__))
FW = os.path.dirname(TU)
K = 3


def zbuduj(bin_):
    zrodla = [os.path.join(TU, "menu_podglad.c"), os.path.join(FW, "czcionki/rox_font.c"),
              os.path.join(FW, "czcionki/rox_fonts_data.c"), os.path.join(FW, "rox_diag/ikona.c"), os.path.join(FW, "rox_diag/ikony.c")]
    subprocess.run(["gcc", "-O2", "-I" + os.path.join(FW, "czcionki"), "-I" + os.path.join(FW, "rox_diag"), "-o", bin_] + zrodla, check=True)


class Okno:
    def __init__(self):
        tmp = tempfile.mkdtemp(prefix="rox_menu_")
        self.bin = os.path.join(tmp, "menu_podglad")
        self.ppm = os.path.join(tmp, "klatka.ppm")
        zbuduj(self.bin)
        self.p = subprocess.Popen([self.bin, self.ppm], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.p.stdout.readline()

        self.r = tk.Tk()
        self.r.title("ROX WEDM - podgląd menu")
        self.r.configure(bg="#2b2b2b")
        g = tk.Frame(self.r, bg="#2b2b2b"); g.pack(padx=14, pady=10)

        lewa = tk.Frame(g, bg="#2b2b2b"); lewa.grid(row=0, column=0, padx=8)
        prawa = tk.Frame(g, bg="#2b2b2b"); prawa.grid(row=0, column=2, padx=8)
        obud = tk.Frame(g, bg="#111", padx=16, pady=16); obud.grid(row=0, column=1)
        self.ekran = tk.Label(obud, bg="black"); self.ekran.pack()

        def przycisk(rodzic, tekst, kl, kolor="#555"):
            b = tk.Button(rodzic, text=tekst, width=9, height=2, bg=kolor, fg="white", activebackground="#777",
                          command=lambda: self.wyslij(kl), font=("DejaVu Sans", 11, "bold"))
            b.pack(pady=10)
        przycisk(lewa, "MENU", "m")
        przycisk(lewa, "BACK\nSTOP", "b")
        przycisk(prawa, "+", "+")
        przycisk(prawa, "-", "-")
        przycisk(prawa, "OK\nSTART", "o", "#2e7d32")

        dol = tk.Frame(self.r, bg="#2b2b2b"); dol.pack(pady=(0, 6))
        tk.Button(dol, text="Menu szybkie (w jezdzie)", command=lambda: self.wyslij("q"), bg="#444", fg="white").pack(side="left", padx=6)
        self.styl = tk.StringVar(value="1")
        for w, t in (("1", "A: lista"), ("2", "B: kafelki"), ("3", "C: karuzela")):
            tk.Radiobutton(dol, text=t, value=w, variable=self.styl, command=lambda w=w: self.wyslij(w),
                           bg="#2b2b2b", fg="white", selectcolor="#444", activebackground="#2b2b2b").pack(side="left", padx=4)
        tk.Label(self.r, bg="#2b2b2b", fg="#aaa", justify="left", font=("DejaVu Sans", 10),
                 text="Klawiatura: strzałki góra/dół = + / -, Enter = OK, Esc = BACK, m = MENU, s = menu szybkie\n"
                      "Jazda: + / - zmienia ekran, OK = start treningu, BACK w treningu = Zakończ. MENU otwiera menu główne."
                 ).pack(padx=10, pady=(0, 10))

        for kl, k in (("<Up>", "+"), ("<Down>", "-"), ("<Return>", "o"), ("<Escape>", "b"), ("<BackSpace>", "b"),
                      ("m", "m"), ("s", "q"), ("1", "1"), ("2", "2"), ("3", "3")):
            self.r.bind(kl, lambda e, k=k: self.wyslij(k))
        self.odswiez()
        self.r.protocol("WM_DELETE_WINDOW", self.koniec)

    def wyslij(self, k):
        if k in "123":
            self.styl.set(k)
        self.p.stdin.write(k + "\n"); self.p.stdin.flush()
        self.p.stdout.readline()
        self.odswiez()

    def odswiez(self):
        im = Image.open(self.ppm).resize((128 * K, 160 * K), Image.NEAREST)
        self.foto = ImageTk.PhotoImage(im)
        self.ekran.configure(image=self.foto)

    def koniec(self):
        self.p.stdin.close(); self.p.wait(timeout=2)
        self.r.destroy()


if __name__ == "__main__":
    Okno().r.mainloop()
