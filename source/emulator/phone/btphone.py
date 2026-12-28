"""The Bluetooth chip of the emulated radio and a phone behind it that plays music. The radio's own Bluetooth software (Blue.exe) runs unchanged:
it starts the chip, pairs with the phone, asks for the songs and shows them on its own music screen, and takes over the phone book.
usage: btphone.py [--port 5399] [--real] [--control file] [--songs file] [--adb adb.exe] [--name text] [--new] [--log]
  without --real   a test phone with the songs below, or those of --songs: a text file, one song per line: title | artist | album | seconds
  --real           the songs of the Android phone on this PC's cable, as they are playing now: title, artist, album, length, position,
                   play and pause, and the radio's buttons work on the phone (needs adb, allowed on the phone). The sound stays on the phone.
                   Like a car, the radio says "play" when it opens its music screen. Bluetooth must be on in the phone for the length.
  --control        a text file to which commands are appended while it runs: next, prev, play, pause, seek N, song N, connect, disconnect,
                   nopos (the phone says it does not know the position), pos, title TEXT, ring NUMBER (somebody calls), hangup
  --book           a text file with the phone book, one contact per line: name | number | number ...  (without it: the one below, never the real phone's)
  --new            the radio does not know the phone yet; it does not try to connect by itself
  --log            every message of the chip
Start it first, then the emulator with GEN15_BT=5399 in the environment. Nothing of this uses the PC's own Bluetooth: the chip in the radio is a
whole one, with a radio part of its own, so it is played here from the serial line up. Everything stays on this PC and the phone.

Layers, from the serial line up:  Bcsp (CSR's serial protocol) - Chip (start-up settings, HCI commands) - Phone (L2CAP, SDP, RFCOMM with
hands-free, AVDTP for the sound, AVCTP/AVRCP for the songs)."""
import argparse, os, re, select, socket, struct, subprocess, sys, threading, time
from pathlib import Path
ap = argparse.ArgumentParser(); ap.add_argument("--port", type=int, default=5399); ap.add_argument("--real", action="store_true"); ap.add_argument("--control"); ap.add_argument("--songs"); ap.add_argument("--book"); ap.add_argument("--adb", default="adb"); ap.add_argument("--name", default="Test phone"); ap.add_argument("--new", action="store_true"); ap.add_argument("--log", action="store_true")
T0 = time.time(); now = time.monotonic
def say(*a): print(f"{time.time() - T0:8.2f}", *a, flush=True)
def dbg(*a):
    if A.log: say("  ", *a)
P = struct.pack; U = struct.unpack_from
SONGS = [("نسم علينا الهوى", "فيروز", "أجمل أغاني فيروز", 221), ("أنت عمري", "أم كلثوم", "روائع أم كلثوم", 3541), ("Blinding Lights", "The Weeknd", "After Hours", 200),
         ("حبيبي يا نور العين (Remix 2024)", "عمرو دياب", "نور العين", 298), ("سوف أحكي لك حكاية طويلة جدا عن مدينة بعيدة", "فرقة الاختبار", "ألبوم", 65), ("Für Elise – Ünïcödé", "Beethoven", "Klassik", 178)]
BOOK = [("أمي", "0700000001"), ("محمد علي", "0700000002", "080000002"), ("فاطمة الزهراء", "0700000003"), ("عبد الرحمن بن خالد عبد العزيز", "0700000004"), ("يوسف 2", "0700000005"), ("خالد (العمل)", "0700000006"),
        ("Anna Svensson", "0700000007"), ("Åsa Öberg", "0700000008"), ("Pizza Roma", "0700000009"), ("لؤي", "0700000010"), ("هدى جمال", "0700000011"), ("Omar عمر", "0700000012")]      # invented numbers
CALLS = {"ich": [1, 6, 3], "och": [0, 10, 7], "mch": [2, 1]}                      # who of them has called, was called, was missed; the newest first
PHONE = bytes.fromhex("5A3C2B1A1200"); RADIO = bytes.fromhex("443322110000")      # Bluetooth addresses, last byte first; invented

class Bcsp:
    """Packets on the serial line. Header: sequence, acknowledge, crc and reliable flags; channel; length; check."""
    SYNC, SYNC_R, CONF, CONF_R = (bytes.fromhex(x) for x in ("dadceded", "acafefee", "adefaced", "deadd0d0"))
    def __init__(s, sock, got, reset, ready): s.sock, s.got, s.reset, s.on_ready = sock, got, reset, ready; s.buf = None; s.esc = False; s.deaf = 0; s.start()
    def start(s): s.up = s.near = False; s.tx = s.rx = 0; s.wait = []; s.sent = []; s.t_sync = 0; s.t_resend = 0; s.need_ack = False
    def raw(s, ch, d, rel=False, seq=0):
        b0 = (seq if rel else 0) | s.rx << 3 | (0x80 if rel else 0); h = bytes([b0, ch | (len(d) & 15) << 4, len(d) >> 4]); h += bytes([~sum(h) & 255])
        s.need_ack = False
        s.sock.sendall(b"\xc0" + (h + d).replace(b"\xdb", b"\xdb\xdd").replace(b"\xc0", b"\xdb\xdc") + b"\xc0")
    def send(s, ch, d): s.wait.append((ch, d)); s.push()
    def push(s):
        while s.up and s.wait and len(s.sent) < 4: ch, d = s.wait.pop(0); s.sent.append((s.tx, ch, d)); s.t_resend = now() + 0.5; s.raw(ch, d, True, s.tx); s.tx = s.tx + 1 & 7
    def feed(s, data):
        for b in data:
            if b == 0xc0:
                if s.buf and len(s.buf) >= 4: s.packet(bytes(s.buf))
                s.buf = bytearray(); s.esc = False
            elif s.buf is None: pass
            elif b == 0xdb: s.esc = True
            else: s.buf.append({0xdc: 0xc0, 0xdd: 0xdb}.get(b, b) if s.esc else b); s.esc = False
    def packet(s, p):
        if now() < s.deaf: return
        n = p[1] >> 4 | p[2] << 4; ch = p[1] & 15; d = p[4:4 + n]
        if sum(p[:4]) & 255 != 255 or len(d) < n: dbg("bad packet", p.hex()); return
        if ch == 1:
            if d[:4] == s.SYNC:
                if s.up: say("the radio starts the chip again"); s.start(); s.reset()
                s.raw(1, s.SYNC_R)
            elif d[:4] == s.CONF: s.raw(1, s.CONF_R); s.ready()                 # it has heard this side already, or it would not be here yet
            elif d[:4] == s.SYNC_R and not s.near: s.near = True; s.raw(1, s.CONF)
            elif d[:4] == s.CONF_R: s.ready()
            return
        ack = p[0] >> 3 & 7
        while s.sent and any((q + 1 & 7) == ack for q, *_ in s.sent): s.sent.pop(0)
        s.push()
        if p[0] & 0x80:
            s.need_ack = True
            if p[0] & 7 != s.rx: return
            s.rx = s.rx + 1 & 7
        if n: s.got(ch, d)
    def ready(s):
        if not s.up: s.up = True; say("chip and radio talk"); s.on_ready(); s.push()
    def clock(s):
        t = now()
        if t < s.deaf: return
        if not s.up and t > s.t_sync: s.t_sync = t + 0.25; s.raw(1, s.CONF if s.near else s.SYNC)
        if s.sent and t > s.t_resend:
            s.t_resend = t + 0.5
            for q, ch, d in s.sent: s.raw(ch, d, True, q)
        elif s.need_ack: s.raw(0, b"")

class Chip:
    """The start-up settings of a BlueCore chip (channel 2) and its HCI side: commands and events (channel 5), data (channel 6)."""
    FEATURES = bytes.fromhex("ffff8f7e98190080"); PEER = bytes.fromhex("ffff8ffe9bff5983")      # the radio sets its chip to Bluetooth 2.0, the phone can more
    def __init__(s, sock): s.link = Bcsp(sock, s.got, s.reset, s.hello); s.ps = {}; s.phone = Phone(s); s.reset()
    def reset(s): s.scan = 0; s.inquiry = 0; s.handle = 0; s.sco = 0; s.timers = []; s.credit = 0; s.ssp = 0; s.strict = 0; s.auth = s.pending = False; s.phone.lost()
    def later(s, dt, f, *a): s.timers.append((now() + dt, f, a))
    def clock(s):
        s.link.clock(); t = now()
        for x in [x for x in s.timers if x[0] <= t]:
            if x in s.timers: s.timers.remove(x); x[1](*x[2])
    def got(s, ch, d):
        if ch == 2: s.bccmd(d)
        elif ch == 5: s.command(U("<H", d)[0], d[3:])
        elif ch == 6:
            h, n = U("<HH", d); s.credit += 1; s.event(0x13, P("<BHH", 1, h & 0xfff, 1)); s.phone.acl(h >> 12 & 3, d[4:4 + n])
        elif ch != 7: dbg("channel", ch, d.hex())
    def hello(s): s.link.send(5, bytes.fromhex("0f0400010000"))              # a chip that has started says: commands are welcome
    def bccmd(s, d):
        typ, n, seq, var, st = U("<5H", d); pl = d[10:]; name = {0x2819: "build id", 0x7003: "setting", 0x4002: "warm restart"}.get(var, hex(var))
        dbg("start-up", {0: "read", 2: "write"}.get(typ, typ), name, pl.hex())
        if var in (0x4001, 0x4002) and typ == 2: say("chip restarted with its settings"); s.link.start(); s.link.deaf = now() + 0.4; s.reset(); return      # a chip needs a moment for that
        if var == 0x2819: pl = P("<H", 0x12A4) + pl[2:]                       # firmware number of a BlueCore 4 with ROM 21
        elif var in (0x7003, 0x7006, 0x700c) and typ == 2:
            k, n16 = U("<HH", pl); s.ps[k] = pl[6:6 + 2 * n16]
            if k == 0xef: s.FEATURES = s.ps[k]
        s.link.send(2, P("<5H", 1, n, seq, var, 0) + pl)
    def event(s, code, d): dbg("event", hex(code), d.hex()); s.link.send(5, bytes([code, len(d)]) + d)
    def done(s, op, d=b"\0"): s.event(0x0e, P("<BH", 1, op) + d)
    def status(s, op, st=0): s.event(0x0f, P("<BBH", st, 1, op))
    def data(s, d):
        for i in range(0, len(d), 300): x = d[i:i + 300]; s.link.send(6, P("<HH", s.handle | (0x1000 if i else 0x2000), len(x)) + x)
    def command(s, op, d):
        dbg("command", hex(op), d.hex()); ok = b"\0"; ph = s.phone; a6 = d[:6]; hh = d[:2]
        if op == 0x0c03: s.scan = 0; s.done(op)
        elif op == 0x1001: s.done(op, ok + P("<BHBHH", 3, 0x12A4, 3, 10, 0x12A4))
        elif op == 0x1002: s.done(op, ok + b"\xff" * 64)
        elif op == 0x1003: s.done(op, ok + s.FEATURES)
        elif op == 0x1004: s.done(op, ok + d[:1] + b"\0" + s.FEATURES)
        elif op == 0x1005: s.done(op, ok + P("<HBHH", 310, 64, 10, 8))
        elif op == 0x1009: s.done(op, ok + RADIO)
        elif op == 0x0c1a: s.scan = d[0]; say("the radio is", ["hidden", "visible", "waiting for known phones", "visible, waiting for phones"][d[0] & 3]); s.done(op); ph.scan(d[0])
        elif op == 0x0c45: s.inquiry = d[0]; s.done(op)
        elif op == 0x0c20: s.strict = d[0]; s.done(op)
        elif op == 0x0c19: s.done(op, ok + bytes([s.scan]))
        elif op == 0x0c56: s.ssp = d[0]; s.done(op)
        elif op == 0x0c55: s.done(op, ok + bytes([s.ssp]))
        elif op == 0x0c13: say("the radio's name:", d.split(b"\0")[0].decode("utf-8", "replace")); s.done(op)
        elif op == 0x0c14: s.done(op, ok + b"radio".ljust(248, b"\0"))
        elif op == 0x0c0d: s.done(op, ok + P("<HH", 16, 0))
        elif op in (0x0c11, 0x0c12): s.done(op, ok + b"\0" * (op == 0x0c12) + b"\1")
        elif op == 0x0c23: s.done(op, ok + bytes(3))
        elif op == 0x0c25: s.done(op, ok + P("<H", 0x60))
        elif op == 0x0c2d: s.done(op, ok + hh + b"\0")
        elif op == 0x0c58: s.done(op, ok + b"\0")
        elif op == 0x0401:
            s.status(op); cod = bytes.fromhex("0c025a"); s.later(1.2, s.event, 0x01, ok)
            if ph.there: s.later(0.4, s.event, *((0x22, b"\1" + PHONE + b"\1\0" + cod + P("<Hb", 0, -50)) if s.inquiry else (0x02, b"\1" + PHONE + b"\1\2\0" + cod + P("<H", 0))))
        elif op == 0x0402: s.timers = [t for t in s.timers if t[1] != s.event]; s.done(op)
        elif op == 0x0405: 
            s.status(op); s.pending = a6 == PHONE and ph.there and s.strict                  # told to be strict, the chip checks the phone before it reports the connection
            if s.pending: s.later(0.2, s.event, 0x17, PHONE)
            else: s.later(0.2, s.connected if a6 == PHONE and ph.there else lambda: s.event(0x03, b"\x04" + P("<H", 0) + a6 + b"\1\0"))
        elif op == 0x0409: s.status(op); s.later(0.1, s.connected)
        elif op == 0x040a: s.status(op); say("the radio refuses the phone, reason", hex(d[6])); s.later(0.05, s.event, 0x03, bytes([d[6]]) + P("<H", 0) + a6 + b"\1\0"); ph.refused()
        elif op == 0x0406:
            s.status(op); h = U("<H", d)[0]
            if h == s.sco: s.sco = 0; s.event(0x05, ok + hh + b"\x16")
            elif h == s.handle: say("the radio ends the connection"); s.drop(0x16)
        elif op == 0x040b: s.done(op, ok + a6); s.later(0.05, s.trusted)
        elif op == 0x040c: s.done(op, ok + a6); s.later(0.05, s.event, *((0x31, PHONE) if s.ssp else (0x16, PHONE)))
        elif op == 0x040d: say("the radio's pairing code:", d[7:7 + d[6]].decode()); s.done(op, ok + a6); s.later(0.1, s.paired)
        elif op == 0x040e: s.done(op, ok + a6); say("the radio does not want this phone: search for it on the radio and choose it there"); s.phone.known = False; s.later(0.05, s.checked, 6); s.later(0.3, s.drop)
        elif op == 0x042b: s.done(op, ok + a6); s.event(0x32, PHONE + b"\1\0\3"); s.later(0.1, s.event, 0x33, PHONE + P("<I", 123456))
        elif op == 0x042c: say("the radio says yes to the pairing"); s.done(op, ok + a6); s.event(0x36, ok + PHONE); s.later(0.1, s.paired)
        elif op in (0x042d, 0x0434): s.done(op, ok + a6); s.event(0x36, b"\5" + PHONE); s.checked(5); s.later(0.3, s.drop)
        elif op == 0x0411: s.status(op); s.auth = True; s.later(0.02, s.event, 0x17, PHONE)
        elif op == 0x0413: s.status(op); s.later(0.05, s.event, 0x08, ok + hh + d[2:3])
        elif op == 0x0419: s.status(op); s.later(0.05, s.event, 0x07, ok + a6 + A.name.encode()[:247].ljust(248, b"\0"))
        elif op == 0x041a: s.done(op, ok + a6)
        elif op == 0x041b: s.status(op); s.event(0x0b, ok + hh + s.PEER)
        elif op == 0x041c: s.status(op); s.event(0x23, ok + hh + d[2:3] + b"\0" + (s.PEER if not d[2] else b"\1" + bytes(7)))
        elif op == 0x041d: s.status(op); s.event(0x0c, ok + hh + P("<BHH", 4, 15, 0x220e))
        elif op == 0x041f: s.status(op); s.event(0x1c, ok + hh + P("<H", 0))
        elif op == 0x040f: s.status(op); s.event(0x1d, ok + hh + d[2:4])
        elif op in (0x0407, 0x0428): s.status(op); s.sco = 0x30; s.event(0x2c, ok + P("<H", s.sco) + PHONE + bytes.fromhex("020c063c003c0002"))
        elif op == 0x0803: s.status(op); s.event(0x14, ok + hh + b"\2" + d[2:4])
        elif op == 0x0804: s.status(op); s.event(0x14, ok + hh + b"\0" + P("<H", 0))
        elif op == 0x0807: s.status(op); s.event(0x0d, ok + hh + b"\0" + d[3:16] + P("<I", 0))
        elif op == 0x0809: s.done(op, ok + hh + bytes([s.role]))
        elif op == 0x080b: s.status(op); s.role = d[6]; s.event(0x12, ok + a6 + d[6:7])
        elif op == 0x080c: s.done(op, ok + hh + P("<H", 0x0f))
        elif op in (0x080d, 0x0811, 0x0c28, 0x0c37, 0x1403): s.done(op, ok + hh)
        elif op in (0x080e, 0x0c15, 0x0c17, 0x0c18): s.done(op, ok + P("<H", 0x0f))
        elif op == 0x1405: s.done(op, ok + hh + b"\0")
        elif op >> 10 in (3, 2, 4, 5, 6): s.done(op)
        else: say("command not known:", hex(op), d.hex()); s.done(op, b"\1")
    role = 0; auth = pending = False; strict = 0
    def connected(s):
        if s.handle: return
        s.handle = 0x2a; s.role = 1; say("connected"); s.event(0x03, P("<BH", 0, s.handle) + PHONE + b"\1\0"); s.phone.connected()
    def drop(s, why=0x13):
        if s.handle: s.event(0x05, P("<BHB", 0, s.handle, why)); s.handle = 0; s.sco = 0; s.auth = False; s.phone.lost()
    def checked(s, why=0):
        if s.pending and why: s.pending = False; s.event(0x03, bytes([why]) + P("<H", 0) + PHONE + b"\1\0")
        elif s.pending: s.pending = False; s.connected()
        if s.auth: s.auth = False; s.event(0x06, P("<BH", why, s.handle))        # only the side that asked gets this answer
    def trusted(s): s.checked(); s.phone.trusted()
    def paired(s): s.event(0x18, PHONE + bytes(range(16)) + b"\4"); say("paired"); s.trusted()

def de(x):
    """a value as an SDP data element: int n bytes ('u16', 5), uuid, text, list"""
    if isinstance(x, list): b = b"".join(map(de, x)); return b"\x35" + bytes([len(b)]) + b if len(b) < 256 else b"\x36" + P(">H", len(b)) + b
    if isinstance(x, str): b = x.encode(); return b"\x25" + bytes([len(b)]) + b
    k, v = x; return {"u8": b"\x08", "u16": b"\x09", "u32": b"\x0a", "id": b"\x19"}[k] + v.to_bytes({"u8": 1, "u32": 4}.get(k, 2), "big")
def ed(b, i=0):
    """data element -> (value, next position); a uuid of 128 bits becomes its short form"""
    t, z = b[i] >> 3, b[i] & 7; i += 1
    if z >= 5: k = 1 << z - 5; n = int.from_bytes(b[i:i + k], "big"); i += k
    else: n = 0 if t == 0 else 1 << z
    v = b[i:i + n]
    if t in (6, 7):
        o = []; j = 0
        while j < len(v): x, j = ed(v, j); o.append(x)
        return o, i + n
    return (v if t in (4, 8) else int.from_bytes(v[:4] if t == 3 else v, "big")), i + n
ID = lambda v: ("id", v); N16 = lambda v: ("u16", v)
def record(h, cls, proto, prof, name, more=()): return {0: ("u32", h), 1: [ID(c) for c in cls], 4: proto, 5: [ID(0x1002)], 6: [N16(0x656e), N16(106), N16(0x100)], 9: prof, 0x100: name, **dict(more)}
L2 = lambda psm: [ID(0x100), N16(psm)]
RECORDS = [record(0x10001, [0x110a], [L2(0x19), [ID(0x19), N16(0x102)]], [[ID(0x110d), N16(0x102)]], "Audio Source", [(0x311, N16(1))]),
           record(0x10002, [0x110c], [L2(0x17), [ID(0x17), N16(0x103)]], [[ID(0x110e), N16(0x104)]], "AV Remote Control Target", [(0x311, N16(1))]),
           record(0x10003, [0x110e, 0x110f], [L2(0x17), [ID(0x17), N16(0x103)]], [[ID(0x110e), N16(0x104)]], "AV Remote Control", [(0x311, N16(2))]),
           record(0x10004, [0x111f, 0x1203], [L2(3)[:1], [ID(3), ("u8", 3)]], [[ID(0x111e), N16(0x106)]], "Voice Gateway", [(0x301, ("u8", 0)), (0x311, N16(0x27))]),
           record(0x10005, [0x1112, 0x1203], [L2(3)[:1], [ID(3), ("u8", 2)]], [[ID(0x1108), N16(0x102)]], "Headset Gateway"),
           record(0x10006, [0x112f], [L2(3)[:1], [ID(3), ("u8", 19)], [ID(8)]], [[ID(0x1130), N16(0x101)]], "OBEX Phonebook Access Server", [(0x314, ("u8", 1))])]

class Chan:
    def __init__(s, psm, near, far): s.psm, s.near, s.far, s.mtu, s.mine, s.theirs, s.open = psm, near, far, 672, False, False, False
class Phone:
    """The phone's software, only what a car radio asks for."""
    def __init__(s, chip): s.chip = chip; s.there = True; s.known = True; s.player = Player(s); s.lost()
    def lost(s): s.ch = {}; s.part = b""; s.ident = 0; s.near = 0x40; s.label = 0; s.notify = {}; s.rest = b""; s.sep = None; s.streaming = False; s.media = 0; s.dlc = {}; s.first = False; s.at = b""; s.hf = None; s.up = False; s.sdp = {}; s.busy = False; s.seq = 0; s.hfp = None; s.calling = 0; s.credit = {}; s.size = {}; s.queue = {}; s.obex = b""; s.path = []; s.body = b""
    def scan(s, v):
        """the radio waits for phones it knows: the phone tries to connect; a radio that does not know it refuses, then it has to be paired on the radio"""
        if v & 2 and s.known and s.there and not s.busy: s.busy = True; s.chip.later(2, s.call)
    def call(s):
        s.busy = False
        if not s.chip.handle and s.chip.scan & 2: s.chip.event(0x04, PHONE + bytes.fromhex("0c025a") + b"\1")
    def refused(s): s.busy = False; s.known = False
    def connected(s): s.busy = False; s.chip.later(1.0, s.ask_trust)
    def ask_trust(s):
        if s.chip.handle and not s.up and not s.chip.auth: s.chip.event(0x17, PHONE)
    def trusted(s):
        s.known = True; s.up = True
        if not s.first: s.first = True; s.chip.later(2.5, s.profiles)
    def profiles(s):
        """what the radio has not opened itself by now, the phone opens"""
        if not s.chip.handle: return
        if not s.dlc: s.look(0x111e, s.hands_free)
        if not s.find(0x19): s.chip.later(1.5, lambda: s.find(0x19) or s.open(0x19))
        s.chip.later(4, lambda: s.find(0x17) or s.open(0x17))
    # ---- L2CAP
    def acl(s, flag, d):
        s.part = s.part + d if flag == 1 else d
        while len(s.part) >= 4:
            n, cid = U("<HH", s.part)
            if len(s.part) < 4 + n: return
            p, s.part = s.part[4:4 + n], b""
            if cid == 1: s.signal(p)
            elif cid in s.ch: s.payload(s.ch[cid], p)
    def l2(s, cid, d):
        if s.chip.handle: s.chip.data(P("<HH", len(d), cid) + d)
    def sig(s, code, ident, d): s.l2(1, P("<BBH", code, ident, len(d)) + d)
    def ask(s, code, d): s.ident = s.ident % 250 + 1; s.sig(code, s.ident, d); return s.ident
    def find(s, psm, n=0): x = [c for c in s.ch.values() if c.psm == psm and c.far]; return x[n] if len(x) > n else None
    def open(s, psm):
        if not s.chip.handle: return
        s.near += 1; c = s.ch[s.near] = Chan(psm, s.near, 0); c.by_me = True; s.ask(2, P("<HH", psm, c.near)); return c
    def signal(s, p):
        while len(p) >= 4:
            code, i, n = U("<BBH", p); d, p = p[4:4 + n], p[4 + n:]
            if code == 2:
                psm, far = U("<HH", d); ok = psm in (1, 3, 0x17, 0x19); dbg("radio opens", hex(psm), "" if ok else "- refused"); s.near += 1
                s.sig(3, i, P("<HHHH", s.near if ok else 0, far, 0 if ok else 2, 0))
                if ok: c = s.ch[s.near] = Chan(psm, s.near, far); c.by_me = False; s.ask(4, P("<HH", far, 0) + P("<BBH", 1, 2, 672))
            elif code == 3:
                far, near, r, _ = U("<HHHH", d); c = s.ch.get(near)
                if c and r == 0: c.far = far; s.ask(4, P("<HH", far, 0) + P("<BBH", 1, 2, 672))
                elif c and r != 1: say("the radio refuses channel", hex(c.psm), "result", r); del s.ch[near]
            elif code == 4:
                near, fl = U("<HH", d); c = s.ch.get(near); o = d[4:]
                while len(o) >= 2:
                    if o[0] & 0x7f == 1 and c: c.mtu = U("<H", o, 2)[0]
                    o = o[2 + o[1]:]
                if c: s.sig(5, i, P("<HHH", c.far, 0, 0)); c.theirs = True; s.ready(c)
                else: s.sig(1, i, P("<HHH", 2, near, 0))
            elif code == 5:
                near, fl, r = U("<HHH", d); c = s.ch.get(near)
                if c: c.mine = True; s.ready(c)
            elif code == 6:
                near, far = U("<HH", d); s.sig(7, i, P("<HH", near, far)); c = s.ch.pop(near, None); c and s.closed(c)
            elif code == 8: s.sig(9, i, d)
            elif code == 10: k = U("<H", d)[0]; s.sig(11, i, P("<HH", k, 0) + {2: P("<I", 0), 3: b"\2" + bytes(7)}.get(k, b"")) if k in (2, 3) else s.sig(11, i, P("<HH", k, 1))
    def ready(s, c):
        if c.open or not (c.mine and c.theirs): return
        c.open = True; dbg("channel open", hex(c.psm), "by the phone" if c.by_me else "by the radio")
        if c.psm == 1 and c.by_me: s.l2(c.far, s.sdp[c.near][0])
        elif c.psm == 3 and c.by_me: s.rf_start(c)
        elif c.psm == 0x19:
            if s.find(0x19, 1) is c: say("channel for the sound is open")
            elif c.by_me: s.av_first(c)
        elif c.psm == 0x17: say("remote control channel is open"); s.player.start()
    def closed(s, c):
        dbg("channel closed", hex(c.psm))
        if c.psm == 3: s.dlc = {}
        if c.psm == 0x17: s.notify = {}
        if c.psm == 0x19 and not s.find(0x19): s.sep = None; s.streaming = False
    def payload(s, c, d): {1: s.sdp_in, 3: s.rf_in, 0x17: s.av_control, 0x19: s.av_stream}[c.psm](c, d)
    # ---- SDP: which services there are
    def look(s, uuid, then):
        c = s.open(1)
        if c: q = de([ID(uuid)]) + P(">H", 600) + de([("u32", 0xffff)]) + b"\0"; s.sdp[c.near] = (P(">BHH", 6, 1, len(q)) + q, then)
    def sdp_in(s, c, d):
        pdu, tid, n = U(">BHH", d); d = d[5:]
        if pdu == 7: k = U(">H", d)[0]; r, _ = ed(d, 2); then = s.sdp.pop(c.near)[1]; s.ask(6, P("<HH", c.far, c.near)); then(r); return
        if pdu not in (2, 4, 6): return
        if pdu == 4: h = U(">I", d)[0]; rec = [r for r in RECORDS if r[0][1] == h]; i = 4
        else:
            want, i = ed(d); want = [w if isinstance(w, int) else int.from_bytes(w, "big") for w in want]; have = lambda r: set(re.findall(rb"\x19(..)", b"".join(map(de, r.values())), re.S))
            rec = [r for r in RECORDS if all(P(">H", w & 0xffff) in have(r) for w in want)]; dbg("radio looks for services", [hex(w) for w in want], "found", len(rec))
        most = U(">H", d, i)[0]; i += 2
        if pdu == 2: o = P(">HH", len(rec), len(rec)) + b"".join(P(">I", r[0][1]) for r in rec) + b"\0"; s.l2(c.far, P(">BHH", 3, tid, len(o)) + o); return
        _, e = ed(d, i); i += {0x35: 2, 0x36: 3}[d[i]]; cont = d[e + 1:e + 1 + d[e]]; lst = []
        while i < e: k = d[i]; lst.append(U(">HH", d, i + 1) if k == 0x0a else U(">H", d, i + 1) * 2); i += 5 if k == 0x0a else 3       # single numbers and ranges
        out = [[x for k in sorted(r) if any(a <= k <= b for a, b in lst) for x in (N16(k), r[k])] for r in rec]; full = de(out if pdu == 6 else (out[0] if out else []))
        at0 = U(">H", cont)[0] if cont else 0; room = min(most, c.mtu - 12); piece = full[at0:at0 + room]; more = at0 + room < len(full)
        o = P(">H", len(piece)) + piece + (b"\2" + P(">H", at0 + room) if more else b"\0"); s.l2(c.far, P(">BHH", pdu + 1, tid, len(o)) + o)
    # ---- RFCOMM with the hands-free profile, so that the radio takes this for a complete phone
    TAB = []
    def fcs(s, b):
        if not s.TAB:
            for i in range(256):
                for _ in range(8): i = i >> 1 ^ (0xe0 if i & 1 else 0)
                s.TAB.append(i)
        x = 0xff
        for v in b: x = s.TAB[x ^ v]
        return 0xff - x
    def rf(s, c, dlci, ctl, d=b"", cmd=True, credit=None):
        cr = cmd == c.by_me; h = bytes([1 | cr << 1 | dlci << 2, ctl | (0x10 if credit is not None else 0)]); ln = bytes([len(d) << 1 | 1]) if len(d) < 128 else P("<H", len(d) << 1)
        s.l2(c.far, h + ln + (bytes([credit]) if credit is not None else b"") + d + bytes([s.fcs(h if ctl == 0xef else h + ln)]))
    def mux(s, c, typ, d, cmd): s.rf(c, 0, 0xef, bytes([1 | cmd << 1 | typ << 2, len(d) << 1 | 1]) + d)
    def rf_start(s, c): s.rf(c, 0, 0x3f)
    def hands_free(s, recs):
        ch = [p[1] for r in recs for k, v in zip(r[::2], r[1::2]) if k == 4 for p in v if p[0] == 3]
        if not ch: say("the radio has no hands-free service"); return
        if s.dlc or s.find(3): return
        s.hf = ch[0]; s.open(3)
    def rf_in(s, c, d):
        dlci, cmd, ctl = d[0] >> 2, bool(d[0] & 2), d[1]; i = 3; n = d[2] >> 1
        if not d[2] & 1: n |= d[3] << 7; i = 4
        pf, ctl = ctl & 0x10, ctl & 0xef
        if ctl == 0xef and pf: s.credit[dlci] = s.credit.get(dlci, 0) + d[i]; i += 1; s.flow(c, dlci)
        b = d[i:i + n]
        if ctl == 0x2f:
            s.rf(c, dlci, 0x73, cmd=False)
            if dlci: s.dlc[dlci] = b""; s.mux(c, 0x38, bytes([dlci << 2 | 3, 0x8d]), 1); dbg("serial channel", dlci >> 1, "opened by the radio")
        elif ctl == 0x63 and dlci == 0: s.mux(c, 0x20, bytes([s.hf << 1, 0xf0, 7, 0]) + P("<H", 330) + b"\0\7", 1)
        elif ctl == 0x63: s.dlc[dlci] = b""; s.mux(c, 0x38, bytes([dlci << 2 | 3, 0x8d]), 1); dbg("serial channel", dlci >> 1, "open")
        elif ctl == 0x43: s.rf(c, dlci, 0x73, cmd=False); s.dlc.pop(dlci, None)
        elif ctl == 0x0f: dbg("serial channel refused", dlci)
        elif ctl == 0xef and dlci == 0 and b:
            t, q, v = b[0] >> 2, bool(b[0] & 2), b[2:]
            if t == 0x20: s.credit[v[0]] = v[7] & 7; s.size[v[0]] = U("<H", v, 4)[0]
            if t == 0x20 and q: s.mux(c, t, v[:1] + (b"\xe0" if v[1] == 0xf0 else b"\0") + v[2:7] + b"\7", 0)
            elif t == 0x20: s.rf(c, v[0], 0x3f)
            elif q: s.mux(c, t, v, 0)
        elif ctl == 0xef and n: s.rf(c, dlci, 0xef, credit=1); s.modem(c, dlci, b) if dlci >> 1 != 19 else s.book_in(c, dlci, b)
    def flow(s, c, dlci):
        """sends what waits for this channel, as much as the radio has room for"""
        q = s.queue.get(dlci, b""); n = min(s.size.get(dlci, 127), c.mtu - 6)
        while q and s.credit.get(dlci, 0) > 0: s.credit[dlci] -= 1; s.rf(c, dlci, 0xef, q[:n]); q = q[n:]
        s.queue[dlci] = q
    # ---- PBAP: the phone book, asked for with OBEX
    def book_in(s, c, dlci, b):
        s.obex += b
        while len(s.obex) >= 3 and len(s.obex) >= (n := U(">H", s.obex, 1)[0]): p, s.obex = s.obex[:n], s.obex[n:]; s.queue[dlci] = s.queue.get(dlci, b"") + s.book_answer(p); s.flow(c, dlci)
    def book_answer(s, p):
        op = p[0]; i = {0x80: 7, 0x85: 5}.get(op, 3); H = {}
        while i < len(p):
            k = p[i]; n = {2: 2, 3: 5}.get(k >> 6) or U(">H", p, i + 1)[0]; H[k] = p[i + 1:i + n] if k >> 7 else p[i + 3:i + n]; i += n
        name = H.get(1, b"").decode("utf-16-be").rstrip("\0"); out = lambda code, b=b"": P(">BH", code, 3 + len(b)) + b
        if op == 0x80: say("the radio opens the phone book"); s.path = []; return out(0xa0, b"\x10\0\x02\0\xcb\0\0\0\1" + (P(">BH", 0x4a, 3 + len(H[0x46])) + H[0x46] if 0x46 in H else b""))
        if op == 0x81: say("the radio closes the phone book"); return out(0xa0)
        if op == 0x85: s.path = s.path[:-1] if p[3] & 1 else s.path; s.path = s.path + [name] if name else ([] if not p[3] & 1 else s.path); dbg("phone book: folder", s.path); return out(0xa0)
        if op == 0xff: s.body = b""; return out(0xa0)
        if op & 0x7f != 3: return out(0xd1)
        head = b""
        if name or 0x42 in H:
            a, w, j = H.get(0x4c, b""), {}, 0
            while j + 1 < len(a): w[a[j]] = int.from_bytes(a[j + 2:j + 2 + a[j + 1]], "big"); j += 2 + a[j + 1]
            kind = H.get(0x42, b"").rstrip(b"\0").decode(); which = (name or (s.path[-1] if s.path else "")).split("/")[-1].removesuffix(".vcf"); most, first = w.get(4, 65535), w.get(5, 0)
            L = [(x, "") for x in [("", "0700000000"), *BOOK]] if which not in CALLS else [(BOOK[i], f"X-IRMC-CALL-DATETIME;{dict(ich='RECEIVED', och='DIALED', mch='MISSED')[which]}:20261227T{18 - k:02d}1500") for k, i in enumerate(CALLS[which])]
            say(f"the radio asks for {kind} {'/'.join(s.path)} {name}: from {first}, at most {most} of {len(L)}")
            if kind not in ("x-bt/phonebook", "x-bt/vcard"): return out(0xc4)
            if kind == "x-bt/vcard": L = L[int(which or "0"):][:1]; most, first = 1, 0
            if which == "mch": head += b"\x4c\0\6\x09\1\0"
            if not most: return out(0xa0, P(">BHBBH", 0x4c, 7, 8, 2, len(L)))
            s.body = "".join(s.card(*x, w.get(7, 0)) for x in L[first:first + most]).encode()
        piece, s.body = s.body[:400], s.body[400:]
        return out(0x90 if s.body else 0xa0, head + P(">BH", 0x48 if s.body else 0x49, 3 + len(piece)) + piece)
    def card(s, who, call, new):
        """as an Android phone writes it: version 2.1 with every byte of a foreign letter as =XX, or 3.0; the name whole (FN) and in its parts (N: family; given; middle)"""
        n = who[0]; q = "" if new or n.isascii() else ";CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE"; w = n.split(); qp = lambda x: "".join(f"={b:02X}" for b in x.encode()) if q else x
        e = qp(n); parts = ";".join(map(qp, (w[-1] if len(w) > 1 else "", w[0] if w else "", " ".join(w[1:-1]))))
        return "\r\n".join(["BEGIN:VCARD", "VERSION:" + ("3.0" if new else "2.1"), f"N{q}:{parts};;", f"FN{q}:{e}", *[f"TEL;{'TYPE=' if new else ''}{k}:{x}" for x, k in zip(who[1:], ("CELL", "HOME", "WORK"))], *([call] if call else []), "END:VCARD", ""])
    def modem(s, c, dlci, b):
        s.dlc[dlci] = s.dlc.get(dlci, b"") + b
        while b"\r" in s.dlc[dlci]:
            l, s.dlc[dlci] = s.dlc[dlci].split(b"\r", 1); l = l.strip().decode("latin-1")
            if not l: continue
            s.hfp = (c, dlci); s.answer(l.upper())
            u = l.upper(); r = {"AT+BRSF": "+BRSF: 352", "AT+CIND=?": '+CIND: ("service",(0,1)),("call",(0,1)),("callsetup",(0-3)),("callheld",(0-2)),("signal",(0-5)),("roam",(0,1)),("battchg",(0-5))', "AT+CIND?": "+CIND: 1,0,0,0,4,0,5",
                 "AT+COPS?": '+COPS: 0,0,"TEST"', "AT+CHLD=?": "+CHLD: (0,1,2,3)", "AT+CGMI": "TEST", "AT+CGMM": "TEST"}
            a = next((v for k, v in r.items() if u.startswith(k)), None); bad = u.startswith(("AT+CPB", "AT+BVRA", "AT+CSCS", "AT+BIA", "AT+CNUM", "AT+CMG", "AT+CNMI", "AT+CMGF", "AT+CPMS")); dbg("modem:", l, "->", a or ("ERROR" if bad else "OK"))
            if a: s.rf(c, dlci, 0xef, f"\r\n{a}\r\n".encode(), credit=1)
            s.rf(c, dlci, 0xef, b"\r\nERROR\r\n" if bad else b"\r\nOK\r\n")
    def say_hf(s, *lines):
        for l in lines: s.rf(*s.hfp, 0xef, f"\r\n{l}\r\n".encode(), credit=1)
    def ring(s, who="", again=0):
        """somebody calls: rings every 3 seconds until it is answered or over"""
        if not s.hfp: say("no hands-free connection"); return
        if again and again != s.call_no: return                              # an earlier call, over by now
        if not again: s.call_no = getattr(s, "call_no", 0) + 1; again = s.call_no
        if not s.calling: s.calling = 1; say("a call comes in"); s.was_on = s.player.on; s.player.play(False); s.say_hf("+CIEV: 3,1")
        if s.calling == 1: s.say_hf("RING", '+CLIP: "' + (who or "0123456789") + '",129'); s.chip.later(3, lambda: s.calling == 1 and s.ring(who, again))
    def hangup(s):
        if s.calling: s.say_hf(*(["+CIEV: 2,0"] if s.calling == 2 else []), "+CIEV: 3,0"); s.calling = 0; say("the call is over"); s.player.play(s.was_on)
    def answer(s, u):
        if u.startswith("ATA") and s.calling == 1: s.calling = 2; say("the radio takes the call"); s.chip.later(0.1, lambda: s.say_hf("+CIEV: 2,1", "+CIEV: 3,0"))
        elif u.startswith("AT+CHUP") and s.calling: say("the radio ends the call"); s.chip.later(0.1, s.hangup)
    # ---- AVDTP: the sound channel; the sound itself is not sent
    SBC = bytes.fromhex("0100 0706 0000 2115 0235".replace(" ", ""))
    CAPS = bytes.fromhex("0100 0706 0000 ffff 0235".replace(" ", ""))
    def av_first(s, c): s.av_ask(c, 1)
    def av_ask(s, c, sig, d=b""): s.label = s.label + 1 & 15; s.l2(c.far, bytes([s.label << 4, sig]) + d)
    def av_stream(s, c, d):
        if s.find(0x19) is not c: return
        lab, typ, sig = d[0] >> 4, d[0] & 3, d[1] & 63; v = d[2:]
        if typ == 0:
            dbg("sound channel: radio asks", sig, v.hex()); ans = {1: b"\x04\x00", 2: s.CAPS, 12: s.CAPS, 4: s.SBC}.get(sig, b"")
            if sig == 13: ans = b""
            s.l2(c.far, bytes([lab << 4 | (2 if sig in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13) else 1), sig]) + ans)
            if sig == 3: s.sep = v[1] >> 2
            elif sig == 7: s.streaming = True; say("the radio wants the sound"); s.player.play(True)
            elif sig == 9: s.streaming = False
        elif typ == 2:
            if sig == 1:
                x = [v[i] >> 2 for i in range(0, len(v), 2) if not v[i] & 2 and v[i + 1] & 8 and v[i + 1] >> 4 == 0]
                if x: s.sep = x[0]; s.av_ask(c, 2, bytes([s.sep << 2]))
            elif sig == 2: s.av_ask(c, 3, bytes([s.sep << 2, 1 << 2]) + s.SBC)
            elif sig == 3: s.av_ask(c, 6, bytes([s.sep << 2]))
            elif sig == 6: s.open(0x19); s.player.on and s.chip.later(1, s.stream)
            elif sig == 7: s.streaming = True; say("the sound channel runs")
        else: say("the radio refuses the sound step", sig, v.hex())
    def stream(s):
        c = s.find(0x19)
        if c and s.sep and not s.streaming: s.av_ask(c, 7, bytes([s.sep << 2]))
    # ---- AVCTP and AVRCP: buttons, song names, length and position
    def av_control(s, c, d):
        lab, kind = d[0] >> 4, d[0] >> 1 & 1; v = d[3:]
        if kind: return
        ctype, sub, op = v[0], v[1], v[2]; back = lambda ct, b: s.l2(c.far, bytes([lab << 4 | 2]) + d[1:3] + bytes([ct, sub, op]) + b)
        if op == 0x30: back(12, bytes.fromhex("0748001958"))
        elif op == 0x31: back(12, bytes.fromhex("0748ffffff"))
        elif op == 0x7c: back(9, v[3:]); s.player.key(v[3] & 0x7f, not v[3] & 0x80)
        elif op == 0:
            pdu, n = v[6], U(">H", v, 8)[0]; a = v[10:10 + n]; ans = lambda b, ct=12: back(ct, v[3:7] + b"\0" + P(">H", len(b)) + b); pl = s.player
            if pdu != 0x30: dbg("songs: radio asks", hex(pdu), a.hex())
            if pdu == 0x10: ans(b"\2\1\0\x19\x58" if a[0] == 2 else bytes([3, len(pl.EVENTS)]) + bytes(pl.EVENTS))
            elif pdu == 0x20:
                ids = [U(">I", a, 9 + 4 * i)[0] for i in range(a[8])] or [1, 2, 3, 4, 5, 6, 7]; t = pl.tags(); b = b"".join(P(">IHH", i, 106, len(t.get(i, b""))) + t.get(i, b"") for i in ids)
                s.long(c, back, v, bytes([len(ids)]) + b); say("the radio asks for the song:", pl.song()[0])
            elif pdu == 0x40: s.long(c, back, v, None)
            elif pdu == 0x41: s.rest = b""; ans(b"")
            elif pdu == 0x30: ln, pos, st = pl.where(); say(f"the radio asks where the song is: {pos} of {ln} ms"); ans(P(">IIB", ln & 0xffffffff, pos & 0xffffffff, st))
            elif pdu == 0x31 and a[0] in pl.EVENTS: s.notify[a[0]] = (c, d[1:3], v[3:6], lab, U(">I", a, 1)[0]); s.tell(a[0], 15)
            elif pdu == 0x50: ans(a[:1])
            elif pdu in (0x17, 0x18, 0x12, 0x14): ans(b"")
            else: back(10, v[3:7] + b"\0\0\1\0" if pdu not in (0x11, 0x13) else v[3:7] + b"\0\0\1\1")
        else: back(8, v[3:])
    def long(s, c, back, v, b):
        first = b is not None
        if first: s.rest = b
        room = min(500, c.mtu - 13); piece, s.rest = s.rest[:room], s.rest[room:]; kind = (1 if s.rest else 0) if first else (2 if s.rest else 3)
        back(12, v[3:6] + (b"\x20" if first else b"\x20") + bytes([kind]) + P(">H", len(piece)) + piece)
    def tell(s, ev, ct=13):
        if ev not in s.notify: return
        c, pid, com, lab, _ = s.notify[ev]; ln, pos, st = s.player.where(); b = bytes([ev]) + {1: bytes([st]), 2: P(">Q", s.player.i), 5: P(">I", pos & 0xffffffff), 13: b""}.get(ev, b"")
        if ct == 13: del s.notify[ev]
        s.l2(c.far, bytes([lab << 4 | 2]) + pid + bytes([ct, 0x48, 0]) + com + b"\x31\0" + P(">H", len(b)) + b)

class Player:
    """The songs and where the current one is."""
    EVENTS = [1, 2, 5]
    def __init__(s, phone): s.ph = phone; s.list = list(SONGS); s.i = 0; s.on = True; s.at = 0.0; s.t = now(); s.nopos = False; s.t_pos = 0
    def start(s): s.t = now()
    def pos(s): return s.at + (now() - s.t if s.on else 0)
    def song(s): return s.list[s.i % len(s.list)]
    def where(s): return (0xffffffff, 0xffffffff, 1 if s.on else 2) if s.nopos else (int(s.song()[3] * 1000), int(max(0, min(s.pos(), s.song()[3] or 1e6)) * 1000), 1 if s.on else 2)
    def tags(s): t = s.song(); return {1: t[0].encode(), 2: t[1].encode(), 3: t[2].encode(), 4: str(s.i % len(s.list) + 1).encode(), 5: str(len(s.list)).encode(), 6: b"", 7: str(int(t[3] * 1000)).encode()}
    def play(s, on):
        if on != s.on: s.at, s.t, s.on = s.pos(), now(), on; say("playing" if on else "paused"); s.ph.tell(1)
    def go(s, i): s.i = i % len(s.list); s.at, s.t = 0.0, now(); say("song:", *s.song()); s.ph.tell(2)
    def seek(s, x): s.at, s.t = float(x), now(); say("position:", x); s.ph.tell(5)
    def key(s, k, down):
        n = {0x44: "play", 0x46: "pause", 0x45: "stop", 0x4b: "next", 0x4c: "previous", 0x49: "forward", 0x48: "back"}.get(k, hex(k))
        if down: say("button on the radio:", n)
        if down and k in (0x44, 0x46, 0x45): s.play(k == 0x44)
        elif down and k == 0x4b: s.go(s.i + 1)
        elif down and k == 0x4c: s.seek(0) if s.pos() > 3 else s.go(s.i - 1)
    def clock(s):
        if s.on and s.pos() >= s.song()[3] and not s.nopos: s.go(s.i + 1)
        if 5 in s.ph.notify and now() > s.t_pos: s.t_pos = now() + max(1, s.ph.notify[5][4]); s.ph.tell(5)
    def command(s, l):
        w, _, x = l.partition(" "); ph = s.ph
        if w == "next": s.go(s.i + 1)
        elif w == "prev": s.go(s.i - 1)
        elif w == "song": s.go(int(x))
        elif w in ("play", "pause"): s.play(w == "play")
        elif w == "seek": s.seek(float(x))
        elif w == "title": s.list[s.i % len(s.list)] = (x,) + tuple(s.song()[1:]); ph.tell(2)
        elif w in ("nopos", "pos"): s.nopos = w == "nopos"; ph.tell(2)
        elif w == "ring": ph.ring(x)
        elif w == "hangup": ph.hangup()
        elif w == "disconnect": say("the phone goes away"); ph.there = False; ph.chip.drop()
        elif w == "connect": ph.there = True; ph.known = True; ph.call()
        elif w: say("command not known:", l)

class RealPlayer(Player):
    """The Android phone on the cable: its current song is read through adb once a second, buttons are sent to it. The length of the song is in
    the phone's report about its own Bluetooth, so Bluetooth has to be on there; without it the radio gets the position only."""
    KEYS = {0x44: "play", 0x46: "pause", 0x45: "stop", 0x4b: "next", 0x4c: "previous"}
    def __init__(s, phone): super().__init__(phone); s.list = [("", "", "", 0)]; s.on = False; s.news = None; s.desc = None; s.names = ("", "", "", 0); s.tries = 0; threading.Thread(target=s.watch, daemon=True).start()
    def start(s): pass                                                       # it plays already
    def adb(s, *a): return subprocess.run([A.adb, "shell", *a], capture_output=True, creationflags=0x08000000).stdout.decode("utf-8", "replace").replace("\r\n", "\n")
    @staticmethod
    def session(t):
        """what 'dumpsys media_session' says about the player that plays, or else about the last one: plays, position, speed, time of that, description"""
        best = None
        for b in re.split(r"\n(?=    \S[^\n]*\n      ownerPid)", t)[1:]:
            m = re.search(r"state=PlaybackState \{state=(?:\w+\()?(\d+)\)?, position=(-?\d+).*?speed=([\d.]+), updated=(\d+)", b); d = re.search(r"metadata: size=\d+, description=([^\n]*)", b)
            if m and d and (best is None or m[1] == "3"):
                best = (m[1] == "3", int(m[2]), float(m[3]), int(m[4]), d[1].strip())
                if m[1] == "3": break
        return best
    @staticmethod
    def song_of(desc, t):
        """title, artist, album and seconds from 'dumpsys bluetooth_manager' for this description, or what can be read from the description alone"""
        l = [(*m.groups()[:3], int(m[4]) / 1000) for m in re.finditer(r'title="(.*?)" artist="(.*?)" album="(.*?)" duration="?(\d+)', t)]
        for x in l:
            if ", ".join(x[:3]) == desc: return x
        for x in l:
            if x[0] and desc.startswith(x[0] + ", "): return x
        p = [x if x != "null" else "" for x in desc.rsplit(", ", 2)]; return (*(p + [""] * (3 - len(p))), 0)
    def read(s):
        t = s.adb("cat /proc/uptime; dumpsys media_session"); up = float(t.split()[0]) * 1000 if t[:1].isdigit() else 0; b = s.session(t)
        if b and b[4] != s.desc: s.desc = b[4]; s.tries = 3
        if b and s.tries:
            s.names = s.song_of(b[4], s.adb("dumpsys bluetooth_manager | grep -a duration=")); s.tries = 0 if s.names[3] else s.tries - 1
        return b and (*b[:4], s.names), up
    def watch(s):
        while True:
            try: s.news = (s.read(), now())
            except Exception as e: say("adb:", e)
            time.sleep(1)
    def clock(s):
        n, s.news = s.news, None
        if n and n[0][0]:
            (on, pos, speed, upd, new), up = n[0]; at = max(0, pos + (up - upd) * speed if on else pos) / 1000 + (now() - n[1] if on else 0)
            if new != s.song(): s.list = [new]; s.i += 1; s.at, s.t = at, now(); say("the phone plays:", *new); s.ph.tell(2)
            if on != s.on: s.at, s.t, s.on = at, now(), on; say("playing" if on else "paused"); s.ph.tell(1)
            elif abs(s.pos() - at) > 1.5: s.seek(at)
    def key(s, k, down):
        if down and k in s.KEYS: say("button on the radio:", s.KEYS[k]); threading.Thread(target=s.adb, args=("cmd", "media_session", "dispatch", s.KEYS[k]), daemon=True).start()

def main():
    ls = socket.create_server(("127.0.0.1", A.port)); say("waiting for the radio on port", A.port); ctl = Path(A.control) if A.control else None; seen = ctl.stat().st_size if ctl and ctl.exists() else 0; known = not A.new
    while True:
        sock, _ = ls.accept(); sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1); say("the radio is on"); chip = Chip(sock); chip.phone.known = known
        try:
            while True:
                if select.select([sock], [], [], 0.01)[0]:
                    d = sock.recv(65536)
                    if not d: break
                    chip.link.feed(d)
                chip.clock(); chip.phone.player.clock()
                if ctl and ctl.exists() and ctl.stat().st_size > seen:
                    with open(ctl, "rb") as f: f.seek(seen); t = f.read()
                    seen += len(t)
                    for l in t.decode("utf-8", "replace").splitlines():
                        if l.strip() == "exit": return
                        chip.phone.player.command(l.strip())
        except OSError: pass
        known = chip.phone.known; say("the radio is off")
if __name__ == "__main__":
    A = ap.parse_args(); sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    if A.songs: SONGS = [(*[x.strip() for x in l.split("|")][:3], float(l.split("|")[3])) for l in Path(A.songs).read_text("utf-8-sig").splitlines() if l.count("|") == 3]
    if A.book: BOOK = [tuple(x.strip() for x in l.split("|")) for l in Path(A.book).read_text("utf-8-sig").splitlines() if "|" in l]; CALLS = {k: [i for i in v if i < len(BOOK)] for k, v in CALLS.items()}
    if A.real: Player = RealPlayer
    main()
