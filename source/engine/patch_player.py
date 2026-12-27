"""The only change to the player: a finger held on the top left corner of the picture does not close it any more (the NAV button opens
the app's main screen instead). The player's source is radio/player of Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0); this is the same as

  raw_live.c, live_should_close:   if(live_hold_on&&now-live_hold_t>=(live_car?2000UL:LIVE_HOLD_MS)){...
  changed to                       if(live_hold_on&&now-live_hold_t>=(live_car?0x7fff0000UL:LIVE_HOLD_MS)){...

One instruction is replaced, so nothing else in the program moves. usage: patch_player.py <HyundaiPlay103.exe of release 0.7.1> <out.exe>"""
import hashlib, struct, sys
from pathlib import Path
ORIGINAL = "13ee0a35d5bcba0bbc7b251991d50c3d8b489d1bfb9dcbfe7fe4fd53fc2e7a27"
AT, OLD, NEW = 0x4DC0, 0x240507D0, 0x3C057FFF                               # addiu $a1, $zero, 2000  ->  lui $a1, 0x7fff
b = bytearray(Path(sys.argv[1]).read_bytes())
if hashlib.sha256(b).hexdigest() != ORIGINAL: sys.exit("this is not the player of release 0.7.1")
assert struct.unpack_from("<I", b, AT)[0] == OLD
struct.pack_into("<I", b, AT, NEW); Path(sys.argv[2]).write_bytes(b); print("player", hashlib.sha256(b).hexdigest()[:12])