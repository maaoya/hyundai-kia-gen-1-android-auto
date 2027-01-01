r"""Builds the app (Herbert.exe) and its setup program, and puts them and the CarPlay engine on the USB stick's folder.  usage: make.py [app] [options for Herbert.exe]      app: leave the CarPlay engine as it is there
With -DALWAYSLOG the app writes what happens with buttons and sound into HKAA\LOG.TXT (at most twice 600 KB), and "Save log" in the setup brings it.
The Android Auto engine in that folder comes ready from the Android Auto project for the same radio. Needs in thirdparty/ (see ../make.py), or in the folder named in THIRDPARTY_AA:
  Hyundai-Gen15-AA-Mod-0.7.1    https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod, tag 0.7.1 (setup.c uses its installer code)"""
import os, shutil, subprocess as sp, sys, ziglang
from pathlib import Path
A = Path(__file__).resolve().parent; S = A.parent; C = S / "carplay" if (S / "carplay").is_dir() else S; REL = S.parent / "release"; M = Path(os.environ.get("THIRDPARTY_AA") or os.environ.get("THIRDPARTY") or S.parent / "thirdparty") / "Hyundai-Gen15-AA-Mod-0.7.1/radio"; STICK = (REL if REL.is_dir() else S.parent) / "CarPlay and Android Auto" / ("USB stick DEBUG" if REL.is_dir() and "-DALWAYSLOG" in sys.argv else "USB stick"); F = STICK / "CarPlayAndroidAuto"
b = [sys.executable, str(S / "shared/build.py")]; inc = str(Path(ziglang.__file__).parent / "lib/include"); (F / "Hyundai147").mkdir(parents=True, exist_ok=True)
sp.run([*b, str(A / "hkaa.c"), str(F / "Herbert.exe"), "-Wno-empty-body", "-Wno-unused-function", f"-I{C}", *[a for a in sys.argv[1:] if a != "app"]], check=True)
sp.run([*b, str(A / "navi.c"), str(F / "Hyundai147/HKNavi.exe")], check=True)
sp.run([*b, str(A / "first.c"), str(F / "HKFirst.exe")], check=True)
sp.run([*b, str(A / "setup.c"), str(F / "Setup.exe"), str(A / "setup_ui.c"), "-isystem", inc, "-iquote", str(M / "launcher"), "-iquote", str(M / "player/src"), "-Wno-everything"], check=True); shutil.copyfile(F / "Setup.exe", STICK / "ABERAHAM.exe")
if "app" not in sys.argv: sp.run([sys.executable, str(C / "make.py"), "engine", str(F / "Hyundai147/HKCarPlay.exe")], check=True)
