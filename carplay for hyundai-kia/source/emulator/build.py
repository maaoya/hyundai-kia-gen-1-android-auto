"""Builds a developer's emulator with the stand-in for the Apple chip (authchip.h).  usage: build.py <out.exe>
The emulator of this repository (source/emulator) stays as it is: a copy gets three more lines."""
import shutil, subprocess as sp, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent; E = H.parents[2] / "source/emulator"; out = Path(sys.argv[1]).resolve()
def add(s, at, more, after=True):
    assert s.count(at) == 1, at
    return s.replace(at, at + more if after else more + at)
with tempfile.TemporaryDirectory() as td:
    d = Path(td) / "emulator"; shutil.copytree(E, d, ignore=shutil.ignore_patterns("phone", "tools", "__pycache__"))
    for n in ("authchip.h", "authchip_data.h"): shutil.copy(H / n, d / n)
    s = (d / "gen15emu.c").read_text(encoding="utf-8")
    s = add(s, '#include "bt.h"\n', '#include "authchip.h"\n')
    s = add(s, "    if (a == 0x10200000) return (v & ~(1u << 24))", "    if (blk == 0x10200000) v = ac_read(off, v);\n", after=False)     # the pins, before the emulator answers for the key controller
    s = add(s, "    else if (blk == 0x10200000) {\n        int b = (off >> 2) & 3;\n", "        ac_write(off, v);\n")
    (d / "gen15emu.c").write_text(s, encoding="utf-8")
    sp.run([sys.executable, "-m", "ziglang", "cc", "-target", "x86_64-windows-gnu", "-O3", "-mcpu=x86_64_v2", "-fno-strict-aliasing", "-fno-sanitize=undefined", "-w", "-o", str(out),
            *(str(d / n) for n in ("gen15emu.c", "win.c", "phone.c", "home.c", "package.c")), *("-l" + n for n in "user32 gdi32 winmm ws2_32 comdlg32 shell32 ole32".split())], check=True)
print(out, out.stat().st_size, "bytes")
