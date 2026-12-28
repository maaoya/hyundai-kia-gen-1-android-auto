"""The changes to the player. Its source is radio/player of Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0). A few instructions are replaced, nothing
else in the program moves. The same in the source:

1. A finger held on the top left corner of the picture does not close it any more (the NAV button opens the app's main screen instead).
     raw_live.c, live_should_close:   now-live_hold_t>=(live_car?2000UL:LIVE_HOLD_MS)  ->  now-live_hold_t>=(live_car?0x7fff0000UL:LIVE_HOLD_MS)

2. The picture comes to the screen only when it is complete. The player's window used to lie on top from the start: black at first, then in
   the dark yellow that stands for "here comes the video", and half a second later the video was switched on. Now the window waits under
   the app's page and comes to the top when the video is on.
     raw_live.c, live_geometry:            SetWindowPos(w,(HWND)-1,0,0,0,0,3)  ->  SetWindowPos(w,(HWND)1,0,0,0,0,3)
     display_trace.c, try_enable_overlay:  field(...result...);flush();        ->  field(...result...);if(result>0)SetWindowPos(media_window,(HWND)-1,0,0,0,0,0x13);
   The first picture that the renderer shows is an empty one of its own, so the video is switched on with the second, the first one from
   the phone. If none comes in 3 seconds, it is switched on as before.
     display_trace.c, try_enable_overlay:  present_count<=0  ->  present_count<=0||(present_count==1&&GetTickCount()-media_start<3000)

3. The way back in the same order: the player's window goes first, and the video is switched off when the screen under it has been drawn
   again, that is when the dark yellow is gone at five points from the top to the bottom (0.4 seconds at most). Before, the dark yellow was
   seen until the log had been written to the memory card and the window went away.
     media_live.c, movie_proc, WM_TIMER:   if(live_car){hide_owned_overlay();ShowWindow(w,0);}field(...);flush();DestroyWindow(w);  ->
       if(live_car&&overlay_dc){int(*pixel)(HDC,int,int)=GetProcAddressW(GetModuleHandleW(L"coredll.dll"),L"GetPixel");int c,y,tries=20;
        if(pixel){c=pixel(overlay_dc,60,40);ShowWindow(w,0);for(y=40;y<480&&tries-->0;)if(pixel(overlay_dc,y+y/2,y)==c)pause(20);else y+=100;pause(30);}
        hide_owned_overlay();}DestroyWindow(w);                       (pause(ms) is WaitForSingleObject((HANDLE)0x42,ms): 0x42 is the player itself)

usage: patch_player.py <HyundaiPlay103.exe of release 0.7.1> <out.exe>"""
import hashlib, struct, sys
from pathlib import Path
ORIGINAL = "13ee0a35d5bcba0bbc7b251991d50c3d8b489d1bfb9dcbfe7fe4fd53fc2e7a27"
CHANGES = [                                                                  # place in the file, new instructions
    (0x4DC0, [0x3C057FFF]),                                                  # lui $a1, 0x7fff
    (0x0F60, [0x24050001]),                                                  # addiu $a1, $zero, 1
    (0x70B4, [0x8C217484, 0x2421FFFF, 0x1820002A]),                          # lw $at, present_count; $at -= 1; blez $at, 0x17d68
    (0x7130, [0x1A000024, 0x00000000,                                        # blez $s0, 0x17dc4: the video is not on yet
              0x3C010002, 0x8C247430,                                        # lw $a0, media_window
              0x2405FFFF, 0x24060000, 0x24070000, 0xAFA00010, 0xAFA00014,    # HWND_TOPMOST, 0, 0, 0, 0
              0x24080013, 0x0C0078E8, 0xAFA80018,                            # SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE; jal SetWindowPos
              0x10000018, 0x00000000,                                        # b 0x17dc4
              0x04200019, 0x00000000,                                        # 0x17d68: bltz $at, 0x17dd0: nothing shown yet
              0x0C0078A4, 0x00000000,                                        # jal GetTickCount
              0x3C010002, 0x8C217434, 0x00410823, 0x2C210BB8,                # lw $at, media_start; $at = $v0 - $at; $at = $at < 3000
              0x14200011, 0x00000000,                                        # bnez $at, 0x17dd0: wait for the phone's first picture
              0x1000FFCE, 0x00000000]),                                      # b 0x17ccc: switch it on
    (0x4B18, [0x1020002F, 0x00000000,                                        # beqz $at, 0x157d8: not in the car
              0x3C040002, 0x0C00789C, 0x24840560,                            # jal GetModuleHandleW(coredll.dll)
              0x00402025, 0x3C050002, 0x0C0078A0, 0x24A5044A,                # jal GetProcAddressW(.., GetPixel)
              0x00408825, 0x3C010032, 0x8C32748C,                            # $s1 = GetPixel; lw $s2, overlay_dc
              0x12400023, 0x02402025, 0x1220001D, 0x2405003C,                # no video on: 0x157d8; no GetPixel: 0x157c8
              0x0220F809, 0x24060028, 0x00409825,                            # $s3 = the dark yellow, at 60, 40
              0x02002025, 0x0C0078EC, 0x24050000,                            # jal ShowWindow($s0, 0)
              0x24140014, 0x24150028,                                        # $s4 = 20 tries; $s5 = 40, the line on the screen
              0x02402025, 0x00152842, 0x00B52821, 0x0220F809, 0x02A03025,    # 0x15778: GetPixel($s2, $s5 * 1.5, $s5)
              0x14530008, 0x2694FFFF,                                        # another colour: 0x157b0; $s4 -= 1
              0x24040042, 0x0C0078FC, 0x24050014,                            # a pause of 20 ms
              0x1E80FFF5, 0x00000000, 0x10000007, 0x00000000,                # $s4 > 0: 0x15778, else 0x157c8
              0x26B50064, 0x2EA101E0, 0x1420FFEF,                            # 0x157b0: $s5 += 100; $s5 < 480: 0x15778
              0x24040042, 0x0C0078FC, 0x2405001E,                            # a pause of 30 ms
              0x0C005F7B, 0x00000000, 0x00000000, 0x00000000]),              # 0x157c8: jal hide_owned_overlay; on to DestroyWindow
]
NAME = (0xEE4A, "GetPixel\0".encode("utf-16le"))                              # over the log line "Automatic close after interval: ", which is not written any more
b = bytearray(Path(sys.argv[1]).read_bytes())
if hashlib.sha256(b).hexdigest() != ORIGINAL: sys.exit("this is not the player of release 0.7.1")
for at, new in CHANGES + [NAME]:
    if isinstance(new, list): new = struct.pack(f"<{len(new)}I", *new)
    b[at:at + len(new)] = new
Path(sys.argv[2]).write_bytes(b); print("player", hashlib.sha256(b).hexdigest()[:12])
