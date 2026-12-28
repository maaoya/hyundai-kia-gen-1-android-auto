# CarPlay for Hyundai and Kia

Apple CarPlay with a cable on the LG GEN15 radio of Hyundai and Kia cars. This folder is separate from the Android Auto app and changes nothing in it.

**State on 28 December 2026: there is no CarPlay to install yet.** The research says it looks possible without extra hardware. Ready to try in the car is a small check program that finds out whether the one part we cannot replace is there: Apple's chip.

## Why it looks possible

| CarPlay needs | In this radio |
| --- | --- |
| An Apple authentication chip. The iPhone refuses a car that cannot prove itself with one | The radio's software is written for exactly such a chip (type 2.0) and uses it for iPods. **Not yet proven in the real car: this is what the check is for** |
| A USB connection that also carries a network | The radio can stay the USB host. One request makes the iPhone offer the network connection |
| Showing H.264 video, sound, touch | Android Auto on this radio already does all three |
| The CarPlay protocol itself | An open program for a BMW radio in nearly the same situation exists (`nbt_carplay`, GPL-3.0, plain C). It has to be moved to this radio's Windows CE |

## The chip check

It installs nothing and changes nothing on the radio. It reads the chip's version and certificate, lets it sign 20 known bytes once, and writes the answer to `CHIP.TXT` on the stick.

1. Copy the **contents** of `Chip check/USB stick` to an empty USB stick (FAT32). Do not mix it with the Android Auto stick: both have a file `ABERAHAM.exe`.
2. Park the car, radio on, no phone on the USB cable. Put the stick in.
3. Hold **SETUP** for about 4 seconds, touch **Update**, then **Check**.
4. Take a photo of the result, touch **Close** and pull the stick out.

| The page says | Meaning |
| --- | --- |
| Apple chip found, test signature done | The most important question is answered. The work can go on |
| The chip answers, but ... | The chip is there. `CHIP.TXT` shows what went wrong |
| The chip does not answer | No usable chip in this radio, or it is connected differently. CarPlay would then need extra hardware with its own Apple chip |

`CHIP.TXT` holds the certificate of the chip in this one car. **Keep it private**: do not upload it or put it into the repository (`.gitignore` here leaves it out). On the PC, `python source/check_result.py CHIP.TXT` checks whether the signature fits the certificate.

Tested in the emulated radio with a stand-in for the chip: a chip that signs, one that does not answer, and one that answers but does not sign. Each time the page was right and the radio's drive was unchanged. The radio's own Update button was not part of that test (the emulator has no USB stick); it starts this program the same way as the Android Auto setup. Not yet run in a real car.

## The way from here

1. Chip check in the car.
2. The radio's USB driver: recognise an iPhone, ask for CarPlay mode, open its two connections (messages and network).
3. Pairing ("Trust this computer?") and authentication with the chip. Goal: the iPhone accepts the car.
4. Network and the CarPlay session. Goal: first picture.
5. Sound, touch, buttons, microphone.

Steps 2 to 5 need an iPhone. What could still stop it:

- An iPhone may not offer CarPlay mode on this radio's USB port.
- The radio's processor is slow (660 MHz, MIPS). The first pairing alone took 35 seconds on the BMW. Whether the running picture is fast enough is not known.
- The radio's USB hardware can damage the last bytes of a transfer whose length is not a multiple of 4. Android Auto works around it; the CarPlay connection needs its own way.

## Technical findings

**Chip.** `USBware.dll` (in NK.bin) opens the driver `I2C1:` and talks to 7-bit address 0x11: registers 0x02/0x03 protocol version, 0x04 device ID, 0x30/0x31 certificate, 0x20/0x21 challenge of 20 bytes, 0x10 start, 0x11/0x12 signature. These are the registers of Apple's coprocessors 2.0B and 2.0C. The driver's `DeviceIoControl` codes: 1 reads (12-byte request passed as the *output* buffer), 2 writes (the same request as the input buffer, size exactly 12). Request: address byte, register byte, 2 unused, pointer to the data, length. It returns 0 if the chip does not answer; the stock code asks up to 100 times with `Sleep(2)`. No power or reset switch for the chip was found in that code.

**USB.** Vendor request 0x52 (IN, value 0, index 4, 1 byte) makes the iPhone connect again with more configurations: Apple's multiplexer (interface class ff/fe/02) and CDC-NCM (02/0d). The radio stays host. The kernel `NK_ActiveSync\NK.bin` also has a USB device driver, in case the older way is needed.

**Base for the port.** `nbt_carplay` by Valentin Radu in [nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) (GPL-3.0-only, `src/carplay`). It runs with a chip 2.0B whose certificate has expired; its authors report iOS 17.7.2 and 27.0.1. The parts of that repository under the PolyForm licence must not be used here.

**Already there from Android Auto.** Requests on endpoint 0, bulk transfers, port reset, client registration with the USB stack, the H.264 decoder (levels below 3.2), sound, touch, wheel buttons. **Still to find in `USBware.dll`:** set configuration, alternate interface setting, claiming an Apple device before the stock iPod driver, a second pair of bulk pipes.

## Files

| | |
| --- | --- |
| `Chip check/USB stick` | ready for the stick |
| `source/chipcheck.c`, `make.py` | the check program and its build (needs only ziglang) |
| `source/check_result.py` | checks `CHIP.TXT` on the PC |
| `source/emulator` | the stand-in for the chip: builds a copy of the emulator, `source/emulator` of the repository stays as it is |

## Sources

[nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) · [nbt-evo-wired-carplay](https://github.com/bw0711/nbt-evo-wired-carplay) · [xcertplay](https://github.com/shilapi/xcertplay) · [LIVI](https://github.com/f-io/LIVI) · [orangecar](https://github.com/sbuysse/orangecar) · [pycarplay](https://github.com/electric-monk/pycarplay) · [copy of Apple's accessory specification](https://www.scribd.com/document/325596037/MFi-Accessory-Interface-Specification-for-Apple-Devices-R2)

Licence of the files here: GPL-3.0. They contain no software of Hyundai, LG or Apple. Not affiliated with them.
