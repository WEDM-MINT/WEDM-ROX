#!/usr/bin/env python3
"""Generator czcionek dla ekranu ROX 11.1 (ST7735 128x160) z wlasnego kroju (G.pkl).

 Uzywa modulow z tools/nesfont w projekcie ESP32 (bez kopiowania G.pkl).
Wymaga numpy, Pillow, scipy: uruchom systemowym "python3" (venv-czcionki nie ma scipy).
Wynik: rox_fonts_data.c (jeden ciagly blok bajtow) + rox_fonts.h (offsety i rozmiary).

Format bloku (little endian, bez wskaznikow - mozna przeniesc do QSPI i czytac z dowolnego adresu):
  czcionka (wyrownana do 4 B), od jej poczatku:
    0  u8  rodzaj (0 = kafle, 1 = bitmapy)     1  u8  kafel px (0 dla bitmap)
    2  u16 size (wysokosc cyfry px)             4  u16 ascent     6 u16 descent
    8  u16 n_glyphs                             10 u16 zapas
    12 u32 off_glify   16 u32 off_kafle   20 u32 off_dane   (od poczatku czcionki)
  glif (12 B): u16 code (Unicode), u8 w, u8 h, i16 x_off, i16 y_off, u16 adv, u16 data_off
    kafle:   w,h w kaflach; data_off = offset mapy (w*h bajtow id kafla) w sekcji dane
    bitmapy: w,h w px;      data_off = offset bitmapy 2bpp w sekcji dane
  piksele 2bpp: 4 w bajcie, pierwszy w najstarszych bitach, wiersz dopelniony do bajtu;
  alfa 0..3 = 0, 1/3, 2/3, 1. Kafel 0 = pusty. x_off/y_off jak w nesfont.
"""
import os, sys, struct
NF = os.environ.get('NESFONT_TOOLS', '')   # narzedzia kroju WEDM, osobny projekt (nie sa w tym repozytorium)
sys.path.insert(0, NF)
import fontbuild as fb
from dodatki import dodaj
from export_c import pack

HERE = os.path.dirname(os.path.abspath(__file__))

# znaki z dodatki.py (polskie litery, nawiasy itd.) doklejone do tablic fontbuild
CH = dodaj({c: fb.G[k] for c, k in fb.KEY.items()})
EXTRA = [c for c in CH if c not in fb.KEY]
for i, c in enumerate(EXTRA):
    fb.KEY[c] = ('pl', i); fb.G[('pl', i)] = CH[c]
PL = 'ąćęłńóśźżĄĆĘŁŃÓŚŹŻ'
ASCII_EXTRA = '()=?;"_*<>#[]|\\'

SMALL_CHARS = fb.DIG + fb.SYM + fb.UP + fb.LO + PL + ASCII_EXTRA
BIG_CHARS = fb.DIG + fb.SYM   # cyfry + ! ' `,.: stopien % / + - x

# rozmiary kafli (px) dla czcionek kafelkowych: size = 20 * kafel
fb.TILE[40] = 2; fb.GAP[40] = 4     # odstep 24/14 kafla jak w 280 -> 4 px
fb.TILE[60] = 3; fb.GAP[60] = 5     # 36/14 ~ 5 px
fb.TILE[80] = 4; fb.GAP[80] = 7     # duze cyfry jak w liczniku ESP32 - 2 cyfry 80 px + ostatnia 40 px

def font_tiles(size):
    f = fb.build_big(size); t = f['tile']
    chars = sorted(BIG_CHARS + ' ', key=ord)
    tiles = b''.join(pack(x) for x in f['tiles'])
    maps = bytearray(); gl = []
    for ch in chars:
        if ch == ' ':
            gl.append((ord(ch), 0, 0, 0, 0, 0, 5 * t)); continue
        g = f['glyphs'][ch]; off = len(maps)
        maps += bytes(int(v) for v in g['map'].ravel())
        gl.append((ord(ch), g['cols'], g['rows'], g['x_off'], g['y_off'], g['adv'], off))
    assert len(f['tiles']) < 256 and len(maps) < 65536
    asc = max(g[2] * t + g[4] for g in gl); desc = max(-g[4] for g in gl)
    return dict(kind=0, tile=t, size=size, asc=asc, desc=desc, gl=gl, tiles=tiles, data=bytes(maps))

def font_bitmap(size, grow, gap_u=12):
    chars = SMALL_CHARS
    f = fb.build_small(size, sorted(set(chars)), grow=grow, gap_u=gap_u)
    data = bytearray(); gl = []
    for ch in sorted(set(chars) | {' '}, key=ord):
        if ch == ' ':
            gl.append((ord(ch), 0, 0, 0, 0, int(size * 0.3), 0)); continue
        g = f['glyphs'][ch]; h, w = g['bmp'].shape
        off = len(data); data += pack(g['bmp'])
        gl.append((ord(ch), w, h, g['x_off'], g['y_off'], g['adv'], off))
    assert len(data) < 65536
    asc = max(g[2] + g[4] for g in gl); desc = max(-g[4] for g in gl)
    return dict(kind=1, tile=0, size=size, asc=asc, desc=desc, gl=gl, tiles=b'', data=bytes(data))

def serialize(f):
    gtab = b''.join(struct.pack('<HBBhhHH', code, w, h, xo, yo, adv, off) for code, w, h, xo, yo, adv, off in f['gl'])
    off_g = 24; off_t = off_g + len(gtab); off_d = off_t + len(f['tiles'])
    hdr = struct.pack('<BBHHHHHIII', f['kind'], f['tile'], f['size'], f['asc'], f['desc'], len(f['gl']), 0, off_g, off_t, off_d)
    assert len(hdr) == 24
    return hdr + gtab + f['tiles'] + f['data']

FONTS = [  # (nazwa makra, czcionka)
    ('BIG60', font_tiles(60)),
    ('BIG40', font_tiles(40)),
    ('BIG80', font_tiles(80)),
    ('MID20', font_bitmap(20, 0.2, gap_u=10)),
    ('SMALL13', font_bitmap(13, 0.25, gap_u=8)),
]

blob = bytearray(); offs = {}
for name, f in FONTS:
    while len(blob) % 4: blob.append(0)
    offs[name] = len(blob); b = serialize(f); blob += b
    print(f'{name:8s} rozmiar {f["size"]:3d} px  znakow {len(f["gl"]):3d}  bajtow {len(b)}')
print('RAZEM', len(blob), 'B')

with open(os.path.join(HERE, 'rox_fonts_data.c'), 'w') as o:
    o.write('/* AUTOGENEROWANE przez gen_rox.py - nie edytowac. Format: patrz gen_rox.py / rox_fonts.h */\n')
    o.write('#include "rox_fonts.h"\n\n')
    o.write(f'const uint8_t rox_fonts_data[{len(blob)}] __attribute__((aligned(4))) = {{\n')
    for i in range(0, len(blob), 16):
        o.write('    ' + ','.join(f'0x{x:02X}' for x in blob[i:i + 16]) + ',\n')
    o.write('};\n')

with open(os.path.join(HERE, 'rox_fonts.h'), 'w') as o:
    o.write('/* AUTOGENEROWANE przez gen_rox.py. Czcionki ROX (jeden blok bajtow, bez wskaznikow). */\n')
    o.write('#ifndef ROX_FONTS_H\n#define ROX_FONTS_H\n#include <stdint.h>\n#include "rox_font.h"\n\n')
    o.write(f'#define ROX_FONTS_SIZE {len(blob)}\nextern const uint8_t rox_fonts_data[ROX_FONTS_SIZE];\n\n')
    o.write('/* Offsety czcionek w bloku. Po przeniesieniu bloku do QSPI: base = adres_qspi + offset. */\n')
    for name, f in FONTS:
        o.write(f'#define ROXF_{name}_OFF {offs[name]}   /* wysokosc cyfry {f["size"]} px */\n')
    o.write('\n/* wskaznik czcionki gdy blok jest w pamieci adresowalnej (flash lub QSPI mapowany) */\n')
    for name, f in FONTS:
        o.write(f'#define ROXF_{name}(base) ((base) + ROXF_{name}_OFF)\n')
    o.write('\n#endif\n')
