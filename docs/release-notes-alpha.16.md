Testing release. It fixes a fault in v0.1.0-alpha.15 on the pager and T-Deck Plus. Experimental: see the [full feature list](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/full-readme.md#what-it-does).

**Fix (pager and T-Deck Plus)**
- After the phone setup page had been used, received voice could be silent and Bluetooth did not start until a restart. The device now **restarts by itself when you leave setup**. Settings and messages are kept, and automatic beacons and the digipeater stay as you had them.

**T-Beam 1W and T3 v1.6.1**
- No change from alpha.15 apart from the version number.
- **Install** with `esptool`; the web installer does not cover these boards. A new board takes the complete image at `0x0` (this **erases saved settings**); one that already runs this firmware keeps them with the `-app-only.bin` file at `0x10000`.
  - T-Beam: `esptool.py --chip esp32s3 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.16-tbeam-1w-sx1262.bin`
  - T3: `esptool.py --chip esp32 --port <PORT> write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.16-t3-v161-sx1278.bin`
- **Attach the antenna before they transmit.**

Everything else that was new in [alpha.15](https://github.com/radiohound/lora-aprs-pager/releases/tag/v0.1.0-alpha.15) is in this release too.

## How to install the pager and T-Deck Plus

- **The web installer** (recommended): [radiohound.github.io/lora-aprs-pager/install](https://radiohound.github.io/lora-aprs-pager/install/). It keeps your saved settings.
- **From alpha.14 or later**, the `-app-only.bin` file is enough and keeps your settings: `esptool.py --chip esp32s3 --port <PORT> write_flash 0x10000 <file>`.
- **From alpha.13 or earlier**, use the web installer, or the complete image at 0x0 (this **erases the saved settings**).

The T-Deck Plus files have `tdeck-plus` in their names; do not put one device's file on the other.
