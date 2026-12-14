# Release notes (DRAFT, not published)

Version number and date to be chosen on the day. Nothing in this branch has been pushed or tagged.

## What is new

- **Bluetooth LE TNC (pager and T-Deck Plus, experimental).** A phone APRS app (aprs.fi on iPhone tested) sees every packet the device hears and can have its messages sent
  through it. Settings, Bluetooth LE TNC: one switch, Off or On, off at every power-on. On battery the pager sleeps with the link up (about 15 mA for the whole pager with the Bluetooth link included, screen dark, measured at the battery **on the pager; the T-Deck draws more and was not measured with Bluetooth**; Bluetooth alone adds about 5 mA to the 10 mA it needs without it).
  Details and limits: [ble-tnc.md](ble-tnc.md).
- **Digipeater** moving-stations-only now tried on the air (first heard is repeated, a second beacon from the same spot is skipped, beacons from places 600 m and more away are repeated).
- **Screen:** the spreading factor is always shown in the bottom row; a Bluetooth icon joins the relay and padlock icons.
- **Built on our own ESP-IDF settings** (needed for the sleeping Bluetooth link).

## Flashing (important)

This release changes the partition table settings and the bootloader. Flash **three images**: bootloader at 0x0, partition table at 0x8000, application at 0x10000
(esptool `--flash-mode keep`). The web installer must be given all three; a stock application-only flash is not enough. Saved settings (NVS) are kept.

## Tested

- Pager: aprs.fi on iPhone (pairing, packets, a message through the pager on the air), 4 hours on battery with the screen dark and the link up, voice call with Bluetooth on (Bluetooth stops for the call and restarts).
- T-Deck: pairing, packets, a message sent on the air, 23 minutes asleep with the link up, ten stop/start cycles, voice call.

## Not tested / known

- Android, PocketPacket, RadioMail.
- One 20 minute run ended with the phone not connected; the cause is not known.
- Memory splits over a long run on a pager used for many tests: the largest free block fell to 29 KB and then voice sound and Bluetooth could not start until a restart.
  Being watched on the release build; see the open item in the status report.
- **T-Deck power.** It has no battery gauge, so there is no figure with Bluetooth on. Expect it to draw clearly more than the pager: the T-Deck's keyboard has a processor of its own that
  stays awake unless it is reprogrammed with a low-power firmware (a board-level job with a serial adapter, which most owners will not have done; see [the keyboard page](tdeck-keyboard.md)).
  Our low-power figures for the T-Deck assume that firmware.
- The 200 m threshold of moving-only was not tried between 19 m and 600 m.
- **T-Deck: spoken messages while a phone is connected.** On the T-Deck, a phone connected at the same time as speech lowered the memory Bluetooth needs to restart. The T-Deck is therefore silent for the pairing messages (the boxes show). Reading received messages aloud with a phone connected has not been tested on the T-Deck. Planned fix: drop the phone link while a message is read aloud, as a voice call does.
