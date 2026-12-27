"""PC as USB host for the phone on the cable, with the drivers Windows already has (WinUSB): switches the phone to accessory mode the
way a car does (AOA requests 51, 52, 53) and opens the two bulk pipes. Test tool only.
The phone's debugging interface is held by the adb server. Nothing is stopped for this: the phone is asked to connect its USB
anew, and this program opens the interface first; adb gets it back as soon as the phone is an accessory."""
import ctypes as C, shutil, subprocess, threading, time
from ctypes import wintypes as W
ADB = "{F72FE0D4-CBCB-407D-8814-9ED673D0DD6B}"; AOA = "{C3516FF6-1B2B-426D-A2D9-7A1B1634AA0A}"; EXE = shutil.which("adb") or r"C:\platform-tools\adb.exe"
CAR = ["Android", "Android Auto", "Android Auto", "2.0.1", "https://www.android.com/auto/", "HU-AAAAAA001"]
k32 = C.WinDLL("kernel32", use_last_error=True); sa = C.WinDLL("setupapi", use_last_error=True); wu = C.WinDLL("winusb", use_last_error=True); ole = C.WinDLL("ole32")
class GUID(C.Structure): _fields_ = [("a", W.DWORD), ("b", W.WORD), ("c", W.WORD), ("d", C.c_ubyte * 8)]
class DID(C.Structure): _fields_ = [("cb", W.DWORD), ("g", GUID), ("fl", W.DWORD), ("r", C.c_void_p)]
class SETUP(C.Structure): _pack_ = 1; _fields_ = [("rt", C.c_ubyte), ("rq", C.c_ubyte), ("val", W.WORD), ("idx", W.WORD), ("len", W.WORD)]
sa.SetupDiGetClassDevsW.restype = C.c_void_p; k32.CreateFileW.restype = C.c_void_p
def paths(guid):
    g = GUID(); ole.CLSIDFromString(guid, C.byref(g)); h = C.c_void_p(sa.SetupDiGetClassDevsW(C.byref(g), None, None, 0x12)); r = []; i = 0
    while True:
        d = DID(); d.cb = C.sizeof(d)
        if not sa.SetupDiEnumDeviceInterfaces(h, None, C.byref(g), i, C.byref(d)): break
        buf = C.create_string_buffer(1024); C.cast(buf, C.POINTER(W.DWORD))[0] = 8
        if sa.SetupDiGetDeviceInterfaceDetailW(h, C.byref(d), buf, 1024, None, None): r.append(C.wstring_at(C.addressof(buf) + 4))
        i += 1
    sa.SetupDiDestroyDeviceInfoList(h); return r
class Usb:
    def __init__(s, path):
        s.f = k32.CreateFileW(path, 0xC0000000, 3, None, 3, 0x40000080, None)
        if s.f in (None, C.c_void_p(-1).value): raise OSError(C.get_last_error(), "open " + C.FormatError(C.get_last_error()))
        s.h = C.c_void_p()
        if not wu.WinUsb_Initialize(C.c_void_p(s.f), C.byref(s.h)): e = C.get_last_error(); k32.CloseHandle(C.c_void_p(s.f)); raise OSError(e, "winusb " + C.FormatError(e))
    def ctl(s, rt, rq, val=0, idx=0, data=b"", n=0):
        b = C.create_string_buffer(data, max(len(data), n, 1)); g = W.DWORD(); p = SETUP(rt, rq, val, idx, n or len(data))
        if not wu.WinUsb_ControlTransfer(s.h, p, b, n or len(data), C.byref(g), None): raise OSError(C.get_last_error(), f"control {rq} " + C.FormatError(C.get_last_error()))
        return b.raw[:g.value]
    def desc(s, kind, idx=0, lang=0):
        b = C.create_string_buffer(4096); g = W.DWORD()
        if not wu.WinUsb_GetDescriptor(s.h, C.c_ubyte(kind), C.c_ubyte(idx), W.WORD(lang), b, 4096, C.byref(g)): raise OSError(C.get_last_error(), "descriptor " + C.FormatError(C.get_last_error()))
        return b.raw[:g.value]
    def policy(s, pipe, what, v): x = W.DWORD(v) if what in (2, 3) else C.c_ubyte(v); return wu.WinUsb_SetPipePolicy(s.h, C.c_ubyte(pipe), what, C.sizeof(x), C.byref(x))
    def read(s, pipe, n):
        b = C.create_string_buffer(n); g = W.DWORD()
        if not wu.WinUsb_ReadPipe(s.h, C.c_ubyte(pipe), b, n, C.byref(g), None): raise OSError(C.get_last_error(), "read " + C.FormatError(C.get_last_error()))
        return b.raw[:g.value]
    def write(s, pipe, d):
        g = W.DWORD()
        if not wu.WinUsb_WritePipe(s.h, C.c_ubyte(pipe), bytes(d), len(d), C.byref(g), None): raise OSError(C.get_last_error(), "write " + C.FormatError(C.get_last_error()))
        return g.value
    def close(s): wu.WinUsb_Free(s.h); k32.CloseHandle(C.c_void_p(s.f))
def adb(*a): r = subprocess.run([EXE, *a], capture_output=True, text=True, timeout=20); return (r.stdout + r.stderr).strip()
def grab(say=print, tries=6):
    """The phone's debugging interface, taken in the moment the phone connects anew."""
    for k in range(tries):
        fn = "ptp" if k % 2 == 0 else "mtp"; t0 = time.time(); gone = False
        threading.Thread(target=lambda: subprocess.run([EXE, "shell", "svc", "usb", "setFunctions", fn], capture_output=True, timeout=15), daemon=True).start()
        while time.time() - t0 < 8:
            p = paths(ADB)
            if not p: gone = True
            elif gone:
                try: u = Usb(p[0]); say(f"USB access after {time.time() - t0:.2f} s, try {k + 1}"); return u
                except OSError: pass
            time.sleep(0.001)
        say(f"try {k + 1}: {'adb was faster' if gone else 'the phone did not reconnect'}")
    raise SystemExit("no USB access to the phone")
def opened(say=print, wait=15):
    t = time.time(); err = "not there"
    while time.time() - t < wait:
        for p in paths(AOA):
            try: u = Usb(p); say(f"accessory open after {time.time() - t:.1f} s"); return u
            except OSError as e: err = e
        time.sleep(0.05)
    raise SystemExit(f"the phone did not come back as an accessory: {err}")
def accessory(strings=CAR, say=print, fresh=True):
    """Returns the open accessory (IN 0x81, OUT 0x01 on Android); switches the phone first if needed."""
    if fresh or not paths(AOA):
        u = grab(say); v = u.ctl(0xC0, 51, n=2); say("accessory protocol of the phone:", v.hex())
        for i, t in enumerate(strings): u.ctl(0x40, 52, 0, i, t.encode() + b"\0")
        u.ctl(0x40, 53); u.close(); say("phone told to become an accessory")
    return opened(say)
