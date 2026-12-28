Testing release for the T-LoRa Pager and T-Deck Plus, and the first one for the LilyGO T-Beam 1W and T3 v1.6.1. Experimental: see the [full feature list](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/full-readme.md#what-it-does).

**Tracking with the screen off**
- **Pager:** when the gyro senses a turn it wakes the GPS early, so turn beacons go out although the GPS sleeps between positions.
- **Pager:** waking the GPS on motion is now on by default, also for settings saved with it off.
- **T-Deck** (no motion sensor): the GPS stays awake while you are moving and sleeps once you are parked.

**Bluetooth**
- **Bluetooth is now on for 5 minutes after every start**, then off if no phone has connected. It can be set to always On or Off, and the choice is saved.
- A phone can read and change the Station, APRS radio and Beacon settings, ask for the battery level and for a beacon, and share one message inbox with the device. A version query tells an app what the radio can do ([protocol](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/ble-protocol.md)).
- **Phone may send** has a new choice, **iGate**, which also lets messages from the internet be sent on the air. Messages an iGate puts on the air are read and acknowledged.
- A paired phone can use the device as its radio for LoRa Voice.
- These are for the project's iPhone app, which is **under development** and not yet available. Other APRS apps work as before ([details](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/ble-tnc.md)).

**LoRa Voice**
- A new speech choice, **2400 EC**: the 2400 bit/s sound with error correction, at SF7. Both ends need this release or later ([details](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/voice.md#2400-ec-error-correction)).
- Fixes: the pager's microphone keeps up while you talk; a long first transmission no longer fails the call; the receiver keeps listening between packets.

**Setup page** (phone browser)
- New: the Bluetooth choice and the LoRa Voice settings.

**Defaults for a new installation** (saved settings are kept)
- Transmit power 22 dBm, for beacons and voice.
- A new message is read aloud.

**Fix**
- Saving the setup page keeps the LoRa Voice settings.

**New: LilyGO T-Beam 1W** (433 MHz)
- A tracker on a small screen and two buttons: beacons, stations heard, messages with ready-made replies, up to 1 W. A Bluetooth TNC for APRS apps, and a radio for the LAPRS app ([details](https://github.com/radiohound/lora-aprs-pager/blob/main/README.md#the-lilygo-t-beam-1w)).
- **Install** with `esptool`; the web installer does not cover this board. `esptool.py --chip esp32s3 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.15-tbeam-1w-sx1262.bin` (this **erases saved settings**). A board that already runs this T-Beam firmware keeps them with the `-app-only.bin` file at `0x10000`.
- **Attach the antenna before it transmits.**

**New: LilyGO T3 v1.6.1** (433 MHz, early)
- On its own: a fixed beacon, digipeater (fill-in or wide) and Wi-Fi iGate, set up from a phone's browser. With the LAPRS app: a full station with messages and LoRa Voice ([details](https://github.com/radiohound/lora-aprs-pager/blob/main/README.md#the-lilygo-t3-v161-early)).
- **Install** with `esptool`; the web installer does not cover this board. `esptool.py --chip esp32 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.15-t3-v161-sx1278.bin` (this **erases saved settings**). A board that already runs this T3 firmware keeps them with the `-app-only.bin` file at `0x10000`.
- For 5 minutes after power-on it makes its own Wi-Fi network (name and password on its screen): join it and open `http://192.168.4.1`. Attach a 433 MHz antenna before it transmits.

## Known issue

**Restart the pager or T-Deck Plus after using the phone setup page.** Until you do, received voice can be silent and Bluetooth does not start.

## How to install the pager and T-Deck Plus

- **The web installer** (recommended): [radiohound.github.io/lora-aprs-pager/install](https://radiohound.github.io/lora-aprs-pager/install/). It keeps your saved settings.
- **From alpha.14**, the `-app-only.bin` file is enough and keeps your settings: `esptool.py --chip esp32s3 --port <PORT> write_flash 0x10000 <file>`.
- **From alpha.13 or earlier**, use the web installer, or the complete image at 0x0 (this **erases the saved settings**).

The T-Deck Plus files have `tdeck-plus` in their names; do not put one device's file on the other.
