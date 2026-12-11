# Version history

Newest first. All releases are testing releases; what has and has not been tried is said in the [full feature list](full-readme.md#what-it-does). Downloads and full notes are on the [Releases page](https://github.com/radiohound/lora-aprs-pager/releases).

### v0.1.0-alpha.12 (2026-12-08): ESP-IDF 5, the new pager screens, voice at 1200 bit/s, both devices

- 2026-12-08 **Built on ESP-IDF 5.5** (Arduino-ESP32 3.3.13 through pioarduino) instead of the end-of-life ESP-IDF 4.4
- 2026-12-08 **The pager looks like the T-Deck:** smooth letters, the LIST + MAP view, rounded chat bubbles, a start-up picture and sound, the call sign screen at start-up
- 2026-12-08 **LoRa Voice: a third speech rate, 1200 bit/s**, for SF8 (long-distance trials, rough sound). Default SF7 with 3200. Combinations that cannot keep up with real time
  are corrected or refused ([table](voice.md#which-spreading-factor-goes-with-which-speech-rate)); the called station follows the caller's settings
- 2026-12-08 **R reads the selected received message aloud**; a stuck voice call ends by itself on the T-Deck (safety net)
- 2026-12-08 **T-Deck pocket lock: any key that types something unlocks it** (Shift or Alt alone and the trackball do not)
- The pager's and the T-Deck's files are both at alpha.12 again

### v0.1.0-alpha.11 (2026-12-07): T-Deck map gestures and GPS sleep off by default (T-Deck files only)

- 2026-12-07 **T-Deck touch screen: drag one finger to move the map, pinch two fingers to zoom** (one level at a time, a bigger pinch can take up to three).
  Only on the plain map screen; a drag that begins on the station list does not move the map ([touch notes](tdeck-touch.md))
- 2026-12-07 **T-Deck: "GPS sleeps (screen off)" is now off by default**, because the T-Deck has no motion sensor and a sleeping GPS can take minutes to notice
  that you have set off. The cost is battery: about 42 mA with the screen off instead of about 25 mA (our optional keyboard firmware), calculated. Switch it on
  again under Menu, Settings, GPS, power and clock; a choice you saved earlier is kept ([T-Deck low power](tdeck-low-power.md))
- 2026-12-07 **A check of the screen's backlight** while the screen is off (a lit backlight with a black screen was seen twice during testing, not understood yet):
  it logs and sets the brightness to 0. The USB command `PL` shows the state
- The pager's files and the installer's pager entry stay at alpha.10

### v0.1.0-alpha.10 (2026-12-06): LoRa Voice (experimental), on both devices

- 2026-12-06 **LoRa Voice (experimental)**: one-to-one push-to-talk voice between a T-Deck Plus and a pager, over LoRa at 433.200 MHz with the
  Codec2 speech coder (LGPL-2.1, [credits](full-readme.md#credits-and-licences-of-things-in-the-firmware)); start a call with `V`, hold `Space` to talk,
  `Backspace` (or the **END CALL** button on the T-Deck's touch screen) to end. Off by default. [How it works and what we measured](voice.md)
- 2026-12-06 **Messages:** an acknowledgement sent while the channel was busy was dropped; it is now tried again after 3 seconds
- 2026-12-06 **T-Deck:** the `T` key and the menu entry for the auto-beacon are **remembered across restarts**

### v0.1.0-alpha.9 (2026-12-06): T-Deck touch screen (T-Deck files only)

- 2026-12-06 **Touch screen on the T-Deck Plus**: tap menu rows, stations in the lists, station icons on the map, and the boxes; a nine-cross
  **calibration** at first start and under Menu, Settings, Screen and sound; a ring and red dot show where each tap was read ([touch notes](tdeck-touch.md))
- 2026-12-06 **Crowded stations on the map** are small dots in their own icon's colour at their true positions; the selected station and the one
  followed stay full icons with labels, and only the selected one is yellow
- 2026-12-06 **Start-up:** after the logo and credits, your own icon and call sign show for a moment; with the chevron on the map there is no call sign label
- 2026-12-06 **Messages are read aloud at once**, without the old 6 second wait
- Only the T-Deck files are in this release; the pager's download and installer stay on alpha.8

### v0.1.0-alpha.8 (2026-12-05): the T-Deck Plus

- 2026-12-05 **First release for the [LilyGO T-Deck Plus](full-readme.md#lilygo-t-deck-plus-alpha)**, installable from the same web installer page: smoothed
  letters, rounded chat bubbles and menus, a pocket lock, a start-up picture, and [low power](tdeck-low-power.md) with an optional
  [keyboard firmware](tdeck-keyboard.md)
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
  40 MHz processor, GPS power off between searches, current leaks removed; measured with a power analyser ([power notes](low-power.md))
- 2026-11-25 **Follow another station**, repeaters that hear you, status icons, motion wake for the GPS
- 2026-11-25 Restart history and many reliability fixes

### v0.1.0-alpha.2 (2026-11-23): the first big power saving

- 2026-11-23 **Light sleep with the screen off, still hearing every packet** (about 24 mA instead of about 65 mA); a Help screen

### v0.1.0-alpha.1 (2026-11-23): first release, written from scratch for the pager

- 2026-11-23 **Offline map** from your own SD card, and **heard stations** with their symbols, four views and full packet details (Mic-E too)
- 2026-11-23 **Beacon** with listen-before-talk
- 2026-11-23 **Messaging** with acknowledgements and retries, quick replies and emoticon pictures
- 2026-11-23 **Setup from a phone**, GPS clock, screen dimming with no lock screen, haptics

