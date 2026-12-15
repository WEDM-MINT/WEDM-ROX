#!/usr/bin/env python3
"""Plansze ekranow licznika do README: docs/ekrany_jazdy.png i docs/ekrany_menu.png.
Ekrany jazdy to zrzuty z licznika (rox.py zrzut) w docs/ekrany, menu rysuje lista_podglad.py tym samym kodem co licznik.
Uzycie: python3 plansza_ekranow.py"""
import os, shutil, subprocess, sys, tempfile
from PIL import Image, ImageDraw, ImageFont
TU = os.path.dirname(os.path.abspath(__file__)); DOC = os.path.join(TU, '..', '..', 'docs'); EK = os.path.join(DOC, 'ekrany')
F = lambda n: ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', n)
JAZDA = [('Prędkość', ['Prędkość', 'Śr. prędkość', 'Maks. prędkość', 'Dystans']), ('Czas', ['Czas jazdy', 'Czas całkowity', 'Godzina']),
         ('Moc', ['Moc', 'Moc 3 s', 'Śr. moc']), ('Tętno', ['Tętno', 'Śr. tętno']), ('Kadencja', ['Kadencja', 'Śr. kadencja', 'Maks. kadencja', 'Noga L / P']),
         ('Wysokość', ['Wysokość', 'Podjazdy']), ('Wykresy', ['Trening (strefy)', 'Strefy mocy', 'Strefy tętna', 'Rekordy mocy', 'Zapas sił', 'Profil wysokości', 'Prędkość 10 min']),
         ('Nawigacja', ['Satelity', 'GPS', 'Do celu', 'Dojazd o']), ('Status', ['Baterie', 'Temperatura', 'Ciśnienie'])]
JAZDA = [(n, [(o, '%d%s' % (r + 1, 'ABCDEFG'[c])) for c, o in enumerate(e)]) for r, (n, e) in enumerate(JAZDA)]
MENU = [('Menu', [('Menu - góra', 'menu_1'), ('Menu - dół', 'menu_6'), ('Zeruj moc', 'menu_zeruj'), ('Jasność', 'menu_jasnosc')]),
        ('Dźwięki', [('Dźwięki', 'menu_dzwieki_1'), ('Głośność', 'menu_dzwieki_2_glosnosc'), ('Przyciski', 'menu_dzwieki_3_rodzaj')]),
        ('Czujniki', [('Lista', 'lista_1_dodane'), ('Szukanie', 'lista_1c_szuka'), ('Szczegóły', 'lista_3_szczegoly_ble'), ('Usuwanie', 'lista_3c_usunac'), ('Zastępowanie', 'lista_3d_zastapic')]),
        ('Koło', [('Sposób', 'kolo_1_sposoby'), ('Rozmiar koła', 'kolo_2_rozmiar'), ('Rodzaj opony', 'kolo_2b_rodzaj'), ('Opona', 'kolo_3_opona')]),
        ('Koło', [('Wpisanie mm', 'kolo_4_mm'), ('Pomiar GPS', 'kolo_5_gps'), ('Wynik GPS', 'kolo_6_gps_wynik')])]
W, H, KX, KY, NR = 256, 320, 280, 372, 170


def plansza(wiersze, wynik):
    p = Image.new('RGB', (NR + max(len(e) for _, e in wiersze) * KX, 24 + len(wiersze) * KY), (236, 238, 242)); d = ImageDraw.Draw(p)
    for r, (nazwa, ek) in enumerate(wiersze):
        y = 24 + r * KY
        d.text((NR // 2, y + H // 2), nazwa, (190, 30, 30), F(26), anchor='mm')
        for c, (op, plik) in enumerate(ek):
            x = NR + c * KX
            p.paste(Image.open(os.path.join(EK, plik + '.png')).convert('RGB').resize((W, H), Image.NEAREST), (x, y))
            d.text((x + W // 2, y + H + 17), op, (30, 30, 40), F(20), anchor='mm')
    p.quantize(64, dither=Image.Dither.NONE).save(os.path.join(DOC, wynik), optimize=True); print(wynik, p.size)


tmp = tempfile.mkdtemp(prefix='rox_menu_')
subprocess.run([sys.executable, os.path.join(TU, 'lista_podglad.py'), tmp], check=True, stdout=subprocess.DEVNULL)
for _, e in MENU:
    for _, f in e: shutil.copy(os.path.join(tmp, f + '.png'), EK)
plansza(JAZDA, 'ekrany_jazdy.png'); plansza(MENU, 'ekrany_menu.png')
