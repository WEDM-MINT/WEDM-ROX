#!/bin/bash
#  buduje test na PC, rysuje ekrany ROX i zapisuje PNG (1:1 i x3) do tego folderu.
cd "$(dirname "$0")" || exit 1
gcc -O2 -Wall -Wextra -o /tmp/test_podglad_rox test_podglad.c rox_font.c rox_fonts_data.c || exit 1
/tmp/test_podglad_rox || exit 1
python3 - <<'PY'
from PIL import Image
names = ['stary', '40', '60', 'znaki']
ims = {}
for n in names:
    im = Image.open(f'podglad_{n}.ppm').convert('RGB'); ims[n] = im
    im.save(f'podglad_{n}.png')
    im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(f'podglad_{n}_x3.png')
row = ['stary', '40', '60']
sheet = Image.new('RGB', (128 * 3 * 3 + 40, 160 * 3), (60, 60, 60))
for i, n in enumerate(row):
    sheet.paste(ims[n].resize((384, 480), Image.NEAREST), (i * (384 + 20), 0))
sheet.save('podglad_porownanie_x3.png')
PY
rm -f podglad_*.ppm
