<div align="center">

<img src="docs/images/emulator-icon.png" width="96" alt="">

# Hyundai/Kia Gen1 CarPlay and Android Auto

**Apple CarPlay and Android Auto with a cable on the factory radio of your Hyundai or Kia, with a home screen that shows your car. All of the radio's own software stays in place.<br>Plus an optional emulator, in case you want to test on your PC.**

by: Claude and معاوية السامرائي

<table>
  <tr>
    <td width="50%"><img src="docs/images/home-dark.png" alt="Home screen at night: a blue Hyundai Santa Fe under stars and a moon, clock, speed, temperature, CarPlay connected"></td>
    <td width="50%"><img src="docs/images/home-light.png" alt="Home screen by day: a silver Hyundai i40 under the sun, clock, speed, temperature, Android Auto connected"></td>
  </tr>
  <tr>
    <th>The home screen in the dark, with an iPhone</th>
    <th>In daylight, with an Android phone</th>
  </tr>
  <tr>
    <td><img src="docs/images/stock-radio.png" alt="The original screen of a Hyundai radio"></td>
    <td><img src="docs/images/android-auto.png" alt="Android Auto with Google Maps on the same radio"></td>
  </tr>
  <tr>
    <th>The same radio before</th>
    <th>Google Maps in Android Auto</th>
  </tr>
</table>

**[Download](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest)** · [Will it work in my car?](#will-it-work-in-my-car) · [Install it](#install-it) · [Your own car picture](#your-own-car-on-the-home-screen) · [Emulator (optional)](#gen15-radio-emulator-optional) · [Build it](source/README.txt) · [Licence](#licence-and-credits)

</div>

> [!WARNING]
> **Experimental, use at your own risk.** Tested in a real Hyundai i40. Earlier versions, with Android Auto only, also in a real Hyundai Santa Fe 2013. Kia radios have only been tested in the emulator. CarPlay has been used with one iPhone so far (iPhone SE, iOS 15). Install it only while parked.

## What it does

- **Connect an iPhone and CarPlay starts. Connect an Android phone and Android Auto starts.** The app sees by itself which one it is.
- **Nothing has to be installed on the phone, and the car needs no extra part.** For CarPlay the app uses the Apple chip that is already in the radio.
- **A home screen with your car.** It is the first thing on the screen after the start: a large clock, the date, speed, temperature outside and inside, and buttons for Android Auto, CarPlay, the radio and the settings.
- **Light by day, dark at night.** The car's light sensor decides, not the time of day. The phone's map follows.
- **You can put in a picture of your own car.** See [Your own car on the home screen](#your-own-car-on-the-home-screen).
- **The radio is silent until you press RADIO**, from the moment it gets power. The phone's music takes over by itself.
- **The clock sets itself** by GPS, or from the iPhone, and changes between summer and winter time in 60 countries.
- **Siri and Google Assistant.** With an iPhone say "Hey Siri" or hold the round button on the CarPlay screen. With Android the **voice button on the steering wheel** opens Google Assistant.
- The app looks like the radio it runs on: **blue for Hyundai, grey and red for Kia**.

<table>
  <tr>
    <td width="50%"><img src="docs/images/home-kia.png" alt="The home screen with the buttons of a Kia radio"></td>
    <td width="50%"><img src="docs/images/settings.png" alt="The settings of the app"></td>
  </tr>
  <tr>
    <th>With the buttons of a Kia</th>
    <th>The settings</th>
  </tr>
</table>

**What happens to the radio's own software?** The app is an extra program that runs beside it. Nothing is deleted. One thing is switched off as long as the app is installed: the radio's own navigation. Its program file `eXpedi_CE.exe` gets the name `eXpedi_CE.orig.exe`, and a small file of the app stands in its place. **Remove** in the setup gives the file its name back and takes the whole app away, with the same USB stick.

## Will it work in my car?

The app is for Hyundai and Kia cars with the **first generation ("Gen1") factory navigation radio made by LG**. It runs Windows CE 6, and its own files call it GEN15. Radios called GEN10 are older, have different hardware and do not work.

| Car | Tested |
|---|---|
| Hyundai i40 | Real car and emulator |
| Hyundai Santa Fe 2013 | Real car (earlier versions, Android Auto only) and emulator |
| Kia Optima, Kia cee'd | Emulator only |
| Other cars with this radio | Not tested |

Before it changes anything, the setup checks the radio's main program. If that is not the tested version, it stops.

## Download

Everything is on the [Releases page](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest).

| File | What it is |
|---|---|
| [CarPlay-Android-Auto-USB-stick.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/CarPlay-Android-Auto-USB-stick.zip) | **The app for the car**, ready for a USB stick |
| [CarPlay-Android-Auto-USB-stick-DEBUG.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/CarPlay-Android-Auto-USB-stick-DEBUG.zip) | The same app, but it keeps a detailed log on the radio. For finding out why something does not work |
| [GEN15-Radio-Emulator.exe](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/GEN15-Radio-Emulator.exe) | **Optional.** [The emulator](#gen15-radio-emulator-optional) for Windows, only in case you want to test on a PC. Not needed for the car |

<a name="install-android-auto"></a>

## Install it

You need:

- an iPhone with Siri switched on, or an Android phone with Android Auto and Google Maps, both up to date
- a USB **data** cable (many cables only charge)
- an empty USB stick of 32 GB or less

Is the Android Auto app on the radio already? Do the same and touch **Update**. The new app takes its place and keeps its settings.

### 1. Prepare the USB stick

1. Format the stick as **FAT32**.
2. Download [CarPlay-Android-Auto-USB-stick.zip](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/releases/latest/download/CarPlay-Android-Auto-USB-stick.zip) and unpack it.
3. Copy everything that was in the zip onto the stick. These four must be at the top level of the stick, not inside another folder:

```
CarPlayAndroidAuto        (folder)
ABERAHAM.exe
upgrade
upgrade.lgu
```

### 2. Install it on the radio

Park the car and leave the radio on until the end. Plug in the stick and wait 10 seconds.

<table>
  <tr>
    <td width="50%"><img src="docs/images/install-1-update.png" alt="Page with the versions of the radio, the Update button at the bottom left is marked"></td>
    <td width="50%"><b>1. Hold the SETUP button for about 4 seconds, then let go.</b><br><br>This page opens. Touch <b>Update</b>.<br><br>If Update is grey, unplug the stick, plug it in again, wait 10 seconds and hold SETUP again. If it stays grey, the stick may be divided as GPT. It has to be MBR: Windows "Disk Management" shows and changes that.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-2-install.png" alt="Setup page of the app, the Install button is marked"></td>
    <td><b>2. Touch Install.</b></td>
  </tr>
  <tr>
    <td><img src="docs/images/install-3-make.png" alt="Page with the question Hyundai or Kia, and a button for each"></td>
    <td><b>3. Touch the make of your car.</b><br><br>The app then looks like its radio. You can change this later with Update.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-4-car.png" alt="Page with the question Which car, and buttons for Hyundai i40 and Hyundai Santa Fe"></td>
    <td><b>4. Touch the car that the home screen shall show.</b><br><br>There is no picture of a Kia yet: with a Kia this page does not come, and the home screen shows the Hyundai i40. You can put in <a href="#your-own-car-on-the-home-screen">a picture of your own car</a>.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-5-colour.png" alt="Page with six colours"></td>
    <td><b>5. Touch its colour.</b></td>
  </tr>
  <tr>
    <td><img src="docs/images/install-6-agree.png" alt="Page with the warning, the Agree button is marked"></td>
    <td><b>6. Read the page and touch Agree.</b></td>
  </tr>
  <tr>
    <td><img src="docs/images/install-7-restart.png" alt="Progress bar while installing"></td>
    <td><b>7. Wait.</b><br><br>The radio restarts by itself at the end. Until then, leave the radio on and the stick in.</td>
  </tr>
  <tr>
    <td><img src="docs/images/install-8-ready.png" alt="The home screen of the app"></td>
    <td><b>8. Take the stick out when the home screen is there.</b><br><br>Unlock the phone and connect it with the cable. iPhone: tap <b>Trust</b> and enter the passcode. Android: allow what Android Auto asks. The very first start takes longer, because the app makes its keys for CarPlay. At this first start the radio can still be heard for some seconds.</td>
  </tr>
</table>

<details>
<summary><b>The Update button stays grey? Install through engineering mode</b></summary>

1. Take the stick out and press **SETUP**.
2. Touch the very bottom of the screen in this order: right, middle, left, middle, right, right.
3. "Testmode Enabled" appears. Touch **OK**, enter the code `654281` and touch **OK**.
4. Touch **System** at the bottom right and press the **DOWN** button five times.
5. Touch **Go Out**. The Windows desktop appears. Do not touch anything else in that menu.
6. Plug in the stick. Double-tap **My Device**, the stick, **CarPlayAndroidAuto** and **Setup**.
7. Go on with picture 2 above.

</details>

**Then check this while parked:** put it in reverse with the phone's picture on the screen. The camera must show at once, if your car has one, and the picture must come back afterwards. Switch the ignition off and on once: the radio must start normally. If one of these is wrong, remove the app.

## Your own car on the home screen

The pictures lie as normal files on the USB stick, in the folder `CarPlayAndroidAuto/Home`. There are two for each car and colour, one for the day and one for the night, for example `i40_day_blue.png` and `i40_night_blue.png`.

1. Make two pictures of your car, or one and use it twice: **PNG, exactly 800 × 480 points**, 24 or 32 bits, not interlaced. Paint in Windows can do that.
2. Put them on the stick in the place of the two of one colour, **with the same names**.
3. Run the setup (**Install** or **Update**) and choose that car and that colour. For a Kia, use the names with `i40`.

Leave these places calm, because the app writes on them: the clock at the top left, speed and temperature at the top right, the buttons in the lowest 72 points. The writing is dark by day and white at night. If a picture cannot be read, the home screen comes without a car.

## Everyday use

Start the car with the phone plugged in, or plug it in later: it connects by itself. One phone at a time.

| Button | What it does |
|---|---|
| **NAV** | The home screen |
| **MAP**, or the phone's button on the home screen | CarPlay or Android Auto on the whole screen |
| **RADIO**, **MEDIA**, **PHONE**, **SETUP** | The radio's own screens, as before |
| **Radio on** / **Radio off** on the home screen | The same as RADIO, without leaving the home screen |
| Voice button on the steering wheel | Google Assistant while an Android phone is connected |
| Next and previous on the steering wheel | Change the song while an Android phone's music plays |

- **Music:** start it on the phone's screen and FM goes silent. Press **RADIO** to hear FM again; the phone's music pauses.
- **Silence:** the radio stays silent after each start until you press **RADIO**. If the ignition is off for less than 20 seconds, as when the engine is started, the radio goes on by itself.
- **CarPlay and the steering wheel:** these buttons do not reach the iPhone yet.
- **Phone calls with Android:** Android Auto always uses Bluetooth for the voice of a call, never the cable. Pair the phone with the radio once: **SETUP**, **Bluetooth**, **Search for Bluetooth devices**. Calls through CarPlay have not been tried in a car yet.
- **Day and night:** the light sensor decides as long as **SETUP**, **Display**, **Map mode** is at Auto. Day and Night there hold for this app, too.

### Settings

Press **NAV** and touch the wheel. All switches are on at first.

| Switch | What happens when it is off |
|---|---|
| Music from Android Auto | The phone plays its music itself or over Bluetooth |
| Google on the voice button | The voice button is always the radio's own voice control |
| Connect when the radio starts | The app connects when you press **MAP** or **NAV** |
| Open when the phone connects | The phone's picture comes when you press **MAP** |

**Date and time** is at the bottom of the same page: the country for summer and winter time, and setting the clock by hand.

### Update or remove it

Do the same as for installing, but touch **Update** or **Remove** on the setup page. **Update** asks again for the car and its colour, and keeps your settings. The radio restarts by itself. After **Remove**, only the radio's own files are left, and its navigation works again. On an iPhone the car can be forgotten under Settings, General, CarPlay.

## Problems and reports

| Problem | What to do |
|---|---|
| The radio does not restart by itself after installing | Hold **EJECT**, then press and turn the volume knob |
| The phone does not connect, or the connection drops | Use another cable first: a weak one is the most frequent reason. Use the USB socket that the radio reads music from |
| CarPlay does not start | Switch on Siri. CarPlay must not be blocked under Settings, Screen Time. Tap **Trust** on the iPhone |
| It stays at "Connecting..." | Unlock the phone and look at its screen. Android Auto may be waiting for an answer there |
| The setup does not find the picture decoder | Copy `NK_ActiveSync\NK.bin` from an official update of your car's make next to `Setup.exe` on the stick and try again. Normally the radio already has this file |
| The clock is wrong by whole hours | **NAV**, the wheel, **Date and time**, and choose the country |
| The clock is not set | It needs GPS, so a view of the sky, and some minutes. Or touch the words on the home screen and set it by hand |
| The map does not open | Save a log, see below |

**To save a log:** leave the radio on, unplug the phone, plug in the stick, open the setup page as for installing and touch **Save log**. The reports are then on the stick, in the folder `CarPlayAndroidAuto\LOGS`.

**To report a problem, or a car that works,** open an [issue](https://github.com/maaoya/hyundai-kia-gen-1-android-auto/issues) with:

- car, model year and phone
- the system version, from the page that opens when you hold **SETUP**
- what you did and what the radio showed, with a photo if you can

Make sure that your device ID is not in a photo. Please do not upload `upgrade.lgu` from an official update, `NK.bin` or other files of the radio: they are not ours to share.

## GEN15 Radio Emulator (optional)

**You do not need the emulator to install or use the app in your car.** It is only there in case you want to test on a PC.

It runs the original software of a Hyundai or Kia GEN15 radio on a Windows PC, with touch and all buttons. Use it to look around in the menus, or to test an app before it goes near a car.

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
- Not emulated: sound, radio reception, Bluetooth, the 3D map and the video decoder. The USB port for the phone is emulated, but to run Android Auto in it you need the developer tools described in [source/README.txt](source/README.txt). CarPlay does not start in it, because it needs the Apple chip of a real radio.
- The radios are kept in `%LOCALAPPDATA%\GEN15 Emulator`. Delete that folder to get the space back.

## What is in this repository

| Folder | What it is |
|---|---|
| [source](source) | All source code, with [build instructions](source/README.txt) |
| [release](release) | The files of the current release, unpacked, with the [instructions as a text file](<release/CarPlay and Android Auto/READ ME FIRST.txt>) |

## Licence and credits

This project is free software under the [GPL-3.0](LICENSE). It builds on the work of others:

- [Hyundai-Gen15-AA-Mod](https://github.com/kvonloraque/Hyundai-Gen15-AA-Mod) 0.7.1 by kvonloraque: the Android Auto engine, the USB driver and the player. The engine and driver here are [changed](source/engine/README.txt): faster, made for this radio's buttons, and connected directly to the phone.
- [nbt_carplay](https://github.com/JayJay3071/nbt-android-auto) by Valentin Radu, CarPlay for a BMW radio: the order and the messages of pairing and of the CarPlay session follow it.
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) and [Monocypher](https://monocypher.org): encryption. [FFmpeg](https://ffmpeg.org): the H.264 decoder that helps the radio's video chip with CarPlay.
- The cars on the home screen are made from the 3D models ["Hyundai I40"](https://sketchfab.com/3d-models/hyundai-i40-1afad9d95b094c98a3e55db2fb331ac9) by MattDoesBlender and ["W_P_I_HYUNDAI SANTA FE"](https://sketchfab.com/3d-models/w-p-i-hyundai-santa-fe-eda45271cd6a4e229a9b67c7c377396b) by zapkolenko07, both [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), changed. Letters: [Outfit](https://github.com/Outfitio/Outfit-Fonts), SIL Open Font License.
- [aasdk](https://github.com/f1xpl/aasdk): the public head unit certificate that Android Auto asks for. Google can block it at any time, and the app would then stop connecting.
- [MediaNavMods](https://github.com/yosicovich/MediaNavMods) by yosicovich: the format of the update files.

Everything that is used, with its licence, is listed in [NOTICE.txt](<release/CarPlay and Android Auto/USB stick/CarPlayAndroidAuto/NOTICE.txt>). No file, key or certificate of Apple, Hyundai, Kia or LG is included.

Hyundai, Kia, LG, Apple, CarPlay, iPhone, Siri, Android, Android Auto, Google Maps and Windows are trademarks of their owners. This project is not affiliated with or endorsed by any of them.
