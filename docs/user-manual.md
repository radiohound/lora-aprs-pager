# User manual: questions and answers

First version (December 2026, for release v0.1.0-alpha.15). It starts with **what you must set up first** and goes on to the deeper topics, so read from the top until
you have what you need. Each heading is a question in the words people use; use your browser's find (Ctrl+F) or the keyword list below. It applies to the **T-LoRa
Pager and the T-Deck Plus** unless it says otherwise, and the menu wording is the same on both. For how things work and what was measured, follow the links to the
detailed pages.

**Menu names are quoted exactly as they appear on the device.** Where the phone setup page (the hotspot page at `http://192.168.4.1`) words something differently, both are given.

## Contents

| Level | Topic |
|---|---|
| **1. Basics** | [Before you start](#1-before-you-start) · [First start: your call sign](#2-first-start-your-call-sign) · [Your station: symbol, comment, path](#3-your-station-symbol-comment-and-path) · [Maps](#4-maps) |
| **2. Everyday use** | [The screen and its icons](#5-the-screen-and-its-icons) · [Beacons](#6-beacons) · [Screen, sound and battery](#7-screen-sound-and-battery) · [The GPS](#8-the-gps) |
| **3. More** | [Digipeater](#9-digipeater) |
| **4. Advanced** | [Bluetooth LE TNC](#10-bluetooth-le-tnc-with-a-phone-app) · [The "Phone may send" setting](#the-phone-may-send-setting) · [Phone apps and beacons](#phone-apps-and-beacons) |

## Keywords

| If you search for | Go to |
|---|---|
| licence, antenna, N0CALL, first start, setup page, hotspot | [1](#1-before-you-start), [2](#2-first-start-your-call-sign) |
| symbol, comment, path, WIDE1-1 | [3](#3-your-station-symbol-comment-and-path) |
| calibrate, calibration, touch screen, taps miss (T-Deck) | [2](#2-first-start-your-call-sign) |
| SD card, FAT32, exFAT, format, map, tiles, no map | [4](#4-maps) |
| icon, icons, symbols on the screen, antenna, padlock, envelope, SF12 | [5](#5-the-screen-and-its-icons) |
| beacon, auto-beacon, smart beaconing, how often | [6](#6-beacons) |
| screen off, dim, brightness, battery, sound | [7](#7-screen-sound-and-battery) |
| GPS, fix, position, time zone | [8](#8-the-gps) |
| digipeater, repeat, relay, moving | [9](#9-digipeater) |
| Bluetooth, BLE, TNC, KISS, pair, passkey, PIN | [10](#10-bluetooth-le-tnc-with-a-phone-app) |
| aprs.fi, iPhone, app, PocketPacket, RadioMail | [Which phone apps work?](#which-phone-apps-work) |
| Phone may send, my messages, my packets, refused, "only messages are allowed" | [The "Phone may send" setting](#the-phone-may-send-setting) |
| phone beacon, position from the phone, two beacons | [Phone apps and beacons](#phone-apps-and-beacons) |

---

# Level 1: Basics

## 1. Before you start

* **It transmits.** You need an **amateur radio licence** and your own **call sign**. Neither device transmits until a call sign is saved (it ships as `N0CALL`).
* **Never transmit without the LoRa antenna attached.** The transmitter can be damaged by running without one. Screw the antenna on before you switch on a beacon.
* It listens on **433.775 MHz** by default (LoRa APRS) and shows the stations it hears.

## 2. First start: your call sign

On the very first start the only thing you must do is save your call sign.

1. **Press Enter.** The device opens its own WiFi hotspot (random password, **QR code on the screen**).
2. Join that hotspot from your phone (scan the QR code).
3. Open **`http://192.168.4.1`** in the phone's browser. This is the **setup page**.
4. Enter your **call sign** and save.

Notes:

* **While the setup screen is open the device still receives but sends nothing** (no beacons, messages or acknowledgements). Leave the screen when you are done; the hotspot then goes off and the device restarts, keeping your settings and messages.
* The setup page also holds the symbol picker, comment, path, power, beacon intervals, screen and sound settings, time zone and more. Everything on it can also be set on
  the device: **Menu, Settings**.
* **T-Deck only: touch calibration.** After the setup, the T-Deck runs a **calibration that cannot be skipped**: touch each of the **nine crosses** on the screen. The result is saved. If you update from a
  version that never asked, it asks once. At the end it reports how far off its crosses were and says if you should do it again (on the author's unit: 3 px at best, 6 px at worst).
  To run it again later: **Menu, Settings, Screen and sound, Calibrate touch screen** (it then has a **Not now** button). The pager has no touch screen. See [touch notes](tdeck-touch.md).
* **Settings on the device itself:** Menu, **Settings**, **My station** (call sign, comment, status text, symbol, path, typed on the keyboard). A press on a setting moves it to
  its next usual value; an unusual value can still be set from the phone page.

## 3. Your station: symbol, comment and path

**Menu, Settings, My station** (or the setup page):

| Setting | What it is |
|---|---|
| **Call sign** | Yours, with an SSID if you like (for example `K6ATV-7`). |
| **Symbol** | The picture other people see on the map. Chosen by name with the knob, or with the picker on the setup page. |
| **Comment** | A short text sent with your beacon. |
| **Status text** | An optional status packet. |
| **Path** | Which repeaters you ask to repeat you (for example `WIDE1-1`). Pick from the usual ones. |

## 4. Maps

* The device draws maps **from your SD card**. The easiest source is the **web map maker** (`radiohound.github.io/lora-aprs-pager`): you draw your area (United States or Europe) on a computer
  with Chrome or Edge and it writes a free public vector map to the card. Raster tiles in the standard `<z>/<x>/<y>.png|jpg` layout also work, the same as the T-Deck LoRa APRS firmware uses.
* **No SD card, or no maps on it?** It starts as usual and shows **positions only**: you, the heard stations in their places and a scale bar. Zoom, the station list, messages and beacons work the same.
* **The card must be formatted FAT32.** Cards over 32 GB usually come formatted **exFAT**, which the devices **cannot read**. At start-up the device then says **"Card is exFAT: format it FAT32"**
  instead of acting as if there were no card. Formatting **erases the card**, so copy anything you want to keep first. Windows' own format tool does not offer FAT32 above 32 GB; use a
  third-party formatting tool, or a macOS or Linux tool that can make FAT32. A 128 GB card formatted FAT32 works in the T-Deck. FAT32 cannot hold a single file of 4 GB or more (see [map files](map-files.md)).
  The devices only **read** the card; they never format or erase it.
* Raster tiles go in `/LoRa_Tracker/Maps/<REGION>/<z>/<x>/<y>.png` (or `.jpg`), 256 px tiles; `/maps/<REGION>` is also accepted. The web map maker writes the right layout for you.
* The card is looked for **at start-up only**. After putting one in, **restart the device**.
* Shaded terrain and close-up trails and streets need extra files: see [map files](map-files.md).

---

# Level 2: Everyday use

## 5. The screen and its icons

The map screen, with every icon and box numbered. The same icons are used on the T-Deck. Picture: demo data; the envelope and the padlock are added where the firmware draws them, using the
firmware's own icon bitmaps.

![The map screen with numbered icons](screenshots/screen-icons.png)

| No. | What you see | What it means |
|---|---|---|
| **1** | Battery shape, top right | The charge, in green; yellow below 30 %, red below 15 %. A white lightning bolt while charging. If you switch **Battery shape** off, the percentage is written next to the clock instead, with a `+` while charging. |
| **2** | Pin | **Green:** the GPS has a fix. **Grey:** no fix. |
| **3** | Antenna | **Grey:** auto-beacon is off. **Green:** auto-beacon is on. **Red:** transmitting right now. **Purple:** a packet was just received (for 2 seconds). |
| **4** | What the knob does | **Pager:** a magnifier (the knob zooms; it starts like this), horizontal arrows (it pans left and right), vertical arrows (it pans up and down) or the station list (it scrolls the stations). **T-Deck:** a ball (the trackball moves the map in every direction; zoom with **I** and **O**) or the station list. |
| **5** | Envelope and a number | Unread messages, and how many. It is not shown when there are none. |
| **6** | Relay tower | The **digipeater** is on. |
| **7** | Bluetooth | **Grey:** Bluetooth LE TNC is on and waiting for a phone. **Blue:** a phone is connected. |
| **8** | Padlock | The screen is being **kept on**. With three of the icons 5 to 8 on, the padlock sits beside the lowest one. |
| **9** | Position and `TX hh:mm` | Latitude and longitude at the **centre of the map** (yours while the map follows you), and the time of your **last beacon**. The beacon time is left out when the row is too short. |
| **10** | Date and time | Local time from the GPS clock (set the time zone under Settings, GPS, power and clock). |
| **11** | `SF12` box | The radio's **spreading factor** (SF7, SF12 and so on). A `*` after it means the radio is not on the standard 125 kHz / 433.775 MHz. |

Every icon in every state:

![Every icon in every state](screenshots/icon-sheet.png)

Also on the map: **DEMO MODE** at the top left in demo mode; a **FOLLOW** line there while you follow a station (its distance, bearing and how long ago it was heard; **PAUSED** if following is paused);
a **north arrow** with a red tip when the map is turned (heading-up); and a **red crosshair** at the centre of the map. The icon column is kept clear of station labels.

## 6. Beacons

A **beacon** sends your position with your symbol and comment. It listens first and **skips the beacon if the channel is busy**.

* **Auto-beaconing is off at power-on** unless you switch on **Auto-beacon at start-up**. The T-Deck also remembers it when you switch it on with T or the menu, and starts beaconing after a restart. You can also send a beacon by hand from the menu (it needs a GPS fix and a saved call sign).
* **Where:** Menu, Settings, **Beacons**: *Auto-beacon at start-up*, *While moving, every*, *Standing still, every*, *Moved means*, *Smart beaconing*, *Transmit power*.
  Defaults: moving, about once a minute after 200 m; standing still, every 10 minutes.
* **Beacon contents** (Menu, Settings, Beacons, Beacon contents...): *Position format* (plain or compressed), *Send altitude*, *Comment, every Nth beacon*, *Status at most every*.
* **Smart beaconing** adjusts the interval to your speed and sends an extra beacon after a turn. Details: [full notes](full-readme.md).

## 7. Screen, sound and battery

* **Let the screen go off.** It is the single cheapest saving: the screen on uses about 70 to 96 mA on the pager, off about 10 mA asleep. **Menu, Settings, Screen and sound**: *Dim after*, *Screen off after*, *Brightness*.
  Any key or the knob wakes it at once; there is no lock screen. A new message also wakes it.
* **Sounds:** *Mail* (how a received message announces itself: chirps, read aloud, or a recording), *Speaker volume*, *Buzz*, *Low battery sound*, *Start-up sound*.
* **Battery shape** in the top right corner shows the charge.
* Plan on about **4 to 5 days** with the screen off on the pager's 1500 mAh battery, and about 11 hours driving with the screen on. See [low power](low-power.md); the T-Deck draws more ([T-Deck low power](tdeck-low-power.md)).
* **USB:** while plugged in the device never sleeps, so do not judge battery life on USB.

## 8. The GPS

* With the **screen on**, the GPS runs all the time. With the screen **off** it sleeps and wakes at intervals to save power. **Menu, Settings, GPS, power and clock**: *GPS sleeps (screen off)*,
  *GPS wake, moving*, *GPS wake, still*, *Motion wakes GPS*, *GPS power off between*.
* **Pager, moving:** it wakes the GPS every minute. With *Motion wakes GPS* (on by default) it notices a start sooner, and with auto beacon and smart beaconing on, the gyro wakes the GPS after a turn.
* **T-Deck, moving:** it has no motion sensor, so the GPS stays on while you move, and sleeps once you have been still for about 4 minutes.
* A beacon sent while the screen is off uses the **last trusted fix**, so it can be a little old. If the last search found no usable position, no beacon goes out.
* **Time zone and clock:** *Time zone, hours from UTC* (California is -8) and *US daylight saving*. The time comes from the GPS and is kept in the clock chip.
* **The device always uses its own GPS.** It does not take its position from a phone (see [Phone apps and beacons](#phone-apps-and-beacons)).

---

# Level 3: More

## 9. Digipeater

The device can **repeat** other stations' packets. Think first: a handheld indoors is a poor digipeater, and one that repeats everything makes a busy channel busier.

* **Menu, Settings, Digipeater:** the **Digipeater** line is **off, fill-in or wide**. It is **off at every power-on**. While on, a green relay tower shows on the map.
  **Fill-in** repeats packets whose next hop is `WIDE1-1` or your call sign; **wide** also repeats `WIDE2-1` and `WIDE2-2`.
* **How do I stop it repeating the same station again and again?** **Moving stations only** (on by default): a position is repeated only from a station that has **moved**
  since the last position the device kept for it (*Moved means*, 200 m by default under Beacons). A station heard for the first time counts as moved. Messages, acknowledgements and
  status carry no position and are always repeated.
* The menu shows how many packets were repeated and skipped since power-on. Details: [Digipeater](digipeater.md).

---

# Level 4: Advanced

## 10. Bluetooth LE TNC with a phone app

### What does Bluetooth do?

The device becomes a **Bluetooth LE TNC** (KISS over Bluetooth LE). A phone APRS app that speaks it sees every LoRa APRS packet the device hears, and can have its
**messages** sent through the device. The device stays a radio modem: the phone draws the map, writes the messages and talks to the internet. It is **not classic
Bluetooth**, so in the app choose "Bluetooth LE" or "BLE TNC". It is **experimental**. Details: [Bluetooth LE TNC](ble-tnc.md).

### How do I turn Bluetooth on?

**Menu, Settings, Bluetooth LE TNC...**, then press the **Bluetooth** line to choose **5 min at start** (the default), **On** or **Off**.

* **5 min at start:** Bluetooth is on for 5 minutes after power-on, so a phone can connect without a visit to the menu. If none does, it goes off. Once a phone has connected it stays on until the phone has been gone for 30 minutes.
* **On** keeps it on, also after a restart. **Off** keeps it off. The choice is saved.
* It starts without a call sign too, so a new device can be set up from a phone. Nothing is transmitted until a call sign is saved.
* It does not run during a **voice call**, in demo or setup mode, or when the battery is at **10 % or less** (unless charging). It starts again by itself above 15 % or when charging.
* A **Bluetooth icon** shows in the icon column: **grey with a clock** while it waits for a phone, **blue** when a phone is connected.

### How do I pair a phone?

1. Switch Bluetooth on. The device advertises as **LoRa APRS Pager XXXX** (pager) or **LoRa APRS TDeck XXXX** (T-Deck); XXXX is the last four characters of its address.
2. In the app, choose the Bluetooth LE TNC and pick that name. If several devices are near, compare XXXX.
3. The device shows a **blue "PAIR THE PHONE" box with a 6 digit number**. Type that number into the phone. A **new number is made for every pairing**.
4. On success the box turns **green, "PHONE PAIRED"**; on a wrong number it turns **red, "PAIRING FAILED"** and the device hangs up on the phone. Start again from step 3.
5. After the first time the phone **reconnects by itself**, also after hours away or after the device has slept. No number is asked.

The **pager also says** the number and the result aloud. The **T-Deck stays silent** for this (its memory is tighter) but shows the same boxes. Any key closes a box.

### Which phone apps work?

Tested: **aprs.fi on iPhone**. Not tried yet: Android, PocketPacket and RadioMail. For the aprs.fi iPhone app:

* Sending messages in it is a **paid in-app feature**, and its login is your aprs.fi account (email), not the APRS-IS passcode. Receiving needs neither.
* Set its **Transmit using** switch to **TNC**, and keep the app **open** to transmit through the TNC.

### The phone says connected, but nothing arrives or goes out

* **Pair again.** A phone whose pairing failed would look connected while every write is refused; the device now hangs up on a failed pairing, so a connection that stays up has paired.
* Look at the counters in **Menu, Settings, Bluetooth LE TNC...**: `Out N, in N, sent N, refused N.` (out = packets to the phone, in = frames from the phone, sent = went on the air, refused = did not).
* Messages go out only under your **call sign**, at most **8 packets a minute**, and only if the channel is free.

### The "Phone may send" setting

**Menu, Settings, Bluetooth LE TNC..., Phone may send.** It decides what the phone may have **transmitted on LoRa**. It does not change what the phone **receives**: the phone always sees every packet the device hears.

| On the device | On the phone setup page | What the phone can have sent on the air |
|---|---|---|
| **nothing** | Nothing | Nothing. The phone only listens. |
| **my messages** (default) | Messages from my call sign | APRS **messages** whose source is your call sign. |
| **my packets** | Any packet from my call sign | Any packet whose source is your call sign, including **position beacons**. |

Whichever you choose, a packet from the phone goes out only if it has **your call sign (any SSID)** as its source, is not a third-party packet, has no internet path
(`TCPIP`, `qA...`, `IGATE`), fits in one LoRa packet, and the channel is free; never more than 8 a minute. The setting is saved.

### Whose call sign does a phone message use?

The **app's**, for example `K6ATV`, not the device's own (for example `K6ATV-6`). Replies come back to the phone, because the device passes on every packet it hears. The device accepts any
SSID of its saved call sign, so the two can differ. Giving the app its own SSID keeps replies for the phone apart from replies for the device.

### Does Bluetooth use a lot of battery?

On the **pager**, screen dark and a phone connected, the **whole pager** (processor, radio listening, GPS asleep with a fix held, and Bluetooth) uses about **15 mA**, read from the battery
gauge. With Bluetooth off the same pager sleeps at about 10 mA, so the link adds about **5 mA**. With the screen lit it is about 90 mA either way. On the **T-Deck** no figure has been measured with
Bluetooth on; it draws more than the pager even with Bluetooth off. See [Bluetooth LE TNC](ble-tnc.md#power).

## Phone apps and beacons

### Why does the app's beacon not go out?

Because of "Phone may send". With the default (**my messages**) the device refuses the app's **position beacon** and counts it under "refused" in the menu. On the USB serial port (115200) the
reason is printed: `ble: refused: only messages are allowed`. Messages written in the app still go out.

What the aprs.fi iPhone app sends as a beacon (captured December 2026): a timestamped position report from your call sign, destination `APFII0` (the app's identifier), path `WIDE1-1,WIDE2-1`, your
phone's current position and altitude, a symbol chosen in the app, and **no speed or course**.

### Should I choose "my packets" so the app can beacon?

Usually **no**. The app's beacon would go on the air **as the app wrote it**: its own path, symbol and altitude, not the device's. If the device is also beaconing, you would have **two beacons**
per interval from the same call sign. Sending the app's beacons through the device has **not been tested on the air**.

### Can the app change the device's beacons or radio settings?

**An APRS app such as aprs.fi: no.** It can send packets (as far as "Phone may send" allows), and the device ignores the standard KISS settings commands (TX delay, persistence and so on).

**The LAPRS iPhone app (under development): yes.** A paired phone running it can change the Station, APRS radio and Beacon settings, ask for a beacon, share the message inbox and use the radio for LoRa Voice
([protocol](ble-protocol.md)). The same settings stay available on the device and the setup page ([Beacons](#6-beacons)).

### Does the device use the phone's position?

**No.** It always uses its **own GPS**. The aprs.fi app's position beacon is refused (or, with "my packets", sent as it is) and is never used as the device's position. Taking the position from the
phone was considered, for devices without a GPS and for saving power, but on a pager or T-Deck it would save only a few mA while driving (estimated), so it was not built.

---

## Not covered yet

This is a first version. Still to be added: the map screens and controls, messaging and the knob, voice calls, the T-Deck keyboard and touch screen, flashing and updating. Until then see the
[full feature list](full-readme.md) and the other pages in this folder. If a question is missing here, that is a gap in this page.
