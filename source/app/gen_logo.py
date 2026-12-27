"""Makes logo.h from logo.png: the Android Auto logo for the main screen, as runs of equal colour on the page's dark background.
The logo is a trademark of Google LLC; logo.png is "Android Auto icon (2026 update).png" from Wikimedia Commons (public domain there: simple shapes).
usage: gen_logo.py [preview.png]"""
import sys
from pathlib import Path
from PIL import Image
HERE = Path(__file__).resolve().parent
SIZE, BACK, COLOURS = 170, (0, 8, 23), 48                                   # the page has this colour, give or take two steps, where the logo is

src = Image.open(HERE / "logo.png").convert("RGBA"); h = round(SIZE * src.height / src.width)
flat = Image.new("RGBA", src.size, BACK + (255,)); flat.alpha_composite(src); im = flat.convert("RGB").resize((SIZE, h), Image.LANCZOS)
cover = src.getchannel("A").resize((SIZE, h), Image.LANCZOS)
q = im.quantize(COLOURS - 1, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE); pal = q.getpalette()[:3 * (COLOURS - 1)]; px, cv = q.load(), cover.load()
runs = []                                                                   # (+ 4 below: the radio's screen rounds green less than red and blue, white would look pink)
for y in range(h):
    row = [px[x, y] + 1 if cv[x, y] > 7 else 0 for x in range(SIZE)]; x = 0      # 0 = the page shows through
    while x < SIZE:
        n = x
        while n < SIZE and row[n] == row[x]: n += 1
        runs += [n - x, row[x]]; x = n
colours = [0] + [pal[i] << 16 | min(255, pal[i + 1] + 4) << 8 | pal[i + 2] for i in range(0, len(pal), 3)]
(HERE / "logo.h").write_text("/* made by gen_logo.py - do not edit. The Android Auto logo is a trademark of Google LLC. */\n"
    f"enum {{ LOGO_W = {SIZE}, LOGO_H = {h} }};\nstatic const DWORD LOGO_COLOUR[] = {{{', '.join(f'0x{c:06X}' for c in colours)}}};\n"
    f"static const BYTE LOGO[] = {{{','.join(map(str, runs))}}};      /* length, colour; 0 = nothing */\n")
print("logo", SIZE, "x", h, "-", len(runs), "bytes")
if len(sys.argv) > 1: im.save(sys.argv[1])