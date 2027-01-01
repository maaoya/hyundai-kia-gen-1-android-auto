"""Builds the USB driver HyundaiCapture103.dll for the radio.  usage: build_driver.py [out.dll] [-DNAME ...]"""
import subprocess as sp, sys, ziglang
from pathlib import Path
H = Path(__file__).resolve().parent; a = sys.argv[1:]; out = a.pop(0) if a and not a[0].startswith("-") else str(H / "HyundaiCapture103.dll")
sp.run([sys.executable, str(H.parent / "shared/build.py"), str(H / "service/HyundaiCapture103.c"), out, f"-I{H / 'service'}", "-isystem", str(Path(ziglang.__file__).parent / "lib/include"), "-DDllMain=Entry", "-include", str(H / "fastmem.h"),
        "-fno-strict-aliasing", "-fwrapv", "-Wno-unused-parameter", "-Wno-unused-function", "-Wno-misleading-indentation", "-Wno-missing-field-initializers", "-Wno-sign-compare", "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast", *a], check=True)
