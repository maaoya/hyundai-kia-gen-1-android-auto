BUILDING FROM SOURCE

  app\        The app (Herbert.exe) and its setup program (Setup.exe)
  engine\     The Android Auto engine for maps only, changed from Hyundai-Gen15-AA-Mod 0.7.1 (see its README.txt)
  build.py    Builds Windows CE 6 MIPS programs with clang, no Microsoft tools
  emulator\   The PC emulator of the radio

You need Windows, Python 3 and:   pip install ziglang==0.17.1

The emulator needs nothing else:
  python source\emulator\build.py                 release\Emulator\GEN15 Radio Emulator.exe

For the radio programs unpack these two into a folder "thirdparty" next to "source":
  Hyundai-Gen15-AA-Mod-0.7.1\                      https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod, version 0.7.1
  mbedtls-82e69999f91126589a28b70dd75b69fbcabe2711\  https://github.com/Mbed-TLS/mbedtls, that commit
then:
  python source\app\make.py                       Herbert.exe and Setup.exe
  python source\engine\build_service.py           HyundaiDiag103.exe
  python source\engine\build_driver.py            HyundaiCapture103.dll
  python source\engine\tls\build_tls.py           HyundaiTLS15.dll
ABERAHAM.exe on the stick is a copy of Setup.exe.
The results are byte for byte the programs in "release\Android Auto app\USB stick".

EMULATOR, FOR DEVELOPERS
  package.c   reads upgrade.lgu and builds the radio's drive     home.c   start window
  i40emu.c    processor and devices of the radio                 win.c    radio window and buttons
  tools\      look into drive images and programs (pip install capstone)

Started as  i40emu <NK.bin> 0 NUL <drive.img>  it skips the start window and is controlled by settings in the
environment (see main() in i40emu.c) and by a control file (see win.c): tap, key, shot.

Android Auto in the emulator: the USB controller is emulated (ehci.h), so the radio's own USB software and the real driver run
as they are. What is plugged in is played by a program on the PC (pip install av pillow cryptography):
  python source\emulator\phone\usbphone.py          a test phone with a moving test picture
  python source\emulator\phone\usbphone.py --real   a real phone on the PC's USB cable, with its own Android Auto (needs adb)
Start it first, then the emulator with I40_PHONE=5299 in the environment. I40_USBFAULT="500,0" plays the damaged bytes of a
real radio. Only the video decoder is missing: playstub.c takes the place of HyundaiPlay103.exe in the folder Hyundai147 of the
emulated drive. It is for the emulator only and must never go into a car. To build it:
  python source\build.py source\emulator\phone\playstub.c HyundaiPlay103.exe -Isource\engine\service
