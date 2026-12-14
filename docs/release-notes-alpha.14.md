Testing release for both devices (T-LoRa Pager and T-Deck Plus). Experimental: what has and has not been tried is in the [full feature list](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/full-readme.md#what-it-does).

**Bluetooth LE TNC (experimental, both devices)**
- A phone APRS app (aprs.fi on iPhone is the one tested) sees every packet the device hears and can have its own messages sent through it: KISS over Bluetooth LE. Settings, Bluetooth LE TNC: one switch, Off or On, off at every power-on. [Details](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/ble-tnc.md)
- Pairing uses a **random 6 digit passkey** each time, shown big on the screen (and spoken on the pager). **PHONE PAIRED** or **PAIRING FAILED** follows; a failed pairing hangs up on the phone. Only a phone paired with the passkey can send.
- **Phone may send:** nothing, messages from your call sign (default), or any packet from your call sign. Only packets with your call sign as the source, no internet paths, at most 8 a minute.
- **On battery the pager sleeps with the link up: about 15 mA for the whole pager** (radio and Bluetooth link included, screen dark, measured on the pager). The T-Deck draws more and was not measured (its keyboard processor stays awake unless it is reprogrammed with a low-power firmware, see [the keyboard page](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/tdeck-keyboard.md)).

**Screen**
- The spreading factor (SF7, SF12...) is always shown in the bottom row. A **Bluetooth icon** (grey with a clock while it waits, blue when a phone is connected) joins the relay and padlock icons.

**Digipeater**
- Moving stations only is now **on by default** (a saved setting is kept). Tried on the air: a first beacon was repeated, a second one from the same spot was skipped, beacons from 600 m to 3.8 km away were repeated.

**Built on the project's own ESP-IDF settings** (power management, tickless idle, Bluetooth modem sleep, the Bluetooth host's memory in the PSRAM).

## How to install: IMPORTANT, a new bootloader

This release changes the bootloader and the build settings, so **an application-only flash from alpha.13 or earlier is not enough**. Use one of:

1. **The web installer** (recommended): [radiohound.github.io/lora-aprs-pager/install](https://radiohound.github.io/lora-aprs-pager/install/). It writes all the parts (bootloader, partition table, boot selector, application) and **keeps your saved settings**.
2. **The complete image**, with `esptool` and the device in download mode. This **erases the saved settings** (you set up your call sign again):

       esptool.py --chip esp32s3 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.14-tlora-pager-sx1262.bin

3. **Building it yourself:** `pio run -e app_release_sdk -t upload` (pager) or `-e tdeck_release_sdk` (T-Deck Plus) writes all three images: bootloader at 0x0, partition table at 0x8000, application at 0x10000.

The `-app-only.bin` files are for devices that **already run alpha.14 or later** (`write_flash 0x10000 ...`). The T-Deck Plus files have `tdeck-plus` in their names; do not put one device's file on the other.

## Tested

- **Pager:** aprs.fi on iPhone: pairing (good and wrong passkey), packets to the phone, a message from the phone sent on the air; 4 hours on battery with the screen dark and the link up; voice calls with Bluetooth on (it stops for the call and starts again); memory flat over about 3 hours.
- **T-Deck Plus:** the same pairing and message tests; 23 minutes asleep on battery with the link up; ten stop/start cycles; memory flat over 3 hours. The T-Deck does **not speak** the pairing messages (the boxes show).

## Not tried / known

- Android, PocketPacket and RadioMail (only aprs.fi on iPhone).
- One 20 minute run once ended with the phone not connected; the cause is not known.
- T-Deck: reading a received message aloud while a phone is connected has not been tried there (a phone connected at the same time as speech used up memory Bluetooth needs to restart). Planned fix: drop the phone link while a message is read aloud, as a voice call does.
- T-Deck current draw with Bluetooth on (no battery gauge); a radio packet waking the pager in the dark is looked at every 100 ms, not by interrupt (delay not measured).
- Moving stations only was not tried between 19 m and 600 m, so the 200 m limit itself was not seen.
