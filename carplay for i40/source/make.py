"""Builds the chip check (ABERAHAM.exe) into "Chip check/USB stick".  usage: make.py [other output file]
Needs only ziglang (see source/README.txt)."""
import subprocess as sp, sys
from pathlib import Path
S = Path(__file__).resolve().parent; out = Path(sys.argv[1]) if len(sys.argv) > 1 else S.parent / "Chip check/USB stick/ABERAHAM.exe"
sp.run([sys.executable, str(S.parents[1] / "source/build.py"), str(S / "chipcheck.c"), str(out), "-Wno-unused-function"], check=True)
