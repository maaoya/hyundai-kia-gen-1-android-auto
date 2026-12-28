<div align="center">

<img src="docs/images/emulator-icon.png" width="96" alt="">

# Hyundai/Kia Gen1 Android Auto

**Android Auto with Google Maps on the factory radio of your Hyundai or Kia, with all its own software still in place.<br>Plus an emulator that runs 11 Hyundai and Kia radios on your PC.**

by: Claude and معاوية السامرائي

<table>
  <tr>
    <td width="50%"><img src="docs/images/stock-radio.png" alt="The original screen of a Hyundai radio"></td>
    <td width="50%"><img src="docs/images/android-auto.png" alt="Android Auto with Google Maps on the same radio"></td>
  </tr>
  <tr>
    <th>The original radio</th>
    <th>The same radio with Android Auto</th>
  </tr>
</table>

**[Download](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest)** · [Will it work in my car?](#will-it-work-in-my-car) · [Install it](#install-android-auto) · [Try it on your PC](#gen15-radio-emulator) · [Build it](source/README.txt) · [Licence](#licence-and-credits)

</div>

> [!WARNING]
> **Experimental.** An earlier version has worked in one real car, a Hyundai i40 (December 2026, with a Galaxy S23 Ultra). The current version, the first one for both Hyundai and Kia, has only been tested on emulated radios on a PC, and nothing has been tested in a real Kia yet.
> You use it at your own risk. Install and test it only while parked.

## What it does

- The **MAP** button of the radio opens Google Maps from your phone, with touch and spoken directions.
- **Nothing has to be installed on the phone.** The radio talks to the Android Auto that is already there, over the USB cable, like a newer car does.
- **Music, news and podcasts** from Android Auto play through the car. FM goes silent by itself, and the **RADIO** button brings it back.
- The **voice button on the steering wheel** opens Google Assistant while the phone is connected. Otherwise it is the radio's own voice control, as before.
- **Phone calls** use Bluetooth as before. If Android Auto is on the screen, it stays there and shows the call.
- The map turns **dark at night** and bright by day, like the radio's own map.
- The app looks like the radio it runs on: **blue for Hyundai, grey and red for Kia**.

<table>
  <tr>
    <td width="50%"><img src="docs/images/app-hyundai.png" alt="Main screen of the app on a Hyundai radio, blue"></td>
    <td width="50%"><img src="docs/images/app-kia.png" alt="Main screen of the app on a Kia radio, grey and red"></td>
  </tr>
  <tr>
    <th>The app on a Hyundai</th>
    <th>The app on a Kia</th>
  </tr>
</table>

**What happens to the radio's own software?** None of its files is changed, replaced or deleted. The app is an extra program that runs beside it. It closes the radio's own navigation after the start, and Google Maps takes its place. You can switch the old navigation on again in the settings, and remove the whole app with the same USB stick.

## Will it work in my car?

The app is for Hyundai and Kia cars with the **first generation ("Gen1") factory navigation radio made by LG**. It runs Windows CE 6, and its own files call it GEN15. Radios called GEN10 are older, have different hardware and do not work.

| Car | Tested |
|---|---|
| Hyundai i40 | Earlier version in one real car, current version in the emulator |
| Kia Optima, Kia cee'd | Only in the emulator, never in a real car |
| Other cars with this radio | Not tested with this version |

Before it changes anything, the setup checks the radio's main program. If that is not the tested version, it stops. This does not replace a test in your car: if you are the first with your model, do the two checks after the installation with special care, and please [tell us how it went](#problems-and-reports).

## Download

Everything is on the [Releases page](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest).

| File | What it is |
|---|---|
| [Android-Auto-USB-stick.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/Android-Auto-USB-stick.zip) | **The app for the car**, ready for a USB stick. Take this one |
| [Android-Auto-USB-stick-DEBUG.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/Android-Auto-USB-stick-DEBUG.zip) | The same app, but it keeps a detailed log on the radio. For finding out why something does not work |
| [GEN15-Radio-Emulator.exe](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/GEN15-Radio-Emulator.exe) | [The emulator](#gen15-radio-emulator) for Windows. You do not need it for the car |

## Install Android Auto

You need:

- an Android phone with Android Auto and Google Maps, both up to date
- a USB **data** cable (many cables only charge)
- an empty USB stick of 32 GB or less

### 1. Prepare the USB stick

1. Format the stick as **FAT32**.
2. Download [Android-Auto-USB-stick.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/Android-Auto-USB-stick.zip) and unpack it.
3. Copy everything that was in the zip onto the stick. These four must be at the top level of the stick, not inside another folder:

```
AndroidAuto        (folder)
ABERAHAM.exe
upgrade
upgrade.lgu
```

### 2. Install it on the radio

Park the car and leave the radio on until the end. Plug in the stick and wait 10 seconds.

<table>
  <tr>
    <td width="50%"><img src="docs/images/install-1-update.png" alt="Page with the versions of the radio, the Update button at the bottom left is marked"></td>
    <td width="50%"><b>1. Hold the SETUP button for about 4 seconds, then let go.</b><br><br>This page opens. Touch <b>Update</b>.<br><br>If Update is grey, unplug the stick, plug it in again, wait 10 seconds and hold SETUP again.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-2-install.png" alt="Setup page of Android Auto, the Install button is marked"></td>
    <td><b>2. Touch Install.</b><br><br>This is the setup of this project, not an update from Hyundai or Kia.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-3-make.png" alt="Page with the question Hyundai or Kia, and a button for each"></td>
    <td><b>3. Touch the make of your car.</b><br><br>The app then looks like its radio. You can change this later with Update.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-4-agree.png" alt="Page with the warning, the Agree button is marked"></td>
    <td><b>4. Read the page and touch Agree.</b></td>
  </tr>
  <tr>
    <td><img src="docs/images/install-5-restart.png" alt="Progress bar while installing"></td>
    <td><b>5. Wait.</b><br><br>The radio restarts by itself at the end. Until then, leave the radio on and the stick in.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-6-ready.png" alt="Android Auto page that asks for the phone"></td>
    <td><b>6. Take the stick out when the radio is on again, and press MAP.</b><br><br>Unlock the phone and connect it with the cable. The first time, look at the phone and allow what Android Auto asks. Google Maps opens on the radio.</td>
  </tr>
</table>

> [!IMPORTANT]
> **Check these two things while you are still parked:**
> 1. If your car has a reversing camera: put it in reverse with the map open. The camera must show at once, and the map must come back afterwards.
> 2. Switch the ignition off and on again. The radio must start normally.
>
> If one of them is wrong, [remove the app](#update-or-remove-it).

<details>
<summary><b>The Update button stays grey? Install through engineering mode</b></summary>

1. Take the stick out and press **SETUP**.
2. Touch the very bottom of the screen in this order: right, middle, left, middle, right, right.
3. "Testmode Enabled" appears. Touch **OK**, enter the code `654281` and touch **OK**.
4. Touch **System** at the bottom right and press the **DOWN** button five times.
5. Touch **Go Out**. The Windows desktop appears. Do not touch anything else in that menu.
6. Plug in the stick. Double-tap **My Device**, the stick, **AndroidAuto** and **Setup**.
7. Go on with picture 2 above.

</details>

## Everyday use

Start the radio with the phone plugged in and it connects by itself.

| Button | What it does |
|---|---|
| **MAP**, **INFO** | Straight to Android Auto with Google Maps |
| **NAV** | The main screen of the app, with **Show map**, **Radio off** / **Radio on**, **Disconnect** and **Settings** while the phone is connected |
| **RADIO**, **MEDIA**, **PHONE**, **SETUP** | The radio's own screens, as before |
| Voice button on the steering wheel | Google Assistant while the phone is connected |
| Next and previous on the steering wheel | Change the song while the phone's music plays |

- **Music:** start it on the Android Auto screen and FM goes silent. Press **RADIO** to hear FM again; the phone's music pauses. If a CD or a USB stick is playing, press **RADIO** first.
- **Radio off** on the main screen silences the radio, with or without a phone. It stays that way after a restart, until you press **RADIO** or touch **Radio on**. While the radio starts, FM can be heard for a few seconds.
- **Phone calls:** Android Auto always uses Bluetooth for the voice of a call, never the cable. Pair the phone with the radio once: **SETUP**, **Bluetooth**, **Search for Bluetooth devices**. When somebody calls while Android Auto is on the screen, **PHONE** answers the call and opens the radio's own call page. On all other screens, that page opens by itself.
- **Day and night:** the map follows the radio's own setting. To choose yourself, press **SETUP**, touch **Display**, set **Map mode** to Auto, Day or Night, and touch **OK**. If the map does not follow, look at the day and night setting of Android Auto on the phone.

### Settings

Press **NAV** and touch **Settings**.

| Switch | At first | What it does |
|---|---|---|
| Hyundai navigation / Kia navigation | Off | On: the radio's own navigation starts with the radio, and **MAP** opens it while no phone is connected. Works from the next start of the radio |
| Music from Android Auto | On | Off: the phone plays its music itself or over Bluetooth. Android Auto connects again for a moment when you change it |
| Google on the voice button | On | Off: the voice button is always the radio's own voice control |
| Connect when the radio starts | On | Off: the app connects when you press **MAP** or **NAV** |
| Open when the phone connects | Off | On: Android Auto comes on the screen by itself |

### Update or remove it

Do the same as for installing, but touch **Update** or **Remove** on the setup page. **Update** asks again whether the car is a Hyundai or a Kia, and keeps your settings. The radio restarts by itself. After **Remove**, only the radio's own files are left.

## Problems and reports

| Problem | What to do |
|---|---|
| The radio does not restart by itself after installing | Hold **EJECT**, then press and turn the volume knob |
| "No phone connected" | Use another cable, use the USB socket that the radio reads music from, and plug the phone in again |
| It stays at "Connecting to your phone" | Unlock the phone and look at its screen. Android Auto may be waiting for an answer there |
| The setup does not find the picture decoder | Copy `NK_ActiveSync\NK.bin` from an official update of your car's make next to `Setup.exe` on the stick and try again. Normally the radio already has this file |
| The clock of the radio is wrong | The radio's own navigation may be what sets it. Switch **Hyundai navigation** or **Kia navigation** on in the settings and start the radio once without the phone |
| The map does not open | Save a log, see below |

**To save a log:** leave the radio on, unplug the phone, plug in the stick, open the setup page as for installing and touch **Save log**. The reports are then on the stick, in the folder `AndroidAuto\LOGS`.

**It works in your car, or it does not?** Both help the next person. Open an [issue](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/issues) with:

- car, model year and phone
- the system version, from the page that opens when you hold **SETUP**
- what you did and what the radio showed, with a photo if you can

Make sure that your device ID is not in a photo. Please do not upload `upgrade.lgu` from an official update, `NK.bin` or other files of the radio: they are not ours to share.

## GEN15 Radio Emulator

Runs the original software of a Hyundai or Kia GEN15 radio on a Windows PC, with touch and all buttons. Use it to look around in the menus, or to test an app before it goes near a car.

<div align="center">
<img src="docs/images/emulator-start.png" width="70%" alt="Start window of the emulator with eleven Hyundai and Kia cars">
</div>
<br>

<table>
  <tr>
    <td width="50%"><img src="docs/images/emulator-hyundai.png" alt="Hyundai i40 radio in the emulator"></td>
    <td width="50%"><img src="docs/images/emulator-kia.png" alt="Kia Optima radio in the emulator"></td>
  </tr>
  <tr>
    <th>Hyundai i40</th>
    <th>Kia Optima</th>
  </tr>
</table>

| Hyundai | Kia |
|---|---|
| i40, i30, Santa Fe, ix35, Veloster | Rio, Carens, cee'd, Sorento, Optima, Sportage |

### Load your radio

The emulator contains **no Hyundai, Kia or LG software**. You load it from an official update:

1. Make an update stick with the official Navigation Updater program of Hyundai or Kia. The file you need on it is `upgrade.lgu`.
2. Download [GEN15-Radio-Emulator.exe](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/GEN15-Radio-Emulator.exe) and start it. There is nothing to install.
3. Press **Open…** and choose `upgrade.lgu`, or drop the file on the window.
4. Choose your car and press **Start**. The first start prepares the radio and needs about 1 GB on your PC for each car.

Click the picture to touch the screen. The buttons of the radio are below it, and **MENU** copies the picture, restarts the radio or lets you choose another car. Your stick is only read, never changed.

Good to know:

- Windows may warn you because the program is not signed. Press **More info**, then **Run anyway**, or [build it yourself](source/README.txt).
- Tested with one European update file, system version 8.2.7, which contains all 11 cars. Other versions and regions may not work.
- Not emulated: sound, radio reception, Bluetooth, the 3D map and the video decoder. The USB port for the phone is emulated, but to run Android Auto in it you need the developer tools described in [source/README.txt](source/README.txt).
- The radios are kept in `%LOCALAPPDATA%\GEN15 Emulator`. Delete that folder to get the space back.

## What is in this repository

| Folder | What it is |
|---|---|
| [source](source) | All source code, with [build instructions](source/README.txt) |
| [release](release) | The files of the current release, unpacked, with the [instructions as a text file](<release/Android Auto app/READ ME FIRST.txt>) |
| [Arabic for Bluetooth](<Arabic for Bluetooth>) | A separate, experimental update for the radio's own Bluetooth pages: Arabic song titles and contacts, a time line for music, and a button for the saved phones. Unlike the Android Auto app, it changes two of the radio's files. Read [its own instructions](<Arabic for Bluetooth/READ ME FIRST.txt>) first |
| [carplay for hyundai-kia](<carplay for hyundai-kia>) | Research into Apple CarPlay for the same radio. There is no CarPlay to install yet |

## Licence and credits

This project is free software under the [GPL-3.0](LICENSE). It builds on the work of others:

- [Hyundai-Gen15-AA-Mod](https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod) 0.7.1 by kvonloraque: the Android Auto engine, the USB driver and the player. The engine and driver here are [changed](source/engine/README.txt): faster, made for this radio's buttons, and connected directly to the phone.
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls): encryption.
- [aasdk](https://github.com/f1xpl/aasdk): the public head unit certificate that Android Auto asks for. Google can block it at any time, and the app would then stop connecting.
- [MediaNavMods](https://github.com/yosicovich/MediaNavMods) by yosicovich: the format of the update files.

Hyundai, Kia, LG, Android, Android Auto, Google Maps, Apple CarPlay and Windows are trademarks of their owners. This project is not affiliated with or endorsed by any of them.
