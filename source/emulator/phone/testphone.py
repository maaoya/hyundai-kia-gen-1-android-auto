"""A stand-in for the phone: enough of Android Auto's wire messages to test the radio side without a phone or certificate.
Sends a moving test picture (H.264) and draws where the radio was touched. usage: testphone.py [--port 5277]"""
import argparse, datetime, fractions, socket, ssl, struct, tempfile, threading, time
from pathlib import Path
import av
from PIL import Image, ImageDraw, ImageFont
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization as z
from cryptography.hazmat.primitives.asymmetric import rsa
from cryptography.x509.oid import NameOID
ap = argparse.ArgumentParser(); ap.add_argument("--port", type=int, default=5277); A = ap.parse_args(); H = Path(__file__).parent
T0 = time.time(); say = lambda *a: print(f"{time.time() - T0:8.2f}", *a, flush=True)
key = rsa.generate_private_key(65537, 2048); who = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "test phone")]); day = datetime.timedelta(1); now = datetime.datetime.now(datetime.timezone.utc)      # its own certificate, new each time
crt = x509.CertificateBuilder().subject_name(who).issuer_name(who).public_key(key.public_key()).serial_number(1).not_valid_before(now - day).not_valid_after(now + 365 * day).sign(key, hashes.SHA256())
pem = Path(tempfile.mkdtemp()) / "t.pem"; pem.write_bytes(key.private_bytes(z.Encoding.PEM, z.PrivateFormat.PKCS8, z.NoEncryption()) + crt.public_bytes(z.Encoding.PEM))
CTX = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); CTX.load_cert_chain(pem); CTX.maximum_version = ssl.TLSVersion.TLSv1_2
def vi(n):
    o = b""
    while n > 127: o += bytes([n & 127 | 128]); n >>= 7
    return o + bytes([n])
def pb(*f): return b"".join(vi(k << 3 | (2 if isinstance(v, bytes) else 0)) + (vi(len(v)) + v if isinstance(v, bytes) else vi(v)) for k, v in f)
def rd(b):
    o, i = {}, 0
    def v():
        nonlocal i
        r = s = 0
        while True:
            c = b[i]; i += 1; r |= (c & 127) << s; s += 7
            if c < 128: return r
    while i < len(b):
        k = v(); t = k & 7
        if t == 0: x = v()
        elif t == 2: n = v(); x = b[i:i + n]; i += n
        else: n = 8 if t == 1 else 4; x = b[i:i + n]; i += n
        o.setdefault(k >> 3, []).append(x)
    return o
FONT = ImageFont.truetype("arial.ttf", 34); SMALL = ImageFont.truetype("arial.ttf", 22)

class Phone:
    def __init__(s, c):
        s.c, s.inb, s.outb = c, ssl.MemoryBIO(), ssl.MemoryBIO(); s.t = CTX.wrap_bio(s.inb, s.outb, server_side=True); s.lock = threading.RLock()
        s.focus = False; s.open = False; s.unacked = 0; s.touch = None; s.touches = []; s.run = True; s.sent = 0
    def frame(s, ch, fl, b, total=None): s.c.sendall(struct.pack(">BBH", ch, fl, len(b)) + (struct.pack(">I", total) if total else b"") + b)
    def plain(s, i, b): s.frame(0, 3, struct.pack(">H", i) + b)
    def send(s, ch, i, b, ctl=0):
        m = struct.pack(">H", i) + b; k = 16000; n = -(-len(m) // k)
        with s.lock:
            for j in range(n):
                s.t.write(m[j * k:j * k + k]); s.frame(ch, 8 | ctl | (1 if j == 0 else 0) | (2 if j == n - 1 else 0), s.outb.read(), len(m) if n > 1 and j == 0 else None)
    def recv(s):
        b = b""
        while len(b) < 4:
            d = s.c.recv(4 - len(b))
            if not d: raise EOFError
            b += d
        ch, fl, n = struct.unpack(">BBH", b); n += 4 if fl & 3 == 1 else 0; d = b""
        while len(d) < n:
            x = s.c.recv(n - len(d))
            if not x: raise EOFError
            d += x
        if fl & 3 == 1: d = d[4:]
        if fl & 8:
            with s.lock:
                s.inb.write(d); d = b""
                while True:
                    try: d += s.t.read(65536)
                    except ssl.SSLWantReadError: break
        return ch, struct.unpack(">H", d[:2])[0], d[2:]
    def shake(s, d):
        s.inb.write(d); done = False
        try: s.t.do_handshake(); done = True
        except ssl.SSLWantReadError: pass
        o = s.outb.read()
        if o: s.plain(3, o)
        if done: say("encrypted connection is up:", s.t.version(), s.t.cipher()[0])
    def main(s):
        opened = 0
        while True:
            ch, i, b = s.recv()
            if ch == 0 and i == 1: say("radio asks for version", b.hex()); s.plain(2, struct.pack(">HHH", 1, 7, 0))
            elif ch == 0 and i == 3: s.shake(b)
            elif ch == 0 and i == 4: say("radio: authentication complete"); s.send(0, 5, pb((4, b"Test phone"), (5, b"TEST")))
            elif ch == 0 and i == 6:
                r = rd(b); say("radio introduces itself:", r[2][0].decode(), r[3][0].decode(), "-", len(r[1]), "channels")
                for k in (1, 2, 3): s.send(k, 7, pb((1, 0), (2, k)), 4)
            elif ch == 0 and i == 11: s.send(0, 12, b)
            elif ch == 0 and i == 15: say("radio says goodbye"); s.send(0, 16, b"")
            elif i == 8:
                opened += 1; say("channel", ch, "open")
                if ch == 1: s.send(1, 0x8002, b"")
                elif ch == 2: s.send(2, 0x8001, pb((1, 13), (2, 0)))
                elif ch == 3: s.send(3, 0x8000, pb((1, 3)))
            elif ch == 3 and i == 0x8003: say("picture channel ready"); s.open = True; threading.Thread(target=s.video, daemon=True).start()
            elif ch == 3 and i == 0x8004: s.unacked = max(0, s.unacked - 1)
            elif ch == 3 and i == 0x8008: s.focus = rd(b)[1][0] == 1; say("radio wants the picture" if s.focus else "radio shows its own screen, picture paused")
            elif ch == 1 and i == 0x8001:
                e = rd(b).get(3)
                if e: e = rd(e[0]); p = rd(e[1][0]); act = e.get(3, [0])[0]; s.touch = (p.get(1, [0])[0], p.get(2, [0])[0]); s.touches.append(s.touch); say("touch", ["down", "up", "move"][act], *s.touch)
    def video(s):
        n = 0; enc = None; t0 = time.time()
        while s.run:
            if not s.focus:
                if enc: s.send(3, 0x8002, b""); enc = None
                time.sleep(0.05); continue
            if s.unacked >= 4: time.sleep(0.005); continue
            if not enc:
                enc = av.CodecContext.create("libx264", "w"); enc.width, enc.height, enc.pix_fmt = 800, 480, "yuv420p"; enc.time_base = fractions.Fraction(1, 30); enc.framerate = 30; enc.bit_rate = 2500000
                enc.profile = "Baseline"; enc.options = {"preset": "veryfast", "tune": "zerolatency", "level": "3.1", "x264-params": "keyint=60:repeat-headers=0:annexb=1"}; enc.flags |= av.codec.context.Flags.global_header; first = True; s.unacked = 0
                s.send(3, 0x8001, pb((1, 1), (2, 0)))
            im = Image.new("RGB", (800, 480), (18, 60, 48)); g = ImageDraw.Draw(im); t = time.time() - t0; x = int(400 + 330 * __import__("math").sin(t * 1.5))
            for k in range(0, 800, 80): g.line((k, 0, k, 480), fill=(30, 85, 68))
            for k in range(0, 480, 80): g.line((0, k, 800, k), fill=(30, 85, 68))
            g.text((400, 60), "TEST PICTURE from the PC, not a phone", font=FONT, fill="white", anchor="mm"); g.text((400, 440), f"picture {n}   touches {len(s.touches)}", font=SMALL, fill=(170, 230, 200), anchor="mm")
            g.ellipse((x - 26, 214, x + 26, 266), fill=(240, 170, 40))
            for q in s.touches[-6:]: g.ellipse((q[0] - 14, q[1] - 14, q[0] + 14, q[1] + 14), outline=(255, 80, 80), width=4)
            f = av.VideoFrame.from_image(im).reformat(format="yuv420p"); f.pts = n; n += 1
            try:
                for p in enc.encode(f):
                    if first: s.send(3, 1, bytes(enc.extradata)); first = False
                    s.send(3, 0, struct.pack(">Q", int(t * 1e6)) + bytes(p)); s.unacked += 1; s.sent += 1
            except OSError: return
            time.sleep(1 / 20)
srv = socket.socket(); srv.bind(("127.0.0.1", A.port)); srv.listen(1); say("test phone ready")
while True:
    c, _ = srv.accept(); c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); p = Phone(c); say("radio connected")
    try: p.main()
    except (EOFError, OSError) as e: say("connection ended", e)
    p.run = False; c.close(); say(f"{p.sent} pictures sent, {len(p.touches)} touches")
