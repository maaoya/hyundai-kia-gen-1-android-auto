"""Compare all files on two emulated drives, byte for byte. usage: fatcmp.py <original.img> <other.img>
The four partitions are compared at the same time, each in its own process."""
import sys
from pathlib import Path
from concurrent.futures import ProcessPoolExecutor
src = (Path(__file__).resolve().parent / "fattool.py").read_text(); exec(src[:src.index("a = sys.argv; tgt")])


class Fast(Fat):
    def read(s, c):         # same bytes as Fat.read, but neighbouring clusters are read in one go
        ch = s.chain(c); out = []; i = 0
        while i < len(ch):
            j = i + 1
            while j < len(ch) and ch[j] == ch[j - 1] + 1: j += 1
            s.f.seek(s.off(ch[i])); out.append(s.f.read((j - i) * s.cb)); i = j
        return b"".join(out)


def tree(v, d, p, out):
    for x in v.ents(d):
        if x[0] in (".", ".."): continue
        if x[3] & 16: out[p + x[0] + "/"] = None; tree(v, x[4], p + x[0] + "/", out)
        else: out[p + x[0]] = (x[4], x[5])


def part(job):
    pa, pb, n = job
    with open(pa, "rb") as A, open(pb, "rb") as B:
        a, b = Fast(A, n), Fast(B, n); ta, tb = {}, {}; tree(a, a.root, "", ta); tree(b, b.root, "", tb); same = 0; ch = []
        for k, v in ta.items():
            if v is None: continue
            w = tb.get(k)
            if w and w[1] == v[1] and (v[1] == 0 or a.read(v[0])[:v[1]] == b.read(w[0])[:w[1]]): same += 1
            else: ch.append(k + (" MISSING" if w is None else " CHANGED"))
        new = [k for k in tb if k not in ta]
    return "\n".join([f"drive {n}: {same} original files identical, {len(ch)} changed or missing, {len(new)} added"] + ["    " + c for c in ch[:15]] + ["    + " + c for c in new[:40]])


if __name__ == "__main__":
    with ProcessPoolExecutor(4) as ex:
        for r in ex.map(part, [(sys.argv[1], sys.argv[2], n) for n in (1, 2, 3, 4)]): print(r, flush=True)
