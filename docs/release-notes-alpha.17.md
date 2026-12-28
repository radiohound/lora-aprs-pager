Testing release. Experimental: see the [full feature list](https://github.com/radiohound/lora-aprs-pager/blob/main/docs/full-readme.md#what-it-does).

**Fix (pager and T-Deck Plus)**
- Voice from a phone: its next transmission is no longer lost when the opening was missed, or when the radio was waiting for a report.

**Voice calls with a phone app (all four devices)**
- A call's hello and goodbye now get through, and a radio stays quiet while the connected app is answering calls. The iPhone app that uses this is still under development.

**Setting up from a phone (all four devices)**
- A radio with no call sign can now be found over Bluetooth, so you can set it from the phone. Nothing is transmitted until you have one. The T3 already did this; the pager, T-Deck Plus and T-Beam are new. A new T-Beam no longer opens Wi-Fi setup by itself (Bluetooth is off while that screen is up); it is still in the Settings menu.

**Web installer**
- [radiohound.github.io/lora-aprs-pager/install](https://radiohound.github.io/lora-aprs-pager/install/) now covers all four: pager, T-Deck Plus, T-Beam 1W and T3 v1.6.1. **Attach the antenna before they transmit.**

## Installing with esptool

- The `-app-only.bin` file at `0x10000` keeps your settings (from alpha.14 or later on the pager and T-Deck).
- The complete image at `0x0` **erases saved settings**. Use `--chip esp32` for the T3 and `--chip esp32s3` for the others.
- The file names say which device each is for; do not put one device's file on another.
