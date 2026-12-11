# lora-aprs-pager

## For the LilyGO T-LoRa Pager and the LilyGO T-Deck Plus

A LoRa APRS tracker, station map and messenger for **two devices**, both **433 MHz**, written from scratch.
It listens on 433.775 MHz, draws the stations it hears on a map from your own SD card, beacons your position, and sends and receives
APRS messages with acknowledgements, all on the device's own screen and keyboard. The map can turn so the way you are moving is at
the top (heading-up), a GPS screen shows the satellites in the sky and their signals, and it can **read messages aloud**. Settings are changed
on the device itself or from a phone.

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
    <td align="center">Wide screen and a rotary knob<br><a href="#what-it-does">What it does</a> · <a href="#controls">Controls</a> · <a href="#power">Power</a></td>
    <td align="center">Keyboard and trackball (alpha, newer)<br><a href="#lilygo-t-deck-plus-alpha">About the T-Deck Plus</a> · <a href="docs/tdeck-low-power.md">Power</a> · <a href="docs/tdeck-keyboard.md">Keyboard firmware</a></td>
  </tr>
</table>

*Both are in demo mode: the stations are simulated. **The shaded terrain on the pager comes from the author's own files and
is not included or offered for download**; maps from the web map maker have no terrain (you can [make your own](docs/map-files.md#making-your-own-terrain)).*

> **[Install it from your browser](https://radiohound.github.io/lora-aprs-pager/install/)**, either device (Chrome or Edge on a computer)
> **· [Download the firmware](https://github.com/radiohound/lora-aprs-pager/releases)** (how to install it by hand: [Build and flash](#build-and-flash))
> **· [What is new in each version](#timeline-versions)**
> **· [Make your map in the browser](https://radiohound.github.io/lora-aprs-pager/)** (United States and Europe)
> **· [Watch it driving](https://radiohound.github.io/lora-aprs-pager/video/heading-up-drive.mp4)** (the pager, 43 seconds)

> **Status: an alpha, working and in active development**, tried by its author on their own devices (**433 MHz, SX1262**). The **pager** has had
> the most use, mostly one unit: offline maps, heard stations, beaconing, two-way messaging and low-power operation with the screen off are among
> what has been used; motion wake while driving, following a station that is moving, and battery runs longer than a day are still being tested.
> The **T-Deck Plus** is newer and has been tried on one unit ([what has and has not been tried](#lilygo-t-deck-plus-alpha)).
> **Testers and bug reports are welcome** ([open an issue](https://github.com/radiohound/lora-aprs-pager/issues)), especially from people with
> another unit of either one.
> **It transmits.** You need an amateur radio licence and your own call sign. Neither device transmits until a call sign is saved.

**Reading this page:** the sections below describe the **T-LoRa Pager** unless they say otherwise. What differs on the T-Deck Plus is in
[its own section](#lilygo-t-deck-plus-alpha).

*Screenshots showing `DEMO MODE` or `N0DEMO` call signs use **demo data**: simulated stations (`N0DEMO-1` to `-8`) produced by the
firmware's demo mode (`DEMO MODE` is shown on the screen, and nothing is transmitted while it is on). In the GPS screen picture the position and altitude
were replaced with sample values (the summit of Mount Diablo); the rest of it is a real reading. In the map credits picture the credits window was
placed over a demo map.*

## Timeline (versions)

Newest first. All releases are testing releases; what has and has not been tried is said under [What it does](#what-it-does). Downloads and full
notes are on the [Releases page](https://github.com/radiohound/lora-aprs-pager/releases).

### v0.1.0-alpha.12 (2026-12-08): ESP-IDF 5, the new pager screens, voice at 1200 bit/s, both devices

- 2026-12-08 **Built on ESP-IDF 5.5** (Arduino-ESP32 3.3.13 through pioarduino) instead of the end-of-life ESP-IDF 4.4
- 2026-12-08 **The pager looks like the T-Deck:** smooth letters, the LIST + MAP view, rounded chat bubbles, a start-up picture and sound, the call sign screen at start-up
- 2026-12-08 **LoRa Voice: a third speech rate, 1200 bit/s**, for SF8 (long-distance trials, rough sound). Default SF7 with 3200. Combinations that cannot keep up with real time
  are corrected or refused ([table](docs/voice.md#which-spreading-factor-goes-with-which-speech-rate)); the called station follows the caller's settings
- 2026-12-08 **R reads the selected received message aloud**; a stuck voice call ends by itself on the T-Deck (safety net)
- 2026-12-08 **T-Deck pocket lock: any key that types something unlocks it** (Shift or Alt alone and the trackball do not)
- The pager's and the T-Deck's files are both at alpha.12 again

### v0.1.0-alpha.11 (2026-12-07): T-Deck map gestures and GPS sleep off by default (T-Deck files only)

- 2026-12-07 **T-Deck touch screen: drag one finger to move the map, pinch two fingers to zoom** (one level at a time, a bigger pinch can take up to three).
  Only on the plain map screen; a drag that begins on the station list does not move the map ([touch notes](docs/tdeck-touch.md))
- 2026-12-07 **T-Deck: "GPS sleeps (screen off)" is now off by default**, because the T-Deck has no motion sensor and a sleeping GPS can take minutes to notice
  that you have set off. The cost is battery: about 42 mA with the screen off instead of about 25 mA (our optional keyboard firmware), calculated. Switch it on
  again under Menu, Settings, GPS, power and clock; a choice you saved earlier is kept ([T-Deck low power](docs/tdeck-low-power.md))
- 2026-12-07 **A check of the screen's backlight** while the screen is off (a lit backlight with a black screen was seen twice during testing, not understood yet):
  it logs and sets the brightness to 0. The USB command `PL` shows the state
- The pager's files and the installer's pager entry stay at alpha.10

### v0.1.0-alpha.10 (2026-12-06): LoRa Voice (experimental), on both devices

- 2026-12-06 **LoRa Voice (experimental)**: one-to-one push-to-talk voice between a T-Deck Plus and a pager, over LoRa at 433.200 MHz with the
  Codec2 speech coder (LGPL-2.1, [credits](#credits-and-licences-of-things-in-the-firmware)); start a call with `V`, hold `Space` to talk,
  `Backspace` (or the **END CALL** button on the T-Deck's touch screen) to end. Off by default. [How it works and what we measured](docs/voice.md)
- 2026-12-06 **Messages:** an acknowledgement sent while the channel was busy was dropped; it is now tried again after 3 seconds
- 2026-12-06 **T-Deck:** the `T` key and the menu entry for the auto-beacon are **remembered across restarts**

### v0.1.0-alpha.9 (2026-12-06): T-Deck touch screen (T-Deck files only)

- 2026-12-06 **Touch screen on the T-Deck Plus**: tap menu rows, stations in the lists, station icons on the map, and the boxes; a nine-cross
  **calibration** at first start and under Menu, Settings, Screen and sound; a ring and red dot show where each tap was read ([touch notes](docs/tdeck-touch.md))
- 2026-12-06 **Crowded stations on the map** are small dots in their own icon's colour at their true positions; the selected station and the one
  followed stay full icons with labels, and only the selected one is yellow
- 2026-12-06 **Start-up:** after the logo and credits, your own icon and call sign show for a moment; with the chevron on the map there is no call sign label
- 2026-12-06 **Messages are read aloud at once**, without the old 6 second wait
- Only the T-Deck files are in this release; the pager's download and installer stay on alpha.8

### v0.1.0-alpha.8 (2026-12-05): the T-Deck Plus

- 2026-12-05 **First release for the [LilyGO T-Deck Plus](#lilygo-t-deck-plus-alpha)**, installable from the same web installer page: smoothed
  letters, rounded chat bubbles and menus, a pocket lock, a start-up picture, and [low power](docs/tdeck-low-power.md) with an optional
  [keyboard firmware](docs/tdeck-keyboard.md)
- 2026-12-05 Read aloud says the **dash** in a call sign ("K 6, A T V, dash 7"), on both devices

### v0.1.0-alpha.7 (2026-12-04): speech after sleeping

- 2026-12-04 Fix: after sleeping with the 40 MHz setting on, the pager's memory stayed slow until a restart, and speech came out broken

### v0.1.0-alpha.6 (2026-12-04): a fix for pagers set up on the pager itself

- 2026-12-04 Fix: settings changed only on the pager's menus, the call sign too, were lost at the next restart if the settings had never been saved
  from the phone page

### v0.1.0-alpha.5 (2026-12-04): better defaults, and install from your browser

- 2026-12-04 **[Web installer](https://radiohound.github.io/lora-aprs-pager/install/)**: install or update from Chrome or Edge; terrain instructions
- 2026-12-04 **On by default** now: gyro-steadied heading, predicted position, smart beaconing, compressed beacons with course and speed, altitude, and
  the comment with every 10th beacon (saved choices are kept)

### v0.1.0-alpha.4 (2026-12-04): the pager talks, and can be set up without a phone

- 2026-12-04 **Messages read aloud** (PicoTTS), in the background while the pager goes on working; spoken reasons when it cannot do something
- 2026-12-04 **All settings on the pager**, including call sign, symbol and path
- 2026-12-04 Battery gauge and charger set correctly; battery voltage in the menu
- 2026-12-03 **Gyro-steadied heading** and **predicted position** (both off by default); better crash records; a message for a card that is not FAT32
- 2026-12-02 **Radio channel**: SF5 to SF12, bandwidth and frequency
- 2026-12-02 **Compressed beacons** with course, speed and altitude
- 2026-11-30 **Smart beaconing** with turn beacons; comment every Nth beacon; status text

### v0.1.0-alpha.3 (2026-11-30): days of battery, maps for anyone, and ready for the road

- 2026-11-30 **[Web map maker](https://radiohound.github.io/lora-aprs-pager/)**: draw your area (United States or Europe) and it puts a public map on the card
- 2026-11-29 **Doubtful GPS positions held back**, and your marker kept sensible while transmitting
- 2026-11-29 **New message box and sounds**, low battery warnings, speaker volume, larger notices
- 2026-11-28 **Vector maps**: public maps at every zoom, close-up streets and trails with shaded terrain; works without an SD card
- 2026-11-28 **Heading-up map** and a **GPS screen** with the satellites
- 2026-11-27 **Battery life from about 1 day to about 4 to 5 days** with the screen off, still listening (10.5 mA asleep, about 13 mA average, estimated):
  40 MHz processor, GPS power off between searches, current leaks removed; measured with a power analyser ([power notes](docs/low-power.md))
- 2026-11-25 **Follow another station**, repeaters that hear you, status icons, motion wake for the GPS
- 2026-11-25 Restart history and many reliability fixes

### v0.1.0-alpha.2 (2026-11-23): the first big power saving

- 2026-11-23 **Light sleep with the screen off, still hearing every packet** (about 24 mA instead of about 65 mA); a Help screen

### v0.1.0-alpha.1 (2026-11-23): first release, written from scratch for the pager

- 2026-11-23 **Offline map** from your own SD card, and **heard stations** with their symbols, four views and full packet details (Mic-E too)
- 2026-11-23 **Beacon** with listen-before-talk
- 2026-11-23 **Messaging** with acknowledgements and retries, quick replies and emoticon pictures
- 2026-11-23 **Setup from a phone**, GPS clock, screen dimming with no lock screen, haptics

## What it does

- **Map.** Offline maps from your SD card, two kinds. The easiest: the **[web map maker](https://radiohound.github.io/lora-aprs-pager/)**, where you
  draw your area (United States or Europe) and it puts a free **public vector map** (OpenStreetMap, by Protomaps) on the card, drawn at every zoom
  (Chrome or Edge on a computer). It has **no shaded terrain** (that takes [files you make yourself](docs/map-files.md#making-your-own-terrain)). Or **raster tiles** in the standard `<z>/<x>/<y>.png|jpg` layout (the same layout the T-Deck LoRa APRS firmware
  uses, so one card works in both). Knob to pan and zoom, GPS position, centre on me. Decoded tiles are cached in PSRAM.
- **Works without an SD card (new).** With no card, or no maps on it, the pager starts as usual and shows **positions only**: you, the heard
  stations in their places relative to you, and a **scale bar** (metres and kilometres). Zoom, pan, heading-up, the station list, messages and
  beacons are used as with a map. The card is looked for **at start-up only**: after putting one in, restart the pager.
- **Close-up vector maps, zooms 15 to 17 (new).** With vector files on the card, zooming past 14 shows roads, trails, points of interest,
  streams and water drawn by the pager itself, with street and trail names written along their lines (and kept upright as the map turns),
  abbreviated the way maps write them. Under it, **shaded terrain** where you have a terrain file (the author's is 1 m lidar), either **Full**,
  **Light** or **Off**, and an optional **trail outline** (Menu, **Settings**, **Map**, or the phone page). Where there is no terrain file, contour lines
  are drawn. **Off** (Full is the default) draws neither shading nor contour lines, for a **faster map**; it makes no difference to raster maps, whose
  shading is part of the picture.
  With raster maps only, the map stops at 14. Close-up maps from the author's files, measured on one pager: a new view takes about 0.7 to
  1.4 s, redrawing one already loaded about 0.14 s in hills and 0.3 to 0.5 s in a dense city. Tried on a drive.
- **Public maps for anywhere (new).** A free public map of OpenStreetMap (no terrain or contours). For the **United States and Europe**, the
  **[map page](https://radiohound.github.io/lora-aprs-pager/)** puts the area you draw on your SD card (Chrome or Edge on a computer; tried on a
  Mac); elsewhere you cut it with typed commands. It needs release v0.1.0-alpha.3 or later. It is
  drawn at every zoom where there is no raster tile, with place names and route numbers when zoomed out. Tried parked on sample areas (demo
  mode), then on one short drive with a card with no raster folder, which went well overall (one pager, one area; no restarts or map read
  errors, the slowest map draw 1.45 s). In the parked sample-area test a first view took 0.6 to 1.6 s zoomed out, except one at zoom 8 that
  took 4.8 s; redraws took 0.2 to 0.3 s, and 0.7 s for a city at zoom 14. How, and the file formats, are in
  [docs/map-files.md](docs/map-files.md).
- **Map credits.** At start-up a small window over the map scrolls through the `credits.txt` files that come with the maps. It closes once all of
  it has been in view (5 s at least) and there is a GPS position, after 60 s at most, or at any key or the knob (on the T-Deck the window sits under the
  start-up picture and does not wait for GPS: 5 s, longer only to finish scrolling); the credits are also in Help,
  page 4.
- **It talks (new; in release v0.1.0-alpha.4 and later).** Choose the message sound **Text to Speech (read aloud)** and a message for you is read
  out: who it is from (the call sign in groups, "K 6, A T V, dash 7") and the text, with emoticons said by name. The voice is **PicoTTS** (American
  English), made on the pager. A message is cut at 100 characters and the speech at 20 seconds; **a press of the wheel stops it**; it is read
  about 6 seconds after the message arrives, so that the acknowledgement goes first. Speech starts after about 1 to 2 seconds and **plays in the
  background**, so the map, GPS, radio and keys go on. When the pager cannot do what you ask, it also says why in a few words. **Tried** on two pagers: sample messages, long digit strings (cut at the limit), a received message read aloud, stopping it with
  the wheel, zooming the map while it talked, and a spoken refusal. **Not yet tried:** speech during a long drive, and its effect on battery life.
  It uses about 1.6 MB of flash and about 2.5 MB of the extra memory.
- **All settings on the pager (new).** Menu, **Settings**: **My station** (call sign, comment, status text, symbol, path, typed on the keyboard;
  the symbol also chosen by name with the knob, the path from the usual ones), **Beacons** and **Beacon contents**, **Radio**, **Map**, **Screen and sound**, and **GPS, power
  and clock**. A press moves a setting to its next usual value; an unusual value can still be set from the phone page. The rules are the phone
  page's. **Checked by tests on a computer and partly used on a pager** (path, sound, volume); not every setting has been walked through.
- **Predicted position (new; on by default from release v0.1.0-alpha.5).** A GPS fix is always a moment old, so while moving, your marker can be drawn ahead of the last fix
  by the time since it arrived plus a quarter second, **never more than 1.25 s of travel**. Only the picture changes: beacons and distances use the
  real fix. Needs about 8 km/h. Tested on a computer and switched on for a day with a drive;
  **how much it helps has not been judged by itself.**
- **Battery gauge and charger (new).** The gauge chip forgets the battery's capacity when the battery is disconnected and then assumes 3000 mAh
  instead of **1500 mAh**: the pager now writes it back at start-up. The charger was left at its own default, a 2048 mA limit: the pager now sets
  **704 mA** (LilyGO's figure) and leaves the charge voltage at 4.208 V. Seen working on one pager. A charge from low takes about 3 hours
  (estimated). The menu's first battery line also shows the **voltage**.
- **A card that is not FAT32 (new)** is named at start-up ("Card is exFAT: format it FAT32") instead of looking like no card. Tested on a
  computer, not yet with such a card in a pager.
- **Heard stations.** Decodes LoRa APRS position packets (plain and compressed positions, objects), draws each station with its
  APRS symbol (24 px, including overlay letters), and keeps a list. Icons that would overlap are fanned out with a line to the true
  position, and the labels are stacked so none covers another. Your own symbol and call sign are drawn too.
- **Four views on the L key**, named as you switch: `LIST+MAP`, `MAP+STATIONS`, `MAP ONLY`, `FULL LIST`. The full list shows, for each
  station, how long ago it was heard, how many packets, whether it came directly or through a digipeater (and which), the path, RSSI and
  SNR, position, distance and bearing from you, its comment, and the complete packet text.
- **Status icons** down the right edge of the map, under the battery: GPS fix (green) or not (grey); the antenna, green with auto-beacon on and
  grey with it off, **red** while transmitting and **purple** for 2 s after a packet is received; what turning the knob does (always shown; it starts as zoom);
  an envelope with the number of unread messages; a padlock while the screen is kept on. The top line shows only `DEMO MODE` or, while following
  a station, its distance, bearing and age.
- **Repeaters that hear you.** When a digipeater repeats one of your packets and the path shows which one, the pager says so and lists it with
  its signal and when it was heard. It has no map position until the pager hears the digipeater's own position.
- **Beacon.** Sends your position with your chosen symbol and comment. Listens first (channel activity detection) and skips the beacon if
  the channel is busy. Auto-beaconing is **off at power-on** unless you switch that on in setup; moving it beacons about once a minute
  after 200 m, standing still every 10 minutes (all settable).
- **Messaging** (design in [docs/messaging.md](docs/messaging.md)). Conversations per call sign with unread badges, threads, compose with
  quick replies on the knob, acks and retries (30 s, then doubling, six tries), one open message per addressee, delete with undo,
  ASCII emoticons drawn as pictures on the screen (the text on the air stays plain ASCII), RSSI and SNR on received messages.
  Messages are kept in the pager's flash.
- **LoRa Voice (experimental; in release v0.1.0-alpha.10 and later).** **Push-to-talk voice between a T-Deck Plus and a pager**, one to one: select a station, press
  **V**, the other device rings, and when it answers you **hold SPACE to talk** and let go to listen, like a small walkie-talkie. The call is set up
  with ordinary APRS messages and then both radios move to **433.200 MHz** (SF7 by default; SF8 with 1600 bit/s for long-distance trials), where the speech is sent with the **Codec2** coder at 1600, 2400 or 3200 bit/s;
  APRS is paused for the length of the call. After each transmission the other side reports back how many packets it heard and how much margin
  there was. Your call sign goes out at the start and end of every transmission. **It is off by default, not encrypted, and needs a licence for the
  frequency you choose.** Measured so far: no lost packets in the house and about 116 m outdoors to a device behind a window; longer range and
  battery use are untested. [How to use it, what it costs and what we measured](docs/voice.md).

  | T-Deck Plus | Pager |
  |---|---|
  | ![T-Deck Plus talking in a call](docs/screenshots/voice-tdeck-talking.png) | ![Pager hearing the other station](docs/screenshots/voice-pager-receiving.png) |

- **Setup from a phone** (or on the pager, above). Press Enter: the pager opens its own WiFi hotspot (random password, QR code on the screen) and serves a
  setup page at `http://192.168.4.1`: call sign, symbol (with a picker), comment, path, power, beacon intervals, haptics, brightness, screen timeout, time zone, the battery shape and how the GPS sleeps while the screen is off.
  The page also has the sounds and speaker volume, heading-up, terrain and trail outline, radio bursts and a Troubleshooting section.
  The hotspot is off again when you leave the screen. **While this screen is open the pager still receives, but sends nothing** (no beacons,
  messages or acks); it does keep watching the battery. Leave the screen when you are done.
- **Clock and battery.** Date and time at the bottom right of the map, from GPS time (kept in the pager's RTC chip, so it is also right at power-on
  without a fix); set your time zone as hours from UTC (California is -8) and tick the box to add an hour in US daylight saving time. An optional
  battery shape in the top right corner shows the charge in green (yellow below 30 %, red below 15 %), with a white lightning bolt while
  charging (with the shape switched off, the percentage in text gets a `+`).
- **Screen timeout.** The screen dims, then the backlight goes off (both times are settable, or never). There is no lock screen: any key or knob turn
  wakes it at once, showing what was there. After the backlight was fully off, that first touch only wakes it. A new message also wakes it.
- **Low power with the screen off.** The processor light-sleeps between events and still hears every packet; the SD card and the display panel are
  powered down; the GPS sleeps and wakes now and then for a fix, **adaptively**: every minute while you are moving, and every few minutes once two fixes in a row
  show you have not moved. With no fix it tries twice more a minute apart, then every 5 minutes or more. Both times, and an off switch, are in the phone setup ("Battery, screen off"). With **motion wake** (off by default, a checkbox in the phone setup) the motion sensor cuts the long GPS sleep short when you start moving
  (tested walking, not yet driving). A beacon sent while
  the screen is off uses the last trusted fix, so it can be a little old; if the last search ended with no usable position, no beacon goes
  out until there is one. See [Battery life](#battery-life). USB disables the sleep, so the serial
  port stays up.
- **Short GPS losses when transmitting (new).** On this pager, transmitting weakens the GPS reception badly (the two
  antennas are side by side; seen on one pager at 20 dBm). It does not happen every time, so nothing is estimated unless the receiver reports no fix. Then, so that your marker does
  not vanish, it moves on once a second at your last speed and direction, at most three times, and waits there for the fix (after 8 seconds it
  turns **grey**, in the same place). To make this possible the pager now keeps reading the GPS and drawing while it sends with the screen on. A loss with no transmission just before it leaves a grey marker at your last real position. Beacons and the GPS icon use real fixes only. This does not improve the reception itself. Tried on one drive of about
  10 minutes with one pager: the marker was much better to follow, the pager reported all 10 beacons sent while moving, and 9 of them showed up on
  aprs.fi (why one did not is not known). Losses around a transmission lasted about 1 to 3 seconds. The log also showed losses with no
  transmission of the pager's near them; their cause is not known.
- **Low battery warnings (new).** A sound from the speaker, a buzz and a large box across the bottom of the screen (30 seconds; one given while the screen is off shows when you wake it) when the battery is low (20 %, or
  3.6 V) and again when very low (10 %, or 3.5 V), also with the screen off. At 3.3 V the pager gives a last warning with a countdown and 30 seconds later
  switches itself off; plugging in USB stops that. A level counts after four readings in a row (about 20 s), and each warning is given once
  until USB is connected again. It switches off on voltage only, because the fuel gauge's percentage is not reliable yet. The
  voltages are first choices, **not checked on this battery**: warnings, sounds and the switch-off were tried on one pager with made-up
  readings (the `battest` build), not by running a battery down. The sound can be switched off on the phone setup page.
- **Notices you can read (new).** Passing notices ("Beacon sent", "Auto beacon ON" and the like) are a banner in
  large letters across the bottom for 4 seconds (at the top on the GPS screen). Notices and the warning and message boxes sit at the bottom,
  so the top of a heading-up map, the way ahead, stays in view.
- **A new message is hard to miss (new; tried on one pager with a real message).** A large box shows who it is from and what it says, for 30 seconds or
  until a key (M opens the messages), and a sound is played once for each new message, also with the screen off. Choose on
  the phone setup page, or on the pager (Menu, **Settings**, **Screen and sound**, **Mail**): **robot chirps** (the default, made for this project), **Text to Speech (read aloud)**, **"You've got packet!"** (a recording of a synthetic
  voice, made with PicoTTS), a **sonar ping**, **classic pager** beeps, or off. The pager plays your choice when you save it.
- **It says when it cannot (new).** Asked by hand for something it cannot do (Power off with USB plugged in, a beacon with no GPS fix or no call
  sign), it shows a box that says why and what to do and buzzes; with the message sound **Text to Speech (read aloud)** it also says in a few
  words why ("USB is plugged in.", "No GPS fix.", "No call sign.").
- **Video:** the heading-up map on a drive (43 seconds, no sound). Click the picture.

  <a href="https://radiohound.github.io/lora-aprs-pager/video/heading-up-drive.mp4"><img src="docs/video/heading-up-drive.jpg" width="300" alt="Video: the heading-up map while driving"></a>

- **Compressed beacons with course and speed, and altitude (new; on by default from release v0.1.0-alpha.5, off in it; sent over days of testing).** On
  the phone setup page, **Position format**: **Plain text** (what it has always sent) or **Compressed, with course and speed**. The compressed form of the
  position is 13 characters instead of 19 (a typical beacon is 53 bytes instead of 59), and other stations and aprs.fi can see **which way you are
  going and how fast**. The course and speed are sent while a recent reading says the pager moves at 3 km/h or more; otherwise only the position.
  The course is in steps of 4 degrees and the speed to about 4 per cent. **Send the altitude** adds it in feet (`/A=`) in front of the comment, with
  either format. Tested on a computer against the specification's own example, our own decoder at several places on earth, and an independent decoder
  (aprslib). **On the air:** one pager, about 17 minutes in all, including one short drive in town (speeds of about 9 to 45 km/h): all 8 compressed
  beacons were received through two iGates, the course and speed decoded to the turns the pager had logged, parked beacons carried no course or speed,
  and aprs.fi showed the symbol and altitude correctly. Not yet tried: highway speeds, other receiving software, the pager with the screen off.
- **Gyro-steadied heading (new; on by default from release v0.1.0-alpha.5, off in it; tried on drives).** On the phone setup page, **Steady the
  heading with the gyro** (needs heading-up). The gyro carries the direction of the map and the arrow between the GPS readings, and each GPS course corrects it
  gently, so the map turns smoothly through a corner instead of in the GPS's steps of a second, and the arrow is **not pulled off while the pager transmits**:
  during a transmission and 3 seconds after it the GPS course is not used at all. The gyro moves the direction only while moving (not at a red light), a GPS course
  that disagrees by more than 35 degrees three readings in a row wins at once (the pager moved on its mount, or the gyro drifted), and the GPS course is not
  used to correct while the gyro says it is turning (it lags a turn). Without the gyro it is the GPS alone, as before. **Tried:** the pager's own code was replayed on
  a recording of one 12 minute drive (screen on, GPS awake), with a transmission simulated every minute that pulled the GPS course off by 35 to 80 degrees:
  the error inside the transmissions fell from a median of 59 degrees to 0.7, and jumps of 20 degrees or more between redraws from 23 to 3 (of 1,661). **Driven** (setting on): the author found the direction steadier and the map rotation smooth. In the record of one hour of a later day, with 499
  readings at 15 km/h or more, the shown direction was typically within 1 degree of a good GPS course, and at worst 15 degrees from it while transmitting. The USB command `Y` prints that record. The gyro runs
  only with the screen on, as before.
- **Smart beaconing (new; on by default from release v0.1.0-alpha.5, off in it; turns tried on drives, speed timing less so).** Switch it on on the phone setup
  page. The **While moving** time (60 s by default) is then used at 90 km/h (56 mph) and faster; slower, it is longer in proportion, up to 3
  times (with 60 s: 90 s at 60 km/h, 120 s at 45 km/h, 180 s at 30 km/h or less, walking included). As before, a timed beacon while moving also
  needs the **Moved** distance, and standing still the long interval is used. **Turns:** an extra beacon just after the GPS direction has changed
  enough and is steady again (60 degrees at 8 km/h, about 32 at highway speed), at least 45 s and 50 m after the last beacon; below 8 km/h turns
  are ignored. Doubtful positions give neither speed nor turns. **With the screen off** the GPS sleeps between fixes, so turns are mostly not
  noticed, and the speed used is the last one read. **Tried:** one drive of about 8 minutes with this version (one pager, screen on): its log shows seven turn beacons, for turns of 74 to
  107 degrees, each at least 47 s after the beacon before, none failed or finding the channel busy, and no restarts. Whether they were
  received has not been checked. A second short drive gave five more turn beacons (turns of 50 to 156 degrees, about 48 s apart), all received. In both drives a turn came
  before any timed beacon was due, so **the speed timing has not been tried on the road**; it is tested on a computer.
- **Radio channel: spreading factor, bandwidth and frequency (new; tried briefly on the air; in release v0.1.0-alpha.4 and later).** On the phone
  setup page (**Radio**) or in the pager's menu (Backspace, **Settings**, **Radio**): spreading factor **SF5 to SF12**, bandwidth **31.25, 62.5, 125, 250
  or 500 kHz**, and a frequency from **420 to 450 MHz** in 2.5 kHz steps. Two presets, **SF12 standard** (the default) and **SF7 standard**, are both
  433.775 MHz and 125 kHz. A change takes effect at once and is kept. On the pager the frequency has its own window: turn the knob to change it,
  press Space to change the step (2.5 kHz, 12.5 kHz, 100 kHz, 1 MHz), press the knob or Enter to keep it, Back cancels. The pager hears **only** stations on the same
  settings, and only they hear it. It always sends with coding rate 4/5; packets say their own coding rate, so a station sending 4/6 is still
  received. **SF5 and SF6** are sent with a 12-symbol preamble (Semtech's advice for them) and only work with radios that support them: the pager's
  SX1262 does, the older SX127x does not (its SF6 is different and it has no SF5). The channel check at those speeds has not been tuned.
  Check that you may use the frequency you choose. Time on the air of a 70-byte packet at 125 kHz: SF12 3.0 s, SF11 1.6 s, SF10 0.8 s, SF9 0.4 s,
  SF8 0.2 s, SF7 0.13 s. A **yellow label** is on the map whenever the channel is not the SF12 standard (SF12 with a star: the bandwidth or frequency
  is not the usual). Receive in bursts only does anything at SF11 and SF12 at 125 kHz. The retry and acknowledgement waits are tuned for the usual
  channel and are not adjusted for the slowest ones. **On the air so far:** SF7 both ways with a Pi; an SF5 beacon heard by an all-SF Pi; a beacon on
  433.575 MHz heard, repeated and passed on by a Pi. Not yet tried: SF6, the other bandwidths, receiving at SF5, messages at the other speeds.
- **Comment and status (new; tried briefly on the air with one pager; in release v0.1.0-alpha.4 and later).** On the phone setup page: **send the comment every N
  beacons** (the first beacon has it, then every Nth; the default is 10 from release v0.1.0-alpha.5, before that 1, every beacon), which makes the others shorter; and an optional **status
  text** (up to 62 characters), sent as an APRS status report. A status report is a packet of its own, so each is **one more transmission**. It
  goes 20 seconds after a beacon, the first once the pager has been on for 10 minutes, then after the first beacon once your chosen time has passed
  (60 minutes by default, 10 at least). No beacons, no status. Seen so far: the comment left off beacons as set, and a first status received 22 seconds after its beacon; **a repeat status has not been
  seen on the air yet** (its timing is tested on a computer).
- **Heading-up map (new; on by default).** The map turns so the way you are moving is at the top, with a north arrow. For north-up, press
  **H**, use the menu or clear its box on the phone setup page; the choice is kept (a pager that already saved north-up stays north-up). Station icons and call signs stay upright; the names printed in the map tiles turn with the
  map. The direction comes from the GPS, so it needs movement (about 4 km/h or more); it changes in steps of 5 degrees or more, and when you stop,
  the last direction is held (after a stop, the checks described under **Position chevron** also decide when the map turns). It is north-up
  until a first direction is known, and while you pan or scroll the list, or follow another station.
  Tried on drives with one pager, with the screen kept on: it turned correctly and quickly enough. On an earlier heading-up drive 7.2 % of the
  GPS's messages arrived damaged; with a larger receive buffer (now in the firmware), a later drive of about 16 minutes had 0.15 % (29 of
  18,751). One drive each, and not under controlled conditions.
- **Doubtful GPS positions are held back (new).** On one pager the 10 s wait at start-up worked and a walk went normally; **no jump has happened
  since, so holding one back has only been tried in tests on a computer.** Indoors one afternoon the receiver reported positions 8 and 9 km
  wrong, and two were beaconed within seconds of the fix returning. Now a jump further than could have been travelled since the last trusted
  position is ignored (the map keeps your previous position, in grey; nothing is sent; the GPS screen says **CHECKING JUMP**) until the readings have agreed
  for 30 s. And after losing the fix for more than 10 s, and at start-up, the map shows the new fix at once but a beacon waits until it has
  been steady for 10 s. Switching the GPS off to save power does not count as losing it. A wrong position that is near, or stays put long
  enough, still gets through. After a long real gap in which you travelled far (without the speed to explain it), expect the 30 s wait.
- **Weak signals are not believed (new; tried on one pager: indoors, restarted receiver, one drive).** On a desk indoors the receiver reported a good-looking fix (3D, HDOP
  1.3) while the position drifted more than a kilometre away, 1000 m below sea level: all but one satellite was weaker than 20 dB-Hz. HDOP
  says nothing about signal strength. A position is now used only with **at least 6 satellites at 20 dB-Hz or more** (4 was tried first
  and let a drifting position through; lapses up to 5 s pass, for our own transmissions) and an altitude above -500 m. **In confirmed
  driving 4 will do:** 30 km/h or more for 10 s with a steady course and positions that really cover that distance, until below 15 km/h
  for 10 s. A drifting receiver reports speed too (23 km/h on the desk), which is why one fast reading is not enough. If the altitude stays
  impossible for a minute with 6 or more strong satellites, as happened once outdoors until a full power-off, the pager **restarts the GPS
  receiver**, which starts it from nothing (at most every 5, then 10, 20, 30 minutes; not yet seen to cure a stuck receiver). A change of
  altitude faster than flight is treated as a jump. While a position is refused your marker stays where it last was, in grey, nothing new is
  sent, and the GPS screen says **UNTRUSTED FIX** and why. (Driving also stops counting after 10 s without a usable position, or when the GPS
  sleeps.) These limits come from one pager and a few screens: indoors, in cities or
  under trees they may refuse a position that would have been good enough, and strong reflected signals can still be wrong. On the one drive
  97 % of the 5 s records at 15 km/h or more had a position in use, with usually 17 to 24 strong satellites, and all beacons were sent; so
  **driving on 4 or 5 strong satellites has not really been tried**. Indoors the stricter rule often accepts nothing. A receiver restart sent
  by hand worked, and took about 5 minutes indoors to give a usable position again; **curing a stuck altitude has not been seen**.
- **Position chevron.** Once the GPS has shown a direction of travel, your position on the map is a red chevron (arrow head) pointing that way,
  with your call sign beside it: straight up on a heading-up map, along your course on a north-up one. It keeps the last direction while you stand
  still. **After a stop the GPS is checked against the gyro (new; tried on one walk and one drive):** on one drive the arrow turned while waiting at a
  light, probably because a wandering GPS position looked like movement. A new direction that matches how far the pager has turned (within
  30 degrees) shows at once; one that does not waits for 30 m of steady travel. At start-up, and just after the screen has been off, there is
  nothing to compare with: it waits until you are about 15 m from where you stopped, or at 10 km/h or more for three readings. The gyro runs
  only while the screen is on (about 1.5 mA, measured in a sleep test, not with the screen on). On the walk, with the screen kept on, its log
  showed new directions followed where GPS and gyro agreed (3 to 20 degrees apart in the entries logged), one disagreeing GPS direction ignored,
  and no case of the GPS having to win against the gyro. A turn of the pager of about 90 degrees on a table read 94. On a later drive of about
  13 minutes the arrow behaved very well at stops (the driver's report); where logged, the gyro and the held arrow were mostly 1 to 4 degrees
  apart, with no direction refused. Once it tilted barely noticeably during a transmission, probably because the transmission deafens the GPS. Until there is a direction, your own APRS symbol is shown. The symbol you transmit does not change.
- **GPS screen.** Press **G**, or choose **GPS satellites** in the menu. On the left, a map of the sky: north up, the horizon on the rim, straight
  overhead in the middle. On the right: no fix (with how long it has been searching) or a 2D / 3D fix, satellites in view, heard and in use, HDOP
  (how well the satellites in use are spread across the sky; it is not a distance), position, altitude, speed and course, and signal bars for up to
  16 of the satellites heard, the strongest. On the sky map the letter says the system (G GPS, E Galileo, C BeiDou, R GLONASS); under the bars the
  colour of the number does. A filled marker or bar is a satellite used in the fix. Without a fix, the last known position is shown in grey.
- **Help screen.** Backspace, then **Help**: the keys and knob actions, a QR code for the map SD card guide, the restart history and the map credits (turn the knob for the next page).
- **Mic-E** position packets (used by many handheld and mobile radios) are decoded, including blanked-digit position ambiguity; checked against
  301 real packets with an independent decoder.
- **Haptic feedback** on knob clicks, new messages, acks and errors.
- **Screenshots over USB** for documentation (`tools/screenshot.py`). The firmware also answers a few one-letter test commands on USB serial
  (`S` screenshot, `M` open Messages, `G<lat>,<lon>,<zoom>` map position, `V<0-3>` station view, `C<call>` select a station, `X` close menus and the GPS screen, `O<terrain><outline>` terrain look for tests (not saved), `K0` / `K1` screen off / wake and `K2` / `K3` close-up map test aids, `Q1` / `Q0` GPS screen on / off, `U<degrees>` test the heading-up map (`U-1` off),
  `H<0-3>` help page, `E1`-`E3` show a refusal box, `J` test the message box and sound, `N0`-`N4` message sound status or play one,
  `W0`-`W3` battery watch status or show a warning, `I` print the motion record and `I9` restart the GPS receiver,
  `N5` read a sample message aloud, `T<text>` say a text, `A<ms>` the pause between call sign letters (not saved), `F<text>` send the speech samples over USB,
  `Y` print the heading record, `L` check the battery gauge, `D<lat>,<lon>[,zoom]` demo mode with simulated stations (never transmits), `B` read the battery gauge, `R` restart; a command with a value
  ends with a new line), and `P...` commands for power
  testing (see [docs/low-power.md](docs/low-power.md)). Send them only from your own computer.

The firmware only **reads** the SD card. Settings and messages live in the pager's own flash.

| | |
|---|---|
| ![List and map view](docs/screenshots/demo-list-map.png) | ![Conversation](docs/screenshots/conversation-thread.png) |
| LIST + MAP view (demo data): six stations with distance, age and signal, the map beside them | A conversation: chat bubbles with time, signal and delivery state; R reads a message aloud |
| ![Full list, following](docs/screenshots/demo-full-list-following.png) | ![Full list, just heard](docs/screenshots/demo-full-list-just-heard.png) |
| FULL LIST view (demo data): everything about the selected station | A station that has just been heard lights up (demo data) |
| ![MAP+STATIONS view](docs/screenshots/demo-map-stations.png) | ![Terrain and trails](docs/screenshots/map-trails.png) |
| MAP+STATIONS view (demo data) | Raster map (zoom 14): terrain and grade-coloured trails from your own map card |
| ![Close-up vector map](docs/screenshots/demo-streets.png) | ![Close-up terrain](docs/screenshots/demo-terrain.png) |
| Close-up vector map (zoom 16, demo data): street names along the streets, heading-up with the position chevron | Close-up with full 1 m terrain (zoom 15, demo data): trails and peak heights |
| ![Writing a message](docs/screenshots/compose.png) | ![Message list](docs/screenshots/conversations.png) |
| Writing a message: the call sign and the text (`:)` typed with Alt+Shift) | Message list |
| ![Setup](docs/screenshots/setup.png) | |
| Phone setup: scan the left code to join the pager's hotspot, the right one to open the page | |
| ![Heading-up map](docs/screenshots/demo-heading-up.png) | ![GPS screen](docs/screenshots/gps-screen.png) |
| Heading-up (demo data): the compass shows where north is | GPS screen (position and altitude replaced with sample values) |
| ![Map credits](docs/screenshots/map-credits.png) | |
| Map credits at start-up (the window placed over a demo map) | |

## Controls

The rotary knob works everywhere on its own; the keyboard types text and gives shortcuts.

**Map**

| | |
|---|---|
| Knob turn / short press | zoom or move / change what turning does (zoom at start, then pan W-E, pan N-S, stations) |
| Knob long press | centre the map on my GPS position |
| `L` | next view: LIST+MAP, MAP+STATIONS, MAP ONLY, FULL LIST |
| `S` | station list order: nearest first / most recent first |
| `M` | messages |
| `C` | centre on me |
| `H` | map heading-up / north-up (kept after a restart) |
| `G` | GPS screen; `G`, `Backspace`, `Enter` or a knob press closes it |
| `T` | auto-beacon on / off (off at every power-on unless set in setup; **on the T-Deck it is remembered across restarts**) |
| `V` | **LoRa Voice (experimental):** call the selected station by voice ([docs/voice.md](docs/voice.md)). In a call: hold `Space` to talk, `Backspace` to end |
| `B` | send one beacon now |
| `Backspace` | main menu: messages, phone setup, beacon now, follow a station / follow me, keep screen on, auto-beacon, Options, GPS satellites, help and restart history, power off |
| `Enter` | phone setup |
| `P` | send a screenshot over USB (with `tools/screenshot.py`) |

**Following:** like a car navigator, the map follows your own position once there is a GPS fix. Panning or scrolling pauses it for 15 seconds;
zooming does not. To follow a moving station instead (a balloon, another vehicle), select it in the list and choose "Follow <station>" in the
Backspace menu; the top row then shows its distance and bearing from you and how long ago it was heard. It moves only when a new position from it is
heard. The same menu goes back to following you.

**Restart history** (Backspace menu, "Help, restart history", third page): the last ten starts with their time, reason (crashes in red) and how
long the run before lasted, plus totals. It is kept in flash, so the RST button and a flat battery do not erase it. This chip reports the RST
button and a power-on the same way.

**Keep screen on** (Backspace menu; the confirmation starts on "No"): the screen does not dim or switch off, which uses much more battery, and a
padlock shows on the map. It is a separate choice from what the map follows, and is always off after a restart.

**Main menu** (Backspace on the map): turn = move, press = choose, long press or Backspace = close. Its top lines show the battery current (and
voltage) with the screen on, and the average current with the screen off. **Settings** in it leads to **My station**, **Beacons** (and
**Beacon contents**), **Radio**, **Map** (heading-up, gyro heading, predicted position, terrain Full / Light / Off, trail outline), **Screen and
sound** (brightness, dim and off times, battery shape, **Mail** sound, **speaker volume**, buzz, low battery sound) and **GPS, power and clock**.
Each press of a setting takes its next value and keeps it. In **My station**, choose a line and type; press the knob or Enter to keep it, hold
the knob to cancel. Battery warnings are never quieter than volume 3.

**Full list view:** turn = select a station, press = write a message to it, long press = show it on the map.
**Messages:** `N` new message, turn = move, press = open / reply / send, long press = menu (reply, cancel retries, delete message,
delete conversation, delete all, undo), `D` = delete (in the list: the conversation, after asking; in a conversation: the selected message **at
once**; undo is possible for 10 s), `Backspace` = back, `M` = back to the map. Typing: hold `Alt` = digits and symbols (`* / + - = : ' " @ _ $ ; ? ! , .`), hold `Alt` and `Shift` together = `( ) < > [ ] \ # % & ^` and the back quote
(so emoticons like `:)` and `<3` can be typed), tap `Shift` = the next letter is a capital.

## Before you transmit

This firmware **transmits** on 433.775 MHz (the LoRa APRS frequency) by default, at up to 22 dBm. It is for **licensed amateur radio operators only**:
- Use your own call sign. The pager will not transmit until you save one (it ships as `N0CALL`).
- 433.775 MHz is the default; the frequency can be changed (420 to 450 MHz, see **Radio channel**), and LoRa Voice uses 433.200 MHz. Check that your licence and your country's band plan allow what you set, on that frequency and at that power.
- It beacons your **GPS position publicly**: anyone on the network can see where you are. Auto-beacon is off at every power-on unless you switch
  it on. One exception: after a **crash restart** (not a power-on or the RST button) it is switched back on if it was on, at most three times in
  a row.
- A numbered message sent to you is **acknowledged automatically**, which transmits.
- Messages are plain text. **Encryption is not allowed on amateur radio**, so none is offered.
- You are responsible for your transmissions: check your local rules before use.

## Power

- **Turn off:** Backspace, choose **Power off**, then **Yes, power off** (the menu starts on No). The pager stops the beacon, saves your
  messages, puts the radio to sleep and tells the battery charger chip (BQ25896) to disconnect the battery. It **refuses while USB is
  connected**, with a box (**CAN'T POWER OFF**, "USB is plugged in."; also spoken with Text to Speech): that is the chip's own rule. The pager also
  switches itself off when the battery is empty (see **Low battery warnings**). Tested on the author's pager: it switched off.
- **Turn on:** hold the **POWER** button for about a second (bottom edge: RST, BOOT, **POWER**, SD socket, USB-C), or plug in USB.
  It starts like any power-on: your settings and messages are kept, auto-beacon is off unless you set it to start on.
- RST restarts the application; BOOT with RST is download mode for flashing (see below). Neither switches the pager off.

### Battery life

| Pager state (default settings) | Current |
|---|---|
| **Asleep:** screen off, still listening (between the once-a-second wake-ups) | **10.5 mA** |
| **Average,** screen off, pager still, including GPS wakes and a beacon every 10 minutes | **about 13 mA** |
| **Screen on, normal brightness** (not dimmed; the top brightness draws much more) | **about 96 mA** |
| **Screen dimmed** | **about 71 mA** |

On the 1500 mAh battery that is **about 4 to 5 days** with the screen off (estimated; a full run down has not been timed). The average depends
mostly on how long the GPS has to search: with weak reception expect about 3 to 4 days. Using the screen, moving, messages and cold shorten
it too.

**Driving (estimates, not measured as a whole):** with the **screen kept on**, plan on **about 11 hours**; it may reach about 15. With the
**screen off**, roughly **2.5 days** of non-stop driving.

Nothing needs setting up. Two of the savings, **GPS power off between searches** and the **40 MHz processor while the screen is off**, can be
switched off under **Troubleshooting** on the phone setup page. They have run for 13 hours on battery with the pager still, and have been road tested with the screen off, but **not on long drives**.

These were measured before the GPS position checks added on 2026-11-29, which may make GPS searches take longer, and before speech, the
background playing of it and the charger and gauge changes; speech's effect on battery life has not been measured.

*How each figure was obtained, and the power use of the parts we measured, are in the [power notes](docs/low-power.md#what-we-ended-up-with); what
each test ran is in [power tests](docs/power-tests.md).*

## LilyGO T-Deck Plus (alpha)

The same application also runs on a **LilyGO T-Deck Plus (433 MHz, SX1262, u-blox GPS)**, released as an alpha from v0.1.0-alpha.8: install it from the
**[web installer](https://radiohound.github.io/lora-aprs-pager/install/)** (choose T-Deck Plus). It is **new and has had little use**: it has been tried
on the author's one T-Deck Plus. It **transmits**, once you have saved your own call sign.

**Tried on it:** the vector map, GPS position, hearing stations and showing their symbols, a beacon heard by another station, messages and their
acknowledgements, setting up from a phone, the screen dimming and going off, and the message sounds and read-aloud (with a longer pause after the
call sign than the pager's), also from a dark screen. The **touch screen** (calibration, menus, station lists, map icons and the boxes) and the crowded-station dots were
tried by the author, including after the screen had dimmed. **On a
drive** (one, on 2026-12-05): automatic and turn beacons were sent as expected, all those compared with APRS-IS had arrived there through nearby
iGates, and there were no restarts.

**Not tried yet, or not known:** the low battery warnings, how close the battery percentage is, how long the battery lasts, how soon it notices you
have set off again after a long stop, and the plain T-Deck or other variants (the GPS is expected to talk at 38400 baud, as the Plus's u-blox one
does). It has been used with a vector map card; raster tiles have not been tried on it.

**Different from the pager:**

- The **trackball** takes the knob's place. On the map, rolling moves the map in any direction and **I** / **O** zoom in and out; in lists and
  menus, rolling up and down chooses. Pressing it is the knob press (with the station list shown, it switches the ball between map and list);
  holding it centres the map on you.
- **Enter** opens phone setup, **Backspace** the menu. The other letter keys are the pager's. The characters `{ | } ~` cannot be typed.
- **Pocket lock:** when the screen goes off, by its timeout or from the menu (**Lock screen**), **any key that types something** wakes it (a letter, number, symbol, Space, Enter or Backspace; Shift or Alt pressed alone send nothing, so they do not); the
  trackball does nothing. That first press only unlocks and is not typed. A trackball press gets a two-note "DUH duh" with the
  screen left as it is, and the third time the T-Deck says "Press any key to unlock" (rolling the ball is silent). A new message still lights the screen, and it stays locked.
  With the screen set never to go off, it locks only from the menu.
- A start-up picture with the version is held (3.75 s at least) while a quiet **"HELLO" in Morse** plays (sound only, nothing is transmitted), at the speaker volume.
  Menu, Settings, Screen and sound, **Start-up sound** turns it off. It stays silent after a crash or a restart of its own.
  Then your own **symbol and call sign** show on their own for a moment (a key press skips the logo, not this).
- The **battery percentage is an estimate** from the voltage (there is no fuel gauge), on a usual curve that has not been checked against this
  battery. With USB connected the icon shows a bolt and keeps the last estimate. Low battery warnings come from it; nothing is switched off.
- **Power saving:** with the screen off and **"GPS sleeps (screen off)" switched on**, it draws about **19.5 mA asleep and 25 mA on average** with our optional keyboard
  firmware (32.5 and 37 mA with LilyGO's), roughly 2 to 3 days on a 2000 mAh battery, calculated, not run down. **That setting is off by default on the T-Deck**
  (from v0.1.0-alpha.11), because the T-Deck has no motion sensor: after standing still, a sleeping GPS can take a few minutes to notice you have set off. With it off
  the GPS stays on and the processor cannot light-sleep, so the screen-off current is about **42 mA with our keyboard firmware (53 mA with LilyGO's)**, roughly 2 days
  on 2000 mAh (calculated from the GPS-awake figure, not run down). Switch it on under Menu, Settings, GPS, power and clock; a choice you saved earlier is kept.
  The screen dims after 30 s and goes off after a minute; the radio keeps listening. Switch it off with its power switch. What was measured, how it was done and the keyboard firmware are in **[T-Deck low
  power](docs/tdeck-low-power.md)**.
- **Touch screen** (from v0.1.0-alpha.9): tap menu rows, stations in the lists, station icons on the map, and the boxes; the first start runs a
  nine-cross **calibration**, which you can repeat under Menu, Settings, Screen and sound. Not yet on the message screens, for typing, or in the
  frequency window. **Drag one finger to move the map and pinch two fingers to zoom** (one level at a time; from v0.1.0-alpha.11). What a tap does, how well it hits and the limits of the screen: **[touch notes](docs/tdeck-touch.md)**.
- **Crowded stations** on the map are shown as small dots in their icon's colour, at their true positions, without labels; the selected station
  and the one being followed stay full icons with labels, and only the selected one is yellow. Zooming in separates the dots.
- With the **chevron** showing (once a direction of travel is known) there is no call sign label beside it; before that, your symbol in a blue ring
  has one.
- **Not there:** the gyro-steadied heading, waking on motion, vibration, and the pager's other savings. The GPS's power cannot be switched
  off on its own.

**Installing it replaces whatever is on the T-Deck** (the web installer too). To be able to go back, save the whole flash first. Put the T-Deck in download mode (hold
the trackball down, tap reset, let go), then, with `esptool.py` (it comes with PlatformIO):

    esptool.py --chip esp32s3 --port <port> read_flash 0 0x1000000 tdeck-backup.bin
    pio run -e tdeck_app -t upload --upload-port <port>

That backup holds your old settings, passwords included: keep it to yourself. Tap reset after flashing if the screen stays dark. The SD card is
laid out as for the pager ([SD card](#sd-card)). `pio run -e tdeck_test` builds a separate hardware test (screen, card, keyboard, trackball,
battery, map, GPS, receive only).

## Hardware

ESP32-S3, 16 MB flash, 8 MB QSPI PSRAM; ST7796 480x222 colour display; **SX1262** radio (the unit it was developed on; an LR1121 version
exists and the bring-up test probes both, but the application drives the SX1262 only); MIA-M10Q GPS; TCA8418 keyboard; rotary encoder; DRV2605 haptic driver; BQ27220 fuel gauge;
BHI260AP motion sensor with gyro; ES8311 audio codec, amplifier and speaker; XL9555 I/O expander that switches power to the radio, GPS, keyboard and SD and **must be initialised before them**; one SPI bus shared by the
display, SD card, radio and NFC. Pins are in `src/boards/tpager/pins.h` and match LilyGoLib's pager variant.

**Opening it up:** you do not need to, but there are photos and notes in [taking the pager apart](docs/disassembly.md).

Things worth knowing (all found on the real hardware):
- Keyboard: the `P` key arrives as raw code 97 and `Enter` as 98 (the chip reports the last column as GPIO-style events), and `Enter` also
  closes matrix key 20. The map is in `src/keymap.h`. The keyboard chip has been seen to stop reporting keys; the firmware now checks its
  setup once a second and re-programs it (cause not proven, suspected radio burst).
- The screen's bytes are swapped for 16-bit pixels in LovyanGFX; icon blending in `src/app/app.cpp` accounts for that.
- Opening the pager's USB serial port with DTR/RTS set resets the chip every time. `tools/screenshot.py` does not set them.

## Build and flash

**The easy way:** the **[web installer](https://radiohound.github.io/lora-aprs-pager/install/)** puts the latest release on a pager from Chrome
or Edge, and keeps the saved settings when updating. The rest of this section is for building it yourself or flashing by hand.

You need [PlatformIO](https://platformio.org/install) (the CLI or the VS Code extension), a LilyGO [T-LoRa Pager](https://lilygo.cc/) (433 MHz, SX1262) and a USB-C cable.
Defaults you may want to change: the clock shows **US Pacific time** (set your own offset on the phone setup page) and the map starts centred on the San Francisco Bay Area until it has a GPS fix.

    pio run -e app                          # the application
    pio run -e app -t upload --upload-port <PORT>

PlatformIO environments: `app` is the application, `pager` is the milestone-1 bring-up test,
`bench` / `bench_tdeck` are the read-only tile benchmarks (see [docs/benchmarks.md](docs/benchmarks.md)); `battest`, `powertest`, `leaktest` and
`gyropower` are test and measurement builds (`battest` **really switches the pager off**; see [docs/power-tests.md](docs/power-tests.md)), and `notx` is
the application with **transmitting compiled out**, for a pager with no LoRa antenna. All but `app`, and `src/bench/`, are development builds you do not
need to use the pager.

**Before the first flash, back up the factory firmware** (the LilyGO menu is replaced by this application):

    python -m esptool --chip esp32s3 --port <PORT> read_flash 0x0 0x1000000 pager-factory-16MB.bin

Restore with `write_flash 0x0 pager-factory-16MB.bin`. LilyGO also publishes factory images in
`Xinyuan-LilyGO/LilyGoLib/firmware`. **To flash, the pager must be in download mode:** hold BOOT, tap RST, release BOOT. After flashing,
press RST alone to start the new firmware.

**Flashing a release file instead of building** (see the Releases page). Put the pager in download mode first, then, with `esptool` installed:

    # first install (or to start clean): the complete image. This ERASES the saved settings (call sign and so on)
    esptool.py --chip esp32s3 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.8-tlora-pager-sx1262.bin
    # update an already installed pager and keep its settings: only the application
    esptool.py --chip esp32s3 --port <PORT> write_flash 0x10000 lora-aprs-pager-v0.1.0-alpha.8-tlora-pager-sx1262-app-only.bin

The T-Deck Plus files have `tdeck-plus` in their names in place of `tlora-pager` and are used the same way (download mode: hold the trackball down,
tap reset, let go). **Do not put one device's file on the other.**

First start: press Enter, join the pager's hotspot from your phone (scan the QR code), open `http://192.168.4.1` and save your call sign.
Until then the pager listens and shows the map but will not transmit.

## SD card

**The card must be FAT32.** Cards over 32 GB usually come formatted exFAT, which the pager cannot read; the pager says so at start-up
("Card is exFAT: format it FAT32"). Formatting erases the card. Windows' own format tool does not offer FAT32 above 32 GB.

`/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.png` or `.jpg`, 256 px tiles on a FAT32 card (the T-Deck's 128 GB FAT32 card mounts
as SDHC and works; `/maps/<REGION>` is accepted too). The first region folder found is used; zoom levels 6, 7, 8, 10, 12 and 14. A card is not
required: without one the screen shows positions only. Optional vector maps go in `/LoRa_Tracker/Vector/`: close-up files and terrain, or a
public base map that works at every zoom without raster tiles, most easily made with the [map page](https://radiohound.github.io/lora-aprs-pager/);
see [docs/map-files.md](docs/map-files.md). For something as large as a continent,
[split it into pieces of about 500 MB](docs/map-files.md#large-areas-split-them-into-pieces) (up to 128 files).
Any set of 256 px tiles in the standard `<z>/<x>/<y>` layout works: the tile packs made for the T-Deck LoRa APRS firmware, or tiles you render yourself
(for example from OpenStreetMap with a tile-rendering tool, respecting the map data's licence and attribution). This firmware only reads the card.

## Tests

The parsers and engines are plain C++ and are tested on a PC:

    for t in aprs batterywarn beacontext buzzquiet cardcheck chargercfg chase clock compress credits emoticons \
             fixgate fixhold gaugecap geo gpsduty gsv hapticpower headingfilter headingup levels loraparams menuopts \
             messaging motionrec msgsounds predict refusal repeater rsthist rxduty savekeys settings smartbeacon \
             speechtext stationedit textedit turnbeacon txbackoff ubx vbase vfiles vrender vterrain vtiles; do
      c++ -std=c++17 -I src test/host/test_$t.cpp -o /tmp/test_$t && /tmp/test_$t; done

Among other things they cover the APRS frame parser and beacon builder, GPS sentences, the u-blox messages sent to the GPS, distance and bearing, the heading-up direction and turning, the gyro-steadied direction, which beacons carry the comment and when the status goes, the compressed beacon, the radio channel limits and time on the air, the smart beaconing times and turns, the satellite sentences for the GPS screen, the settings validation, the messaging engine
(including a message and its ack going through two engines), the emoticon matcher, the keyboard map and text entry (key sequences with the real key numbers), the GPS position checks, battery warnings,
sounds, what is spoken and how call signs and road names are said, the settings menus and My station, the predicted position, the card format
check, the battery gauge and charger settings, and the vector map code. The map page has its own test (`node test/web/test_mapcore.mjs`).

## Layout

| | |
|---|---|
| `src/app/app.cpp` | the application: map, stations, beacon, setup hotspot, glue |
| `src/aprs.h`, `src/nmea.h`, `src/geo.h`, `src/ubx.h`, `src/gpsduty.h`, `src/rxduty.h` | APRS frames, GPS sentences, distance / bearing, u-blox GPS messages, the GPS sleep interval, the receive burst timing (plain C++) |
| `src/messaging.h`, `src/msg_ui.h`, `src/emoticons.h` | messaging engine, its screens, emoticon matching |
| `src/settings_core.h`, `src/webui.h` | settings and their validation, the phone setup page |
| `src/boards/tpager/` | the pager's hardware: pins, screen, I/O expander, knob and keyboard chip, haptics, speaker, motion sensor; battery, charger and clock chips (`board_chips.h`); start-up power, the shared SD / radio bus, switching the SD card, GPS and backlight (`board.h`) |
| `src/boards/tdeck/`, `src/tdeck_test/`, `src/spkplay.h` | **in progress:** the T-Deck's pins and hardware; the application built for it (beacons, messaging and phone setup; battery percentage estimated from the voltage) (`pio run -e tdeck_app`); a bring-up test (`pio run -e tdeck_test`); playing sound, shared by both boards |
| `src/beacon.h`, `src/keymap.h` | beacon timing, the keyboard layout |
| `src/turnbeacon.h` | when a turn is worth a beacon (plain C++) |
| `src/loraparams.h` | the radio channel: limits, presets, preamble, time on the air (plain C++) |
| `src/headingfilter.h` | the gyro-steadied direction: the gyro between GPS courses, held through transmissions (plain C++) |
| `src/headingup.h` | which way is up on the heading-up map (plain C++) |
| `src/fixgate.h`, `src/fixhold.h` | which GPS positions are believed; my marker through a short dropout while sending (plain C++) |
| `src/gyroturn.h`, `src/app/gyro.h` | how far the pager has turned (plain C++); running the gyro while the screen is on |
| `src/motionrec.h`, `src/buzzquiet.h` | the record of motion beside the GPS; ignoring the pager's own buzz |
| `src/batterywarn.h`, `src/tones.h`, `src/msgsounds.h`, `src/refusal.h`, `src/levels.h` | battery warnings, warning tones, message sounds, spoken refusals, volume and brightness steps (plain C++) |
| `src/speechtext.h`, `src/app/tts.cpp`, `src/app/speechplay.h`, `lib/picotts/` | what is said (plain C++); making speech on the pager; playing it in the background; the PicoTTS engine and voice |
| `src/menuopts.h`, `src/stationedit.h` | the settings the pager's menus change; My station typed on the pager (plain C++) |
| `src/predict.h`, `src/cardcheck.h` | my marker drawn a little ahead; why a card did not open (plain C++) |
| `src/gaugecap.h`, `src/chargercfg.h`, `src/app/gaugefix.cpp` | the battery gauge's capacity and the charger's settings |
| `src/repeater.h`, `src/txbackoff.h`, `src/rsthist.h`, `src/hapticpower.h` | which repeater sent a copy, waiting after failed sends, the restart history, powering the haptic driver (plain C++) |
| `src/clock.h`, `src/textedit.h` | local time; typing on the keyboard (plain C++) |
| `src/app/symbols.h` | drawing the APRS symbol icons (also used by the T-Deck test) |
| `src/ui_icons.h` | the status icons (made by `tools/make_ui_icons.py`) |
| `src/app/powertest.h`, `src/app/leaktest.h`, `src/app/gyropower.h` | power measurement builds only, not part of the normal firmware |
| `src/chase.h` | what the map follows (me or a chosen station), and keeping the screen on (plain C++) |
| `src/gsv.h`, `src/app/gpsscreen.h` | the satellite sentences (plain C++), and the GPS screen |
| `src/vtiles.h`, `src/vrender.h`, `src/vbase.h`, `src/vwide.h`, `src/vterrain.h`, `src/vlabels.h`, `src/vfiles.h` | reading PMTiles / vector tiles, drawing them, placing names, picking files (plain C++) |
| `src/app/vecmap.h`, `src/credits.h` | the close-up map and terrain in the application; fitting the credits on the screen |
| `src/symbols24.bin`, `src/emoji18.bin`, `src/web/` | icon data built by the scripts in `tools/` |
| `tools/` | icon builders, `screenshot.py`, `mockup/` (screenshot in a picture of the device), `count_vec.py`, `shard_map.py` (splits large maps), `make_vector_card.py`, `vt_preview.py` with `vt_preview.cpp` (the public map on a computer); checks of the map code on a PC: `vt_dump.cpp` with `check_vtiles.py`, `vt_bench.cpp`, `vt_names.cpp`; `analyze_powertest.py`, `analyze_leaktest.py`, `analyze_gyropower.py` (power recordings), `make_sound_samples.cpp`; `src/main.cpp` is the `pager` bring-up test |
| `tools/make_terrain.py` | shaded terrain from elevation files you download |
| `web/installer/`, `tools/make_site.py` | the web installer (ESP Web Tools) and what puts the web site together; `web/installer/release.json` names the release it installs |
| `web/mapmaker/` | the map page (published with GitHub Pages by `.github/workflows/pages.yml`); its test is `node test/web/test_mapcore.mjs`; Leaflet is included under its own licence |
| `docs/map-files.md` | the map files on the SD card: layout, format, credits |
| `docs/messaging.md` | the messaging design and the reasoning behind it |
| `docs/disassembly.md`, `docs/disassembly/`, `docs/video/` | taking the pager apart, with photos; the video of the heading-up map |
| `docs/benchmarks.md` | tile and vector measurements |
| `docs/low-power.md` | where the power goes on this board, what was measured, how to save energy |
| `docs/tdeck-low-power.md` | the same for the T-Deck |
| `docs/tdeck-keyboard.md` | the T-Deck's keyboard processor: our low-power firmware, how to install and update it |
| `docs/power-tests.md` | what each power test ran and switched, and the long battery runs |

## Not done yet

Other position formats (weather, telemetry and others) are not decoded; bulletins, group text and meeting-spot objects are
designed but not built; speech does not yet announce stations (with road names: tried only as samples on a computer); the LilyGO menu cannot be kept alongside this application (it needs a
two-app flash layout); the tocall is the experimental `APZPGR` (`APLAB2` has been [requested](https://github.com/aprsorg/aprs-deviceid/issues/438) and is not yet listed);
LoRa Voice is one to one only, between these two devices: listening in on a voice frequency (monitoring, as on a repeater or a net) has not been built, and there is no menu row for its list of call signs to answer automatically (see [docs/voice.md](docs/voice.md)); the USB serial link has twice stayed silent after a long run on battery until the cable was plugged in again (cause not found); the [web map maker](https://radiohound.github.io/lora-aprs-pager/) has no shaded terrain (that takes [files you make yourself](docs/map-files.md#making-your-own-terrain)).


## Releases

What each version added is in the [timeline](#timeline-versions). All releases are meant for people who are comfortable flashing firmware and who
hold an amateur radio licence. The source here may be newer than the latest release.
Bug reports are welcome. Not done yet is listed above; changing to the registered tocall once it is listed (the pager currently transmits as the
experimental `APZPGR`, see `docs/tocall-request.md`) is one of the first things to do.

## Licence

The code is under the MIT licence (see `LICENSE`). The pictures, libraries and the voice below keep their own terms.

## Credits and licences of things in the firmware

These pictures are **not** covered by this project's own licence:
- **APRS symbols:** the aprs.fi symbol set by Heikki Hannikainen, OH7LZB (https://github.com/hessu/aprs-symbols), included here with this credit.
  Its licensing is mixed and partly unknown: most symbols are vectorised from the old APRS bitmaps whose designers and licence are unknown,
  some are CC BY-SA 2.0 or public domain, and a few are brand logos (Apple, Microsoft, Kenwood) that belong to those companies. Read its
  `COPYRIGHT.md`. If you are a rights holder and want a symbol removed, open an issue. Built into `src/symbols24.bin` and `src/web/sym*.png` by `tools/make_symbols.py` and `tools/make_symbol_sheets.py`.
- **Emoticon pictures:** Twemoji graphics, (c) Twitter, Inc and other contributors, CC-BY 4.0 (https://github.com/jdecked/twemoji,
  LICENSE-GRAPHICS), built into `src/emoji18.bin` by `tools/make_emoji.py`.

**Speech:** PicoTTS by SVOX AG, with its American English voice, Apache License 2.0; the engine, voice data, licence text and the changes made
to it are in [`lib/picotts`](lib/picotts) (from https://github.com/DiUS/esp-picotts, whose ESP32 resource loading is Apache 2.0, (c) 2024 DiUS
Computing). The voice data files carry no notice of their own and are distributed as part of that engine.

**LoRa Voice (speech coder):** Codec2 by David Rowe and contributors, LGPL-2.1 (https://github.com/drowe67/codec2), used through Phil Schatzmann's
arduino-codec2 library (https://github.com/pschatzmann/arduino-codec2), **unchanged and pinned** to commit `08dcf502d20d5a8311103978dc2a01e75d34bf78`
in `platformio.ini`; change that line to build with another version. The LGPL licence text is in the library's repository. The rest of this project
stays MIT. More in [docs/voice.md](docs/voice.md#licence-and-credits).

**T-Deck keyboard firmware:** `src/tdeck_keyboard` is based on LilyGO's keyboard example, MIT licence ([notice](docs/LilyGO-keyboard-LICENSE.txt)).

**Fonts:** the smoothed letters on the T-Deck's message screens are DejaVu Sans ([licence](docs/DejaVu-LICENSE.txt)), made into
`src/smoothfonts_data.h` by `tools/make_smooth_fonts.py`.

**T-Deck:** its pin numbers, speaker pins, radio voltage and GPS settings were checked against the board files of CA2RXU's LoRa APRS Tracker and
LilyGO's LilyGoLib.

Libraries: LovyanGFX (display), RadioLib (radio), SensorLib (motion sensor; the firmware also contains the Bosch BHI260AP firmware image that
comes with it), and the Arduino-ESP32 core; see each project for its licence. Pin numbers, the board's start-up order, and the charger current
and battery capacity were checked against LilyGO's LilyGoLib (MIT). The sound chip's register values (`src/boards/tpager/speaker.h`) follow `es8311.c` in
LilyGoLib, from Espressif's esp_codec_dev (Apache-2.0, (c) 2023 Espressif Systems). The recorded phrase "You've got packet!"
(`src/voice_packet.pcm`) was made with PicoTTS, with the pause before its last word shortened by hand. The map tiles belong to whoever made them: credit them where
they are shown.

## Prior art (searched 2026-11-22)

No existing LoRa APRS firmware for the Pager and no handheld that draws heard LoRa APRS stations on its own screen was found; that is
"none found", not proof of first. Nearest: Trail Mate (Pager, SD tile map, Meshtastic/MeshCore only), a T-Deck Plus tracker by 2E0LXY
(map planned, different frequency), dk8hc's T-Deck+ firmware (list only), and the CA2RXU tracker (no Pager, no map).
