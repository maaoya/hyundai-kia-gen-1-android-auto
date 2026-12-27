"""Builds the app (Herbert.exe) and its setup program (Setup.exe).  usage: make.py [options for Herbert.exe, such as -DALWAYSLOG]
Needs thirdparty/ as described in source/README.txt."""
import os, subprocess as sp, sys, ziglang
from pathlib import Path
A = Path(__file__).resolve().parent; M = Path(os.environ.get("THIRDPARTY") or A.parents[1] / "thirdparty") / "Hyundai-Gen15-AA-Mod-0.7.1/radio"
b = [sys.executable, str(A.parent / "build.py")]; inc = str(Path(ziglang.__file__).parent / "lib/include")
sp.run([*b, str(A / "i40aa.c"), str(A / "Herbert.exe"), *sys.argv[1:]], check=True)
sp.run([*b, str(A / "setup.c"), str(A / "Setup.exe"), str(A / "setup_ui.c"), "-isystem", inc, f"-I{M / 'launcher'}", f"-I{M / 'player/src'}", "-Wno-everything"], check=True)
