"""Makes stock_data.h: the "prints" (checksums without addresses) of the functions of the stock Bluetooth programs that our library needs, see stock.h.
usage: gen_stock.py <folder with Homer.exe and Blue.exe of the radio, system version 8.2.7>
Only checksums are written, no code of the stock software. The names are those of the .map files that lie next to the programs."""
import json, struct, sys
from pathlib import Path

def load(f):
    b = f.read_bytes(); h = struct.unpack_from("<I", b, 60)[0]; s = h + 24 + struct.unpack_from("<H", b, h + 20)[0]; n, va, _, at = struct.unpack_from("<4I", b, s + 8)
    return list(struct.unpack_from(f"<{n // 4}I", b, at)), 0x10000 + va
def word(w, up):                                                            # the same as print_word() in patch.h; up: set of registers
    op, rs, rt, rd = w >> 26, w >> 21 & 31, w >> 16 & 31, w >> 11 & 31; half = rs in up
    if op in (2, 3): return op << 26
    if op == 15: up.add(rt); return w & 0xffff0000
    if op == 0: (up.add if w & 63 == 0x21 and (half or rt in up) else up.discard)(rd); return w
    if 8 <= op <= 14 or 0x20 <= op <= 0x26: up.discard(rt)
    elif op < 0x28 or op > 0x2e: return w
    return w & 0xffff0000 if half else w
def shape(t):
    up = set(); return [word(w, up) for w in t]
def total(l):
    x = 0x811c9dc5
    for w in l: x = (x ^ w) * 0x01000193 & 0xffffffff
    return x

# what, first and last command of the part that is compared (it must not begin between the two halves of an address); then the addresses in it: name, the command with the lower half, what is added
HOMER = [("phone book: SetPhonebookEntry", 0x24040, 0x24130, [("BOOK", 0x2409c, 0), ("FOUND", 0x24044, 0)]),
    ("calling lists: SetCallingListEntry", 0x13590, 0x135f8, [("CALLS", 0x135ac, 0)]),
    ("calling lists, numbers: CopyCallingListNameToKeypad", 0x12930, 0x12984, [("CALLNUM", 0x1293c, 0x1f68)]),
    ("page of a call", 0x3cb6c, 0x3cc30, [("NAME", 0x3cb70, 0x34), ("NUMBER", 0x3cc24, 0xd90)]),
    ("speed dial: ShortCut", 0x2cb40, 0x2cc3c, [("SCREEN", 0x2cb5c, 0), ("SPEED", 0x2cb84, 0)]),
    ("page of a contact: PhoneSaveBtn", 0x231c0, 0x232b8, [("CONTACT", 0x232a4, 0)]),
    ("music: isTrackInfoDisplayable", 0x55030, 0x55060, [("INFO3", 0x55034, 0), ("INFO4", 0x55044, 0)]),
    ("music: SetNewTrackName, SetNewAlbumName, SetNewTrackArtist", 0x1d920, 0x1dac0, [("TRACK", 0x1d938, 0)]),
    ("music: requestStreamingPlay", 0x550ac, 0x550f0, [("PLAYING", 0x550c0, 0)]),
    ("music: AVRCP_SONGINFO_IND", 0x55cb0, 0x56114, []),
    ("connecting: the clock for the next attempt", 0x69440, 0x694b8, [("RETRY", None, 0)]),
    ("connecting: requestAutoConnection", 0x5205c, 0x520b8, [("TRYING", 0x52070, 0)]),
    ("saved phones: the list opens", 0x5679c, 0x567ec, [("LIST", None, 0), ("SETUP", 0x567a0, 0)]),
    ("page with one button: the finger leaves the screen", 0x3c584, 0x3c6a4, [("PRESS", None, 0), ("POPUP", 0x3c588, 0)]),
    ("Bluetooth settings: RunCommand", 0x46b2c, 0x46c60, [("CHOOSE", None, 0)]),
    ("words of a button: SetButtonTextIndex", 0x4b2d4, 0x4b30c, [("WORDS", None, 0)])]
BLUE = [("names of a song, time: armdMetadataHandleCfm", 0x283a4, 0x2889c, [("SONG", 0x283c8, 0), ("TIMELINE", 0x28864, 0)]),
    ("asks for the time: AvrcpMetadata_GetPlayStatus", 0x28990, 0x28a4c, [("ASK", None, 0), ("LINK", 0x289cc, 0)]),
    ("is a phone connected for music: handleAvDisconnectInd", 0x25940, 0x259e0, [("OPEN", 0x25954, 0)]),
    ("contacts: InitParser", 0x1e8b4, 0x1e92c, [("PARSER", 0x1e8d4, 0), ("HANDLER", 0x1e90c, 0)]),
    ("contacts: CARD_SetUserData, SetPropHandler, SetDataHandler", 0x1a58c, 0x1a5a4, []),
    ("contacts: DataHandler", 0x1d928, 0x1e808, [("CARDFN", None, 0), ("PROPERTY", 0x1d9d4, 0)]),
    ("connecting: AUTO_CONNECTION_REQ", 0x12860, 0x128a8, [("AUTO", 0x1288c, 0), ("DEVICES", 0x12898, 0)])]

# the system calls that our library takes over in them
CALLS = {"HOMER": [("DRAW", "DrawTextW"), ("LOOP", "DispatchMessageW")], "BLUE": [("PRINT", "NKDbgPrintfW"), ("DISPATCH", "DispatchMessageW"), ("COPY", "strncat_s"), ("POST", "PostMessageW")]}
ORD = json.loads((Path(__file__).resolve().parents[1] / "coredll.json").read_text())

out = ["/* made by gen_stock.py - do not edit. Checksums of functions in the radio's Bluetooth programs, see patch.h */", f"enum {{ STOCK_PRINTS = {max(len(HOMER), len(BLUE))} }};"]; data = []
for tag, f, L in (("HOMER", "Homer.exe", HOMER), ("BLUE", "Blue.exe", BLUE)):
    text, va = load(Path(sys.argv[1]) / f); P, Q, N = [], [], []; first = {}
    for i, w in enumerate(text): first.setdefault(word(w, set()), []).append(i)
    for k, (what, a, z, refs) in enumerate(L):
        i, n = (a - va) // 4, (z - a) // 4; s = shape(text[i:i + n]); x = total(s); same = [j for j in first[s[0]] if j + n <= len(text) and total(shape(text[j:j + n])) == x]
        if same != [i]: sys.exit(f"{what}: found {len(same)} times")
        P.append(f"    {{{n}, 0x{s[0]:08X}, 0x{x:08X}}},".ljust(44) + f"/* {what} */")
        for name, lo, add in refs:
            N.append(f"{tag[0]}_{name}")
            if lo is None: Q.append((k, 0xffff, 0, 0)); at = a
            else:
                j = (lo - va) // 4; r = text[j] >> 21 & 31; h = next(h for h in range(j - 1, i - 1, -1) if text[h] >> 26 == 15 and text[h] >> 16 & 31 == r); v = text[j] & 0xffff
                Q.append((k, h - i, j - i, add)); at = (text[h] << 16 & 0xffffffff) + (v - 0x10000 if v & 0x8000 else v) + add
            print(f"{N[-1]:12} {at & 0xffffffff:#x}")
    C = CALLS[tag]; t = tag[0]
    out += [f"enum {{ {', '.join(N)}, {tag}_PLACES,", f"    {', '.join(f'{t}_{n}' + (f' = {tag}_PLACES' if not i else '') for i, (n, _) in enumerate(C))}, {tag}_ALL }};"]
    data += [f"static const PRINT {tag}_PRINT[] = {{", *P, "};", f"static const PLACE {tag}_PLACE[] = {{{', '.join('{%d, %d, %d, %d}' % q for q in Q)}}};", f"static const WORD {tag}_IMPORT[] = {{{', '.join(f'{ORD[n]} /* {n} */' for _, n in C)}}};"]
out += ["#ifndef PLACES_ONLY", *data, "#endif"]
Path(__file__).with_name("stock_data.h").write_bytes(("\n".join(out) + "\n").encode())
