Testing release for both devices (T-LoRa Pager and T-Deck Plus). Experimental: see the [full feature list](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/full-readme.md#what-it-does).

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

## How to install

- **The web installer** (recommended): [radiohound.github.io/lora-aprs-pager/install](https://radiohound.github.io/lora-aprs-pager/install/). It keeps your saved settings.
- **From alpha.14**, the `-app-only.bin` file is enough and keeps your settings: `esptool.py --chip esp32s3 --port <PORT> write_flash 0x10000 <file>`.
- **From alpha.13 or earlier**, use the web installer, or the complete image at 0x0 (this **erases the saved settings**).

The T-Deck Plus files have `tdeck-plus` in their names; do not put one device's file on the other.
