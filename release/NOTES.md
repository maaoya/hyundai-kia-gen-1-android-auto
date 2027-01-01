CarPlay and Android Auto on the first generation ("Gen1", LG GEN15) factory navigation radio of Hyundai and Kia, with a cable. Nothing has to be installed on the phone, and the car needs no extra part.

> [!WARNING]
> **Experimental, use at your own risk.** Tested in a real Hyundai i40. Earlier versions, with Android Auto only, also in a real Hyundai Santa Fe 2013. Kia radios have only been tested in the emulator. CarPlay has been used with one iPhone so far (iPhone SE, iOS 15). Install it only while parked.

### Which file do I need?

| File | For |
|---|---|
| **CarPlay-Android-Auto-USB-stick.zip** | Your car. Unpack it and copy everything in it to an empty USB stick (FAT32) |
| CarPlay-Android-Auto-USB-stick-DEBUG.zip | The same app with a detailed log, for finding out why something does not work |
| GEN15-Radio-Emulator.exe | **Optional**, only in case you want to test on a Windows PC. Not needed for the car |

**[How to install it, with pictures](https://github.com/maaoya/hyundai-kia-gen-1-android-auto#install-it)**. If the Android Auto app is on your radio already, touch **Update**: it is replaced and keeps its settings.

### What is in this version

- **New: CarPlay.** Connect an iPhone and CarPlay starts, connect an Android phone and Android Auto starts. The radio's own Apple chip is used.
- **New: a home screen** with your car, a large clock, speed and temperature. It comes before the radio's own pages.
- **New: light and dark by the car's light sensor.** You can put in a picture of your own car.
- **New: the radio stays silent** from the moment it gets power until you press RADIO. At the very first start after the installation it can still be heard for some seconds.
- **New: the clock sets itself** by GPS or from the iPhone, and knows summer and winter time in 60 countries.
- The radio's own navigation is switched off while the app is installed. **Remove** brings it back.
- Steering wheel buttons do not reach the iPhone yet, and calls through CarPlay have not been tried in a car.
