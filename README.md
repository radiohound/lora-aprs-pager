> **This is the `lacf3-dev2` test branch, not the release.** It adds LACF 3.0.0-dev.2, a draft compact frame format being worked
> out with Fabrice Morel, F4MLV. There are no downloads for it: build it yourself with PlatformIO (`pio run -e app` pager,
> `-e tdeck_app` T-Deck, `-e tbeam` T-Beam 1W, `-e t3` T3 v1.6.1). For the released firmware use the
> [main branch](https://github.com/radiohound/lora-aprs-pager). It has not been tried on the air.
>
> - **Received LACF is always read.** Stations, messages and the phone app see it as ordinary packets.
> - **Sending it is off until you turn it on:** pager and T-Deck, the menu item *Send LACF (test)* or the phone setup page;
>   T-Beam and T3, the setup web page. Radios and iGates without LACF cannot read what you then send.
> - **The digipeater** (pager, T-Deck, T3) repeats a LACF frame as LACF and adds its signal report; a text frame stays text.
> - Third-party traffic from the internet is always sent as text.

# lora-aprs-pager

## A LoRa APRS tracker, station map, messenger, digipeater and iGate for LilyGO boards: T-LoRa Pager, T-Deck Plus, T-Beam 1W and T3 v1.6.1

All four are **433 MHz** boards, and this firmware is written from scratch for them. It listens on 433.775 MHz, beacons, and sends and receives
APRS messages with acknowledgements. A phone can set them up and use them, and a phone APRS app can use one as a **Bluetooth LE TNC**. The
**pager and T-Deck Plus** also draw the stations they hear on a map from your own SD card, on their own screens and keyboards.

<table>
  <tr>
    <th>LilyGO T-LoRa Pager</th>
    <th>LilyGO T-Deck Plus</th>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/pager-photo.jpg" alt="The T-LoRa Pager showing a close-up map with shaded terrain, named trails and a station list" width="440"></td>
    <td align="center"><img src="docs/screenshots/tdeck-photo.jpg" alt="The T-Deck Plus showing a trail map" width="270"></td>
  </tr>
  <tr>
    <td align="center">Wide screen and a rotary knob</td>
    <td align="center">Keyboard, trackball and touch screen (newer)</td>
  </tr>
  <tr>
    <th>LilyGO T-Beam 1W</th>
    <th>LilyGO T3 v1.6.1</th>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/tbeam-photo.jpg" alt="The LilyGO T-Beam 1W with its small screen showing a call sign and Listening" width="150"></td>
    <td align="center"><img src="docs/screenshots/t3-photo.jpg" alt="The LilyGO T3 v1.6.1 showing its start-up screen" width="330"></td>
  </tr>
  <tr>
    <td align="center">1 watt, with GPS</td>
    <td align="center">Small and simple, no GPS</td>
  </tr>
</table>

*The pager and T-Deck are in demo mode: the stations are simulated. The shaded terrain on the pager comes from the author's own files and is not
included or offered for download.*

| Board | What it has | Best for |
|---|---|---|
| **[T-LoRa Pager](#what-it-does)** | Colour screen, keyboard, knob, GPS | Carrying, with maps |
| **[T-Deck Plus](#the-t-deck-plus-alpha)** | Colour touch screen, keyboard, trackball, GPS | Carrying, with maps |
| **[T-Beam 1W](#the-lilygo-t-beam-1w)** | Small screen, buttons, GPS, 1 watt | Tracking from a car, or as the phone's radio |
| **[T3 v1.6.1](#the-lilygo-t3-v161-early)** | Small screen, no GPS | A fixed digipeater or iGate, or as the phone's radio |

> **[Install it from your browser](https://radiohound.github.io/lora-aprs-pager/install/)** (all four boards; Chrome or Edge on a computer)
> **· [Download the firmware](https://github.com/radiohound/lora-aprs-pager/releases)**
> **· [Make your map in the browser](https://radiohound.github.io/lora-aprs-pager/)** (United States and Europe)
> **· [What is new in each version](docs/version-history.md)**
> **· [Watch it driving](https://radiohound.github.io/lora-aprs-pager/video/heading-up-drive.mp4)** (43 seconds)

> **Status: an alpha, working and in active development.** Tried by its author on their own devices. The **pager** has had the most use
> (mostly one unit); the **T-Deck Plus**, **T-Beam 1W** and **T3** are newer and have each been tried on one unit. **Testers and bug reports are welcome**
> ([open an issue](https://github.com/radiohound/lora-aprs-pager/issues)), especially from people with another unit of any of them.
> What has and has not been tried is stated in the [full feature list](docs/full-readme.md#what-it-does).
>
> **It transmits.** You need an amateur radio licence and your own call sign. No board transmits until a call sign is saved.

**Base station:** [lora-aprs-pi](https://github.com/radiohound/lora-aprs-pi) is the Raspberry Pi version: a tracker, digipeater and iGate
for LoRa HATs and SX1302 concentrators that also speaks LoRa Voice with this firmware (a USB headset on the Pi), with the same digipeater rules.

## What it does

- **Map.** Offline maps from your SD card: a free public vector map you make in the browser (United States or Europe, no shaded terrain), or
  raster tiles in the standard `<z>/<x>/<y>` layout (the same as the T-Deck LoRa APRS firmware). With vector files, close-up zooms show roads,
  trails and names. It also works with no card, showing positions only. [Map files](docs/map-files.md)
- **Heard stations.** Decodes LoRa APRS positions (plain, compressed, objects, Mic-E), draws each with its APRS symbol, and keeps a list with
  signal, distance, bearing and path. Four views on the **L** key.
- **Beacon.** Sends your position with the symbol and comment you choose, including compressed beacons with course, speed and altitude, smart
  beaconing and turn beacons. It listens first and skips the beacon if the channel is busy. Auto-beacon is off at every power-on.
- **Messaging.** Conversations per call sign, acknowledgements and retries, quick replies, emoticons shown as pictures. [Messaging design](docs/messaging.md)
- **It can talk.** Messages can be read aloud (PicoTTS) and the device says why when it cannot do something.
- **LoRa Voice (experimental).** Push-to-talk voice between a T-Deck Plus and a pager, one to one, over 433.200 MHz with Codec2; with a phone, also
  [from other radios](docs/voice.md#with-a-phone). The call screen shows who is
  talking, how far away they are and in which direction (their position travels with the voice). A **monitor** mode listens to the channel and plays any call, showing who
  is talking to whom. Off by default, not encrypted, and it needs a licence for the frequency you choose. [How to use it and what we measured](docs/voice.md). **Listen:** [LoRa Voice encoded sample](https://radiohound.github.io/lora-aprs-pager/audio/lora-voice-call.wav) (the pager, 3200 bit/s), [the pager's text to speech sample](https://radiohound.github.io/lora-aprs-pager/audio/pager-speech.wav)
- **Digipeater (experimental).** Repeats other stations' plain LoRa APRS packets (fill-in or wide), off at every power-on, with a 3.5 s wait, cancelled when a higher
  digipeater repeats first, and an option for moving stations only. [How it works](docs/digipeater.md)
- **Bluetooth LE TNC (experimental).** A phone APRS app sees every packet the pager or T-Deck Plus hears, and can have its own messages sent through it:
  KISS over **Bluetooth LE** (the standard in hessu's BLE-KISS-API; it is not classic Bluetooth, so choose "Bluetooth LE" or "BLE TNC" in the app). Tested with **aprs.fi on iPhone**;
  PocketPacket, RadioMail and Android are not tried yet. On for 5 minutes after power-on by default, or always On or Off (Settings, Bluetooth LE TNC). Pairing uses a random passkey shown on the screen, and only a phone
  paired with it can send. The pager sleeps with the link up (about 15 mA for the whole pager, radio and Bluetooth link included, with the screen dark on battery; measured on the pager,
  the T-Deck draws more). A Bluetooth icon shows on the screen while it is on. [How it works](docs/ble-tnc.md)
- **Heading-up map.** The map turns so the way you are moving is at the top, steadied by the gyro on the pager. North-up is one key away.
- **GPS handling.** A GPS screen with the satellites in the sky, checks that hold back doubtful positions, and a marker that carries on
  through short losses.
- **Radio channel.** Spreading factor SF5 to SF12, bandwidth 31.25 to 500 kHz and frequency 420 to 450 MHz are set on the device; the usual
  channel is 433.775 MHz, SF12 or SF7, 125 kHz.
- **Setup from a phone.** Press Enter, join the device's own Wi-Fi hotspot and open the setup page at `http://192.168.4.1`. Everything
  is also on the device's menus.
- **Low power with the screen off.** The processor light-sleeps and still hears every packet; the GPS sleeps and wakes for a fix. While you move,
  the pager's gyro wakes it after a turn, and the T-Deck (no motion sensor) keeps it on.
  Warnings for a low battery. [Figures below](#power)

The full list, with what was tried, how and when, is in **[the full feature list](docs/full-readme.md#what-it-does)**. Keys and knob actions
are in **[Controls](docs/full-readme.md#controls)**. Setup and everyday questions are in the **[user manual](docs/user-manual.md)**.

| | |
|---|---|
| ![List and map view](docs/screenshots/demo-list-map.png) | ![Conversation](docs/screenshots/conversation-thread.png) |
| LIST + MAP view (demo data) | A conversation |
| ![Close-up vector map](docs/screenshots/demo-streets.png) | ![GPS screen](docs/screenshots/gps-screen.png) |
| Close-up vector map (demo data) | GPS screen (position and altitude replaced with sample values) |
| ![LoRa Voice call on the pager](docs/screenshots/voice-call-pager.png) | ![LoRa Voice call on the T-Deck Plus](docs/screenshots/voice-call-tdeck.png) |
| LoRa Voice call, pager (drawn from the screen layout, sample values) | LoRa Voice call, T-Deck Plus (drawn, sample values) |
| ![LoRa Voice monitor on the pager](docs/screenshots/voice-monitor-pager.png) | ![LoRa Voice monitor on the T-Deck Plus](docs/screenshots/voice-monitor-tdeck.png) |
| LoRa Voice monitor, pager: a call to us (drawn) | LoRa Voice monitor, T-Deck Plus (drawn) |

## Before you transmit

This firmware **transmits** on 433.775 MHz (the LoRa APRS frequency) by default, at up to 22 dBm on the pager and T-Deck Plus, 1 watt on the T-Beam 1W and 20 dBm
on the T3. It is for **licensed amateur radio operators only**:

- Use your own call sign. The device will not transmit until you save one (it ships as `N0CALL`).
- 433.775 MHz is the default; the frequency can be changed (420 to 450 MHz), and LoRa Voice uses 433.200 MHz. Check that your licence and your
  country's band plan allow what you set, on that frequency and at that power.
- It beacons your **GPS position publicly**: anyone on the network can see where you are. Auto-beacon is off at every power-on unless you switch
  it on (one exception: after a crash restart it is switched back on if it was on, at most three times in a row).
- A numbered message sent to you is **acknowledged automatically**, which transmits.
- Messages are plain text. **Encryption is not allowed on amateur radio**, so none is offered.
- You are responsible for your transmissions: check your local rules before use.

## Install

**The easy way:** the **[web installer](https://radiohound.github.io/lora-aprs-pager/install/)** puts the latest release on any of the four devices from
Chrome or Edge, and keeps your saved settings when updating. Building it yourself, flashing by hand and backing up the factory firmware are in
**[Build and flash](docs/full-readme.md#build-and-flash)**. Installing replaces whatever is on the device, so save the factory firmware first if you
want to go back.

**New to it? Start with the [user manual](docs/user-manual.md):** questions and answers from the first-start basics (call sign, SD card, maps, beacons) to the advanced topics (digipeater, Bluetooth LE TNC), with a keyword list to search.

**First start, pager and T-Deck Plus:** press Enter, join the device's hotspot from your phone (scan the QR code), open `http://192.168.4.1` and save your call sign.
Until then it listens and shows the map but will not transmit.
Any of the four can also be given its call sign from the [LAPRS app](#the-iphone-app-under-development); for the T-Beam and T3 see their sections below.

**SD card:** the card must be **FAT32** (cards over 32 GB usually come as exFAT, which the device cannot read; it says so at start-up).
Maps go in `/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.png` or `.jpg`, and vector files in `/LoRa_Tracker/Vector/`. Without a card it shows
positions only. The firmware only reads the card. [Details](docs/map-files.md)

## Power

| Pager state (default settings) | Current |
|---|---|
| **Asleep:** screen off, still listening | **10.5 mA** |
| **Average,** screen off, pager still, including GPS wakes and a beacon every 10 minutes | **about 13 mA** |
| **Screen on, normal brightness** | **about 96 mA** |
| **Screen dimmed** | **about 71 mA** |

On the 1500 mAh battery that is **about 4 to 5 days** with the screen off (estimated; a full run down has not been timed), or about 3 to 4 days
with weak GPS reception. Driving with the screen kept on: about 11 hours (estimated). These figures were measured before several later changes
and are not a guarantee. The T-Deck Plus draws more; its figures are in [T-Deck low power](docs/tdeck-low-power.md). How each figure was
obtained: [power notes](docs/low-power.md#what-we-ended-up-with), [power tests](docs/power-tests.md).

## The T-Deck Plus (alpha)

The same application runs on a **LilyGO T-Deck Plus** (433 MHz, SX1262, u-blox GPS), from v0.1.0-alpha.8. It is **new and has had little use**: one
unit, tried on the vector map, GPS, hearing stations, beacons, messages, phone setup, message sounds and read-aloud, touch, and one drive. Not
tried yet: the low battery warnings, how long the battery lasts, raster tiles, and other variants. A trackball takes the knob's place, there is a
touch screen (drag to move the map, pinch to zoom), and a pocket lock wakes on any typed key. It has no motion sensor, so no gyro heading and no
motion wake. Full notes: **[T-Deck Plus section](docs/full-readme.md#lilygo-t-deck-plus-alpha)**, [touch](docs/tdeck-touch.md),
[keyboard firmware](docs/tdeck-keyboard.md).

## The LilyGO T-Beam 1W

A tracker with a small screen and two buttons, its own GPS and up to 1 W.

**On its own:**

- **Beacon:** by hand or automatic, with smart and turn beacons, the symbol and comment you choose, and a status text.
- **Stations and messages:** each station heard is shown as it arrives. Messages addressed to your call sign are kept and acknowledged, and you
  can answer with a ready-made reply.
- **Radio:** presets or your own frequency, spreading factor and bandwidth; 10 dBm, 22 dBm or 30 dBm (1 W). A fan cools the board, and if it
  gets too hot, High is sent as Medium.
- **Setup:** from the buttons, or from a phone's browser over the T-Beam's own Wi-Fi network (start it in Settings; the screen shows the name
  and password, then open `http://192.168.4.1`). A new unit can also
  be given its call sign from the LAPRS app over Bluetooth.
- **Power saving:** with the screen off and the unit standing still, the GPS is switched off between checks.

**With a phone:** a Bluetooth LE TNC for APRS apps, or the [LAPRS app](#the-iphone-app-under-development) for the map, messages, settings and
LoRa Voice. It has no digipeater or iGate of its own.

Download it from the [releases](https://github.com/radiohound/lora-aprs-pager/releases) (from v0.1.0-alpha.15; the release notes say how to install it), or build and upload with
PlatformIO: `pio run -e tbeam -t upload`. Or use the [web installer](https://radiohound.github.io/lora-aprs-pager/install/). **Attach the antenna before it transmits.**

## The LilyGO T3 v1.6.1 (early)

The popular T3 (TTGO LoRa32) 433 MHz board, with an ESP32-PICO-D4, an SX1278 and a small OLED. It works two ways: **on its own** as a
digipeater and iGate on a hill or a rooftop, or **with the LAPRS iPhone app** as a full LoRa APRS station with voice. New, and tried on one board.

**On its own**, carrying on after a power cut:

- **Fixed beacon:** from a position you set, at the interval you choose.
- **Digipeater:** off, fill-in (WIDE1-1) or wide (WIDE2-N), for all stations or only moving ones.
- **iGate:** over Wi-Fi, stations heard are passed to APRS-IS. Messages from the internet to a station heard here can be sent on the air
  (off unless you turn it on; not tried yet).
- **Screen:** each station as it is heard, with distance and direction, and messages to its call sign. On its own it does not keep or
  acknowledge messages.

**Setting it up without the app:** for 5 minutes after power-on the T3 makes its own Wi-Fi network. Its name and password are on the
screen; join it and open `http://192.168.4.1`. The page sets the call sign, comment, frequency, spreading factor, fixed beacon, digipeater,
Wi-Fi and iGate, bandwidth, power, path and map symbol.

**With the app**, the phone supplies the screen, keyboard, GPS, microphone and speaker:

- **Map and stations**, **messages** with acknowledgements (the phone sends them, so the app must be connected), and **beacons** at the
  phone's position, or at the fixed one when the phone's is not known.
- **LoRa Voice:** push to talk, both ways. While voice is on, the T3 does not hear or send APRS, so digipeating, iGate and beacons pause.
- **Settings:** everything above, including the fixed station. A **Bluetooth only** choice keeps Wi-Fi off altogether.
- **APRS-IS through the phone:** passing what the T3 hears to the internet, and (Apps may transmit: iGate) messages back to RF. Only
  while the app is running. Not tried on the T3 yet.

**Not yet:** holding messages for the phone while it is away, weather or telemetry, and updates over Wi-Fi. The T3's own iGate does not
pass the phone's beacons and messages to APRS-IS, or bring messages for its own call sign from the internet. The app also shows some
settings the T3 does not use (automatic and smart beaconing, screen and clock).

**Memory** is tight on this board (no PSRAM), so it uses the NimBLE library for Bluetooth. With a phone connected and the iGate running,
about 80 KB was free.

**Power:** up to 20 dBm (100 mW). Packets and voice both start at 17 dBm (50 mW). The radio chip is rated for 20 dBm only 1% of the time
(about 36 seconds an hour), so long or frequent transmitting there may overheat or wear it.

Download it from the [releases](https://github.com/radiohound/lora-aprs-pager/releases) (from v0.1.0-alpha.15; the release notes say how to install it), or build and upload with
PlatformIO: `pio run -e t3 -t upload`. Attach a 433 MHz antenna before it transmits.

## The iPhone app (under development)

**LAPRS** is an iPhone app for LoRa APRS. It connects over Bluetooth to a pager, T-Deck Plus, T-Beam or T3 running this firmware, or to a
Raspberry Pi running [lora-aprs-pi](https://github.com/radiohound/lora-aprs-pi). It is **under development** and cannot be downloaded yet.

- **Map:** the stations heard, with their APRS symbols, and red dots showing where you were heard. Works without cell service with maps you
  download by area or state, down to street level; uses Apple Maps when there is a connection.
- **Stations:** a list with distance and direction, and filters for weather, moving and fixed stations.
- **Messages:** conversations like a phone's texting, with delivery status, retries, and hold to cancel or delete. A pager, T-Deck or
  T-Beam shares them, so the radio and the phone show the same ones.
- **Beacons:** your own position and symbol, sent by hand or automatically, standing still or moving.
- **Voice calls:** call one station and be called, with recently called stations one tap away.
- **LoRa Voice:** hold to talk, with the phone's microphone and speaker and noise removal. It picks the best codec both ends can play,
  including neural voices with error correction, which a pager or T-Deck cannot hear without a phone.
- **Radio settings:** frequency, spreading factor, bandwidth, power, call sign, beacon and voice settings, set from the phone, including
  a T3's fixed station (beacon, digipeater, Wi-Fi iGate). A new radio with no call sign can be set up this way: connect over Bluetooth and
  enter it. Nothing is transmitted until then. A Raspberry Pi is set up on its own web page.
- **APRS-IS:** see stations from the internet within a distance you choose, and send and receive messages that way. The app can also act
  as an iGate, and pass messages from the internet to RF.

## Hardware

**Pager:** ESP32-S3, 16 MB flash, 8 MB PSRAM; 480x222 colour display; SX1262 radio; MIA-M10Q GPS; keyboard, rotary encoder, haptic driver, fuel
gauge, motion sensor with gyro, audio codec and speaker; one SPI bus shared by the display, SD card, radio and NFC. Opening it up is not
needed, but there are [photos and notes](docs/disassembly.md). Pin numbers and things worth knowing are in the
[full notes](docs/full-readme.md#hardware).

## Not done yet

Other position formats (weather, telemetry) are not decoded; bulletins, group text and meeting-spot objects are designed but not built; speech
does not yet announce stations; the LilyGO menu cannot be kept alongside this application; the tocall is the experimental `APZPGR`
(`APLAB2` has been [requested](https://github.com/aprsorg/aprs-deviceid/issues/438) and is not yet listed); LoRa Voice calls between a pager and a T-Deck are one to one only, and the monitor only listens;
the USB serial link has twice stayed silent after a long run on battery until the cable was plugged in again (cause not found); the web map
maker has no shaded terrain (that takes [files you make yourself](docs/map-files.md#making-your-own-terrain)).

## Contributing and tests

Bug reports are welcome. The parsers and engines are plain C++ and are tested on a PC (the command and a list of what is covered are in the
[full notes](docs/full-readme.md#tests)). The map page has its own test (`node test/web/test_mapcore.mjs`). Where the source files are:
[layout](docs/full-readme.md#layout).

## Licence and credits

The code is under the MIT licence (see `LICENSE`). The pictures, libraries and the voice keep their own terms:

- **APRS symbols:** the aprs.fi symbol set by Heikki Hannikainen, OH7LZB; licensing is mixed, read its `COPYRIGHT.md`. Open an issue if you are a rights holder and want a symbol removed.
- **Emoticons:** Twemoji graphics, CC-BY 4.0.
- **Speech:** PicoTTS by SVOX AG, Apache License 2.0 (in [`lib/picotts`](lib/picotts)).
- **LoRa Voice:** Codec2 by David Rowe and contributors, LGPL-2.1, through Phil Schatzmann's arduino-codec2 library, unchanged and pinned. The rest stays MIT. [More](docs/voice.md#licence-and-credits)
- **Keyboard firmware, fonts, libraries and board data:** LilyGO's keyboard example (MIT), DejaVu Sans, LovyanGFX, RadioLib, SensorLib, the Arduino-ESP32 core, and LilyGO's LilyGoLib and CA2RXU's LoRa APRS Tracker for pin numbers and settings.
- The map tiles belong to whoever made them: credit them where they are shown.

The complete list of credits is in **[the full notes](docs/full-readme.md#credits-and-licences-of-things-in-the-firmware)**. A search for prior art
(2026-11-22) found no existing LoRa APRS firmware for the Pager that draws heard stations on its own screen; the nearest are listed there.
