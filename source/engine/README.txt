The Android Auto engine for Hyundai and Kia (LG GEN15 radio)

A modified version of Hyundai-Gen15-AA-Mod 0.7.1, Copyright (C) 2026 kvonloraque, GPL-3.0
(https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod). Last modified 2026-12-28. GPL-3.0 applies to this version as well.
The untouched original is release 0.7.1 of that project.

DIRECT LINK, NO APP ON THE PHONE
The original sends everything through a helper app on the phone, which repeats what the radio's USB has damaged: now and then a
byte at the end of a transfer arrives wrong. This version talks to the phone's own Android Auto, and deals with the cause:
  - The radio's USB software (USBware) uses a buffer directly only if it is given the physical address. The original driver gave
    the virtual address alone. USBware then copies the data through memory of its own, and that copy ends in single bytes when the
    length is not a multiple of four. The byte that arrived wrong was always the first of those.
  - The driver now has its own uncached memory with both addresses, used in whole 32-bit words only, and compares every word.
  - Every transfer to the phone is a multiple of four bytes long. Messages are padded with a field that the phone skips.
  - The phone's transfers have any length. A wrong last byte is always in the 16 byte check value at the end of a TLS record, never
    in the content. The TLS layer lets up to four wrong bytes there pass and counts them (tls\damage.c). This gives up TLS's
    protection against somebody who changes the data on the cable between phone and radio.
  - After a session the phone does not listen any more until its USB has been disconnected. The driver resets the port for that.
Tested on the emulator with the radio's original USB software and a real phone (Galaxy S21), and in one real i40 (Galaxy S23 Ultra).

WHAT ELSE IS MODIFIED
service\  -> HyundaiDiag103.exe (build_service.py)
  - The link is usb103.c. The link through the helper app, and the test modes are gone.
  - Channels: touch, picture, music, spoken guidance, system sounds. The microphone is opened only while the phone listens
    (Google Assistant): 16 kHz mono from the radio's wave input 1.
  - Music from the phone is heard only while the radio's audio source is Bluetooth. When music arrives during FM, AM or AUX, the engine
    asks the app to switch the source (NAVCTL.play, see app\sound.h). When the source leaves Bluetooth, the phone is told to pause.
    With NAVCTL.no_music (a switch in the app's settings) the music channel is not offered: the phone plays its music itself.
  - The voice button of the steering wheel is sent to the phone as key 84 (NAVCTL.assist): it opens the Assistant.
  - Other keys from the app (NAVCTL.key): 87 and 88 are the next and the previous song.
  - Day and night (sensor 10): the app decides as the radio does for its own map (NAVCTL.night, night_tick in app\hkaa.c), and the phone
    is told at the start and at every change. The original always said "day".
  - The phone shows the real name of the car (sd_car in aa103.c). The app reads the number of the model from the radio's main program
    (NAVCTL.car). The phone knows a car again by this name, so the i40 keeps the one it had in the first versions.
  - Google Maps is opened on the phone (key 65538) when the connection starts and each time MAP is pressed.
  - Data is decrypted in place and written straight into the player's ring buffer; frames are parsed without a copy.
  - The answer to a picture is held back while the player is more than 3 pictures behind (400 ms at most), so that the phone skips
    pictures instead of the delay growing.
  - A key frame is asked for again if none came, or after a dropped picture.
  - The radio's decoder refuses H.264 level 3.2 and higher. If the phone announces one, it is changed to 3.0 on the way to the player.
  - Debug version (build_service.py <out.exe> -DMAPLOG, watch103.c): the player runs under a debugger, and every start of the map is
    written to MAPLOG.TXT when it ends. It is in "release\CarPlay and Android Auto\USB stick DEBUG". The setup's button "Save log"
    copies the logs to the stick.
  - The two decoder files from the radio's firmware have no relocations. If their addresses are taken, as in a real i40, the player
    crashes. The setup now adds the relocations (make_movable in app\setup.c).
  - No writes to the memory card while connected. Shorter waits before a new connection. A goodbye is sent after errors too.
service\HyundaiCapture103.c  -> HyundaiCapture103.dll, the USB driver (build_driver.py)
  - Besides the above: a phone that is already plugged in when the radio starts is taken too, and on any port of the controller.
tls\  -> HyundaiTLS15.dll (build_tls.py), Mbed TLS 3.6
  - ChaCha20-Poly1305 with 32-bit code of our own is preferred: the lightest cipher the phone accepts.
  - Random numbers from CeGenRandom, no second check of the key pair, faster big-number code: shorter connection time.

HyundaiPlay103.exe (player, uses the radio's own decoder) is release 0.7.1 with a few instructions changed. patch_player.py makes
the changes and explains them:
  - A finger held on the top left corner does not close the picture any more. The NAV button opens the app's main screen instead.
  - The picture comes to the screen only when it is complete. Until then the app's page stays.
  - When the picture closes, the screen under it is drawn first, then the video is switched off.

The folder app is the app itself (Herbert.exe) and its setup program, written for this project, GPL-3.0.
emulator\phone\playstub.c is the stand-in for the player; it is for the emulator only and never goes into the car.
