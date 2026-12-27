"""PC side of the emulated i40's USB cable. Plays the phone's relay app (HLNK, tools/hlnk.py of the engine) and passes the untouched
Android Auto stream to a "head unit server": the real phone through  adb forward tcp:5277 tcp:5277  or a test server.
Port P: relay link. Port P+1: H.264 in, decoded 800x480 RGB565 pictures out (the emulator has no video decoder hardware).
usage: phonebridge.py [--port 5299] [--aa 127.0.0.1:5277] [--save folder]   Everything stays on this PC and the phone."""
import argparse, socket, struct, sys, threading, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "thirdparty/Hyundai-Gen15-AA-Mod-0.7.1/tools"))      # hlnk.py, the relay protocol
import hlnk
hlnk.RTO = 0.4
ap = argparse.ArgumentParser(); ap.add_argument("--port", type=int, default=5299); ap.add_argument("--aa", default="127.0.0.1:5277"); ap.add_argument("--save"); A = ap.parse_args()
T0 = time.time(); say = lambda *a: print(f"{time.time() - T0:8.2f}", *a, flush=True)

def listen(port):
    s = socket.socket(); s.bind(("127.0.0.1", port)); s.listen(1); return s

def relay(c):
    lock = threading.RLock(); aa = {"s": None, "n": 0}; files = {}; count = [0, 0]
    def deliver(b):
        count[0] += len(b)
        if L.mode == hlnk.MODE_FILES: sink.feed(b)
        elif aa["s"]:
            try: aa["s"].sendall(b)
            except OSError: pass
    def save(name, data):
        say("report from the radio:", name, len(data), "bytes")
        if A.save: Path(A.save).mkdir(parents=True, exist_ok=True); (Path(A.save) / hlnk.safe_name(name)).write_bytes(data)
    sink = hlnk.FileSink(save, lambda: say("reports complete"))
    def from_aa(s, n):
        try:
            while aa["n"] == n and (d := s.recv(16384)):
                count[1] += len(d)
                while d and aa["n"] == n:
                    with lock: k = L.send(d)
                    d = d[k:]
                    if d: time.sleep(0.001)
        except OSError: pass
        if aa["n"] == n:
            say(f"Android Auto closed the connection ({count[0]} bytes to the phone, {count[1]} from it)"); aa["s"] = None
            with lock: L.close()
    def session(up):
        aa["n"] += 1; old = aa["s"]; aa["s"] = None
        if old: old.close()
        if not up: say("the radio ended the session:", getattr(L, "bye_reason", "")); return
        if L.mode == hlnk.MODE_FILES: say("the radio sends its reports"); return
        try:
            h, p = A.aa.split(":"); s = socket.create_connection((h, int(p)), 3); s.settimeout(None); s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        except OSError as e: say("no head unit server on the phone:", e); threading.Timer(0.2, lambda: c.fileno() >= 0 and L.close()).start(); return
        aa["s"] = s; count[:] = 0, 0; say("session: radio <-> Android Auto"); threading.Thread(target=from_aa, args=(s, aa["n"]), daemon=True).start()
    L = hlnk.Link(c.sendall, deliver, host=False, on_session=session)
    def timer():
        while c.fileno() >= 0:
            time.sleep(0.05)
            try:
                with lock: L.poll()
            except OSError: return
    threading.Thread(target=timer, daemon=True).start()
    try:
        while d := c.recv(65536):
            with lock: L.feed(d)
    except OSError: pass
    session(False); c.close(); say("radio unplugged", L.stats)

def pictures(c):
    import av
    from av.video.reformatter import VideoReformatter
    st = {"pic": None, "n": 0, "sent": 0, "want": False, "stop": False}; cv = threading.Condition(); dec = av.CodecContext.create("h264", "r"); dec.thread_type = "SLICE"; ref = VideoReformatter(); nal = 0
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
                except av.FFmpegError as e: say("decoder:", e); fr = []
                for f in fr:
                    with cv: st["pic"], st["n"] = f, st["n"] + 1; cv.notify_all()
                    if st["n"] == 1: say(f"first picture {f.width}x{f.height} {f.format.name}")
    except OSError: pass
    with cv: st["stop"] = True; cv.notify_all()
    c.close(); say(f"picture stream ended: {nal} units, {st['n']} pictures, {st['sent']} shown")

def serve(port, fn, name):
    s = listen(port)
    while True: c, _ = s.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); say(name, "connected"); threading.Thread(target=fn, args=(c,), daemon=True).start()
threading.Thread(target=serve, args=(A.port + 1, pictures, "picture port"), daemon=True).start(); say("ready"); serve(A.port, relay, "radio")
