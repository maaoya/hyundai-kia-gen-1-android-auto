"""List, read, add or delete files inside an emulated drive image (FAT32 partitions made by package.c).
usage: fattool.py <img> ls <1/dir>  |  get <1/dir/file> <out>  |  put <file> <1/dir/NAME.EXT>  |  mkdir <1/dir>  |  del <1/dir/file>
The leading number is the partition. 'put' overwrites a file of the same name."""
import struct as st, sys


class Fat:
    def __init__(s, f, part):
        s.f = f; f.seek(446 + 16 * (part - 1) + 8); s.start = st.unpack("<I", f.read(4))[0]
        b = s.rd(0, 1); s.spc = b[13]; s.res = st.unpack_from("<H", b, 14)[0]; s.fsz = st.unpack_from("<I", b, 36)[0]; s.root = st.unpack_from("<I", b, 44)[0]
        s.nclus = (st.unpack_from("<I", b, 32)[0] - s.res - 2 * s.fsz) // s.spc; s.fat = bytearray(s.rd(s.res, s.fsz)); s.cb = s.spc * 512
    def rd(s, sec, n): s.f.seek((s.start + sec) * 512); return s.f.read(n * 512)
    def off(s, c): return (s.start + s.res + 2 * s.fsz + (c - 2) * s.spc) * 512
    def nx(s, c): return st.unpack_from("<I", s.fat, 4 * c)[0] & 0x0FFFFFFF
    def chain(s, c):
        r = []
        while 2 <= c < 0x0FFFFFF8: r.append(c); c = s.nx(c)
        return r
    def read(s, c):
        out = b""
        for k in s.chain(c): s.f.seek(s.off(k)); out += s.f.read(s.cb)
        return out
    def alloc(s, n):
        r = []; c = 2
        while len(r) < n:
            if s.nx(c) == 0: r.append(c)
            c += 1
            if c >= s.nclus + 2: raise SystemExit("drive full")
        for i, c in enumerate(r): st.pack_into("<I", s.fat, 4 * c, r[i + 1] if i + 1 < n else 0x0FFFFFFF)
        return r
    def save(s):
        for k in (0, 1): s.f.seek((s.start + s.res + k * s.fsz) * 512); s.f.write(s.fat)
    def write(s, cl, data):
        for i, c in enumerate(cl): s.f.seek(s.off(c)); s.f.write(data[i * s.cb:(i + 1) * s.cb].ljust(s.cb, b"\0"))
    def ents(s, d):
        b = s.read(d); lfn = {}
        for i in range(0, len(b), 32):
            e = b[i:i + 32]
            if e[0] == 0: return
            if e[0] == 0xE5: lfn = {}; continue
            if e[11] == 15: lfn[e[0] & 31] = e[1:11] + e[14:26] + e[28:32]; continue
            sn = e[:8].decode("latin1").rstrip() + ("." + e[8:11].decode("latin1").rstrip() if e[8:11].strip() else "")
            ln = b"".join(lfn[k] for k in sorted(lfn)).decode("utf-16le", "replace").split("\0")[0] if lfn else sn; lfn = {}
            if not e[11] & 8: yield ln, sn, i, e[11], (st.unpack_from("<H", e, 20)[0] << 16) | st.unpack_from("<H", e, 26)[0], st.unpack_from("<I", e, 28)[0]
    def find(s, d, name): return next((x for x in s.ents(d) if name.lower() in (x[0].lower(), x[1].lower())), None)
    def walk(s, parts):
        d = s.root
        for p in parts:
            x = s.find(d, p)
            if not x: raise SystemExit(f"no folder {p}")
            d = x[4]
        return d
    def setent(s, d, i, data): c = s.chain(d); s.f.seek(s.off(c[i // s.cb]) + i % s.cb); s.f.write(data)
    def add(s, d, name, attr, clus, size):
        b, _, e = name.rpartition(".") if "." in name else (name, "", ""); raw = s.read(d); used = {raw[k:k + 11] for k in range(0, len(raw), 32)}; out = b""
        sn = (b.ljust(8) + e.ljust(3)).encode()
        if name != name.upper() or len(b) > 8 or len(e) > 3 or not b.replace("_", "").isalnum():       # long name + short alias
            c = "".join(x for x in b.upper() if x.isalnum()); k = 1
            while (sn := (c[:6 - (k > 9)] + f"~{k}").ljust(8).encode() + e.upper()[:3].ljust(3).encode()) in used: k += 1
            cs = 0
            for x in sn: cs = (((cs & 1) << 7) + (cs >> 1) + x) & 255
            n = -(-len(name) // 13); u = (name.encode("utf-16le") + (b"\0\0" if len(name) % 13 else b"")).ljust(n * 26, b"\xff")
            for i in range(n, 0, -1): q = u[(i - 1) * 26:i * 26]; out += bytes([i | (64 if i == n else 0)]) + q[:10] + b"\x0f\0" + bytes([cs]) + q[10:22] + b"\0\0" + q[22:]
        out += sn + bytes([attr]) + bytes(8) + st.pack("<HHHHI", clus >> 16, 0, 0x5D9A, clus & 0xFFFF, size)
        i = next((k for k in range(0, len(raw), 32) if raw[k] == 0), len(raw))
        while i + len(out) + 32 > len(raw): c = s.chain(d); n = s.alloc(1); st.pack_into("<I", s.fat, 4 * c[-1], n[0]); s.write(n, b""); raw += bytes(s.cb)
        for k in range(0, len(out), 32): s.setent(d, i + k, out[k:k + 32])
    def drop(s, d, x):
        for c in s.chain(x[4]): st.pack_into("<I", s.fat, 4 * c, 0)
        s.setent(d, x[2], b"\xe5")


a = sys.argv; tgt = (a[4] if a[2] == "put" else a[3]).strip("/").split("/")
with open(a[1], "rb" if a[2] in ("ls", "get") else "r+b") as f:
    v = Fat(f, int(tgt[0])); p = tgt[1:]
    if a[2] == "ls":
        for x in v.ents(v.walk(p)): print(f"{x[5]:>10} {'<dir>' if x[3] & 16 else ''} {x[0]}")
    elif a[2] == "get":
        x = v.find(v.walk(p[:-1]), p[-1])
        if not x: raise SystemExit("no such file")
        open(a[4], "wb").write(v.read(x[4])[:x[5]] if x[5] else b"")
    else:
        d = v.walk(p[:-1]); x = v.find(d, p[-1])
        if a[2] == "mkdir":
            if not x:
                c = v.alloc(1); e = lambda n, k: n.ljust(11).encode() + b"\x10" + bytes(8) + st.pack("<HHHHI", k >> 16, 0, 0x5D9A, k & 0xFFFF, 0)
                v.write(c, e(".", c[0]) + e("..", 0 if d == v.root else d)); v.add(d, p[-1], 16, c[0], 0)
        elif a[2] == "del":
            if x: v.drop(d, x)
        elif a[2] == "put":
            data = open(a[3], "rb").read()
            if x: v.drop(d, x)
            c = v.alloc(max(1, -(-len(data) // v.cb))); v.write(c, data); v.add(d, p[-1], 32, c[0], len(data))
        v.save()
