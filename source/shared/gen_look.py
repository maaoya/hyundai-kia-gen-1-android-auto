"""Makes look_data.h: the two back arrows and the "by" line as small masks (16 steps of cover), and the measured text sizes.
Windows CE cannot join Arabic letters, so that line is drawn here on the PC. usage: gen_look.py <HDR.ttf> [preview.png]"""
import subprocess, sys, tempfile
from pathlib import Path
from PIL import Image, ImageDraw
HERE = Path(__file__).resolve().parent
S = 8


def arrow():
    """Back arrow, 40 x 28 points, drawn 8 times larger."""
    im = Image.new("L", (40 * S, 28 * S)); d = ImageDraw.Draw(im); p = lambda *a: [v * S for v in a]
    d.polygon(p(0, 7.5, 14, 0, 14, 15), 255)
    d.rounded_rectangle(p(-20, 4, 39, 26.6), 11 * S, 255); d.rounded_rectangle(p(-20, 10, 33, 20.6), 5.2 * S, 0)
    d.rectangle(p(-1, 15.1, 5, 28), 0); d.rectangle(p(0, 0, 13.9, 3.9), 0); d.rectangle(p(0, 15.1, 14, 20.6), 0)
    m = Image.new("L", im.size); ImageDraw.Draw(m).polygon(p(0, 7.5, 14, 0, 14, 15), 255)
    cut = Image.new("L", im.size, 255); ImageDraw.Draw(cut).rectangle(p(0, 0, 13.9, 15.05), 0)
    im = Image.composite(im, m, cut); return im.resize((40, 28), Image.LANCZOS)


def arrow_kia():
    """The same for the Kia look: thinner, and with small corners."""
    im = Image.new("L", (40 * S, 28 * S)); d = ImageDraw.Draw(im); p = lambda *a: [round(v * S) for v in a]
    d.rounded_rectangle(p(-20, 5, 38.5, 26.5), 7 * S, 255); d.rounded_rectangle(p(-20, 10, 33, 21), 2.5 * S, 0)
    d.rectangle(p(-1, 0, 4.9, 28), 0); d.rectangle(p(0, 0, 13.9, 20.9), 0); d.polygon(p(0, 7.5, 14, 0, 14, 15), 255)
    return im.resize((40, 28), Image.LANCZOS)


def credit(font):
    """by: Claude and (name) - set by Windows itself, which joins the Arabic letters correctly."""
    out = Path(tempfile.gettempdir()) / "aa_credit.png"
    ps = r'''
param($font, $out)
Add-Type -AssemblyName System.Drawing
$pc = New-Object Drawing.Text.PrivateFontCollection; $pc.AddFontFile($font)
$latin = New-Object Drawing.Font($pc.Families[0], 208, [Drawing.FontStyle]::Regular, [Drawing.GraphicsUnit]::Pixel)
$arab = New-Object Drawing.Font('Segoe UI', 224, [Drawing.FontStyle]::Regular, [Drawing.GraphicsUnit]::Pixel)
$name = -join [char[]](0x645,0x639,0x627,0x648,0x64A,0x629,0x20,0x627,0x644,0x633,0x627,0x645,0x631,0x627,0x626,0x64A)
$b = New-Object Drawing.Bitmap 4800, 480; $g = [Drawing.Graphics]::FromImage($b); $g.Clear([Drawing.Color]::Black); $g.TextRenderingHint = 'AntiAlias'; $g.SmoothingMode = 'AntiAlias'
$t = New-Object Drawing.StringFormat([Drawing.StringFormat]::GenericTypographic); $t.FormatFlags = $t.FormatFlags -bor [Drawing.StringFormatFlags]::MeasureTrailingSpaces
$r = New-Object Drawing.StringFormat($t); $r.FormatFlags = $r.FormatFlags -bor [Drawing.StringFormatFlags]::DirectionRightToLeft
$base = 320; $w = [Drawing.Brushes]::White
function Asc($f) { $m = $f.FontFamily; $f.Size * $m.GetCellAscent($f.Style) / $m.GetEmHeight($f.Style) }
$s = 'by: Claude and '; $g.DrawString($s, $latin, $w, 16, $base - (Asc $latin), $t); $x = 16 + $g.MeasureString($s, $latin, 9999, $t).Width + 24
$n = $g.MeasureString($name, $arab, 9999, $r).Width; $g.DrawString($name, $arab, $w, $x + $n, $base - (Asc $arab), $r)
$g.Dispose(); $b.Save($out)
'''
    f = Path(tempfile.gettempdir()) / "aa_credit.ps1"; f.write_text(ps, encoding="utf-8-sig")
    subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(f), str(font), str(out)], check=True)
    im = Image.open(out).convert("L"); l, t, r, b = im.getbbox(); l, t = l // S * S, t // S * S; w, h = -(-(r - l) // S), -(-(b - t) // S)
    return im.crop((l, t, l + w * S, t + h * S)).resize((w, h), Image.LANCZOS)


def c_mask(name, im):
    w, h = im.size; px = im.load(); q = lambda x, y: min(15, round(px[x, y] / 17)) if x < w else 0
    data = [q(x, y) << 4 | q(x + 1, y) for y in range(h) for x in range(0, w, 2)]
    return f"enum {{ {name}_W = {w}, {name}_H = {h} }};\nstatic const BYTE {name}[] = {{{','.join(map(str, data))}}};\n"


a, c = arrow(), credit(Path(sys.argv[1]))
(HERE / "look_data.h").write_text("/* made by gen_look.py - do not edit */\n"
    "/* sizes and positions measured on the stock pages */\n"
    "enum { LOOK_PX_BODY = 26, LOOK_PX_TITLE = 48, LOOK_PX_SMALL = 21, LOOK_TITLE_Y = 54, LOOK_BAR_TEXT = 6, LOOK_HALF_LINE = 18 };\n"
    "#ifndef LOOK_QUALITY\n#define LOOK_QUALITY 4\n#endif\n" + c_mask("M_BACK", a) + c_mask("M_KIA", arrow_kia()) + "#ifdef LOOK_CREDIT\n" + c_mask("M_CREDIT", c) + "#endif\n")
print("arrow", a.size, "credit", c.size)
if len(sys.argv) > 2:
    p = Image.new("L", (max(c.width, 160) + 20, 200)); p.paste(c.resize((c.width, c.height)), (10, 10)); p.paste(a.resize((160, 112)), (10, 70)); p.resize((p.width * 2, p.height * 2), Image.LANCZOS).save(sys.argv[2])
