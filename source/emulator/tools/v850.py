"""Small V850ES disassembler for the audio/power controller's firmware. usage: v850.py <file> <addr:count ...> | find <hex imm ...> | ref <hex addr ...>"""
import struct as st, sys
COND = "bv bl be bnh bn br blt ble bnv bnl bne bh bp bsa bge bgt".split()
R = lambda n: {3: "sp", 4: "gp", 5: "tp", 30: "ep", 31: "lp"}.get(n, f"r{n}")
s = lambda v, n: v - (1 << n) if v >> (n - 1) & 1 else v
F1 = "mov not divh jmp satsubr satsub satadd mulh or xor and tst subr sub add cmp".split()
F2 = "mov satadd add cmp shr sar shl mulh".split()
F6 = "addi movea movhi satsubi ori xori andi mulhi".split()


def one(b, a):
    """returns (length, text, target or None)"""
    h = st.unpack_from("<H", b, a)[0]; w = st.unpack_from("<H", b, a + 2)[0] if a + 4 <= len(b) else 0
    r1, r2, op = h & 31, h >> 11, h >> 5 & 63
    if h == 0: return 2, "nop", None
    if op < 16:
        if op == 3: return (2, f"jmp [{R(r1)}]", None) if not r2 else (2, f"sld.bu/hu {(h & 15) * (2 if h & 16 else 1):#x}[ep],{R(r2)}", None)
        if op == 2 and not r2: return 2, f"switch {R(r1)}", None
        if not r2 and op in (4, 5, 6, 7): return 2, f"{('zxb', 'sxb', 'zxh', 'sxh')[op - 4]} {R(r1)}", None
        return 2, f"{F1[op]} {R(r1)},{R(r2)}", None
    if op < 24:
        if not r2 and op < 18: return 2, f"callt {h & 63}", None
        return 2, f"{F2[op - 16]} {s(r1, 5) if op not in (20, 21, 22) else r1},{R(r2)}", None
    if op < 44:
        k = h >> 7 & 15; d = h & 127
        if k == 6: return 2, f"sld.b {d:#x}[ep],{R(r2)}", None
        if k == 7: return 2, f"sst.b {R(r2)},{d:#x}[ep]", None
        if k == 8: return 2, f"sld.h {d * 2:#x}[ep],{R(r2)}", None
        if k == 9: return 2, f"sst.h {R(r2)},{d * 2:#x}[ep]", None
        return 2, (f"sst.w {R(r2)},{(d >> 1) * 4:#x}[ep]" if h & 1 else f"sld.w {(d >> 1) * 4:#x}[ep],{R(r2)}"), None
    if op < 48: t = a + s((h >> 11 << 4 | (h >> 4 & 7) << 1), 9); return 2, f"{COND[h & 15]} {t:#x}", t
    if op < 56:
        if op == 49 and not r2: v = st.unpack_from("<I", b, a + 2)[0]; return 6, f"mov {v:#x},{R(r1)}", None
        if op in (50, 51) and not r2: return 4, f"dispose {(h >> 1 & 31) * 4:#x},list{w >> 5:#x}" + (f",[{R(w & 31)}]" if w & 31 else ""), None
        return 4, f"{F6[op - 48]} {w if op in (50, 52, 53, 54) else s(w, 16):#x},{R(r1)},{R(r2)}", None
    d = s(w, 16)
    if op == 56: return 4, f"ld.b {d:#x}[{R(r1)}],{R(r2)}", None
    if op == 57: return 4, f"ld.{'w' if w & 1 else 'h'} {d & ~1:#x}[{R(r1)}],{R(r2)}", None
    if op == 58: return 4, f"st.b {R(r2)},{d:#x}[{R(r1)}]", None
    if op == 59: return 4, f"st.{'w' if w & 1 else 'h'} {R(r2)},{d & ~1:#x}[{R(r1)}]", None
    if op in (60, 61):
        if w & 1: return (4, f"ld.bu {(d & ~1) | (op & 1):#x}[{R(r1)}],{R(r2)}", None) if r2 else (4 if (w >> 0 & 31) in (1, 3) else 6 if (w & 31) in (11, 19) else 8, f"prepare list{w >> 5:#x},{(h >> 1 & 31) * 4:#x}", None)
        t = a + s((h & 63) << 16 | w, 22); return 4, (f"jarl {t:#x},{R(r2)}" if r2 else f"jr {t:#x}"), t
    if op == 62: return 4, f"{('set1', 'not1', 'clr1', 'tst1')[h >> 14]} {h >> 11 & 7},{d:#x}[{R(r1)}]", None
    if w & 1: return 4, f"ld.hu {d & ~1:#x}[{R(r1)}],{R(r2)}", None
    k = w >> 5 & 63
    if k == 0: return 4, f"setf {COND[h & 15][1:]},{R(r2)}", None
    t = {1: f"ldsr {R(r1)},sr{r2}", 2: f"stsr sr{r1},{R(r2)}", 4: f"shr {R(r1)},{R(r2)}", 5: f"sar {R(r1)},{R(r2)}", 6: f"shl {R(r1)},{R(r2)}", 7: f"{('set1', 'not1', 'clr1', 'tst1')[w & 3]} {R(r2)},[{R(r1)}]", 8: f"trap {r1}", 9: "halt", 10: "reti" if w == 0x140 else "ctret" if w == 0x144 else "dbret", 11: "ei" if h >> 15 else "di", 16: f"sasf {COND[h & 15][1:]},{R(r2)}", 17: f"mul {R(r1)},{R(r2)},{R(w >> 11)}", 20: f"divh {R(r1)},{R(r2)},{R(w >> 11)}", 22: f"div {R(r1)},{R(r2)},{R(w >> 11)}"}.get(k)
    if 18 <= k < 20: t = f"mul {s((w >> 2 & 15) << 5 | r1, 9)},{R(r2)},{R(w >> 11)}"
    if 24 <= k < 26: t = f"cmov {COND[w >> 1 & 15][1:]},{s(r1, 5) if k == 24 else R(r1)},{R(r2)},{R(w >> 11)}"
    if k == 26: t = f"{ {0: 'bsw', 2: 'bsh', 4: 'hsw'}.get(w & 6, 'bsx')} {R(r2)},{R(w >> 11)}"
    return 4, t or f"?? {h:04x} {w:04x}", None


def show(b, a, n):
    for _ in range(n):
        if a + 2 > len(b): break
        l, t, _x = one(b, a); print(f"{a:06x}  {b[a:a + l].hex():16s} {t}"); a += l


if __name__ == "__main__":
    b = open(sys.argv[1], "rb").read()
    if sys.argv[2] == "find":                                              # instructions with one of these constants, at every even address
        want = [int(x, 16) for x in sys.argv[3:]]; pat = [f"{x:#x}," for x in want] + [f"{-x:#x}," for x in want]
        for a in range(0, len(b) - 6, 2):
            if b[a:a + 2] == b"\xff\xff": continue
            t = one(b, a)[1]
            if t.split()[0] in ("addi", "movea", "xori", "andi", "ori") and any(f" {p}" in t for p in pat): print(f"{a:06x}  {t}")
    elif sys.argv[2] == "ref":
        want = {int(x, 16) for x in sys.argv[3:]}
        for a in range(0, len(b) - 6, 2):
            l, t, x = one(b, a)
            if x in want: print(f"{a:06x}  {t}")
    else:
        for q in sys.argv[2:]:
            a, _, n = q.partition(":"); print("-----", a); show(b, int(a, 16), int(n or 40))
