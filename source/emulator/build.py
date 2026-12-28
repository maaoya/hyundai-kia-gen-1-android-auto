"""Builds the emulator.  usage: build.py [out.exe]      Needs only: pip install ziglang"""
import subprocess as sp, sys, tempfile
from pathlib import Path
H = Path(__file__).resolve().parent
out = Path(sys.argv[1] if len(sys.argv) > 1 else H.parents[1] / "release" / "Emulator" / "GEN15 Radio Emulator.exe").resolve()
zig = [sys.executable, "-m", "ziglang"]
with tempfile.TemporaryDirectory() as td:
    res = Path(td) / "emulator.res"; sp.run([*zig, "rc", "/:auto-includes", "none", "--", "emulator.rc", str(res)], cwd=H, check=True)
    exe = Path(td) / "out.exe"
    sp.run([*zig, "cc", "-target", "x86_64-windows-gnu", "-O3", "-mcpu=x86_64_v2", "-fno-strict-aliasing", "-fno-sanitize=undefined", "-s", "-w", "-Wl,--subsystem,windows", "-o", str(exe),
            *(str(H / n) for n in ("gen15emu.c", "win.c", "phone.c", "home.c", "package.c")), str(res),
            *("-l" + n for n in "user32 gdi32 winmm ws2_32 comdlg32 shell32 ole32".split())], check=True)
    out.parent.mkdir(parents=True, exist_ok=True); out.write_bytes(exe.read_bytes())
print(out, out.stat().st_size, "bytes")
