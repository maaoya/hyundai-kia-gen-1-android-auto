"""Build a Windows CE 6 MIPS program for the GEN15 radio of Hyundai and Kia with the clang inside ziglang (no Microsoft tools).
usage: build.py <source.c> <out.exe> [-DNAME ...]
With an output name ending in .dll it makes a relocatable DLL that exports all functions named CAP_* (a CE stream driver).
clang makes an ELF linked at 0x10000 (CE always loads an EXE there); this script repacks it as a CE PE file that
imports the system calls it uses from coredll.dll by number."""
import json, struct as st, subprocess as sp, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
BASE = 0x10000
DLL = False
ORD = {k: int(v) for k, v in json.loads((HERE / "coredll.json").read_text()).items()}
CC = [sys.executable, "-m", "ziglang", "clang", "-target", "mipsel-none-elf", "-march=mips2", "-mabi=32", "-mno-abicalls",
      "-fno-pic", "-G0", "-msoft-float", "-fshort-wchar", "-ffreestanding", "-fno-stack-protector", "-fno-unwind-tables",
      "-fno-asynchronous-unwind-tables", "-fno-builtin", "-O2", "-ffunction-sections", "-fdata-sections"]
up = lambda n, a: (n + a - 1) & ~(a - 1)


def elf(path):
    b = path.read_bytes(); h = st.unpack_from("<16sHHIIIIIHHHHHH", b)
    sh = [st.unpack_from("<10I", b, h[6] + i * h[11]) for i in range(h[12])]
    cs = lambda o: b[o:b.index(b"\0", o)].decode()
    sec = {cs(sh[h[13]][4] + s[0]): s for s in sh}; sym = {}
    for s in sh:
        if s[1] == 2:
            for i in range(s[4], s[4] + s[5], 16):
                n, v, _, _, _, ndx = st.unpack_from("<IIIBBH", b, i)
                if n: sym[cs(sh[s[6]][4] + n)] = (v, ndx)
    return b, h[4], sec, sym


def relocs(b, sec, sym):
    """PE base relocations from the ELF ones that --emit-relocs kept. CE loads at 64 KB steps, so only the upper halves change."""
    lo, hi = sym["__imp_desc"][0], sym["__iat"][0]; xl, xh = sym["__exp"][0], sym["__exp_end"][0]; pages = {}
    for n, s in sec.items():
        if s[1] != 9 or n[4:] not in (".text", ".rdata", ".data"): continue
        for i in range(s[4], s[4] + s[5], 8):
            at, info = st.unpack_from("<II", b, i); t = {2: 3, 4: 5, 5: 1}.get(info & 255)      # word, jump, upper half (written as "high adjusted", the kind CE applies)
            if t is None:
                assert info & 255 in (0, 6), info & 255
                continue
            if not (t == 3 and (lo <= at < hi or xl <= at < xh)): pages.setdefault((at - BASE) >> 12, []).extend([4 << 12 | (at & 4095), 0] if t == 1 else [t << 12 | (at & 4095)])
    out = b""
    for p, l in sorted(pages.items()):
        if len(l) & 1: l.append(0)
        out += st.pack("<II", p << 12, 8 + 2 * len(l)) + st.pack(f"<{len(l)}H", *l)
    return out


def pack(path, out):
    b, entry, sec, sym = elf(path); parts = []
    for name, flags in ((".text", 0x60000020), (".rdata", 0x40000040), (".data", 0xC0000040), (".bss", 0xC0000080)):
        s = sec.get(name)
        if s and s[5]: parts.append((name, s[3] - BASE, s[5], b"" if s[1] == 8 else b[s[4]:s[4] + s[5]], flags))
    if DLL: r = relocs(b, sec, sym); rva = up(parts[-1][1] + parts[-1][2], 4096); parts.append((".reloc", rva, len(r), r, 0x42000040))
    hs = up(0x80 + 24 + 224 + 40 * len(parts), 512); off = hs; heads = b""; body = b""
    for name, va, size, raw, flags in parts:
        rs = up(len(raw), 512); heads += st.pack("<8s6I2HI", name.encode(), size, va, rs, off if rs else 0, 0, 0, 0, 0, flags)
        body += raw.ljust(rs, b"\0"); off += rs
    v = lambda n: sym[n][0] - BASE; opt = bytearray(224)
    st.pack_into("<HBB9I6H4I2H6I", opt, 0, 0x10B, 0, 1, up(len(parts[0][3]), 512), sum(up(len(p[3]), 512) for p in parts[1:]),
                 sum(p[2] for p in parts if p[4] & 0x80), entry - BASE, parts[0][1], sec[".data"][3] - BASE, BASE, 4096, 512,
                 6, 0, 0, 0, 6, 0, 0, up(parts[-1][1] + parts[-1][2], 4096), hs, 0, 9, 0, 0x10000, 0x1000, 0x100000, 0x1000, 0, 16)
    st.pack_into("<II", opt, 104, v("__imp_desc"), 40); st.pack_into("<II", opt, 192, v("__iat"), v("__iat_end") - v("__iat"))
    if DLL: st.pack_into("<II", opt, 96, v("__exp"), v("__exp_end") - v("__exp")); st.pack_into("<II", opt, 136, rva, len(r))
    dos = bytearray(0x80); dos[:2] = b"MZ"; st.pack_into("<I", dos, 0x3C, 0x80)
    head = bytes(dos) + b"PE\0\0" + st.pack("<HHIIIHH", 0x166, len(parts), 0, 0, 0, 224, 0x210E if DLL else 0x10F) + bytes(opt) + heads
    out.write_bytes(head.ljust(hs, b"\0") + body); print(out, out.stat().st_size, "bytes")


def main(src, out, extra):
    global BASE, DLL
    if out.suffix.lower() == ".dll": DLL, BASE = True, 0x10000000
    with tempfile.TemporaryDirectory() as td:
        d = Path(td); o = d / "m.o"
        more = [x for x in extra if x.endswith(".c")]; extra = [x for x in extra if x not in more]          # further source files of the same program
        cc = lambda s, t: sp.run([*CC, "-std=c11", "-Wall", "-Wextra", "-I", str(HERE), *extra, "-c", str(s), "-o", str(t)], check=True)
        cc(src, o)
        if more:
            parts = [o] + [d / f"m{i}.o" for i in range(len(more))]; o = d / "all.o"
            for s, t in zip(more, parts[1:]): cc(s, t)
            sp.run([sys.executable, "-m", "ziglang", "ld.lld", "-m", "elf32ltsmip", "-r", *map(str, parts), "-o", str(o)], check=True)
        link(o, out, d)


def link(o, out, d, prefix="CAP_"):
    need = sorted(n for n, (_, x) in elf(o)[3].items() if x == 0 and n != "__iat_end"); miss = [n for n in need if n not in ORD]
    if miss: sys.exit(f"not in coredll: {miss}")
    a = [".set noreorder", ".set noat", ".text"]
    for i, n in enumerate(need): a += [f".globl {n}", f"{n}:", f"lui $8,%hi(__iat+{4*i})", f"lw $8,%lo(__iat+{4*i})($8)", "jr $8", "nop"]
    t = [f".word {0x80000000 | ORD[n]}" for n in need] + [".word 0"]
    a += ['.section .idata,"aw",@progbits', ".balign 4", ".globl __imp_desc", "__imp_desc:", f".word __ilt-{BASE},0,0,__dll-{BASE},__iat-{BASE}", ".space 20",
          "__ilt:", *t, ".globl __iat", "__iat:", *t, ".globl __iat_end", "__iat_end:", "__dll:", '.asciz "COREDLL.dll"']
    if DLL:
        ex = sorted(n for n, (_, x) in elf(o)[3].items() if x and n.startswith(prefix) and "." not in n); nm = out.name
        a += [".balign 4", ".globl __exp, __exp_end", "__exp:", f".word 0,0,0,__en-{BASE},1,{len(ex)},{len(ex)},__ef-{BASE},__et-{BASE},__eo-{BASE}", "__ef:", *[f".word {n}-{BASE}" for n in ex],
              "__et:", *[f".word __n{i}-{BASE}" for i in range(len(ex))], "__eo:", *[f".2byte {i}" for i in range(len(ex))], "__en:", f'.asciz "{nm}"', *[f'__n{i}: .asciz "{n}"' for i, n in enumerate(ex)], "__exp_end:"]
    (d / "i.s").write_text("\n".join(a) + "\n"); sp.run([*CC, "-c", str(d / "i.s"), "-o", str(d / "i.o")], check=True)
    (d / "l.ld").write_text("ENTRY(Entry) SECTIONS { . = %d; .text : { *(.text .text.*) } . = ALIGN(4096); .rdata : { *(.rodata .rodata.*) } . = ALIGN(4096);"
                            " .data : { *(.data .data.* .sdata .sdata.*) KEEP(*(.idata)) } . = ALIGN(4096); .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) }"
                            " /DISCARD/ : { *(.MIPS.abiflags .reginfo .pdr .comment .note* .mdebug* .llvm_addrsig .eh_frame*) } }" % (BASE + 0x1000))
    sp.run([sys.executable, "-m", "ziglang", "ld.lld", "-m", "elf32ltsmip", "-static", "--gc-sections", *(["--emit-relocs"] if DLL else []), "-T", str(d / "l.ld"), str(o), str(d / "i.o"), "-o", str(d / "m.elf")], check=True)
    pack(d / "m.elf", out)


if __name__ == "__main__":
    main(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:])
