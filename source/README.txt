BUILDING FROM SOURCE

  app\        The Android Auto app (Herbert.exe) and its setup program (Setup.exe), for Hyundai and Kia
  engine\     The Android Auto engine for maps only, changed from Hyundai-Gen15-AA-Mod 0.7.1 (see its README.txt)
  bluetooth\  Arabic and a time line in the radio's own Bluetooth pages: a separate update with its own setup program
  build.py    Builds Windows CE 6 MIPS programs with clang, no Microsoft tools
  emulator\   The PC emulator of the radio

You need Windows, Python 3 and:   pip install ziglang==0.17.1

The emulator and the Bluetooth update need nothing else:
  python source\emulator\build.py                 release\Emulator\GEN15 Radio Emulator.exe
  python source\bluetooth\make.py                 i40bt.dll and Setup.exe of the Bluetooth update

For Android Auto unpack these two into a folder "thirdparty" next to "source":
  Hyundai-Gen15-AA-Mod-0.7.1\                      https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod, version 0.7.1
  mbedtls-82e69999f91126589a28b70dd75b69fbcabe2711\  https://github.com/Mbed-TLS/mbedtls, that commit
then:
  python source\app\make.py                       Herbert.exe and Setup.exe (with -DALWAYSLOG: Herbert.exe of "USB stick DEBUG")
  python source\engine\build_service.py           HyundaiDiag103.exe
  python source\engine\build_driver.py            HyundaiCapture103.dll
  python source\engine\tls\build_tls.py           HyundaiTLS15.dll
  python source\engine\patch_player.py <HyundaiPlay103.exe of release 0.7.1> <new file>      HyundaiPlay103.exe
ABERAHAM.exe on the stick is a copy of Setup.exe. The logo on the main screen is app\logo.png, turned into logo.h by gen_logo.py.
Hyundai and Kia: it is one program with two looks (app\look.h, look_kia). Setup asks for the make and leaves the answer, h or k, in
\Storage Card\HKAA\LOOK.TXT. The app reads it when it starts, and tells the engine which make the phone should see (NAVCTL.kia).
The results are byte for byte the programs in "release\Android Auto app\USB stick".

THE BLUETOOTH UPDATE: ARABIC, A TIME LINE, THE SAVED PHONES (bluetooth\)
This is a product of its own. It has nothing to do with Android Auto: neither needs the other, and neither touches the other's files.
The stock software has no Arabic letters: song titles and names show as squares, and its music page has no time line. This adds both.
While it tries to reach the last phone, for up to four minutes, no other one can be chosen. Now the page "Connecting" has a button for that.
Setup changes two files of the radio for it: \Storage Card\System\Homer.exe (the Bluetooth pages) and Blue.exe (the connection). When they
start, they load i40bt.dll, which lies next to them. Nothing else in the two files is changed. Never put them into this repository: they
belong to LG. Setup changes the ones that are on the radio.
  bluetooth.c     the library i40bt.dll: draws Arabic lines and whole song names (Homer.exe), keeps whole names and the time of the song (Blue.exe)
  timeline.h      the time line on the music page, drawn by the library in Homer.exe
  saved.h         the button "View Bluetooth device list" on the page "Connecting": ends the trying (Blue.exe), opens the list (Homer.exe)
  bluetooth.h     what the library in the two programs shares, and the safety net (see below)
  patch.h         the change itself: what is added to a file, how to undo it, how a program is recognised
  gen_stock.py    makes stock_data.h (checksums and places, no code) from a folder with the original Homer.exe and Blue.exe
  setup.c         the setup program, with files.h (backup, change and way back) and pages.h (its touch pages)
  arabic.h        joins the letters, puts them in order from right to left and draws them; arabic_data.h has their outlines
  gen_arabic.py   makes arabic_data.h from Noto Sans Arabic (SIL Open Font License 1.1, NotoSansArabic-OFL.txt)
Only app\look.h, the drawing of buttons and backgrounds, is used by both setup programs. ABERAHAM.exe on the stick is a copy of Setup.exe.
The programs are recognised by the functions that are used, not by the whole file. If one of these functions is another one, setup leaves
both files alone.

The way back:
  - The originals are kept on the radio in \Storage Card\I40BT backup and on the stick in ArabicBluetooth\BACKUP. "Restore" in setup puts
    them back. Is a backup missing or damaged, the original is made again out of the changed file and compared by checksum.
  - The files change places after the stock programs have been closed, just before the restart. The new ones are written and compared before.
  - The radio starts without these two programs, or with damaged ones; only Bluetooth is missing then, and setup can be started.
  - An endless loop in the library would slow down the whole radio so much that it stays black. So the library watches itself: if something
    of it takes longer than 5 seconds, it leaves a note, ends the Bluetooth program it is in and keeps out until setup is run again.
  - The first start after a change is a trial, with a note on the drive (BT1.TXT to BT4.TXT in \Storage Card\I40BT, see bluetooth.h). After
    two bad starts the library keeps out until setup is run again, and the two programs run as they always did.

EMULATOR, FOR DEVELOPERS
  package.c   reads upgrade.lgu and builds the radio's drive     home.c   start window
  gen15emu.c  processor and devices of the radio                 win.c    radio window and buttons
  tools\      look into drive images and programs (pip install capstone)

Started as  gen15emu <NK.bin> 0 NUL <drive.img>  it skips the start window and is controlled by settings in the
environment (see main() in gen15emu.c) and by a control file (see win.c): tap, key, shot.

Android Auto in the emulator: the USB controller is emulated (ehci.h), so the radio's own USB software and the real driver run
as they are. What is plugged in is played by a program on the PC (pip install av pillow cryptography):
  python source\emulator\phone\usbphone.py          a test phone with a moving test picture
  python source\emulator\phone\usbphone.py --real   a real phone on the PC's USB cable, with its own Android Auto (needs adb)
Start it first, then the emulator with GEN15_PHONE=5299 in the environment. GEN15_USBFAULT="500,0" plays the damaged bytes of a
real radio. Only the video decoder is missing: playstub.c takes the place of HyundaiPlay103.exe in the folder Hyundai147 of the
emulated drive. It is for the emulator only and must never go into a car. To build it:
  python source\build.py source\emulator\phone\playstub.c HyundaiPlay103.exe -Isource\engine\service

Bluetooth in the emulator: the radio's Bluetooth chip is played by a program on the PC (bt.h passes the bytes on), with a phone behind it:
music with titles and times, phone book, calling lists and calls. The radio's own Bluetooth software runs as it is.
  python source\emulator\phone\btphone.py          a test phone with Arabic songs and contacts; its first lines list all options
  python source\emulator\phone\btphone.py --real   the songs that a real phone on the PC's USB cable is playing (needs adb)
Start it first, then the emulator with GEN15_BT=5399 in the environment. GEN15_BT and GEN15_PHONE can be used together.
