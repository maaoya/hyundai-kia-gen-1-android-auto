"""Draws the emulator's icon: a car radio with a lit tuning scale and two knobs.  usage: make_icon.py [preview.png]"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
HERE = Path(__file__).resolve().parent


def draw(size):
    """Drawn 8 times larger. Small sizes get fewer and thicker lines, so that they stay clear."""
    small = size <= 32; n = size * 8; k = n / 256; p = lambda *a: [v * k for v in a]
    im = Image.new("RGBA", (n, n)); mask = Image.new("L", (n, n)); ImageDraw.Draw(mask).rounded_rectangle(p(8, 8, 248, 248), 54 * k, 255)
    back = Image.new("RGBA", (n, n)); d = ImageDraw.Draw(back)
    for y in range(n):
        t = y / n; d.line((0, y, n, y), (int(44 - 26 * t), int(58 - 32 * t), int(92 - 46 * t), 255))
    im.paste(back, (0, 0), mask); d = ImageDraw.Draw(im)
    scr = p(30, 46, 226, 164) if not small else p(26, 40, 230, 166)
    d.rounded_rectangle(scr, 18 * k, (6, 10, 22, 255))
    glow = Image.new("RGBA", (n, n)); g = ImageDraw.Draw(glow); blue, red = (96, 178, 255, 255), (255, 92, 48, 255)
    xs = range(50, 210, 13) if not small else range(54, 210, 38)
    for i, x in enumerate(xs):
        top = (94 if i % 3 else 78) if not small else 84; g.line(p(x, top, x, 132), blue, int((5 if not small else 15) * k))
    if not small: g.line(p(44, 140, 212, 140), blue, int(4 * k))
    x = 128 if small else 147; g.rounded_rectangle(p(x - (9 if small else 5), 62, x + (9 if small else 5), 146), 5 * k, red)
    halo = glow.filter(ImageFilter.GaussianBlur(9 * k)); im.alpha_composite(halo); im.alpha_composite(glow); d = ImageDraw.Draw(im)
    for cx in (68, 188):
        r = 25 if not small else 28; cy = 204; d.ellipse(p(cx - r, cy - r, cx + r, cy + r), (208, 218, 234, 255))
        if not small: d.ellipse(p(cx - r + 7, cy - r + 7, cx + r - 7, cy + r - 7), (92, 106, 134, 255)); d.line(p(cx, cy - r + 9, cx, cy - 5), (240, 245, 255, 255), int(6 * k))
    if not small:
        for i in range(3): d.rounded_rectangle(p(104 + i * 18, 196, 116 + i * 18, 212), 4 * k, (120, 136, 168, 255))
    return im.resize((size, size), Image.LANCZOS)


sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]; ims = {s: draw(s) for s in sizes}
ims[256].save(HERE / "emulator.ico", sizes=[(s, s) for s in sizes], append_images=[ims[s] for s in sizes[:-1]]); print("emulator.ico")
if len(sys.argv) > 1:
    o = Image.new("RGBA", (560, 280), (240, 240, 240, 255)); x = 10
    for s in (256, 96, 48, 32, 16): o.alpha_composite(ims[s], (x, 12)); x += s + 10
    o.save(sys.argv[1])
