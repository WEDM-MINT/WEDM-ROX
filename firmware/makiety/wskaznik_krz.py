#!/usr/bin/env python3
"""Makieta wskaznika krzyzowki w pasku u gory.

Po co: "mapa" menu krzyzowki u gory ekranu - 5 poziomych paskow (wierszy), srodkowy = aktualny
wiersz (wyrozniony), skrajne przygaszone; kazdy pasek to prostokaciki = funkcje wiersza; pasek przesuwa sie tak,
ze wybrana funkcja stoi zawsze w tym samym miejscu (srodek). To tylko schemat do uzgodnienia, nie kod licznika.
Uzycie: wskaznik_krz.py WYJSCIE.png
"""
import sys
from PIL import Image, ImageDraw, ImageFont

W, H = 128, 160
# uklad z licznika (rox krz): nazwa wiersza, funkcje, zapamietany wybor
WIERSZE = [
    ("Prędkość", ["prędkość", "śr. prędkość", "maks. prędkość", "dystans"], 0),
    ("Czas", ["czas jazdy", "czas całkowity", "godzina"], 0),
    ("Moc", ["moc", "moc 3 s", "śr. moc", "Trening"], 1),
    ("Tętno", ["tętno", "śr. tętno"], 0),
    ("Kadencja", ["kadencja", "śr. kadencja", "maks. kadencja"], 0),
    ("Wysokość", ["wysokość", "podjazdy"], 0),
    ("Status", ["bateria", "temperatura", "GPS"], 0),
]
KROK, PW = 7, 5                   # prostokacik 5 px + 2 px odstepu
WYS = [2, 2, 3, 2, 2]             # wysokosc paskow (srodkowy wyzszy)
X0, X1 = 44, 84                   # okno wskaznika miedzy bateria a zegarem (40 px)
CX = 64                           # wybrana funkcja zawsze tu (srodek ekranu)
KOL = {  # (zwykly, wybrany) dla odleglosci od srodka 0, 1, 2
    0: ((110, 110, 110), (255, 255, 255)),
    1: ((70, 70, 70), (150, 150, 150)),
    2: ((38, 38, 38), (75, 75, 75)),
}
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FB = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def wskaznik(d, wyb, akt, sk=1, ox=0, oy=0):
    """Rysuje 5 paskow; akt = aktualny wiersz, wyb = wybor w kazdym wierszu."""
    y = 1
    for r in range(5):
        dw = r - 2
        wi = (akt + dw) % len(WIERSZE)          # wiersze w kolko (7 wierszy, widac 5)
        n = len(WIERSZE[wi][1])
        zw, wb = KOL[abs(dw)]
        for f in range(n):
            x = CX - PW // 2 + (f - wyb[wi]) * KROK   # pasek przesuniety: wybrana funkcja na srodku
            if x < X0 or x + PW > X1:
                continue
            k = wb if f == wyb[wi] else zw
            d.rectangle([ox + x * sk, oy + y * sk, ox + (x + PW) * sk - 1, oy + (y + WYS[r]) * sk - 1], fill=k)
        y += WYS[r] + 1


def ekran(wyb, akt, opis_duzy):
    im = Image.new("RGB", (W, H), "black")
    d = ImageDraw.Draw(im)
    # bateria (lewo) i zegar (prawo) jak w v0.36
    d.rectangle([2, 4, 20, 12], outline="white"); d.rectangle([21, 6, 22, 10], fill="white")
    d.rectangle([4, 6, 16, 10], fill=(0, 200, 0))
    f13 = ImageFont.truetype(F, 11)
    d.text((W - 3, 3), "07:35", font=f13, fill="white", anchor="ra")
    wskaznik(d, wyb, akt)
    d.line([0, 17, W, 17], fill=(40, 40, 40))
    # tresc ekranu (schematycznie)
    nazwa, funk, _ = WIERSZE[akt]
    d.text((4, 24), funk[wyb[akt]], font=ImageFont.truetype(F, 12), fill=(120, 120, 120))
    d.text((W - 6, 95), opis_duzy, font=ImageFont.truetype(FB, 54), fill="white", anchor="rs")
    d.text((W - 6, 140), "(treść ekranu bez zmian)", font=ImageFont.truetype(F, 9), fill=(90, 90, 90), anchor="rs")
    return im


def main(wyj):
    wyb = [w[2] for w in WIERSZE]
    klatki = []
    akt = 2
    klatki.append(("1. Start: wiersz Moc, funkcja moc 3 s", dict(wyb=list(wyb), akt=akt), "245"))
    wyb[2] = 2
    klatki.append(("2. krótko \"+\": śr. moc - pasek Moc\nprzesunął się w lewo, wybór stoi w miejscu", dict(wyb=list(wyb), akt=2), "212"))
    klatki.append(("3. krótko START: następny wiersz Tętno -\nwszystkie paski przesunęły się w górę", dict(wyb=list(wyb), akt=3), "142"))
    wyb[3] = 1
    klatki.append(("4. krótko \"+\": śr. tętno - pasek Tętno\nw lewo", dict(wyb=list(wyb), akt=3), "138"))

    S = 3                       # powiekszenie ekranu
    Z = 12                      # powiekszenie samego wskaznika
    kol_w = W * S + 40
    szer = kol_w * len(klatki) + 40
    wys = 70 + H * S + 30 + 18 * Z + 130
    out = Image.new("RGB", (szer, wys), (43, 43, 43))
    d = ImageDraw.Draw(out)
    ft = ImageFont.truetype(FB, 20); fo = ImageFont.truetype(F, 14)
    d.text((20, 18), "Wskaźnik krzyżówki w pasku u góry - makieta (ekran 128x160, powiększenie x3; niżej sam wskaźnik x12)", font=ft, fill="white")
    for i, (opis, st, duzy) in enumerate(klatki):
        x = 20 + i * kol_w
        e = ekran(st["wyb"], st["akt"], duzy).resize((W * S, H * S), Image.NEAREST)
        out.paste(e, (x, 60))
        d.rectangle([x - 1, 59, x + W * S, 60 + H * S], outline=(90, 90, 90))
        # powiekszony wskaznik z podpisami wierszy
        y0 = 60 + H * S + 30
        zx = x - (X0 - 2) * Z + 10
        d.rectangle([x, y0 - 4, x + W * S - 1, y0 + 18 * Z - 30], fill="black")
        tmp = Image.new("RGB", (W, 18), "black")
        wskaznik(ImageDraw.Draw(tmp), st["wyb"], st["akt"])
        wyc = tmp.crop((X0 - 1, 0, X1 + 1, 17)).resize(((X1 - X0 + 2) * 8, 17 * 8), Image.NEAREST)
        out.paste(wyc, (x + 6, y0))
        d.line([x + 6 + (CX - X0 + 1) * 8, y0 - 6, x + 6 + (CX - X0 + 1) * 8, y0 - 1], fill=(255, 200, 0), width=2)
        yy = y0 + 1 * 8
        for r, h in enumerate(WYS):
            wi = (st["akt"] + r - 2) % len(WIERSZE)
            kol = "white" if r == 2 else (150, 150, 150) if abs(r - 2) == 1 else (90, 90, 90)
            d.text((x + 6 + (X1 - X0 + 2) * 8 + 6, yy + h * 4), WIERSZE[wi][0], font=fo, fill=kol, anchor="lm")
            yy += (h + 1) * 8
        d.multiline_text((x, y0 + 17 * 8 + 12), opis, font=fo, fill="white", spacing=4)
    out.save(wyj)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "wskaznik_krz.png")
