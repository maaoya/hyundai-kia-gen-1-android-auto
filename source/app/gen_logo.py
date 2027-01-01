"""Makes logo.h: the two icons of the app, each in two sizes, as runs of equal colour; points at a rim carry how much of them is covered, so they lie on any background.
Android Auto: logo.png, "Android Auto icon (2026 update).png" from Wikimedia Commons (public domain there: simple shapes), a trademark of Google LLC.
CarPlay: drawn here, no file of Apple. CarPlay is a trademark of Apple Inc.
usage: gen_logo.py [preview.png]"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw
HERE = Path(__file__).resolve().parent
LARGE, SMALL, COLOURS = 170, 108, 40


def carplay(S=1360):
    """A light tile, a dark ring that is open on the left, a green arrow for "play" in it."""
    u = S / 170; g = Image.new("RGB", (1, 170)); [g.putpixel((0, y), tuple(round(a + (b - a) * y / 169) for a, b in zip((255, 255, 255), (206, 216, 228)))) for y in range(170)]
    face = g.resize((S, S), Image.BILINEAR); d = ImageDraw.Draw(face); m = 29 * u; w = round(15 * u)
    d.arc((m, m, S - m, S - m), 215, 145, (28, 32, 40), w)
    for a in (215, 145):                                                       # round ends of the ring
        import math
        r = (S - 2 * m) / 2 - w / 2; x, y = S / 2 + r * math.cos(math.radians(a)), S / 2 + r * math.sin(math.radians(a)); d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), (28, 32, 40))
    p = [(66, 57), (66, 113), (113, 85)]; c = 7 * u; d.polygon([(x * u, y * u) for x, y in p], (38, 178, 78)); q = [(x * u, y * u) for x, y in p]
    for i in range(3): d.line((q[i], q[(i + 1) % 3]), (38, 178, 78), round(c))
    for x, y in q: d.ellipse((x - c / 2, y - c / 2, x + c / 2, y + c / 2), (38, 178, 78))
    mask = Image.new("L", (S, S)); ImageDraw.Draw(mask).rounded_rectangle((2 * u, 2 * u, S - 2 * u, S - 2 * u), 37 * u, 255); face.putalpha(mask); return face


def runs(src, size):
    """Width, height, colours, and the picture: length, colour (0 = nothing); length 0 = one point of a rim: colour, cover 1 to 255."""
    h = round(size * src.height / src.width); big = src.convert("RGBa").resize((size, h), Image.LANCZOS).convert("RGBA"); cover = big.getchannel("A"); im = big.convert("RGB")
    solid = Image.new("RGB", (size, h)); solid.paste(im, mask=cover.point(lambda v: 255 if v > 7 else 0)); q = solid.quantize(COLOURS, method=Image.Quantize.MEDIANCUT, kmeans=3, dither=Image.Dither.NONE); pal = (q.getpalette() + [0] * 768)[:3 * COLOURS]; px, cv = q.load(), cover.load(); out = []
    for y in range(h):
        row = [(0, 0) if cv[x, y] < 8 else (px[x, y] + 1, 255 if cv[x, y] > 247 else cv[x, y]) for x in range(size)]; x = 0
        while x < size:
            if 0 < row[x][1] < 255: out += [0, *row[x]]; x += 1; continue
            n = x
            while n < size and row[n] == row[x]: n += 1
            out += [n - x, row[x][0]]; x = n
    return size, h, [0] + [pal[i] << 16 | min(255, pal[i + 1] + 4) << 8 | pal[i + 2] for i in range(0, len(pal), 3)], out      # + 4: the radio's screen rounds green less than red and blue, white would look pink


if __name__ == "__main__":
    src = [carplay(), Image.open(HERE / "logo.png").convert("RGBA")]; t = "/* made by gen_logo.py - do not edit. The Android Auto logo is a trademark of Google LLC, CarPlay one of Apple Inc. */\ntypedef struct { short w, h; const DWORD *colour; const BYTE *run, *end; } LOGO;      /* run: length, colour, 0 = nothing; length 0 = one point: colour, cover */\n"; names = []
    for n, im in zip(("CP", "AA"), src):
        for s in (LARGE, SMALL):
            k = f"{n}{s}"; w, h, c, r = runs(im, s); print(k, w, "x", h, "-", len(r), "bytes"); names.append(f"{{{w}, {h}, C_{k}, L_{k}, L_{k} + sizeof L_{k}}}")
            t += f"static const DWORD C_{k}[] = {{{', '.join(f'0x{x:06X}' for x in c)}}};\nstatic const BYTE L_{k}[] = {{{','.join(map(str, r))}}};\n"
    (HERE / "logo.h").write_text(t + f"static const LOGO LOGOS[2][2] = {{{{{names[2]}, {names[3]}}}, {{{names[0]}, {names[1]}}}}};      /* [0] Android Auto, [1] CarPlay; large, small */\n")
    if len(sys.argv) > 1:
        p = Image.new("RGB", (400, 200), (24, 40, 90)); x = 15
        for im in src: s = im.convert("RGBa").resize((170, round(170 * im.height / im.width)), Image.LANCZOS).convert("RGBA"); p.paste(s, (x, 15), s); x += 195
        p.save(sys.argv[1])