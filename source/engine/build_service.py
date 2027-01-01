"""Builds the Maps-only engine service HyundaiDiag103.exe for the radio.  usage: build_service.py [out.exe] [-DNAME ...]"""
import subprocess as sp, sys, ziglang
from pathlib import Path
H = Path(__file__).resolve().parent; a = sys.argv[1:]; out = a.pop(0) if a and not a[0].startswith("-") else str(H / "HyundaiDiag103.exe")
sp.run([sys.executable, str(H.parent / "shared/build.py"), str(H / "service/HyundaiDiag103.c"), out, f"-I{H / 'service'}", "-isystem", str(Path(ziglang.__file__).parent / "lib/include"),
        "-fno-strict-aliasing", "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-misleading-indentation", "-Wno-missing-field-initializers", "-Wno-sign-compare", *a], check=True)
