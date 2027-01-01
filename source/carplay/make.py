"""Builds the programs of the USB sticks.  usage: make.py [chip | iphone | carplay | engine] [output file]     without anything: all, into their "USB stick" folders
engine = HKCarPlay.exe, CarPlay for the app on the radio (app/make.py builds the app and its setup)
Needs only Python and ziglang (pip install ziglang); the CarPlay check also these, in the folder thirdparty next to "source" (or the one named in THIRDPARTY):
  mbedtls-82e69999f91126589a28b70dd75b69fbcabe2711    https://github.com/Mbed-TLS/mbedtls, that commit
  monocypher-4.0.2                                    https://github.com/LoupVaillant/Monocypher, tag 4.0.2
  FFmpeg-n7.1                                         https://github.com/FFmpeg/FFmpeg, tag n7.1 (only its H.264 decoder is used; the folder "ffmpeg" here holds its settings)
The files in "shared" come from the Android Auto project for the same radio."""
import os, subprocess as sp, sys, tempfile, ziglang
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
S = Path(__file__).resolve().parent; R = S / "shared" if (S / "shared").is_dir() else S.parent / "shared"; sys.path.insert(0, str(S)); import chipprog
def build(src, out, *more): sp.run([sys.executable, str(R / "build.py"), str(src), str(out), "-Wno-unused-function", *more], check=True)
def chip(out): build(S / "chipcheck.c", out)
def driver(d):                                                              # the USB driver, as a header: it travels inside the program
        dll = d / "cpusb.dll"
        build(S / "cpusb.c", dll, f"-I{R}", "-isystem", str(Path(ziglang.__file__).parent / "lib/include"), "-include", str(R / "fastmem.h"), "-fno-strict-aliasing", "-fwrapv", "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast")
        (d / "cpusb_dll.h").write_text("static const BYTE CPUSB_DLL[] = {" + ",".join(map(str, dll.read_bytes())) + "};\n")
def iphone(out):
    with tempfile.TemporaryDirectory() as td: d = Path(td); driver(d); build(S / "iphone.c", out, f"-I{d}")
THIRD = Path(os.environ.get("THIRDPARTY") or R.parents[1] / "thirdparty"); MBED, MONO, FF = THIRD / "mbedtls-82e69999f91126589a28b70dd75b69fbcabe2711", THIRD / "monocypher-4.0.2/src", THIRD / "FFmpeg-n7.1"; LIB = Path(ziglang.__file__).parent / "lib"
FF_CODEC = """allcodecs atsc_a53 avcodec bitstream_filters bsf cabac codec_desc codec_par decode encode error_resilience get_buffer golomb h2645_parse h2645_sei h2645_vui h2645data h264_cabac h264_cavlc h264_direct h264_loopfilter
 h264_mb h264_parse h264_picture h264_ps h264_refs h264_sei h264_slice h264chroma h264data h264dec h264dsp h264idct h264pred h264qpel h274 lcevcdec mathtables me_cmp options packet profiles refstruct simple_idct startcode threadprogress utils videodsp vlc"""
FF_UTIL = """ambient_viewing_environment avsscanf avstring bprint buffer channel_layout dict display error eval film_grain_params frame hwcontext imgutils log log2_tab mastering_display_metadata mathematics mem opt parseutils pixdesc
 random_seed rational reverse samplefmt sha stereo3d time timecode utils video_enc_params"""
FF_CC = [sys.executable, "-m", "ziglang", "cc", "-target", "mipsel-linux-musleabi", "-mcpu=mips32+soft_float", "-mno-abicalls", "-fno-pic", "-G0", "-O3", "-ffunction-sections", "-fdata-sections", "-fno-stack-protector", "-fno-unwind-tables", "-fno-asynchronous-unwind-tables", "-fno-sanitize=all",
         "-std=c17", "-w", "-DHAVE_AV_CONFIG_H", "-D_GNU_SOURCE", "-DNDEBUG", f"-I{S / 'ffmpeg'}", f"-I{FF}", f"-I{S}"]
# The radio's processor holds only 16 KB of code at a time and waits long for the rest. ffmpeg/pic.profdata tells the compiler which parts of the decoder a CarPlay picture needs (made by
# emulator/speed/profile.sh from a film): those are built small, the others are moved out of the way (hot-cold-split), and HOT are laid next to each other. Together a picture takes half the time.
SMALL = "cabac h264_cabac h264_cavlc h264_direct h264_loopfilter h264_mb h264_picture h264_refs h264_slice h264dec h2645_parse".split(); PIXELS = "h264dsp h264idct h264qpel h264chroma h264pred videodsp".split()
PROFILE = [f"-fprofile-instr-use={S / 'ffmpeg/pic.profdata'}", "-mllvm", "-hot-cold-split=true", "-fno-unroll-loops"]
HOT = """decode_slice ff_h264_decode_mb_cabac decode_cabac_mb_skip fill_decode_neighbors fill_decode_caches get_cabac_noinline decode_cabac_mb_mvd decode_cabac_residual_nondc_internal decode_cabac_residual_dc_internal decode_cabac_mb_intra4x4_pred_mode
 ff_h264_hl_decode_mb hl_decode_mb_simple_8 mc_part_420_simple_8 put_h264_qpel16_mc00_8_c put_h264_chroma_mc8_8_c ff_h264_idct_add16_8_c ff_h264_idct_add_8_c ff_h264_idct_dc_add_8_c ff_h264_idct_add8_8_c ff_h264_idct8_add4_8_c ff_h264_idct8_add_8_c
 ff_h264_idct8_dc_add_8_c ff_h264_chroma_dc_dequant_idct_8_c put_h264_qpel8_h_lowpass_8 put_h264_qpel8_v_lowpass_8 loop_filter ff_h264_filter_mb h264_filter_mb_fast_internal h264_v_loop_filter_luma_8_c h264_h_loop_filter_luma_8_c""".split()
CONVERT = """tm_picture square get_rest get_block get get_cbp pass pass_even how_far code code_ue put_rest put_one code_block nothing eight_to_four rest8 eight numbers mend back4 colours_again""".split()      # the same for the converter in front of the video chip (tomain.c): it and the decoder never work at the same time
def flags(p):
    if p.name == "tomain.c": return [*(x for x in FF_CC if x != "-O3"), "-Os", "-fwrapv"]
    return [*(x for x in FF_CC if x != "-O3"), "-O2" if p.stem in PIXELS else "-Os", *PROFILE] if p.parent.name == "libavcodec" and p.stem in SMALL + PIXELS else FF_CC
def run(cmd): r = sp.run(cmd, capture_output=True, text=True); r.returncode and sys.exit(r.stderr[:4000]); return r.stderr
def picture():
    """the picture part (picture.c), FFmpeg's decoder and the compiler's number functions, as objects; those of others are kept for the next time"""
    if not FF.exists(): sys.exit(f"FFmpeg is missing: {FF}")
    keep = FF / "built"; keep.mkdir(exist_ok=True); src = [*(FF / f"libavcodec/{n}.c" for n in FF_CODEC.split()), *(FF / f"libavutil/{n}.c" for n in FF_UTIL.split()), S / "picture.c", S / "tomain.c"]; conf = max(p.stat().st_mtime for p in (S / "ffmpeg").rglob("*.*")); crt = keep / "numbers.o"
    def one(p):
        o = keep / f"{p.parent.name}-{p.stem}.o"
        if p.parent == S or not o.exists() or o.stat().st_mtime < conf: run([*flags(p), "-c", str(p), "-o", str(o)])
        return o
    if not crt.exists(): run([sys.executable, "-m", "ziglang", "build-obj", str(LIB / "compiler_rt.zig"), "-target", "mipsel-freestanding-eabi", "-mcpu", "mips32+soft_float+noabicalls", "-O", "ReleaseSmall", "-fno-PIC", "-fstrip", "-ffunction-sections", f"-femit-bin={crt}"])
    with ThreadPoolExecutor(8) as x: return [*x.map(one, src), crt]
def film(d):
    """the video chip's test films, made with FFmpeg, as the iPhone would send them: the settings, then pictures with the length before each part. chipfilm.h264: High as the iPhone's, 8 pictures; chipfilm2.h264: 4 of them as real Main, without blocks of 8 x 8;
    chipfilm3.h264: High, a small picture and 3 with ever more in them, the last with a third more numbers than the largest that an iPhone sent in the car; chipfilm4.h264: High, a grey picture and one with a single pattern of 8 x 8 in each square, all 64 in 9 strengths, then 24 squares with patterns of 4 x 4, edges not smoothed"""
    row = lambda b: ",".join(map(str, map(int, b))); text = "typedef struct { DWORD n, set_n; const BYTE *set, *whole, *data; const DWORD *at; } TESTFILM;\n"; all_ = []
    for k, name in enumerate(("chipfilm.h264", "chipfilm2.h264", "chipfilm3.h264", "chipfilm4.h264")):
        unit = [u.rstrip(b"\0") for u in (S / name).read_bytes().replace(b"\0\0\0\1", b"\0\0\1").split(b"\0\0\1")[1:]]; sps, pps = (next(u for u in unit if u[0] & 31 == n) for n in (7, 8)); part = [u for u in unit if u[0] & 31 in (1, 5)]; at = [0]
        for u in part: at.append(at[-1] + 4 + len(u))
        rec = bytes([1, *sps[1:4], 255, 225, 0, len(sps)]) + sps + bytes([1, 0, len(pps)]) + pps
        text += f"static const BYTE F{k}_SET[] = {{{row(rec)}}}, F{k}_WHOLE[] = {{{row(u[0] & 31 == 5 for u in part)}}}, F{k}_DATA[] = {{{row(b''.join(len(u).to_bytes(4, 'big') + u for u in part) + bytes(64))}}}; static const DWORD F{k}_AT[] = {{{row(at)}}};\n"; all_.append(f"{{{len(part)}, {len(rec)}, F{k}_SET, F{k}_WHOLE, F{k}_DATA, F{k}_AT}}")
    (d / "chipfilm.h").write_text(text + f"static const TESTFILM FILMS[4] = {{{', '.join(all_)}}};\n")
def engine(out): carplay(out, "engine")
def carplay(out, main="carplay"):
    if not MBED.exists() or not MONO.exists(): sys.exit(f"Mbed TLS or Monocypher is missing in {THIRD}")
    sys.path.insert(0, str(R)); import build as b
    with tempfile.TemporaryDirectory() as td:
        d = Path(td); driver(d); film(d); chipprog.header(d / "chipprog.h"); cc = [*b.CC, "-std=c11", "-isystem", str(Path(ziglang.__file__).parent / "lib/include"), "-nostdlibinc", "-DCP_RADIO", '-DMBEDTLS_CONFIG_FILE="cp_mbed_config.h"', f"-I{S}", f"-I{R}", f"-I{d}"]
        lib = [f"-I{R / 'shim'}", f"-I{MBED / 'include'}", f"-I{MBED / 'library'}", f"-I{MONO}", f"-I{MONO / 'optional'}"]; src = [*(MBED / "library").glob("*.c"), MONO / "monocypher.c", MONO / "optional/monocypher-ed25519.c", *(S / f"{n}.c" for n in ("cplink", "net6", "airplay", "bonjour", "cp_runtime", "cp_libc", "chipvideo", main))]; more_o = picture()
        def one(p):
            ours = p.parent == S; o = d / (p.stem + ".o"); more = [] if p.name in ("carplay.c", "engine.c", "chipvideo.c") else lib
            more = more + (["-Wall", "-Wextra", "-Wno-unused-function", "-Wno-empty-body"] if ours else ["-w"]) + (["-Dmbedtls_x509_get_name=cp_get_name"] if p.name == "x509_crt.c" else [])
            r = sp.run([*cc, *more, "-c", str(p), "-o", str(o)], capture_output=True, text=True); return o, r.returncode, r.stderr if ours or r.returncode else ""
        with ThreadPoolExecutor(8) as x: done = list(x.map(one, src))
        for _, _, e in done: e and print(e)
        if any(c for _, c, _ in done): sys.exit(1)
        (d / "drop.ld").write_text("SECTIONS { .text.hot : { " + " ".join(f"*(.text.hot.{n} .text.{n})" for n in HOT + CONVERT) + " *(.text.hot .text.hot.*) } /DISCARD/ : { *(.pdr .reginfo .MIPS.abiflags .comment .note* .mdebug* .llvm_addrsig) } }")
        sp.run([sys.executable, "-m", "ziglang", "ld.lld", "-T", str(d / "drop.ld"), "-m", "elf32ltsmip", "-w", "-r", "--gc-sections", "--entry=Entry", *[str(o) for o, _, _ in done], *map(str, more_o), "-o", str(d / "all.o")], check=True); b.link(d / "all.o", Path(out), d)
WHAT = {"chip": (chip, "Chip check"), "iphone": (iphone, "iPhone check"), "carplay": (carplay, "CarPlay check"), "engine": (engine, "")}
if not (S / "chipcheck.c").exists(): WHAT = {"engine": WHAT["engine"]}                 # the test programs are not in every copy of these sources
if __name__ == "__main__":
    a = sys.argv[1:]
    for k in [a[0]] if a else WHAT: WHAT[k][0](Path(a[1]).resolve() if len(a) > 1 else S / "HKCarPlay.exe" if k == "engine" else S.parent / WHAT[k][1] / "USB stick/ABERAHAM.exe")