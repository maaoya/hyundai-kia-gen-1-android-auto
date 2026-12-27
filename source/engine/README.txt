The map-only Android Auto engine for the i40 (LG GEN15 radio)

A modified version of Hyundai-Gen15-AA-Mod 0.7.1, Copyright (C) 2026 kvonloraque, GPL-3.0
(https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod). Modified 2026-12-27. GPL-3.0 applies to this version as well.
The untouched original is release 0.7.1 of that project.

WHAT IS MODIFIED
service\  -> HyundaiDiag103.exe (build_service.py)
  - Relay link only. Test modes, microphone recording and the other links are gone.
  - Channels: touch, picture, spoken guidance. A microphone is announced because the phone refuses to connect without one, but it
    is never opened. Phone music and system sounds are announced only if MUSIC.TXT is in the Hyundai147 folder.
  - Google Maps is opened on the phone (key 65538) when the connection starts and each time MAP is pressed.
  - Data is decrypted in place and written straight into the player's ring buffer; frames are parsed without a copy.
  - The answer to a picture is held back while the player is more than 3 pictures behind (400 ms at most), so that the phone skips
    pictures instead of the delay growing.
  - A key frame is asked for again if none came, or after a dropped picture.
  - No writes to the memory card while connected. Shorter waits before a new connection. A goodbye is sent after errors too.
tls\  -> HyundaiTLS15.dll (build_tls.py), Mbed TLS 3.6
  - ChaCha20-Poly1305 with 32-bit code of our own is preferred: the lightest cipher the phone accepts.
  - Random numbers from CeGenRandom, no second check of the key pair, faster big-number code: shorter connection time.

NOT MODIFIED: HyundaiCapture103.dll (USB driver) and HyundaiPlay103.exe (player, uses the radio's own decoder) of release 0.7.1.

The folder app is the app itself (Herbert.exe) and its setup program, written for this project, GPL-3.0.
The folder emulator/phone has the stand-ins for USB driver and player; they are for the emulator only and never go into the car.
