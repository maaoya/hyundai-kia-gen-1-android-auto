"""Makes what the home screen is drawn from (home.h):
  home_data.h              the letters (font Outfit, SIL Open Font License, https://github.com/Outfitio/Outfit-Fonts), the icons of the buttons and the two small logos
  Home/<car>_<light>_<colour>.png on the USB stick's folder: the finished pictures of the cars, 800x480, made elsewhere out of two 3D models (see NOTICE.txt there)
usage: gen_home.py Outfit.ttf [folder with the pictures]          picture(png) below gives the file that setup makes of one of them on the radio (for tests)"""
import math, struct, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
HERE = Path(__file__).resolve().parent; TOP = HERE.parent.parent; HOME = (TOP / "release" if (TOP / "release").is_dir() else TOP) / "CarPlay and Android Auto/USB stick/CarPlayAndroidAuto/Home"; Q = 8


def half(im):                                                                # 16 steps of cover, two points per byte
    w, h = im.size; p = im.load(); o = []
    for y in range(h):
        r = [min(15, round(p[x, y] / 17)) for x in range(w)] + [0]; o += [r[i] << 4 | r[i + 1] for i in range(0, w, 2)]
    return o


def face(path, name, px, weight, chars):
    """Letters without hints, drawn large and made smaller: left, top (from the line they stand on), width, height, way to the next one in 1/16 of a point, place of the bits."""
    f = ImageFont.truetype(path, px * Q); f.set_variation_by_axes([weight]); bits = []; g = []
    for c in chars:
        l, t, r, b = f.getbbox(c, anchor="ls")
        if r > l and b > t:
            x0, y0, x1, y1 = math.floor(l / Q), math.floor(t / Q), math.ceil(r / Q), math.ceil(b / Q); im = Image.new("L", ((x1 - x0) * Q, (y1 - y0) * Q)); ImageDraw.Draw(im).text((-x0 * Q, -y0 * Q), c, 255, f, anchor="ls"); im = im.resize((x1 - x0, y1 - y0), Image.BOX)
        else: x0 = y0 = 0; im = None
        g.append((x0, y0, im.width if im else 0, im.height if im else 0, round(f.getlength(c) / Q * 16), len(bits))); bits += half(im) if im else []
    return f"static const BYTE B_{name}[] = {{{','.join(map(str, bits))}}};\nstatic const GLYPH G_{name}[] = {{{', '.join('{%d,%d,%d,%d,%d,%d}' % x for x in g)}}};\n", len(bits)


def icon(name, r, n=34):
    k = 16; im = Image.new("L", (n * k, n * k)); d = ImageDraw.Draw(im); c = n * k / 2; u = r * k; at = lambda x, y: (c + x * u, c + y * u); ball = lambda x, y, q, v=255: d.ellipse((c + (x - q) * u, c + (y - q) * u, c + (x + q) * u, c + (y + q) * u), v)
    if name == "RADIO":
        ball(0, 0, .2); w = .16
        for q in (.54, .94):
            for s in (0, 180):
                e = math.degrees(.75); d.arc((c - (q + w / 2) * u, c - (q + w / 2) * u, c + (q + w / 2) * u, c + (q + w / 2) * u), s - e, s + e, 255, round(w * u))
                for a in (s - e, s + e): ball(q * math.cos(math.radians(a)), q * math.sin(math.radians(a)), w / 2)
    else:
        d.polygon([at(math.cos(i / 32 * math.tau) * (1 if i % 4 < 2 else .77), math.sin(i / 32 * math.tau) * (1 if i % 4 < 2 else .77)) for i in range(32)], 255); ball(0, 0, .36, 0)
    return f"static const BYTE I_{name}[] = {{{','.join(map(str, half(im.resize((n, n), Image.BOX))))}}};\n"


def picture(png):
    """Like make_picture in setup.c: 16 bytes in front, then the points as the radio's screen has them, finely mixed (look_565 in look.h)."""
    im = Image.open(png).convert("RGB"); assert im.size == (800, 480); b = im.tobytes(); d5, d6 = ((1, 5), (7, 3)), ((0, 2), (3, 1)); o = bytearray(768000); s = 0
    for y in range(480):
        for x in range(800):
            i = 3 * (800 * y + x); p, q = d5[y & 1][x & 1], d6[y & 1][x & 1]; struct.pack_into("<H", o, 2 * (800 * y + x), min(255, b[i] + p) >> 3 << 11 | min(255, b[i + 1] + q) >> 2 << 5 | min(255, b[i + 2] + p) >> 3)
    for v in struct.unpack("<192000I", o): s = ((s << 1 | s >> 31) ^ v) & 0xFFFFFFFF
    return struct.pack("<4I", 0x31434950, 480 << 16 | 800, s, 0) + bytes(o)


if __name__ == "__main__":
    from gen_logo import carplay, runs
    big = "0123456789:-"; small = "".join(map(chr, range(32, 127))) + "\u00b0"
    t = "/* made by gen_home.py - do not edit. Letters: font Outfit, SIL Open Font License 1.1. The Android Auto logo is a trademark of Google LLC, CarPlay one of Apple Inc. */\ntypedef struct { short x, y, w, h, next; int at; } GLYPH;      /* left, top, size, way to the next letter in 1/16 of a point, where its bits begin: 16 steps of cover, two points per byte */\ntypedef struct { const GLYPH *g; const BYTE *bits; int first; } LETTERS;\n"
    for name, px, weight, chars in (("CLOCK_DARK", 168, 300, big), ("CLOCK_LIGHT", 168, 400, big), ("LARGE_DARK", 72, 300, big), ("LARGE_LIGHT", 72, 400, big), ("LINE_DARK", 21, 500, small), ("LINE_LIGHT", 21, 600, small), ("NAME", 19, 450, small), ("UNDER", 14, 450, small)): a, n = face(sys.argv[1], name, px, weight, chars); t += a; print(name, n, "bytes")
    t += f"static const LETTERS CLOCK[2] = {{{{G_CLOCK_LIGHT, B_CLOCK_LIGHT, 0}}, {{G_CLOCK_DARK, B_CLOCK_DARK, 0}}}}, LARGE[2] = {{{{G_LARGE_LIGHT, B_LARGE_LIGHT, 0}}, {{G_LARGE_DARK, B_LARGE_DARK, 0}}}}, LINE[2] = {{{{G_LINE_LIGHT, B_LINE_LIGHT, 32}}, {{G_LINE_DARK, B_LINE_DARK, 32}}}};      /* [0] by day, [1] at night. CLOCK, LARGE: 0 to 9, colon, minus */\nstatic const LETTERS NAME = {{G_NAME, B_NAME, 32}}, UNDER = {{G_UNDER, B_UNDER, 32}};      /* the buttons */\nenum {{ ICON = 34 }};\n"
    for name, r in (("RADIO", 15), ("GEAR", 17)): t += icon(name, r)
    names = []
    for n, im in (("AA", Image.open(HERE / "logo.png").convert("RGBA")), ("CP", carplay())):
        w, h, c, r = runs(im, 42); names.append(f"{{{w}, {h}, C_{n}42, L_{n}42, L_{n}42 + sizeof L_{n}42}}"); t += f"static const DWORD C_{n}42[] = {{{', '.join(f'0x{x:06X}' for x in c)}}};\nstatic const BYTE L_{n}42[] = {{{','.join(map(str, r))}}};\n"; print(n, w, h, len(r), "bytes")
    (HERE / "home_data.h").write_text(t + f"static const LOGO SMALL_LOGO[2] = {{{names[0]}, {names[1]}}};\n", encoding="ascii"); total = 0
    for p in sorted(Path(sys.argv[2]).glob("*.png")) if len(sys.argv) > 2 else ():
        HOME.mkdir(parents=True, exist_ok=True); im = Image.open(p).convert("RGB").point([min(255, (v + 1) // 2 * 2) for v in range(256)] * 3); im.save(HOME / p.name, "PNG", optimize=True); total += (HOME / p.name).stat().st_size      # even values only: the screen has fewer colours than that, and the files get a third smaller
    print(total, "bytes of pictures")
