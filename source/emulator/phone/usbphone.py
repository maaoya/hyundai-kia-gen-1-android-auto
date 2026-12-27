"""What is plugged into the emulated radio's USB port (ehci.h): a phone, seen the way the radio's own USB software sees a real one -
first as an ordinary phone with file transfer, then, asked for it, as an accessory with Android Auto on its two bulk pipes.
usage: usbphone.py [--port 5299] [--real] [--control file] [--save folder] [--ask seconds]
  without --real   a test phone made here (testphone.py): moving test picture, needs no phone
  --real           the phone on this PC's cable, with its own Android Auto (aoausb.py; adb must be allowed on the phone)
  --control        a text file to which commands are appended while it runs: unplug, plug, leave (the phone ends Android Auto), hang
  --ask            the test phone waits this long before it goes on, like a phone that asks its user something first
Port+1 takes H.264 pictures and returns them decoded, for playstub.c. Needs: pip install av pillow cryptography
Everything stays on this PC and the phone."""
import argparse, os, queue, socket, struct, sys, threading, time
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path.insert(0, str(H))
ap = argparse.ArgumentParser(); ap.add_argument("--port", type=int, default=5299); ap.add_argument("--real", action="store_true"); ap.add_argument("--control"); ap.add_argument("--save"); ap.add_argument("--ask", type=float, default=0); A = ap.parse_args()
T0 = time.time(); say = lambda *a: print(f"{time.time() - T0:8.2f}", *a, flush=True)
# what a Galaxy S21 says about itself (no serial number): with file transfer, and as an accessory
DEV = {"mtp": "1201100200000040e8046068040501020301", "acc": "1201100200000040d118012d040501020301"}
CONFIG = {"mtp": "09029f0005010480fa 090400000306010105 07058102000200 07050102000200 070582031c0006 080b010202020108 090401000102020106 0524001001 0524010002 04240202 0524060102 070584030a0009"
                 " 09040200020a000007 07058302000200 07050202000200 0904030002ff400200 07058502000200 07050302000200 0904040002ff42010a 07050402000200 07058602000200 0824800c00010001",
          "acc": "0902370002010480fa 0904000002ffff0005 07058102000200 07050102000200 0904010002ff420105 07050202000200 07058202000200"}
TEXT = {1: "samsung", 2: "Test phone", 3: "0000000000"}

class Pipe:
    """The accessory's two bulk pipes as the phone's software sees them: like a socket, but a transfer counts as taken only when it is read."""
    def __init__(s, port): s.p, s.q, s.b, s.dead, s.lens, s.n = port, queue.Queue(), b"", False, [0] * 4, 0; s.room = threading.Semaphore(3); s.hang = False
    def recv(s, n):
        while not s.b:
            if s.dead: return b""
            try: d = s.q.get(timeout=0.2)
            except queue.Empty: continue
            while s.hang and not s.dead: time.sleep(0.1)
            if d is None or s.dead: return b""
            s.lens[len(d) & 3] += 1; s.n += 1; s.b = d
            if len(d) % 512 == 0: say(f"### a transfer of {len(d)} bytes: a real phone would wait for more")
            s.p.msg(5, 1)
        d, s.b = s.b[:n], s.b[n:]; return d
    def sendall(s, d):
        for i in range(0, len(d), 16384): s.put(d[i:i + 16384], i + 16384 >= len(d) or len(d) - i < 16384)
        if len(d) % 16384 == 0: s.put(b"", True)
    def put(s, d, end):
        while not s.room.acquire(timeout=0.2):
            if s.dead: raise OSError("unplugged")
        if s.dead: raise OSError("unplugged")
        s.p.msg(2, 1, end, d)
    def close(s): s.dead = True; s.q.put(None)

class Port:
    """One plug. Subclasses: what happens on control requests 51-53 and on the pipes."""
    def __init__(s, sock): s.sock, s.lock, s.mode, s.conf, s.t_reset, s.pipe, s.alive, s.inside = sock, threading.Lock(), None, 0, 0, None, True, 0; threading.Thread(target=s.clock, daemon=True).start()
    def msg(s, kind, ep=0, flag=0, d=b""):
        with s.lock:
            try: s.sock.sendall(struct.pack("<4BI", kind, ep, int(flag), 0, len(d)) + d)
            except OSError: pass
    def plug(s, mode): s.mode, s.conf, s.t_reset = mode, 0, 0; say("plugged in:", {"mtp": "phone with file transfer", "acc": "phone as accessory"}[mode]); s.msg(3)
    def unplug(s):
        if s.mode: s.mode = None; s.stop(); s.msg(4); say("unplugged")
    def stop(s):
        if s.pipe: say(f"transfers from the radio by length mod 4: {s.pipe.lens}"); s.pipe.close(); s.pipe = None
    def clock(s):
        while s.alive:
            time.sleep(0.05)
            if s.mode == "acc" and not s.conf and s.t_reset and time.time() - s.t_reset > 1: s.t_reset = 0; say("the radio has reset the port and is silent: the phone leaves accessory mode"); s.back()
    def control(s, r):
        b, q, val, idx, n = struct.unpack("<BBHHH", r[:8]); d = r[8:]; ok = lambda x=b"": s.msg(1, 0, 0, x[:n])
        if (b, q) == (0x80, 6):
            k = val >> 8; t = bytes.fromhex(DEV[s.mode]) if k == 1 else bytes.fromhex(CONFIG[s.mode]) if k == 2 and not val & 255 else b"\x04\x03\x09\x04" if val == 0x300 else None
            if k == 3 and val & 255: x = TEXT.get(val & 255, "MTP").encode("utf-16le"); t = bytes([len(x) + 2, 3]) + x
            return ok(t) if t else s.msg(1, 0, 1)
        if (b, q) == (0, 9): s.conf = val; ok(); say("configured by the radio"); return s.start() if s.mode == "acc" and val else None
        if (b & 0x7F, q) in ((0, 0), (1, 0), (2, 0)) and n: return ok(b"\0\0")
        if (b, q) == (0x80, 8): return ok(bytes([s.conf]))
        if b in (0, 1, 2) and q in (1, 3, 11): return ok()
        if b in (0xC0, 0x40) and 51 <= q <= 53 and s.mode == "mtp": return s.aoa(b, q, idx, d, n)
        say("request refused:", r[:8].hex()); s.msg(1, 0, 1)
    def run(s):
        f = s.sock.makefile("rb")
        try:
            while h := f.read(8):
                if len(h) < 8: break
                kind, ep, flag, _, n = struct.unpack("<4BI", h); d = f.read(n) if n else b""
                if kind == 1 and s.mode: s.control(d)
                elif kind == 2 and s.pipe and ep == 1: s.pipe.q.put(d)
                elif kind == 3: s.conf = 0; s.t_reset = time.time(); s.stop()
                elif kind == 4 and s.pipe: s.pipe.room.release()
        except OSError: pass
        s.alive = False; s.stop(); say("radio gone")

class TestPhone(Port):
    names = {}
    def aoa(s, b, q, idx, d, n):
        if q == 51: return s.msg(1, 0, 0, b"\2\0")
        if q == 52: s.names[idx] = d.split(b"\0")[0].decode("latin-1"); return s.msg(1)
        s.msg(1); say("the radio asks for:", s.names); right = s.names.get(0) == "Android" and s.names.get(1) == "Android Auto"
        if not right: say("### not the names Android Auto listens to")
        def go(): time.sleep(0.05); s.unplug(); time.sleep(0.6); s.right = right; s.plug("acc")
        threading.Thread(target=go, daemon=True).start()
    def start(s):
        if not s.right: return
        p = s.pipe = Pipe(s)
        def aa():
            import testphone
            time.sleep(0.3); ph = testphone.Phone(p, say, A.ask); s.phone = ph
            try: ph.main()
            except (EOFError, OSError, KeyError, struct.error) as e: say("Android Auto on the test phone ended:", type(e).__name__, e)
            ph.run = False; say(f"{ph.sent} pictures sent, {len(ph.touches)} touches")
        threading.Thread(target=aa, daemon=True).start()
    def back(s): s.unplug(); time.sleep(0.5); s.plug("mtp")
    def begin(s): s.plug("mtp")
    def leave(s): s.phone.leave()

class RealPhone(Port):
    """The accessory is the real one: its bytes go to the emulated radio and back, transfer by transfer."""
    u = None
    def begin(s): import aoausb; s.a = aoausb; s.u = aoausb.grab(say); s.plug("mtp")
    def aoa(s, b, q, idx, d, n):
        try: x = s.u.ctl(b, q, 0, idx, d, n if q == 51 else 0); s.msg(1, 0, 0, x if q == 51 else b"")
        except OSError as e: say("the phone refused:", e); return s.msg(1, 0, 1)
        if q == 53:
            def go(): s.u.close(); s.unplug(); s.u = s.a.opened(say); s.u.policy(1, 3, 0); s.plug("acc")
            threading.Thread(target=go, daemon=True).start()
    def start(s):
        p = s.pipe = Pipe(s); u = s.u
        def up():
            while d := p.recv(1 << 20):
                try: u.write(1, d)
                except OSError as e: return say("to the phone:", e)
        def down():
            n = 0
            try:
                while not p.dead: d = u.read(0x81, 16384); n += len(d); p.put(d, len(d) < 16384)
            except OSError as e: say("from the phone:", e, n, "bytes")
            if not p.dead and s.mode == "acc": say("the phone has disconnected"); s.back()
        threading.Thread(target=up, daemon=True).start(); threading.Thread(target=down, daemon=True).start()
    def back(s):
        s.unplug(); u, s.u = s.u, None
        if u: u.close()
        s.begin()
    def leave(s): say("not possible with the real phone")

def commands(get):
    if not A.control: return
    f = Path(A.control); f.write_text(""); at = 0
    while True:
        time.sleep(0.1); t = f.read_text(errors="replace"); new, at = t[at:], len(t); p = get()
        for c in new.split():
            say("command:", c)
            if c == "exit": os._exit(0)
            if not p: continue
            if c == "unplug": p.unplug()
            elif c == "plug": p.begin()
            elif c == "leave": p.leave()
            elif c == "hang" and p.pipe: p.pipe.hang = True

def pictures(c):
    import av
    from av.video.reformatter import VideoReformatter
    st = {"pic": None, "n": 0, "sent": 0, "want": False, "stop": False}; cv = threading.Condition(); dec = av.CodecContext.create("h264", "r"); dec.thread_type = "SLICE"; ref = VideoReformatter(); nal = bad = 0
    def out():
        while True:
            with cv:
                cv.wait_for(lambda: st["stop"] or st["want"] and st["n"] != st["sent"])
                if st["stop"]: return
                f, st["sent"], st["want"] = st["pic"], st["n"], False
            g = ref.reformat(f, 800, 480, "rgb565le"); b = bytes(g.planes[0]); w = g.planes[0].line_size
            if w != 1600: b = b"".join(b[y * w:y * w + 1600] for y in range(480))
            if A.save and st["sent"] % 30 == 1: Path(A.save).mkdir(parents=True, exist_ok=True); f.to_image().save(Path(A.save) / "last_picture.png")
            try: c.sendall(b)
            except OSError: return
    threading.Thread(target=out, daemon=True).start(); buf = bytearray()
    try:
        while d := c.recv(1 << 18):
            buf += d
            while len(buf) >= 8:
                n, fl = struct.unpack_from("<II", buf); t = 8 + ((n + 7) & ~7)
                if len(buf) < t: break
                au = bytes(buf[8:8 + n]); del buf[:t]
                if not n:
                    with cv: st["want"] = True; cv.notify_all()
                    continue
                nal += 1
                try: fr = dec.decode(av.Packet(au))
                except av.FFmpegError as e: say("decoder:", e); fr = []; bad += 1
                for f in fr:
                    with cv: st["pic"], st["n"] = f, st["n"] + 1; cv.notify_all()
                    if st["n"] == 1: say(f"first picture {f.width}x{f.height} {f.format.name}")
    except OSError: pass
    with cv: st["stop"] = True; cv.notify_all()
    c.close(); say(f"picture stream ended: {nal} units, {st['n']} pictures, {st['sent']} shown, {bad} refused by the decoder")

def serve(port, fn):
    s = socket.socket(); s.bind(("127.0.0.1", port)); s.listen(1)
    while True: c, _ = s.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); threading.Thread(target=fn, args=(c,), daemon=True).start()
now = [None]
def radio(c):
    say("radio connected"); p = now[0] = (RealPhone if A.real else TestPhone)(c); threading.Thread(target=p.begin, daemon=True).start(); p.run()
    if now[0] is p: now[0] = None
threading.Thread(target=serve, args=(A.port + 1, pictures), daemon=True).start(); threading.Thread(target=commands, args=(lambda: now[0],), daemon=True).start(); say("ready"); serve(A.port, radio)
