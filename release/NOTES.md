Android Auto with Google Maps on the first generation ("Gen1", LG GEN15) factory navigation radio of Hyundai and Kia. Nothing has to be installed on the phone.

> [!WARNING]
> **Experimental, use at your own risk.** Tested in a real Hyundai i40 and a real Hyundai Santa Fe 2013 (earlier versions). Kia radios have only been tested in the emulator. Install it only while parked.

### Which file do I need?

| File | For |
|---|---|
| **Android-Auto-USB-stick.zip** | Your car. Unpack it and copy everything in it to an empty USB stick (FAT32) |
| Android-Auto-USB-stick-DEBUG.zip | The same app with a detailed log, for finding out why something does not work |
| GEN15-Radio-Emulator.exe | **Optional**, only in case you want to test on a Windows PC. Not needed for the car |

**[How to install it, with pictures](https://github.com/maaoya/hyundai-kia-gen-1-android-auto#install-android-auto)**

### What is in this version

- **New:** a loading screen with the Android Auto logo until the picture is there.
- **Fixed:** Android Auto comes to the screen only when its picture is ready, with no black or yellow in between.
- **Fixed:** the radio's own old map no longer shows for a moment when you press MAP or NAV.
- The phone shows the real name of the car, for example Hyundai Santa Fe or Kia Optima. The app gets the model from the radio. The phone may ask for permission once more, because it sees a new car.
- One app for both makes. The setup asks "Hyundai or Kia?", and the app takes the look of that radio: blue for Hyundai, grey and red for Kia.
- Google Maps on the **MAP** button, with touch and spoken directions.
- Music, news and podcasts through the car, and Google Assistant on the voice button of the steering wheel.
- The map turns dark at night and bright by day, like the radio's own map.
- **Update** keeps your settings. **Remove** leaves only the radio's own files.
