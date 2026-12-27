"""Disassemble a MIPS CE program from the firmware, with names from LG's .map file.
usage: pedis.py <file.exe> <va|symbol>[:count] ...   |  pedis.py <file.exe> str <regex>   |  pedis.py <file.exe> xref <va>  |  pedis.py <file.exe> sym <regex>"""
import bisect, os, re, struct, sys
from capstone import Cs, CS_ARCH_MIPS, CS_MODE_MIPS32, CS_MODE_LITTLE_ENDIAN
path = sys.argv[1]; b = open(path, "rb").read(); pe = struct.unpack_from("<I", b, 0x3c)[0]
nsec, optsz = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]; opt = pe + 24
base = struct.unpack_from("<I", b, opt + 28)[0]; secs = []
for i in range(nsec):
    o = opt + optsz + 40 * i; nm = b[o:o + 8].rstrip(b"\0").decode(); vs, va, rs, ra = struct.unpack_from("<4I", b, o + 8); secs.append((nm, base + va, vs, ra, rs))
def rd(va, n):
    for nm, v, vs, ra, rs in secs:
        if v <= va < v + rs: return b[ra + va - v:ra + va - v + min(n, rs - (va - v))]
    return b""
imps = {}
for d in range(200):
    t = rd(base + struct.unpack_from("<I", b, opt + 104)[0] + 20 * d, 20)
    if len(t) < 20 or not any(t): break
    ilt, _, _, nm, iat = struct.unpack("<5I", t); dll = rd(base + nm, 40).split(b"\0")[0].decode(); k = 0
    while True:
        w = rd(base + (ilt or iat) + 4 * k, 4)
        if len(w) < 4 or w == b"\0\0\0\0": break
        w = struct.unpack("<I", w)[0]; imps[base + iat + 4 * k] = f"{dll}!{w & 0xffff if w >> 31 else rd(base + w + 2, 60).split(bytes(1))[0].decode()}"; k += 1
syms = {}
mp = os.path.splitext(path)[0] + ".map"
if os.path.exists(mp):
    for l in open(mp, encoding="latin-1"):
        m = re.match(r"\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{8})\s", l)
        if m: syms.setdefault(int(m[2], 16), m[1])
keys = sorted(syms)
def name(a):
    if a in imps: return imps[a]
    i = bisect.bisect_right(keys, a) - 1
    return "" if i < 0 or a - keys[i] > 0x4000 else syms[keys[i]] + (f"+{a - keys[i]:#x}" if a != keys[i] else "")
def text(v):
    r = rd(v, 160)
    if not r: return ""
    n = r.split(b"\0")[0]
    if len(n) > 3 and all(32 <= c < 127 or c in (9, 10, 13) for c in n): return repr(n.decode())
    w = r[:len(r) & ~1].decode("utf-16le", "replace").split("\0")[0]
    return "L" + repr(w) if len(w) > 1 and w.isascii() and w.isprintable() or "\r" in w[-3:] else ""
md = Cs(CS_ARCH_MIPS, CS_MODE_MIPS32 | CS_MODE_LITTLE_ENDIAN); md.skipdata = True
def show(va, n):
    hi = {}
    for i in md.disasm(rd(va, 4 * n), va):
        if i.address in syms: print(f"{syms[i.address]}:")
        op = [x.strip() for x in i.op_str.split(",")]; note = ""
        try:
            if i.mnemonic == "lui": hi[op[0]] = int(op[1], 0) << 16
            elif i.mnemonic in ("addiu", "ori") and op[1] in hi: v = (hi[op[1]] + int(op[2], 0)) & 0xffffffff; note = f"{v:#x} {text(v) or name(v)}"
            elif i.mnemonic in ("jal", "j"): note = name(int(op[0], 0))
            elif "(" in i.op_str:
                r = i.op_str.split("(")[1].rstrip(")")
                if r in hi: v = (hi[r] + int(op[1].split("(")[0] or "0", 0)) & 0xffffffff; note = f"{v:#x} {name(v)}"
        except ValueError: pass
        print(f"{i.address:08x}  {i.mnemonic:8s}{i.op_str:28s} {note}".rstrip())
def xref(t):
    for nm, v, vs, ra, rs in secs:
        if nm != ".text": continue
        w = struct.unpack_from(f"<{rs // 4}I", b, ra); hi = {}
        for k, x in enumerate(w):
            if x >> 26 == 15: hi[(x >> 16) & 31] = ((x & 0xffff) << 16, k)
            elif x >> 26 == 3 and (v & 0xf0000000 | (x & 0x3ffffff) << 2) == t: print("call at", hex(v + 4 * k), name(v + 4 * k))
            elif x >> 26 in (9, 13, 32, 33, 35, 36, 37, 40, 41, 43):
                h = hi.get((x >> 21) & 31)
                if h and k - h[1] < 60:
                    im = x & 0xffff; im = im - 65536 if im & 0x8000 and x >> 26 != 13 else im
                    if (h[0] + im) & 0xffffffff == t: print("xref at", hex(v + 4 * k), name(v + 4 * k))
if sys.argv[2] == "str":
    for nm, v, vs, ra, rs in secs:
        for m in re.finditer(rb"(?:[\x20-\x7e\r\n\t]\0){3,}|[\x20-\x7e]{5,}", b[ra:ra + rs]):
            s = m.group(); s = s.decode("utf-16le") if b"\0" in s else s.decode()
            if re.search(sys.argv[3], s): print(f"{v + m.start():08x} {s!r}")
elif sys.argv[2] == "xref": [xref(int(x, 16)) for x in sys.argv[3:]]
elif sys.argv[2] == "sym": [print(f"{a:08x} {syms[a]}") for a in keys if re.search(sys.argv[3], syms[a])]
else:
    rev = {v: k for k, v in syms.items()}
    for a in sys.argv[2:]:
        s, _, n = a.partition(":"); v = rev[s] if s in rev else int(s, 16); print("-----", s, name(v)); show(v, int(n or 60))
