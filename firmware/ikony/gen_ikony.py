#!/usr/bin/env python3
"""gen_ikony.py - ikony licznika ROX WEDM, skopiowane z licznika ESP32
(osobny projekt). Zmiany:
bez karty pamieci, flaga z odwrocona szachownica.
Generuje firmware/rox_diag/ikony.c i ikony.h: wygładzone piktogramy 2bpp (4 poziomy alfa).

Każdy piktogram rysowany jest wektorowo w powiększeniu SS razy (Pillow), zmniejszany z uśrednianiem
i kwantyzowany do 0..3. Format w C taki jak w ui.c: { szer, wys, bpp=2, dane... }, wiersze MSB-first
dopełnione do bajtu.

Użycie: python3 firmware/ikony/gen_ikony.py (z katalogu projektu; wymaga Pillow)
"""
import math
import os
from PIL import Image, ImageDraw

SS = 8                       # nadpróbkowanie
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rox_diag")


def canvas(w, h):
    im = Image.new("L", (w * SS, h * SS), 0)
    return im, ImageDraw.Draw(im)


def S(*v):
    """współrzędne w pikselach docelowych -> piksele nadpróbkowane"""
    return [x * SS for x in v]


def ring(d, cx, cy, r, t):
    d.ellipse(S(cx - r, cy - r, cx + r, cy + r), fill=255)
    d.ellipse(S(cx - r + t, cy - r + t, cx + r - t, cy + r - t), fill=0)


def thick_line(d, pts, t):
    d.line([tuple(S(*p)) for p in pts], fill=255, width=int(t * SS), joint="curve")
    for p in (pts[0], pts[-1]):                       # zaokrąglone końce
        d.ellipse(S(p[0] - t / 2, p[1] - t / 2, p[0] + t / 2, p[1] + t / 2), fill=255)


def heart(w=28, h=25):
    im, d = canvas(w, h)
    r = w / 4
    d.ellipse(S(0.5, 0.5, 0.5 + 2 * r, 0.5 + 2 * r), fill=255)
    d.ellipse(S(w - 0.5 - 2 * r, 0.5, w - 0.5, 0.5 + 2 * r), fill=255)
    d.polygon([tuple(S(1.2, r + 3)), tuple(S(w - 1.2, r + 3)), tuple(S(w / 2, h - 0.5))], fill=255)
    return im


def bolt(w=20, h=28):
    im, d = canvas(w, h)
    p = [(12.5, 0.5), (1.5, 16), (9, 16), (6.5, 27.5), (18.5, 11), (11, 11), (14.5, 0.5)]
    d.polygon([tuple(S(*q)) for q in p], fill=255)
    return im


def wheel(w=28, h=28):
    """kolo (czujnik predkosci): cienka opona, 10 lekkich szprych, duza piasta. zamiast grubego kola
    z ESP32. Na arkuszu
    bylo 32x32; tu 28, bo 32 zachodzilo na pasek baterii na ekranie Baterie (wiersz ma 29 px)."""
    im, d = canvas(w, h)
    c = w / 2
    ring(d, c, c, 13.8, 1.9)
    for i in range(10):
        a = math.radians(i * 36 + 18)
        d.line([tuple(S(c + r * math.cos(a), c + r * math.sin(a))) for r in (3.6, 12.5)], fill=255, width=int(1.05 * SS))
    ring(d, c, c, 4.2, 1.7)
    d.ellipse(S(c - 1, c - 1, c + 1, c + 1), fill=255)
    return im


def btn(w=30, h=28):
    """przycisk zdalny: przycisk wysyłający fale"""
    im, d = canvas(w, h)
    d.ellipse(S(9, 13, 21, 25), fill=255)
    d.rounded_rectangle(S(6, 21, 24, 27.5), radius=2 * SS, fill=255)
    for r, t in ((8, 2.6), (13.5, 2.6)):
        d.arc(S(15 - r, 13 - r, 15 + r, 13 + r), 215, 325, fill=255, width=int(t * SS))
    return im


def gps(w=22, h=28):
    """pinezka lokalizacji"""
    im, d = canvas(w, h)
    c, r = w / 2, w / 2 - 0.5
    d.ellipse(S(c - r, 0.5, c + r, 0.5 + 2 * r), fill=255)
    d.polygon([tuple(S(c - r * 0.86, r + 6)), tuple(S(c + r * 0.86, r + 6)), tuple(S(c, h - 0.5))], fill=255)
    d.ellipse(S(c - 4.2, r + 0.5 - 4.2, c + 4.2, r + 0.5 + 4.2), fill=0)
    return im


def sd(w=22, h=28):
    im, d = canvas(w, h)
    p = [(7, 0.5), (w - 0.5, 0.5), (w - 0.5, h - 0.5), (0.5, h - 0.5), (0.5, 7)]
    d.polygon([tuple(S(*q)) for q in p], fill=255)
    for x in (6, 10, 14, 18):                          # styki
        if x < w - 1:
            d.rectangle(S(x - 1, 3, x + 1, 9), fill=0)
    return im


def wifi(w=30, h=24):
    """lacznosc bezprzewodowa: kropka i 3 luki w rownych odstepach"""
    im, d = canvas(w, h)
    cx, cy = w / 2, h - 2.8
    for r in (21, 14.8, 8.6):
        d.arc(S(cx - r, cy - r, cx + r, cy + r), 225, 315, fill=255, width=int(2.9 * SS))
    d.ellipse(S(cx - 2.6, cy - 2.6, cx + 2.6, cy + 2.6), fill=255)
    return im


def rec(w=24):
    im, d = canvas(w, w)
    d.ellipse(S(0.5, 0.5, w - 0.5, w - 0.5), fill=255)
    return im


def rec_ring(w=24):
    im, d = canvas(w, w)
    ring(d, w / 2, w / 2, w / 2 - 0.5, 3)
    return im


def nav_arrow(w=22, h=26):
    """pozycja na mapie; zmniejszona z 36x40 do rozmiaru reszty ikon"""
    im, d = canvas(w, h)
    p = [(w / 2, 0.5), (w - 0.5, h - 0.5), (w / 2, h - 7), (0.5, h - 0.5)]
    d.polygon([tuple(S(*q)) for q in p], fill=255)
    return im


def speed(w=30, h=26):
    """prędkościomierz"""
    im, d = canvas(w, h)
    c, cy, r = w / 2, 16, 14
    d.arc(S(c - r, cy - r, c + r, cy + r), 150, 390, fill=255, width=int(3.2 * SS))
    a = math.radians(-50)
    thick_line(d, [(c, cy), (c + 10 * math.cos(a), cy + 10 * math.sin(a))], 3)
    d.ellipse(S(c - 3, cy - 3, c + 3, cy + 3), fill=255)
    return im


def road(w=28, h=28):
    """droga w perspektywie"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(*q)) for q in [(9, 0.5), (19, 0.5), (27.5, 27.5), (0.5, 27.5)]], fill=255)
    for y0, y1 in ((3, 8), (12, 17), (21, 26)):
        d.rectangle(S(13, y0, 15, y1), fill=0)
    return im


def crank(w=28, h=28):
    """korba z pedałem"""
    im, d = canvas(w, h)
    ring(d, 11, 11, 10, 3)
    d.ellipse(S(8.5, 8.5, 13.5, 13.5), fill=255)
    thick_line(d, [(11, 11), (22, 22)], 3.2)
    thick_line(d, [(17, 25.5), (26.5, 20.5)], 3.4)
    return im


def watch(w=26, h=28):
    """stoper"""
    im, d = canvas(w, h)
    c, cy, r = w / 2, 16, 11.5
    ring(d, c, cy, r, 3)
    thick_line(d, [(c, cy), (c, cy - 7)], 2.6)
    thick_line(d, [(c, cy), (c + 5, cy)], 2.6)
    thick_line(d, [(c - 4, 1.8), (c + 4, 1.8)], 3)
    return im


def zegar(w=26, h=28):
    """zegarek: jak stoper, ale bez przycisku u gory """
    im, d = canvas(w, h)
    c, cy, r = w / 2, 16, 11.5
    ring(d, c, cy, r, 3)
    thick_line(d, [(c, cy), (c, cy - 7)], 2.6)
    thick_line(d, [(c, cy), (c + 5, cy)], 2.6)
    return im


def lap(w=28, h=28):
    """flaga w szachownicę"""
    im, d = canvas(w, h)
    d.rectangle(S(3, 0.5, 5.5, 27.5), fill=255)
    for i in range(4):
        for j in range(3):
            if (i + j) % 2 == 1:     # odwrocona szachownica
                d.rectangle(S(6 + i * 5.3, 1 + j * 5.3, 11.3 + i * 5.3, 6.3 + j * 5.3), fill=255)
    return im


def mount(w=32, h=26):
    """góra: dwa szczyty - przewyższenie"""
    im, d = canvas(w, h)
    #
    # zbocza szare = 2/3 krycia (kolor z aplikacji przygaszony), sniezne czapy pelne
    d.polygon([tuple(S(*q)) for q in [(0.5, 25.5), (12, 3), (18, 13), (22, 8), (31.5, 25.5)]], fill=170)
    d.polygon([tuple(S(*q)) for q in [(12, 3), (16.2, 11.3), (13.6, 9.6), (11.2, 12), (8.4, 10.4)]], fill=255)   # snieg, wyzszy szczyt
    d.polygon([tuple(S(*q)) for q in [(22, 8), (25.2, 13.8), (23.2, 12.6), (21.4, 14), (19.4, 12.4)]], fill=255)  # snieg, nizszy szczyt
    return im


def slope(w=30, h=24):
    """nachylenie: trójkąt prostokątny"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(*q)) for q in [(0.5, 23.5), (29.5, 23.5), (29.5, 2)]], fill=255)
    d.polygon([tuple(S(*q)) for q in [(8, 20.5), (26.5, 20.5), (26.5, 8.5)]], fill=0)
    return im


def radar(w=30, h=26):
    """radar: samochód widziany z tyłu"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(*q)) for q in [(6.5, 2), (23.5, 2), (27, 11), (3, 11)]], fill=255)          # kabina
    d.polygon([tuple(S(*q)) for q in [(9, 4.6), (21, 4.6), (23.4, 9.4), (6.6, 9.4)]], fill=0)      # szyba
    d.rounded_rectangle(S(0.5, 10, 29.5, 21), radius=3 * SS, fill=255)                              # nadwozie
    d.rounded_rectangle(S(3, 13.5, 8.5, 17), radius=1.5 * SS, fill=0)                                # światła
    d.rounded_rectangle(S(21.5, 13.5, 27, 17), radius=1.5 * SS, fill=0)
    d.rounded_rectangle(S(2.5, 20, 8, 25.5), radius=1.5 * SS, fill=255)                              # koła
    d.rounded_rectangle(S(22, 20, 27.5, 25.5), radius=1.5 * SS, fill=255)
    return im


def trasa(w=28, h=28):
    """nawigacja: kreta trasa od punktu do pinezki"""
    im, d = canvas(w, h)
    d.ellipse(S(1, 21, 7, 27), fill=255)
    thick_line(d, [(4, 24), (12, 24), (16, 20), (12, 15), (8, 11), (12, 7), (17, 7)], 2.6)
    d.ellipse(S(17, 0.5, 27, 10.5), fill=255)
    d.polygon([tuple(S(17.6, 7)), tuple(S(26.4, 7)), tuple(S(22, 15))], fill=255)
    d.ellipse(S(20, 3.5, 24, 7.5), fill=0)
    return im


def kompas(w=28, h=28):
    """kompas: tarcza z igla, polnoc pelna, poludnie przygaszone"""
    im, d = canvas(w, h)
    ring(d, 14, 14, 13.5, 2.6)
    d.polygon([tuple(S(14, 4)), tuple(S(18, 14)), tuple(S(10, 14))], fill=255)
    d.polygon([tuple(S(14, 24)), tuple(S(18, 14)), tuple(S(10, 14))], fill=110)
    return im


def skok(w=28, h=28):
    """skok: rampa, plaski tor lotu z kropek i ladowisko """
    im, d = canvas(w, h)
    d.polygon([tuple(S(*p)) for p in [(0.5, 27.5), (8, 27.5), (8, 22)]], fill=255)   # rampa
    d.rectangle(S(20, 26.5, 28, 28), fill=255)                                     # ladowisko
    n = 13
    for i in range(1, n + 1):                                                      # plaska parabola, 13 drobnych kropek
        t = i / n
        x, y = 8 + 19 * t, 22 - 13 * 4 * t * (1 - t) + 4 * t
        d.ellipse(S(x - 1.0, y - 1.0, x + 1.0, y + 1.0), fill=255)
    return im


def termometr(w=20, h=28):
    """temperatura: termometr z kulka i slupkiem, kreski skali"""
    im, d = canvas(w, h)
    d.rounded_rectangle(S(5, 0.5, 13, 21), radius=4 * SS, fill=255)        # rurka (obrys)
    d.rounded_rectangle(S(7, 2.5, 11, 21), radius=2 * SS, fill=0)          # wnetrze
    d.ellipse(S(2.5, 16.5, 15.5, 27.5), fill=255)                          # kulka
    d.rectangle(S(7.6, 9, 10.4, 21), fill=255)                             # slupek
    for y in (4, 8, 12):                                                   # skala
        d.rectangle(S(15, y, 19, y + 1.4), fill=255)
    return im


def bateria(w=28, h=16):
    """poziom baterii: sam obrys z bieguna; wypelnienie (poziom) rysuje program wewnatrz
    prostokata x 3..22, y 3..12"""
    im, d = canvas(w, h)
    d.rounded_rectangle(S(0.5, 0.5, 24.5, 15.5), radius=2.5 * SS, fill=255)
    d.rounded_rectangle(S(2.3, 2.3, 22.7, 13.7), radius=1.2 * SS, fill=0)
    d.rounded_rectangle(S(25, 4.5, 27.5, 11.5), radius=1 * SS, fill=255)
    return im


BOLT_MALY = [(5.2, 0.2), (0.6, 6.8), (4.2, 6.8), (3, 11.8), (8.8, 4.6), (5.2, 4.6), (7.6, 0.2)]


def ladowanie(w=10, h=12):
    """znak ladowania: mala blyskawica do srodka ikony baterii"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(x + 0.5, y)) for x, y in BOLT_MALY], fill=255)
    return im


def ladowanie_obrys(w=10, h=12):
    """czarna obwodka pod blyskawica - zeby byla widoczna i na wypelnieniu, i na pustym wnetrzu"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(x + 0.5, y)) for x, y in BOLT_MALY], fill=255)
    from PIL import ImageFilter
    return im.filter(ImageFilter.MaxFilter(2 * SS + 1))          # obwodka ok. 1 px dookola


# --- ikony systemowe (uspienie, zapis, ustawienia, synchronizacja, blad, mikrokontroler)

def uspienie(w=28, h=28):
    """uspienie: ksiezyc i litery z"""
    im, d = canvas(w, h)
    d.ellipse(S(1, 6, 23, 28), fill=255)
    d.ellipse(S(7, 2, 29, 24), fill=0)                              # wyciecie sierpa
    for x, y, a in [(16, 3, 6), (23, 11, 4.5)]:                     # litery Z
        thick_line(d, [(x, y), (x + a, y), (x, y + a), (x + a, y + a)], 1.5)
    return im


def zapis(w=26, h=26):
    """zapis: dyskietka"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(*p)) for p in [(1, 1), (20, 1), (25, 6), (25, 25), (1, 25)]], fill=255)
    d.rectangle(S(6, 1, 18, 9), fill=0)                             # okno migawki
    d.rectangle(S(13.5, 2.6, 16.5, 7.4), fill=255)                  # migawka
    d.rectangle(S(5, 14, 21, 22.5), fill=0)                         # etykieta
    return im


def ustawienia(w=28, h=28):
    """ustawienia: kolo zebate"""
    im, d = canvas(w, h)
    c, n = 14, 8
    for i in range(n):                                              # zeby
        a = 2 * math.pi * i / n
        pts = []
        for da, r in [(-0.2, 10), (-0.15, 13.5), (0.15, 13.5), (0.2, 10)]:
            pts.append((c + r * math.cos(a + da), c + r * math.sin(a + da)))
        d.polygon([tuple(S(*p)) for p in pts], fill=255)
    d.ellipse(S(c - 10.5, c - 10.5, c + 10.5, c + 10.5), fill=255)
    d.ellipse(S(c - 4.5, c - 4.5, c + 4.5, c + 4.5), fill=0)
    return im


def synchronizacja(w=28, h=28):
    """synchronizacja: dwie strzalki po okregu"""
    im, d = canvas(w, h)
    c, r = 14, 10
    for start in (200, 20):                                         # dwa luki po ok. 130 stopni
        pts = [(c + r * math.cos(math.radians(a)), c + r * math.sin(math.radians(a))) for a in range(start, start + 131, 10)]
        thick_line(d, pts, 2.6)
        a = math.radians(start + 135)                               # grot na koncu luku
        x, y = c + r * math.cos(a), c + r * math.sin(a)
        tx, ty = -math.sin(a), math.cos(a)                          # kierunek ruchu
        nx, ny = math.cos(a), math.sin(a)
        d.polygon([tuple(S(*p)) for p in [(x + tx * 3.5, y + ty * 3.5), (x - tx * 1.5 + nx * 4, y - ty * 1.5 + ny * 4),
                                          (x - tx * 1.5 - nx * 4, y - ty * 1.5 - ny * 4)]], fill=255)
    return im


def blad(w=28, h=26):
    """blad: wykrzyknik w trojkacie (wycietym)"""
    im, d = canvas(w, h)
    d.polygon([tuple(S(*p)) for p in [(14, 0.5), (27.5, 25), (0.5, 25)]], fill=255)
    d.polygon([tuple(S(*p)) for p in [(12.2, 9), (15.8, 9), (15, 18), (13, 18)]], fill=0)
    d.ellipse(S(12.4, 19.5, 15.6, 22.7), fill=0)
    return im


def mikrokontroler(w=28, h=28):
    """mikrokontroler: uklad scalony z nozkami na czterech bokach"""
    im, d = canvas(w, h)
    d.rounded_rectangle(S(5, 5, 23, 23), radius=1.5 * SS, fill=255)
    d.rectangle(S(9, 9, 19, 19), fill=0)
    d.ellipse(S(7, 7, 9.4, 9.4), fill=0)                            # znacznik nozki 1
    for k in range(4):
        p = 8 + k * 4
        d.rectangle(S(p, 0.5, p + 1.8, 5), fill=255); d.rectangle(S(p, 23, p + 1.8, 27.5), fill=255)
        d.rectangle(S(0.5, p, 5, p + 1.8), fill=255); d.rectangle(S(23, p, 27.5, p + 1.8), fill=255)
    return im


def cisnienie(w=28, h=28):
    """cisnienie: tarcza barometru ze skala i wskazowka"""
    im, d = canvas(w, h)
    c = 14
    ring(d, c, c, 13.5, 2)
    for a in range(135, 406, 45):                                  # kreski skali na luku 270 stopni
        r = math.radians(a)
        thick_line(d, [(c + 8.5 * math.cos(r), c + 8.5 * math.sin(r)), (c + 10.8 * math.cos(r), c + 10.8 * math.sin(r))], 1.4)
    r = math.radians(300)                                          # wskazowka w prawo do gory
    tip = (c + 9 * math.cos(r), c + 9 * math.sin(r))
    nx, ny = -math.sin(r) * 1.6, math.cos(r) * 1.6
    d.polygon([tuple(S(*p)) for p in [tip, (c + nx, c + ny), (c - nx, c - ny)]], fill=255)
    d.ellipse(S(c - 2.4, c - 2.4, c + 2.4, c + 2.4), fill=255)
    return im


def przerzutka(w=28, h=30):
    """przerzutka: gladkie duze kolo z linia lancucha u gory, grube ramie od
    srodka kola do gornego kolka wozka (zaslania kolo - czarna obwodka), wozek nieco wezszy niz kolka,
    jedna linia lancucha od dolnego kolka"""
    from PIL import ImageFilter
    im, d = canvas(w, h)
    cx, cy, r = 11, 10, 8.6
    ring(d, cx, cy, r, 2)
    thick_line(d, [(cx, cy - r + 1), (w - 0.8, cy - r + 1)], 2)
    a, b, rk = (18.5, 19), (12, 26.6), 2.9
    def przod(rysuj):                                               # element z przodu: czarna obwodka + biel
        m, dm = canvas(w, h)
        rysuj(dm)
        im.paste(0, (0, 0), m.filter(ImageFilter.MaxFilter(int(1.6 * SS) | 1)))
        im.paste(255, (0, 0), m)

    def wozek(dm):
        thick_line(dm, [a, b], 5.0)
        for x, y in (a, b):
            dm.ellipse(S(x - rk, y - rk, x + rk, y + rk), fill=255)
    przod(wozek)
    d = ImageDraw.Draw(im)
    for x, y in (a, b):                                             # kolka: wyciecie z piasta
        d.ellipse(S(x - rk + 1.1, y - rk + 1.1, x + rk - 1.1, y + rk - 1.1), fill=0)
        d.ellipse(S(x - 0.9, y - 0.9, x + 0.9, y + 0.9), fill=255)
    przod(lambda dm: thick_line(dm, [(cx, cy), a], 5.4))           # gorne ramie zaslania wozek
    d = ImageDraw.Draw(im)
    d.ellipse(S(a[0] - 1.1, a[1] - 1.1, a[0] + 1.1, a[1] + 1.1), fill=0)   # sworzen na koncu ramienia (os gornego kolka)
    thick_line(d, [(b[0], b[1] + rk), (w - 0.8, b[1] + 1.4)], 2)
    return im


# --- kategorie krzyzowki bez ikon

def kalorie(w=22, h=28):
    """kalorie: plomien z jezykiem w srodku"""
    im, d = canvas(w, h)
    zew = [(11, 0.5), (14, 6), (18.5, 10), (21, 16), (20.5, 21), (17, 26), (11, 27.5), (5, 26), (1.5, 21), (1, 16),
           (3.5, 10.5), (6, 13), (7, 7)]
    d.polygon([tuple(S(*p)) for p in zew], fill=255)
    wew = [(11, 13), (14.5, 18), (15, 22), (11, 25.5), (7, 22), (7.5, 18.5), (9, 19.5)]
    d.polygon([tuple(S(*p)) for p in wew], fill=0)
    return im


def ebike(w=32, h=28):
    """e-bike: rower z blyskawica nad rama"""
    im, d = canvas(w, h)
    ring(d, 7, 21, 6, 1.6)
    ring(d, 25, 21, 6, 1.6)
    thick_line(d, [(7, 21), (13, 12), (23, 12), (25, 21)], 1.6)
    thick_line(d, [(7, 21), (15, 21), (13, 12)], 1.6)
    thick_line(d, [(15, 21), (23, 12)], 1.6)
    thick_line(d, [(23, 12), (22, 8.5), (25, 8)], 1.5)               # kierownica
    thick_line(d, [(11.5, 10), (14.5, 10)], 1.5)                    # siodelko
    d.polygon([tuple(S(*p)) for p in [(17, 0.3), (13.4, 5.6), (16, 5.6), (15, 9.8), (19.2, 4), (16.6, 4), (18.2, 0.3)]], fill=255)
    return im


def status(w=26, h=28):
    """status licznika: obudowa licznika z ekranem i znakiem "ok" na ekranie"""
    im, d = canvas(w, h)
    d.rounded_rectangle(S(1, 0.5, 25, 27.5), radius=4 * SS, fill=255)
    d.rounded_rectangle(S(4, 4, 22, 20), radius=1.2 * SS, fill=0)
    thick_line(d, [(8, 12.5), (11.5, 16), (18, 8.5)], 2.2)         # ptaszek
    for x in (8, 13, 18):                                          # przyciski pod ekranem
        d.ellipse(S(x - 1.1, 22.7, x + 1.1, 24.9), fill=0)
    return im


def pobieranie(w=26, h=28):
    """pobieranie: strzalka w dol do tacki"""
    im, d = canvas(w, h)
    d.rectangle(S(10.3, 0.5, 15.7, 12), fill=255)                                   # trzon strzalki
    d.polygon([tuple(S(*p)) for p in [(4, 10), (22, 10), (13, 19.5)]], fill=255)    # grot
    thick_line(d, [(2, 17), (2, 26), (24, 26), (24, 17)], 2.6)                      # tacka
    return im


def jasnosc(w=28, h=28):
    """jasnosc: slonce - kolo i 8 promieni"""
    im, d = canvas(w, h)
    c = 14
    d.ellipse(S(c - 6, c - 6, c + 6, c + 6), fill=255)
    for i in range(8):
        a = math.pi / 4 * i
        thick_line(d, [(c + 9 * math.cos(a), c + 9 * math.sin(a)), (c + 12.6 * math.cos(a), c + 12.6 * math.sin(a))], 2.4)
    return im


# --- swiatlo
#

def swiatlo(w=30, h=24):
    """swiatlo rowerowe: reflektor z boku i 4 promienie"""
    im, d = canvas(w, h)
    d.pieslice(S(1, 1, 23, 23), 90, 270, fill=255)
    d.rectangle(S(11.9, 1, 14.5, 23), fill=255)
    for y in (3, 9, 15, 21):
        thick_line(d, [(18.5, y - 0.5), (28, y + 0.5)], 2.4)
    return im


def zarowka(w=20, h=28):
    """zarowka / podswietlenie: pelna banka z odblaskiem; bez promieni, zeby nie mylic ze sloncem (JASNOSC)"""
    im, d = canvas(w, h)
    c = 10
    d.ellipse(S(c - 9.3, 0.5, c + 9.3, 19.1), fill=255)
    d.polygon([tuple(S(*p)) for p in [(2.3, 15), (17.7, 15), (14, 20.6), (6, 20.6)]], fill=255)
    d.rounded_rectangle(S(c - 3.6, 21.8, c + 3.6, 24), radius=0.8 * SS, fill=255)      # gwint
    d.rounded_rectangle(S(c - 2.6, 25, c + 2.6, 27.2), radius=0.8 * SS, fill=255)
    d.arc(S(c - 6.2, 3.6, c + 6.2, 16), 185, 265, fill=0, width=int(2 * SS))           # odblask
    return im


def dzwonek(w=24, h=28):
    """dzwonek: alarm, powiadomienie"""
    im, d = canvas(w, h)
    c = 12
    d.ellipse(S(c - 1.9, 0.5, c + 1.9, 4.3), fill=255)
    d.ellipse(S(c - 7, 2.8, c + 7, 16.8), fill=255)
    d.polygon([tuple(S(*p)) for p in [(c - 7, 9.8), (c + 7, 9.8), (c + 7.6, 16), (c + 10, 20.6), (c - 10, 20.6),
                                      (c - 7.6, 16)]], fill=255)
    d.rounded_rectangle(S(c - 10.6, 19, c + 10.6, 22), radius=1.4 * SS, fill=255)
    d.pieslice(S(c - 3.4, 20.4, c + 3.4, 27.2), 0, 180, fill=255)                      # serce dzwonka
    return im


def glosnik(w=30, h=26):
    """glosnik: dzwiek, glosnosc"""
    im, d = canvas(w, h)
    d.rounded_rectangle(S(0.5, 8, 8, 18), radius=1.2 * SS, fill=255)
    d.polygon([tuple(S(*p)) for p in [(6, 8.5), (14.5, 1.5), (14.5, 24.5), (6, 17.5)]], fill=255)
    for r in (7, 13):
        d.arc(S(15 - r, 13 - r, 15 + r, 13 + r), -45, 45, fill=255, width=int(2.6 * SS))
    return im


ICONS = [
    ("HEART", heart()), ("BOLT", bolt()), ("WHEEL", wheel()), ("BTN", btn()), ("GPS", gps()),
    ("WIFI", wifi()), ("REC", rec()), ("REC_RING", rec_ring()), ("NAV_ARROW", nav_arrow()),
    ("SPEED", speed()), ("ROAD", road()), ("CRANK", crank()), ("WATCH", watch()), ("LAP", lap()), ("MOUNT", mount()), ("SLOPE", slope()), ("RADAR", radar()),
    ("TRASA", trasa()), ("KOMPAS", kompas()), ("SKOK", skok()),
    ("TERMOMETR", termometr()), ("BATERIA", bateria()),
    ("LADOWANIE", ladowanie()), ("LADOWANIE_OBRYS", ladowanie_obrys()),
    ("USPIENIE", uspienie()), ("ZAPIS", zapis()), ("USTAWIENIA", ustawienia()), ("SYNCHRONIZACJA", synchronizacja()),
    ("BLAD", blad()), ("MIKROKONTROLER", mikrokontroler()),
    ("CISNIENIE", cisnienie()), ("PRZERZUTKA", przerzutka()),
    ("KALORIE", kalorie()), ("EBIKE", ebike()), ("STATUS", status()),
    ("POBIERANIE", pobieranie()), ("JASNOSC", jasnosc()),
    ("SWIATLO", swiatlo()), ("ZAROWKA", zarowka()), ("DZWONEK", dzwonek()), ("GLOSNIK", glosnik()), ("ZEGAR", zegar()),
]


def to_2bpp(im):
    w, h = im.size[0] // SS, im.size[1] // SS
    small = im.resize((w, h), Image.BOX)
    px = small.load()
    rows = []
    for y in range(h):
        row, acc, n = [], 0, 0
        for x in range(w):
            v = min(3, (px[x, y] * 3 + 127) // 255)
            acc = (acc << 2) | v
            n += 1
            if n == 4:
                row.append(acc)
                acc, n = 0, 0
        if n:
            row.append(acc << (2 * (4 - n)))
        rows.extend(row)
    return w, h, rows


def main():
    c = ["/* WYGENEROWANE przez firmware/ikony/gen_ikony.py - nie edytuj recznie. Piktogramy 2bpp {szer, wys, bpp, dane}. */",
         '#include "ikony.h"', ""]
    hdr = ["/* WYGENEROWANE przez firmware/ikony/gen_ikony.py */", "#pragma once", "#include <stdint.h>", ""]
    for name, im in ICONS:
        w, h, data = to_2bpp(im)
        c.append(f"const uint8_t ico_{name}[] = {{ {w}, {h}, 2,")
        for i in range(0, len(data), 16):
            c.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
        c.append("};")
        hdr.append(f"extern const uint8_t ico_{name}[];   /* {w}x{h} */")
    with open(os.path.join(OUT, "ikony.c"), "w") as f:
        f.write("\n".join(c) + "\n")
    with open(os.path.join(OUT, "ikony.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    print(f"zapisano {len(ICONS)} piktogramow")


if __name__ == "__main__":
    main()
