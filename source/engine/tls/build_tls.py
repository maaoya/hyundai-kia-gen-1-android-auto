"""Builds the fast HyundaiTLS15.dll for the radio (Mbed TLS, TLS 1.2 client, ChaCha20-Poly1305 / AES-GCM).  usage: build_tls.py [out.dll]"""
import os, subprocess as sp, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import ziglang
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "shared"))
import build
M = Path(os.environ.get("THIRDPARTY") or HERE.parents[2] / "thirdparty") / "mbedtls-82e69999f91126589a28b70dd75b69fbcabe2711"
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent / "HyundaiTLS15.dll"
CC = [x for x in build.CC if x != "-O2"] + ["-isystem", str(Path(ziglang.__file__).parent / "lib/include"), "-std=c11", "-nostdlibinc", "-w", '-DMBEDTLS_CONFIG_FILE="hy_mbed_config.h"',
     f"-I{HERE}", f"-I{HERE.parent}", f"-I{HERE / 'shim'}", f"-I{M / 'include'}", f"-I{M / 'library'}"]
HOT = {"chacha20_fast.c", "poly1305.c", "chachapoly.c", "damage.c", "gcm.c", "aes.c", "hy_runtime.c", "bignum.c", "bignum_core.c", "ecp.c", "ecp_curves.c", "rsa.c"}
own = [HERE / n for n in ("hy_tls.c", "damage.c", "hy_runtime.c", "chacha20_fast.c", "x509.c")]
src = [p for p in (M / "library").glob("*.c") if p.name not in ("chacha20.c", "x509.c")] + own
with tempfile.TemporaryDirectory() as td:
    d = Path(td)

    def one(p):
        own = [f"-Dmbedtls_{n}_auth_decrypt=hy_{n}_auth_decrypt" for n in ("gcm", "chachapoly")] if p.name == "cipher.c" else []      # see damage.c
        o = d / (p.stem + ".o"); r = sp.run([*CC, *own, "-O3" if p.name in HOT else "-O2", "-c", str(p), "-o", str(o)], capture_output=True, text=True); return p.name, r.returncode, r.stderr
    with ThreadPoolExecutor(8) as ex: bad = [x for x in ex.map(one, src) if x[1]]
    for n, _, e in bad: print(n, e[:1500])
    if bad: sys.exit(1)
    names = [n for n in "HYTLS_Open HYTLS_Feed HYTLS_Drain HYTLS_Step HYTLS_Write HYTLS_Read HYTLS_HandshakeDone HYTLS_PeerFlags HYTLS_LastError HYTLS_Close HYTLS_SelfTest HYTLS_Damage".split()]
    (d / "drop.ld").write_text("SECTIONS { /DISCARD/ : { *(.pdr .reginfo .MIPS.abiflags .comment .note* .mdebug* .llvm_addrsig) } }")
    sp.run([sys.executable, "-m", "ziglang", "ld.lld", "-T", str(d / "drop.ld"), "-m", "elf32ltsmip", "-r", "--gc-sections", "--entry=Entry", *["--undefined=" + n for n in names], *[str(d / (p.stem + ".o")) for p in src], "-o", str(d / "all.o")], check=True)
    build.DLL, build.BASE = True, 0x10000000
    build.link(d / "all.o", OUT, d, "HYTLS_")
