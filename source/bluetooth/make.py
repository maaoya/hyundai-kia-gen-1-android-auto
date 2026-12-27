"""Builds the library (i40bt.dll) and its setup program (Setup.exe).  usage: make.py [folder for the two files]
Needs only ziglang (see source/README.txt)."""
import subprocess as sp, sys
from pathlib import Path
B = Path(__file__).resolve().parent; T = Path(sys.argv[1]) if len(sys.argv) > 1 else B
for src, out in (("bluetooth.c", "i40bt.dll"), ("setup.c", "Setup.exe")):
    sp.run([sys.executable, str(B.parent / "build.py"), str(B / src), str(T / out), "-Wno-unused-function", "-Wno-empty-body"], check=True)
