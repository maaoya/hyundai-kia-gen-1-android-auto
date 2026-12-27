"""Makes arabic_data.h: the letters of an Arabic font as small outlines, in all four joined forms, for arabic.h.
usage: gen_arabic.py <NotoSansArabic[wdth,wght].ttf> <HDR.ttf>       needs: pip install fonttools uharfbuzz
Noto Sans Arabic: https://fonts.google.com/noto/specimen/Noto+Sans+Arabic, SIL Open Font License 1.1.
HDR.ttf is the radio's own font; only the list of the characters it has is taken from it."""
import sys, unicodedata as ud
from pathlib import Path
import uharfbuzz as hb
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
EM, WEIGHT = 512, 500                                                   # units per letter height; the font goes from 100 (thin) to 900 (black)
font = hb.Font(hb.Face(Path(sys.argv[1]).read_bytes())); font.set_variations({"wght": WEIGHT, "wdth": 100}); K = EM / font.face.upem; J = "\u200d"
# letters that join only to the letter before them; all others here join on both sides
RIGHT = set(map(chr, [*range(0x622, 0x626), 0x627, 0x629, *range(0x62f, 0x633), 0x648, *range(0x671, 0x674), *range(0x688, 0x69a), 0x6c0, *range(0x6c3, 0x6cc), 0x6cd, 0x6cf, 0x6d2, 0x6d3, 0x6d5]))
LETTERS = [chr(c) for c in [*range(0x621, 0x63b), *range(0x640, 0x64b), *range(0x671, 0x674), *range(0x679, 0x6d4), 0x6d5]]
ALONE = [chr(c) for c in [0x20, 0x60c, 0x61b, 0x61f, *range(0x660, 0x66e), 0x6d4, *range(0x6f0, 0x6fa)]]
MARKS = [chr(c) for c in [*range(0x64b, 0x656), 0x670]]


class Pen(BasePen):
    """collects contours as lists of (x, y, on the curve)"""
    def __init__(s, x, y): super().__init__(None); s.c = []; s.o = (x, y)
    def add(s, p, on): s.c[-1].append(((p[0] + s.o[0]) * K, (p[1] + s.o[1]) * K, on))
    def _moveTo(s, p): s.c.append([]); s.add(p, 1)
    def _lineTo(s, p): s.add(p, 1)
    def _qCurveToOne(s, a, b): s.add(a, 0); s.add(b, 1)
    def _curveToOne(s, *a): raise SystemExit("this font has cubic curves; not expected")


def shape(t, skip=0):
    """outline and width of t; of its first characters (skip) only the effect on the others counts"""
    b = hb.Buffer(); b.add_str(t); b.direction = "rtl"; b.script = "Arab"; b.language = "ar"; b.flags = hb.BufferFlags.REMOVE_DEFAULT_IGNORABLES; hb.shape(font, b)
    x = 0; out = []
    for i, p in zip(b.glyph_infos, b.glyph_positions):
        if i.codepoint == 0: return None
        if i.cluster < skip: continue
        q = Pen(x + p.x_offset, p.y_offset); font.draw_glyph_with_pen(i.codepoint, q); out += q.c; x += p.x_advance
    return out, x * K


GL, seen, stream = [], {}, bytearray()
def glyph(t, skip=0):
    """number of the outline for this text; the same outline is kept once"""
    r = shape(t, skip)
    if r is None: return None
    cs, adv = r; b = bytearray([len(cs)]); px = py = 0; X, Y = [], []; assert len(cs) < 256
    for c in cs:
        if len(c) > 1 and c[-1] == c[0]: c = c[:-1]                      # closed anyway
        keep = []
        for i, (x, y, on) in enumerate(c):                               # a point exactly between two control points need not be written
            a, z = c[i - 1], c[(i + 1) % len(c)]
            if i and on and not a[2] and not z[2] and abs((a[0] + z[0]) / 2 - x) < 0.3 and abs((a[1] + z[1]) / 2 - y) < 0.3: continue
            keep.append((round(x), round(y), on))
        assert len(keep) < 256 and keep[0][2]
        b.append(len(keep)); b += bytes(sum(keep[i + k][2] << k for k in range(8) if i + k < len(keep)) for i in range(0, len(keep), 8))
        for x, y, on in keep:
            for d in (x - px, y - py): b += bytes([d & 255]) if -128 < d < 128 else b"\x80" + (d & 0xffff).to_bytes(2, "little")
            px, py = x, y; X.append(x); Y.append(y)
    key = bytes(b), round(adv)
    if key not in seen: seen[key] = len(GL); GL.append((len(stream), round(adv), *((min(X), max(X), min(Y), max(Y)) if X else (0, 0, 0, 0)))); stream.extend(b)
    return seen[key]


rows = []
for c in ALONE:
    g = glyph(c)
    if g is not None: rows.append((ord(c), 0, g, 0, 0, 0))
for c in LETTERS:
    if shape(c) is None: continue
    kind = 0 if c == "\u0621" else 3 if c == "\u0640" else 1 if c in RIGHT else 2     # joins: nothing, both but no letter itself, before, both
    g = glyph("\u062f" + c, 1); f = glyph(J + c) if kind else g                      # alone, but in a word: the font has another picture of one letter all by itself
    rows.append((ord(c), kind, g, f, glyph(c + J) if kind > 1 else g, glyph(J + c + J) if kind > 1 else f))
for c in MARKS:
    if shape("\u25cc" + c) is not None: rows.append((ord(c), 4, glyph(c), 0, 0, 0))
rows.sort(); lam = [(glyph("\u0644" + a), glyph(J + "\u0644" + a)) for a in "\u0622\u0623\u0625\u0627"]
known = {chr(r[0]) for r in rows}
pres = []
for c in [*range(0xfb50, 0xfbff), 0xfdf2, *range(0xfe80, 0xfefd)]:        # old texts with the joined forms as characters: back to letters
    t = ud.normalize("NFKC", chr(c))
    if t != chr(c) and 0 < len(t) <= 4 and all(x in known for x in t): pres.append((c, t))
cm = sorted(x for x in TTFont(sys.argv[2], lazy=True).getBestCmap() if x < 0x3400); keep = []
for x in cm:
    if keep and x - keep[-1][1] == 1: keep[-1][1] = x
    else: keep.append([x, x])
def plain(c):
    t = ud.normalize("NFD", chr(c))
    for n in range(len(t), 0, -1):
        u = ud.normalize("NFC", t[:n])
        if len(u) == 1 and ord(u) in cm: return ord(u)
    return 0
viet = [plain(c) for c in range(0x1e00, 0x1f00)]
def arr(name, typ, v, n=22): v = list(map(str, v)); return f"static const {typ} {name}[] = {{\n" + "".join(",".join(v[i:i + n]) + ",\n" for i in range(0, len(v), n)) + "};\n"
out = ("/* made by gen_arabic.py - do not edit.\n   The outlines are from Noto Sans Arabic, Copyright 2022 The Noto Project Authors (https://github.com/notofonts/arabic),\n"
       "   SIL Open Font License 1.1, see NotoSansArabic-OFL.txt */\n"
       f"enum {{ AR_EM = {EM} }};\n/* one outline: where it starts in AR_OUT, how far it moves on, left, right, lowest, highest */\ntypedef struct {{ WORD at; short adv, x0, x1, y0, y1; }} AR_GLYPH;\n" + f"static const AR_GLYPH AR_GL[] = {{\n" + "".join("".join("{%d,%d,%d,%d,%d,%d}," % g for g in GL[i:i + 8]) + "\n" for i in range(0, len(GL), 8)) + "};\n"
       "/* one letter: code, how it joins (0 not, 1 to the one before, 2 to both, 3 only a line, 4 a mark), its outline alone, at the end, at the start, in the middle */\n"
       "typedef struct { WORD ch, join, g[4]; } AR_LETTER;\nstatic const AR_LETTER AR_LET[] = {\n" + "".join("".join("{%d,%d,{%d,%d,%d,%d}}," % r for r in rows[i:i + 8]) + "\n" for i in range(0, len(rows), 8)) + "};\n"
       "/* lam with alef (622, 623, 625, 627): one outline, alone and at the end */\nstatic const WORD AR_LAM[4][2] = {" + ",".join("{%d,%d}" % x for x in lam) + "};\n"
       "/* joined forms as characters -> letters */\nstatic const struct { WORD ch, to[4]; } AR_PRES[] = {\n" + "".join("".join("{%d,{%s}}," % (c, ",".join(str(ord(x)) for x in t)) for c, t in pres[i:i + 10]) + "\n" for i in range(0, len(pres), 10)) + "};\n"
       "/* characters below 3400 that the radio's own font has */\n" + arr("AR_HDR", "WORD", [x for r in keep for x in r]) + "/* 1E00 to 1EFF (Vietnamese and others): the nearest letter it has */\n" + arr("AR_1E", "WORD", viet) + arr("AR_OUT", "BYTE", stream, 40))
Path(__file__).with_name("arabic_data.h").write_text(out, encoding="ascii", newline="\n")
print(len(GL), "outlines", len(stream), "bytes,", len(rows), "characters,", len(pres), "joined forms,", len(keep), "ranges")
