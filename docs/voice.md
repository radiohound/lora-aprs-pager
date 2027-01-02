# LoRa Voice (experimental)

Push-to-talk **voice over LoRa** on the **T-Deck Plus** and the **T-LoRa Pager** running this firmware: call one station, or call **CQ** to anyone
listening. To call one station, select it, press **V** and choose **Call a station**; the other device rings, and when it is answered you hold **SPACE**
to talk and let go to listen. It works like a small walkie-talkie: only one side talks at a time.

The pages below describe the pager and T-Deck on their own. A phone can also talk through a radio: see [With a phone](#with-a-phone).

> **Experimental.** It works and has been tested a lot on the bench and around one house, but it is new. Only our own devices can talk to each
> other this way (it is not a standard and no other LoRa device understands it). It is **off by default**. Read [Before you use it](#before-you-use-it).

| Pager, in a call (hearing the other station) | T-Deck Plus, in a call (hearing the other station) |
|---|---|
| ![Pager in a call: who is talking, distance, bearing and position](screenshots/voice-call-pager.png) | ![T-Deck Plus in a call: distance, bearing and position](screenshots/voice-call-tdeck.png) |

| Pager, monitoring the channel | T-Deck Plus, monitoring the channel |
|---|---|
| ![Pager monitoring: a call to us](screenshots/voice-monitor-pager.png) | ![T-Deck Plus monitoring: a call to us](screenshots/voice-monitor-tdeck.png) |

*These pictures are drawn from earlier screen layouts with sample call signs, distances and positions; they are not photographs or screen captures.
Since v0.1.0-alpha.18 the screen is not redrawn while voice is on the air, so the live distance and bearing shown in them do not appear.*

## Before you use it

* **Your licence is your own business.** The voice channel is **433.200 MHz** by default (you can pick 433.300, 433.400 or 433.600). In the United
  States that is inside the 70 cm amateur band, which needs an **amateur licence**. In other countries the same frequency can fall under other
  rules (some license-free 433 MHz bands do not allow voice, or limit power and duty cycle). Check what applies where you are before you transmit.
  The firmware sends **your call sign at the start and at the end of every transmission**, which is what station identification asks for, but it
  does not make a transmission legal.
* **It is not encrypted.** Anyone with a receiver set to the same radio settings and a Codec2 or neural decoder can listen.
* **Fit the antenna** before you transmit, as with everything else here.
* **It is off by default.** Turn it on, **on both devices**: **Menu, Settings, LoRa Voice (experimental)..., Voice calls**.
* **Both devices must hear each other on the normal APRS channel first**, because the call is set up there (see [How it works](#how-it-works)).

## With a phone

The [LAPRS iPhone app](../README.md#the-iphone-app-under-development) (under development) uses the radio as its modem for voice: the phone is the
microphone, the speaker and the screen. It works through a **pager, T-Deck Plus, T-Beam 1W or T3** running this firmware, or a Raspberry Pi
running [lora-aprs-pi](https://github.com/radiohound/lora-aprs-pi).

* **Push to talk on the voice channel**, up to 30 seconds at a time, heard by anyone listening there. No call needs to be set up.
* **Call one station:** tap **CALL** on the Talk screen and pick a station heard lately, one you called recently, or type a call sign. The request
  goes out on the normal APRS channel, as between a pager and a T-Deck, so the two stations must hear each other there. A pager or T-Deck being
  called without a phone needs **Voice calls** on.
* **Being called:** the app rings and you answer or decline there. The connected radio stays quiet while the app is answering calls.
* **To use it:** connect the app to the radio over Bluetooth, tap **TALK** on the app's Radio page, and hold to talk. For neural speech, leave the
  codec on **Auto** or choose a Neural one. **Phone may send** on the radio must not be Nothing. **Voice calls** in the pager's or T-Deck's menu
  does not need to be on.
* **The radio's call sign must match yours.** While voice is on, the radio is on the voice channel and does not hear or send APRS.
* **Speech:** Codec2 at 1600, 2400, 2400 EC or 3200, or a **neural voice** (with or without error correction) that sounds more natural at the
  same small size. SF7 or SF8 (neural: SF7 or lower).
* **Auto** (the default) uses 2400 EC until everyone heard in the last 5 minutes can play neural speech, then neural with error correction.
  You can also choose the codec yourself.
* **Neural speech** is heard by a phone, a Raspberry Pi, or a pager or T-Deck with neural voice (from v0.1.0-alpha.18).

The protocol is in [ble-protocol.md](ble-protocol.md).

## Settings

**Menu, Settings, LoRa Voice (experimental)...** The defaults work for a first call; change nothing unless you have a reason.

| Setting | Default | What it does |
|---|---|---|
| **Voice calls** | off | Turns the feature on. Both devices need it. With it off, a call request is declined with "off". |
| **Voice channel** | 433.200 MHz | The frequency both devices move to during a call: 433.200, 433.300, 433.400 or 433.600. The caller's choice is used. |
| **Spreading factor** | SF7 | 5 to 8. A higher number reaches further but each packet takes longer on the air, and the voice has to be sent in step with real time, so only some combinations with the speech rate work: see the table below. |
| **Voice power** | 22 dBm | Transmit power for voice: 2, 5, 10, 14, 17, 20 or 22 dBm. Replies (the signal report) always go out at 10 dBm. |
| **Speech** | 3200 bit/s | The Codec2 speech rate: 1600, 2400, **2400 EC** or 3200. A higher rate sounds better; **2400 EC** is the 2400 sound with error correction (see [2400 EC](#2400-ec-error-correction)); at SF7 or lower; 1600 is the only one that fits at SF8, which reaches further (for long-distance trials), and it keeps up with real time only just. A saved 1200 from alpha.12 becomes 1600. **2400 neural** and **2400 neural EC** are the [neural voice](#neural-voice). |
| **Microphone gain** | 18 dB | 12, 18, 24 or 30 dB. Lower it if the meter pins at the top while you talk. |
| **Ring on a call** | on | A sound and a buzz when a call comes in. |
| **Answer by itself** | off | See [Answering by itself](#answering-by-itself). |
| **Backup copy of speech** | off | Each packet also carries the previous packet's speech again at low quality (Codec2 700C, 14 bytes), so one lost packet is filled in from the next. See [Backup copy](#backup-copy). Only works when it fits: it is switched off by itself at SF8. **Experimental: measured too slow for the processor, leave it off.** |
| **Monitor voice channel** (on the main menu, not a setting) | | Listen to the voice channel for anybody's calls. See [Monitoring](#monitoring). Shown only when Voice calls is on. |

### Which spreading factor goes with which speech rate

A Codec2 packet carries 160 ms of speech (2400 EC and neural EC: 120 ms), so it has to be on the air for **less than 160 ms** or the sender falls behind real time and the sound breaks up.
The program allows a packet at most 150 ms. Time on the air per packet (125 kHz, measured by calculation, not on the radio):

| Spreading factor | 1600 bit/s (35 bytes) | 2400 bit/s (51 bytes) | 3200 bit/s (67 bytes) | Range |
|---|---|---|---|---|
| SF5 | 27 ms: works | 35 ms: works | 43 ms: works | shortest |
| SF6 | 47 ms: works | 60 ms: works | 75 ms: works | |
| **SF7** | 77 ms: works | 103 ms: works | **123 ms: works (the default)** | |
| **SF8** | 144 ms: works, barely | 185 ms: too slow | 226 ms: too slow | about 2.5 dB better than SF7 |
| SF9 and up | 247 ms: too slow | too slow | too slow | not usable for voice |

A combination that cannot keep up is **corrected automatically**: first to a lower speech rate (SF8 with 2400 or 3200 becomes 1600), and if that is not enough,
to a lower spreading factor. A call request with such a combination from another device is refused. The default is **SF7 with 3200 bit/s**, the best sound. **SF8 with 1600 bit/s** reaches further, with only about 16 ms to spare in each 160 ms packet: use it for long-distance trials.

### Neural voice

**2400 neural** and **2400 neural EC** (with error correction) sound more natural than Codec2 at the same size. They need SF7 or lower. The codec is the
[neural-voice-codec](https://github.com/radiohound/neural-voice-codec) library.

* The caller's choice is used for a call, and both devices need firmware with neural voice.
* A monitor and a CQ call play whatever they hear. A CQ call talks in the voice set under **Speech**.
* Talking in neural voice from a **pager** has had only a short first test on the air.

### 2400 EC (error correction)

**2400 EC** sends the same 2400 bit/s Codec2 speech, but arranged so that a packet damaged on the way can often be repaired, and a packet lost altogether
leaves a gap that is hard to hear. It is meant for weak signals, where a few packets arrive damaged or not at all.

* **Repair of damaged packets.** The radio checks every packet and normally throws away one with a wrong bit. In 2400 EC the most important bits are protected with a
  **Golay (24,12) code**, which corrects up to 3 wrong bits in each 12-bit group: the packet header and, for each 20 ms of speech, the 12 bits that matter most (is it a voiced sound,
  the pitch and loudness, and the top of the first two spectrum values). A damaged packet whose protected bits can be repaired is used instead of being lost. The other 36
  bits of each 20 ms are **not** protected, so a repaired packet can still carry a small error in a less important detail. The bits are also spread over the packet, so one
  bad radio symbol does not wreck one group.
* **Concealment of lost packets.** Every packet carries every other 20 ms of two neighbouring 120 ms blocks, so a lost packet takes away alternate pieces of sound, not a whole
  stretch. The receiver fills a single missing 20 ms piece from the pieces before and after it (keeping the pitch and loudness), repeats the last sound quietly over two, and plays
  silence over three or more. This is a guess, not a correction.
* **What it costs.** Packets are 53 bytes, 120 ms of speech each, about 103 ms on the air at SF7, so it works at **SF7 or lower**; at SF8 and up a call that asks for it is
  corrected to 1600 bit/s as described above. There is no backup copy in this mode (error correction takes its place). The speech is delayed by one extra block (120 ms).
* **Both devices need a version with 2400 EC** and both must choose it. A device without it refuses the call with "VOICE NO params"; nothing is sent that it could mistake for speech.
* **Measured** (December 2026, pager sending to a T-Deck Plus, indoors and around the house, SF7, 2 dBm built-in antennas): at an average signal of -62 to -99 dBm, 14
  transmissions of 2.5 to 20 s: 1 to 6 percent of packets missing at the weakest points (-95 to -99 dBm), 8 damaged packets repaired, 127 frames guessed in all. Listening to the recordings: all
  clearly readable, hardly any bad spots. **Not yet measured:** the point where it breaks down (about 20 percent of packets lost), a side by side with plain 2400 on the same path, and calls longer than 20 s.
  The simulator (computer, real speech) shows the repair and the guessing are worth the extra bytes, but the radio path was only tested over these short distances.
* **Recordings for checking:** the T-Deck and the pager print a record of every received 2400 EC transmission on the USB serial port (lines starting `voice: ecrec`).
  `test/voice_e2e/ecrec/ecreport.py` turns a saved serial log into a sound file, a CSV and a report page with the signal of each packet (see the README there).

### Backup copy

A LoRa packet either arrives whole or is lost, so a lost packet leaves a 160 ms gap. The **Backup copy of speech** setting adds a small **backup copy of the previous packet's speech**
(Codec2 700C, 14 bytes) to each packet. A speech packet is then lost for good only if it **and** the one after it are lost (about 1 % at 10 % loss if drops were independent;
real losses come in bursts, so less). The cost is more airtime, 160 ms more delay before a gap can be filled, a second encoder running during a call, and the repaired
speech sounds like 700C. Time on the air with the backup added (125 kHz, by calculation, same 150 ms limit as above):

| Spreading factor | 1600 + backup (49 bytes) | 2400 + backup (65 bytes) | 3200 + backup (81 bytes) |
|---|---|---|---|
| SF5 | 34 ms: works | 43 ms: works | 50 ms: works |
| SF6 | 60 ms: works | 72 ms: works | 85 ms: works |
| **SF7** | 98 ms: works | **123 ms: works** | 144 ms: works, barely (6 ms to spare) |
| SF8 | 175 ms: too slow | 216 ms: too slow | 257 ms: too slow |

**Measured on the devices (December 2026): it does not work in real time.** The 700C encoder takes about **242 ms to encode 160 ms of speech** on the
processor beside the main encoder, so the sender cannot keep up. The packing, the airtime fit and the setting are tested on a computer, and the setting still
exists, but it should stay off. A lost packet is a short gap of **silence** (we also tried repeating the last sound, faded; by ear the silent gap was preferred, so
that is off). The numbers below are by calculation and describe the packet, not a working feature.

So at the default SF7, **2400 + backup** (123 ms, the same airtime as 3200 today) is the comfortable pairing; 3200 + backup only just fits. SF8 has no room for a backup
copy at any speech rate, so the backup copy is switched off by itself there (with a note on the call screen). The sender announces the backup copy in the call-setup packet, so the
receiver needs nothing set; an older receiver (alpha.12) ignores it and plays the normal speech, a lost packet simply stays a gap there.

## What it sounds like

Two recordings, so you can judge the quality before you try it (your browser plays them):

- **[LoRa Voice encoded sample](https://radiohound.github.io/lora-aprs-pager/audio/lora-voice-call.wav):** the pager talking, received by the T-Deck Plus over the air
  at 3200 bit/s, 42 of 42 packets, 6.7 seconds. It is the sound Codec2 gives back after the radio link, with nothing added.
- **[The pager's text to speech sample](https://radiohound.github.io/lora-aprs-pager/audio/pager-speech.wav):** what the built-in text to speech (PicoTTS) says,
  for comparison. This is not sent over the radio.

## Making a call

1. On the map or in the list, **select the station** you want to talk to (it must be one of our devices with **Voice calls** on).
2. Press **V**, choose **Call a station** and press **Enter**. The screen says **Calling** with a countdown.
3. The other device **rings**. On it, press **Enter** to answer or **Backspace** to decline (or let it ring out: 20 seconds).
4. Within a few seconds both devices show the **in-call screen**, and you can talk.

The caller can **cancel** while it is calling with **Backspace**. If the other side declines, is busy, has Voice calls off, or does not answer
within about 30 seconds, you get a short note saying so.

### CQ: calling anyone

Press **V**, choose **CQ call** and press **Enter**. The box shows the voice channel and spreading factor. **Hold SPACE** to talk. No station is selected, nothing is
sent on the APRS channel, nobody rings and no report comes back: you are heard by whoever is listening on the voice channel. **Backspace** ends it.

## In a call

| Pager, talking | T-Deck Plus, talking |
|---|---|
| ![Pager talking: TX tag, microphone level, time](screenshots/voice-talking-pager.png) | ![T-Deck Plus talking: TX tag, microphone level, time and the END CALL button](screenshots/voice-talking-tdeck.png) |

| | T-Deck Plus | Pager |
|---|---|---|
| **Talk** | hold **SPACE** (the trackball press also works) | hold **SPACE** |
| **Stop talking** | let go | let go |
| **End the call** | **Backspace**, or hold the red **HOLD: END** button for half a second | **Backspace** |

* **Hold to talk, let go to stop.** There is no toggle.
* **The screen holds still while voice is on the air**, apart from the TX or RX tag: drawing it would break up the speech.
* **A transmission lasts 30 seconds at most**, then it stops by itself. Let go and press again to carry on.
* **After you let go**, the other device sends back a short **report**: how many packets it heard, the signal strength and a **margin** in dB (how
  far above the weakest signal it could still have decoded). You see it at the bottom of your screen, for example
  *"K6ATV-6 heard 45 of 45, margin +68 dB"*. A margin below about 10 dB means you are near the edge.
* **The call ends by itself** if nobody talks for 60 seconds, or if the other side never shows up on the voice channel.
* The **END CALL button** appears only when the T-Deck's touch screen has been calibrated (see [the touch screen page](tdeck-touch.md)).
* **While a call is on, APRS is paused** on both devices: no beacons, no messages in or out. They come back by themselves when the call ends.
  A message sent to you during a call is not received.

### Reading the screen

The screen is drawn between transmissions. While you talk or hear the other station, only the **TX** or **RX** tag changes.

* **The tag at the top left:** **STBY** (waiting), **RX** (hearing the other station), **TX** (you are talking). Your call sign is next to it, then a
  **GPS tag** (green with the number of satellites when your position is live and goes out with your voice; grey **GPS -** when you have no position), and
  the other station's call sign at the top right.
* **The big number** is the voice frequency. The chips below it are the radio settings: **LoRa**, the spreading factor and the speech rate.
* **The meter and the graph** show the signal strength of what was last heard, or your microphone level for what you last said.
* **The line under the graph** says *"Hold SPACE to talk"*, a note, or the report on your last transmission.

## Slow data: who, where and how well

Every **Codec2** voice packet carries **2 extra bytes**. Together, over a cycle of 10 packets (1.6 s), they send a 20-byte block: **your call sign** (3 packets), **the call sign you
are talking to** (3), **your position** (3: latitude and longitude, about 1 to 2 m) and **how you heard the other side's last transmission** (1: signal and noise). The
call signs are packed (base 40, up to 9 characters with the SSID). The first packet of a cycle is `seq % 10 = 0`, so no index byte is needed.

* The other device has the call sign after about 0.5 s and the position after about 1.4 s. Since v0.1.0-alpha.18 the screen is not redrawn while voice is on the
  air, so the distance, bearing and *heard you* figures are not shown live. A lost packet only delays an item to the next cycle; a position is used only when all three
  of its packets are from the same cycle.
* **A third station** on the channel with the same settings is recognised by its call sign and its speech is **ignored**, so it cannot talk over your call.
* **Neural voice has no slow data:** no position or addressee is received with it, and another station using neural voice on the same channel is **not** filtered out.
* **The last packet of a transmission is one byte longer** (an end marker, 0x04), so the receiver knows at once that the speech is over; the old end packet and the
  1.5 s timeout stay as the fallback.
* **Position:** the GPS is read while you listen and **thrown away while you transmit** (the radio spoils it), so what goes out is the **last live position** from just
  before, for up to 10 minutes. With no position the screen says *no position* (their side) or *your GPS has no fix* (yours).
* Announced in the call-setup packet like the backup copy, so alpha.12 devices ignore the extra bytes and still play the speech. It fits every speech rate and spreading
  factor that fits without it.

## Monitoring

**Menu, Monitor voice channel** (a row on the main menu that appears when Voice calls is on) turns the device into a **listening post**: it sits on the voice
channel and **plays every call it hears, whoever it is between**, in Codec2 or neural voice. Between transmissions the screen shows the last station heard, who it was calling (Codec2 only), how long
ago and the kind of voice it used; while a transmission comes in, only the **RX** tag changes. The tags show **MON**, your GPS state and **RX**. **Backspace** stops.

* **It never transmits** while monitoring: no hello, no report, no push-to-talk. A monitor cannot disturb a call.
* The talker and the addressee come from the [slow data](#slow-data-who-where-and-how-well); a sender without it (alpha.12) shows as *unknown*.
* **To talk back** leave the monitor and start a normal call from the list.
* It listens on the voice channel and spreading factor set in the Voice menu; the kind of voice and the speech rate are taken from each sender's announcement. If it misses the first packet of a transmission whose kind of voice differs from the last one, it does not hear that transmission.

## Answering by itself

For a device that sits unattended (a base station, say a T-Deck on a roof antenna), **Menu, Settings, LoRa Voice (experimental)..., Answer by itself** makes
it accept a call without anyone pressing a key. To keep strangers out, **it answers only the call signs on its list**. With no list set, that is
**only your own call sign** (any SSID: a device called `K6ATV-4` answers `K6ATV-6` but nobody else). It answers **at most 6 calls an hour**. A list of
other call signs (up to 62 characters, separated by commas) is set on the phone setup page, under **Answer by itself for**; there is no menu row for it.

## How it works

* **The call is set up with ordinary APRS messages on the normal channel**: `VOICE? 433.200 SF7 3200` from the caller, `VOICE OK ...` (or
  `VOICE NO`) from the answering device, each acknowledged. They are sent **directly**, with no digipeater path, so **both devices must hear each
  other directly**; a call does not go through digipeaters. Other stations just see a few short text messages that they cannot do anything with.
* **Then both radios move to the voice channel** (433.200 MHz, 125 kHz bandwidth, SF7 and 3200 bit/s by default) and the voice is sent there. The devices say
  hello to each other until each has heard the other.
* **Voice packets** in Codec2 carry 160 ms of speech each (at 2400 bit/s: 51 bytes, about 103 ms on the air at SF7; at 1600 bit/s: 35 bytes, about 144 ms at SF8; 2400 EC and neural EC packets carry 120 ms), plus the
  [2 slow-data bytes](#slow-data-who-where-and-how-well). The receiver keeps a small buffer and plays what it has; a lost packet is a short gap of silence (in 2400 EC the receiver repairs or fills it, see [2400 EC](#2400-ec-error-correction)).
* **When the call ends**, a goodbye is sent (three times, in case one is missed) and both radios go back to the APRS channel and their normal
  settings.
* Every transmission begins and ends with your call sign.

## What we measured, and what we have not

* **December 2026 test (pager and T-Deck, built-in antennas, house):** 85 of 85, 37 of 37 and 38 of 38 packets, none lost; sending kept real time (the slowest packet
  15 ms late against a 40 ms limit). The pager heard the other side's **position** from the first cycle, and a third device without an antenna
  decoded it too while monitoring at -124 dBm (36 of 62 packets). A call screen with the talker, distance, bearing and signal worked on both devices.
* **Bench and house:** both devices in the same house, 0 lost packets over long transmissions in both directions. Voice delay is about the same as
  commercial digital voice radios; speech is clear but **robotic**, as with Codec2 at 2400 bit/s.
* **Outdoors, short range:** about **116 metres** to a device indoors behind a window, with the built-in antennas at 2 dBm, no loss.
* **Not tested yet:** **range between pagers and T-Decks** with proper antennas or at 10 dBm (the earlier default) (the [range test below](#range-test-2975-km-185-miles) used Raspberry Pi stations), long calls, battery life during a call, other T-Deck or pager units,
  anything near other users of the same frequency.
* **Known limitations:** a call is one to one; CQ reaches anyone listening, and a monitor only listens; SF8 with 1600 bit/s is the longest reach that keeps up with real time, with very little margin; the T-Deck's
  keyboard and the processor run at full speed during a call, so a call costs battery (not measured).

## Range test: 29.75 km (18.5 miles)

This test used two Raspberry Pi stations running [lora-aprs-pi](https://github.com/radiohound/lora-aprs-pi), **not pagers or T-Decks**. They use the same voice format.

**19 December 2026.** Voice over LoRa between two Raspberry Pi 4s with MeshAdv HATs (E22-400M30S).
The base, on a hill near Gilroy, California, ran in parrot mode: it recorded each transmission and
sent it straight back. The car was parked 29.75 km away, with its position from GPS. 433.2 MHz,
SF7, 125 kHz, Codec2 2400 with error correction.

**Path:** line of sight. The car was on a peak with a clear path to the hill where the base was,
about the best case for this distance. Don't expect it from ordinary ground.

**Antennas:** base, a Comet GP-3 fiberglass vertical, 25 feet (7.6 m) above the ground; car, a
TX400-BLG-55 fiberglass antenna (6 dBi) on the roof, 4.5 feet (1.4 m) above the ground. The powers
below are what went to the antenna, before antenna gain and not counting any cable loss.

| Car power | Base power | Transmissions | Car to base: base station received | Base to car: car got back |
|---|---|---|---|---|
| 1 W | 1 W | 4 | 351 of 378 (93%) | 338 of 351 (96%) |
| 0.32 W | 1 W | 2 | 158 of 170 (93%) | 152 of 158 (96%) |
| 0.16 W | 1 W | 3 | 233 of 274 (85%) | 148 of 150 (99%), two transmissions; the third didn't come back |

The figures are packets. The base can only send back what it received, so the last column is
counted out of that. Both ends kept their own records and
audio. Signal at the base was about -92 to -95 dBm, with average SNR between -1 and -5 dB. Lost
speech was partly filled in by the receiver: at the base, 1.8% of speech was silent overall, and
3.9% at 0.16 W. Repair of damaged packets on this radio was added to the Pi software after the
test, so it played no part in these figures.

## If something does not work

* **The other device never rings:** is **Voice calls** on, on both? Do they hear each other's beacons on the normal channel? (The request is
  sent once per few seconds for up to 30 seconds.)
* **It rings, you answer, and nothing happens:** one of the acknowledgements was lost. The answering side now joins the voice channel by itself
  after 14 seconds; if both sit on it and hear nothing, the call ends after 12 to 30 seconds. Try again.
* **A lot of dropouts:** look at the margin in the report. Below 10 dB, move closer or raise **Voice power**.
* **No sound:** check the volume (**Menu, Screen and sound**). The T-Deck and the pager use their own speakers.
* **My own beacon stopped:** that is on purpose, APRS is paused from the first ring to the end of the call.

## Licence and credits

* The voice is coded with **Codec2**, by David Rowe and contributors, **LGPL 2.1**. The firmware uses the **arduino-codec2** library by Phil
  Schatzmann (<https://github.com/pschatzmann/arduino-codec2>, a port of <https://github.com/drowe67/codec2>), **unchanged**, pinned to commit
  `08dcf502d20d5a8311103978dc2a01e75d34bf78` (see `platformio.ini`). You can rebuild the firmware with another version of it by changing that
  line. The LGPL asks that you can do exactly that, and that you receive the licence text, which is in the library's repository.
* **Neural voice** is the NeuralVoice library from [neural-voice-codec](https://github.com/radiohound/neural-voice-codec), **BSD 3-clause**, built on Opus's FARGAN (**BSD**). The version used is named in `platformio.ini`.
* The rest of this project is **MIT**.
