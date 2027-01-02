# Version history

Newest first. All releases are testing releases; what has and has not been tried is said in the [full feature list](full-readme.md#what-it-does). Downloads and full notes are on the [Releases page](https://github.com/radiohound/lora-aprs-pager/releases).

### v0.1.0-alpha.18 (2027-01-01): neural voice, CQ calls, and quiet while the phone reads

- 2027-01-01 **Neural voice, pager and T-Deck:** talk and listen in a more natural-sounding voice at 2400 bit/s, plain or error-corrected, from the
  [neural-voice-codec](https://github.com/radiohound/neural-voice-codec) library ([how](voice.md#neural-voice))
- 2027-01-01 **Phone setup page** offers the neural speech choices
- 2027-01-01 **CQ call:** **V** now offers a CQ to anyone on the voice channel, or a call to the selected station
- 2027-01-01 **Monitor and CQ** play whatever they hear, Codec2 or neural, and the last heard line says which
- 2027-01-01 **End call** on the T-Deck's screen needs a half-second hold, so a brush does not end a call
- 2027-01-01 **Fix:** the screen is no longer redrawn while voice is on the air, which made a phone's speech stutter
- 2027-01-01 **Fix, T-Deck:** the RX box on the monitor screen is no longer cut off
- 2027-01-01 **Read aloud:** while a connected phone app reads new messages itself, the radio stays quiet

### v0.1.0-alpha.17 (2026-12-27): voice calls with the phone app, and Bluetooth before the call sign is set

- 2026-12-27 **Fix, pager and T-Deck:** a phone's next transmission is no longer lost when its opening was missed or when the radio was waiting for a
  report
- 2026-12-27 **Voice calls from a phone app:** a call's hello and goodbye are let through, and a radio stays quiet while the connected app answers
  calls ([protocol](ble-protocol.md))
- 2026-12-27 **Bluetooth:** the pager, T-Deck and T-Beam now offer it without a call sign, as the T3 does, so a phone can set one on any of the four;
  nothing is transmitted until then
- 2026-12-27 **Web installer:** the T-Beam 1W and the T3 v1.6.1 too

### v0.1.0-alpha.16 (2026-12-27): the pager and T-Deck restart after phone setup

- 2026-12-27 **Fix, pager and T-Deck:** leaving phone setup restarts the device, so that received voice plays and Bluetooth starts afterwards

### v0.1.0-alpha.15 (2026-12-27): screen-off turn beacons, a phone as the second screen, voice with error correction, and the first T-Beam 1W and T3 downloads

- 2026-12-27 **Pager gyro wake:** the GPS stays on for up to 30 seconds after the fix, so a second turn right after the first is still seen
- 2026-12-26 **Screen-off tracking:** on the pager the gyro wakes the GPS after a turn, and motion wake is on by default (also for settings saved
  with it off); the T-Deck stays awake while moving
- 2026-12-22 to 27 **Bluetooth:** on for 5 minutes at start by default (or always On or Off, saved); settings, beacon, battery, voice and a shared
  message inbox for a paired phone; "Phone may send" gains iGate; a version query ([protocol](ble-protocol.md))
- 2026-12-27 **LilyGO T-Beam 1W:** first release files: tracker with beacons, stations and messages, Bluetooth TNC, and a radio for the phone app
- 2026-12-27 **LilyGO T3 v1.6.1:** first release files: fixed beacon, digipeater, Wi-Fi iGate, and a radio for the phone app
- 2026-12-27 **Setup pages:** the Bluetooth choice and LoRa Voice settings on the pager and T-Deck; Bluetooth and power saving on the T-Beam; bandwidth,
  power, path and map symbol on the T3
- **Defaults:** transmit power 22 dBm and new messages read aloud (saved settings are kept)
- **LoRa Voice:** 2400 EC (error correction, SF7) and fixes to the pager's microphone, the first transmission of a call and the receiver ([voice](voice.md))

### v0.1.0-alpha.14 (2026-12-14): Bluetooth LE TNC, the project's own ESP-IDF settings, both devices

- 2026-12-14 **Bluetooth pairing:** a random 6 digit passkey for every pairing, shown big (spoken on the pager), then PHONE PAIRED or PAIRING FAILED; only a phone paired with the passkey may send; a failed pairing hangs up on the phone; the T-Deck does not speak the pairing
- 2026-12-14 **Digipeater: moving stations only is on by default** (a saved setting is kept); tried on the air

- 2026-12-13 **Always visible on the screen:** the spreading factor (SF7, SF12...) in a white-on-black box in the bottom row next to the clock; a Bluetooth icon (grey with a clock
  while waiting for a phone, blue when one is connected) in the icon column with the relay and padlock icons
- 2026-12-13 **Both devices now use the project's own ESP-IDF settings** (power management, tickless idle, Bluetooth modem sleep, the Bluetooth host's memory in the PSRAM); needed for the
  sleeping Bluetooth link. Flash three images (bootloader, partition table, application) when moving from an older build
- 2026-12-13 **Bluetooth LE TNC (experimental, pager and T-Deck Plus):** a phone APRS app sees every packet the pager hears and can have messages sent through it (KISS over Bluetooth LE);
  one switch, off at every power-on; on battery the pager sleeps with the link up (about 15 mA for the whole pager, radio and Bluetooth link together, with the screen dark; measured on the pager, the T-Deck draws more); "Phone may send" is in the menu and on the phone page ([details](ble-tnc.md))
- 2026-12-11 **Digipeater (experimental):** repeats plain LoRa APRS packets (fill-in or wide), off at every power-on, 3.5 s wait with cancel when another station repeats first,
  30 s duplicate check, optional moving stations only; switched on in Settings, Digipeater (a relay icon shows on the map while it is on); "moving stations only" is also on the phone page ([details](digipeater.md))
- 2026-12-11 **LoRa Voice:** after each heard transmission the speech bytes can be printed on the USB log (key `k`), to make a recording of a call on a computer

### v0.1.0-alpha.13 (2026-12-11): LoRa Voice shows who and where, a voice monitor, both devices

- 2026-12-11 **LoRa Voice slow data:** every voice packet carries 2 bytes that, over 1.6 s, send your call sign, the call sign you are calling, your position and how you
  heard the other side. The call screen shows the talker, the distance and the bearing; a third station on the channel is ignored; the last packet carries an end
  marker. Old devices (alpha.12) ignore the extra bytes and still play the speech ([details](voice.md#slow-data-who-where-and-how-well))
- 2026-12-11 **LoRa Voice monitor** (Menu, LoRa Voice, Monitor voice channel): listens to the voice channel, plays every call and shows who is talking to whom
  (*TO YOU* or *not for you*); it never transmits ([details](voice.md#monitoring))
- 2026-12-11 **The voice screen** has a **GPS tag** (green with the satellite count when your position is live) and, in the monitor, an **RX tag**; a smaller frequency
  and a data box while hearing a sender that sends slow data
- 2026-12-11 **GPS during calls:** the GPS is read while you listen and its data is thrown away while you transmit (the radio spoils it); the position that goes out is
  the last live one. Before this the GPS was not read during a call at all
- 2026-12-11 **1600 bit/s replaces 1200** in the speech options (SF8 fits only 1600); a saved 1200 becomes 1600 and a 1200 call from alpha.12 is still understood
- 2026-12-11 **Backup copy of speech (experimental, off by default):** each packet repeats the previous one's speech at low quality; measured too slow for the processor,
  so leave it off. Lost packets stay silent gaps
- 2026-12-11 **Voice on the T-Deck:** the screen is not fully redrawn while you talk (a full redraw took 65 ms and cost a quarter of the microphone blocks); 0 lost packets
  and no late packets in the test
- 2026-12-11 **57 KB less internal memory in use** (the debugging record of GPS headings moved to external memory); the voice playback task now says in the log if it
  could not start
- 2026-12-11 **T-Deck: GPS sleep is on by default** with a 1 minute wake (it was off); a saved set still on the old defaults is changed once; see [T-Deck low power](tdeck-low-power.md)
- The README is shorter (full text in [full-readme.md](full-readme.md), this page for the history)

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

