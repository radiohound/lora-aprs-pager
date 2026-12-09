# LoRa Voice (experimental)

Push-to-talk **voice over LoRa**, one to one, between a **T-Deck Plus** and a **T-LoRa Pager** running this firmware. You select a station,
press **V**, the other device rings, and when it is answered you hold **SPACE** to talk and let go to listen. It works like a small walkie-talkie:
only one side talks at a time.

> **Experimental.** It works and has been tested a lot on the bench and around one house, but it is new. Only our own devices can talk to each
> other this way (it is not a standard and no other LoRa device understands it). It is **off by default**. Read [Before you use it](#before-you-use-it).

| T-Deck Plus, hearing | T-Deck Plus, talking |
|---|---|
| ![T-Deck receiving](screenshots/voice-tdeck-receiving.png) | ![T-Deck talking](screenshots/voice-tdeck-talking.png) |

| Pager, hearing | Pager, talking |
|---|---|
| ![Pager receiving](screenshots/voice-pager-receiving.png) | ![Pager talking](screenshots/voice-pager-talking.png) |

## Before you use it

* **Your licence is your own business.** The voice channel is **433.200 MHz** by default (you can pick 433.300, 433.400 or 433.600). In the United
  States that is inside the 70 cm amateur band, which needs an **amateur licence**. In other countries the same frequency can fall under other
  rules (some license-free 433 MHz bands do not allow voice, or limit power and duty cycle). Check what applies where you are before you transmit.
  The firmware sends **your call sign at the start and at the end of every transmission**, which is what station identification asks for, but it
  does not make a transmission legal.
* **It is not encrypted.** Anyone with a receiver set to the same radio settings and a Codec2 decoder can listen.
* **Fit the antenna** before you transmit, as with everything else here.
* **It is off by default.** Turn it on, **on both devices**: **Menu, LoRa Voice (experimental)..., Voice calls**.
* **Both devices must hear each other on the normal APRS channel first**, because the call is set up there (see [How it works](#how-it-works)).

## Settings

**Menu, LoRa Voice (experimental)...** The defaults work for a first call; change nothing unless you have a reason.

| Setting | Default | What it does |
|---|---|---|
| **Voice calls** | off | Turns the feature on. Both devices need it. With it off, a call request is declined with "off". |
| **Voice channel** | 433.200 MHz | The frequency both devices move to during a call: 433.200, 433.300, 433.400 or 433.600. The caller's choice is used. |
| **Spreading factor** | SF7 | 5 to 8. A higher number reaches further but each packet takes longer on the air, and the voice has to be sent in step with real time, so only some combinations with the speech rate work: see the table below. |
| **Voice power** | 10 dBm | Transmit power for voice: 2, 5, 10, 14, 17, 20 or 22 dBm. Replies (the signal report) always go out at 10 dBm. |
| **Speech** | 3200 bit/s | The Codec2 speech rate: 1600, 2400 or 3200. A higher rate sounds better; 1600 is the only one that fits at SF8, which reaches further (for long-distance trials), and it keeps up with real time only just. A saved 1200 from alpha.12 becomes 1600. |
| **Microphone gain** | 18 dB | 12, 18, 24 or 30 dB. Lower it if the meter pins at the top while you talk. |
| **Ring on a call** | on | A sound and a buzz when a call comes in. |
| **Answer by itself** | off | See [Answering by itself](#answering-by-itself). |
| **Backup copy of speech** | off | Each packet also carries the previous packet's speech again at low quality (Codec2 700C, 14 bytes), so one lost packet is filled in from the next. See [Backup copy](#backup-copy). Only works when it fits: it is switched off by itself at SF8. **Experimental, not tested on the air yet.** |

### Which spreading factor goes with which speech rate

Each packet carries 160 ms of speech, so it has to be on the air for **less than 160 ms** or the sender falls behind real time and the sound breaks up.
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

So at the default SF7, **2400 + backup** (123 ms, the same airtime as 3200 today) is the comfortable pairing; 3200 + backup only just fits. SF8 has no room for a backup
copy at any speech rate, so the backup copy is switched off by itself there (with a note on the call screen). The sender announces the backup copy in the call-setup packet, so the
receiver needs nothing set; an older receiver (alpha.12) ignores it and plays the normal speech, a lost packet simply stays a gap there. **Built on the `voice-backup` branch,
host-tested (packing, the airtime fit, the setting); not yet tried between two devices, and the processor load of two encoders is not measured.**

## Making a call

1. On the map or in the list, **select the station** you want to talk to (it must be one of our devices with **Voice calls** on).
2. Press **V**. The screen says **Calling** with a countdown.
3. The other device **rings**. On it, press **Enter** to answer or **Backspace** to decline (or let it ring out: 20 seconds).
4. Within a few seconds both devices show the **in-call screen**, and you can talk.

The caller can **cancel** while it is calling with **Backspace**. If the other side declines, is busy, has Voice calls off, or does not answer
within about 30 seconds, you get a short note saying so.

## In a call

| | T-Deck Plus | Pager |
|---|---|---|
| **Talk** | hold **SPACE** (the trackball press also works) | hold **SPACE** |
| **Stop talking** | let go | let go |
| **End the call** | **Backspace**, or tap the red **END CALL** button | **Backspace** |

* **Hold to talk, let go to stop.** There is no toggle.
* **A transmission lasts 30 seconds at most**, then it stops by itself. Let go and press again to carry on.
* **After you let go**, the other device sends back a short **report**: how many packets it heard, the signal strength and a **margin** in dB (how
  far above the weakest signal it could still have decoded). You see it at the bottom of your screen, for example
  *"K6ATV-6 heard 45 of 45, margin +68 dB"*. A margin below about 10 dB means you are near the edge.
* **The call ends by itself** if nobody talks for 60 seconds, or if the other side never shows up on the voice channel.
* The **END CALL button** appears only when the T-Deck's touch screen has been calibrated (see [the touch screen page](tdeck-touch.md)).
* **While a call is on, APRS is paused** on both devices: no beacons, no messages in or out. They come back by themselves when the call ends.
  A message sent to you during a call is not received.

### Reading the screen

* **The tag at the top left:** **STBY** (waiting), **RX** (hearing the other station), **TX** (you are talking). Your call sign is next to it, the
  other station's at the top right.
* **The big number** is the voice frequency. The chips below it are the radio settings: **LoRa**, the spreading factor and the speech rate.
* **The meter** is the signal strength of the packets being heard in dBm, or your **microphone level** while you talk.
* **The graph** below it shows one point per packet: the signal strength while hearing, or the microphone level while talking.
* **The line under the graph** says what is happening: *"is talking: 35 packets"*, *"TALKING 0:04 / 0:30"*, or the report of your last transmission.

## Answering by itself

For a device that sits unattended (a base station, say a T-Deck on a roof antenna), **Menu, LoRa Voice (experimental)..., Answer by itself** makes
it accept a call without anyone pressing a key. To keep strangers out, **it answers only the call signs on its list**. With no list set, that is
**only your own call sign** (any SSID: a device called `K6ATV-4` answers `K6ATV-6` but nobody else). It answers **at most 6 calls an hour**. A list of
other call signs can be stored in the settings (the key is `vallow`, up to 62 characters, separated by commas) but there is no menu row or setup
page field for it yet.

## How it works

* **The call is set up with ordinary APRS messages on the normal channel**: `VOICE? 433.200 SF7 3200` from the caller, `VOICE OK ...` (or
  `VOICE NO`) from the answering device, each acknowledged. They are sent **directly**, with no digipeater path, so **both devices must hear each
  other directly**; a call does not go through digipeaters. Other stations just see a few short text messages that they cannot do anything with.
* **Then both radios move to the voice channel** (433.200 MHz, 125 kHz bandwidth, SF7 and 3200 bit/s by default) and the voice is sent there. The devices say
  hello to each other until each has heard the other.
* **Voice packets** carry 160 ms of speech each (**Codec2** at 2400 bit/s: 51 bytes, about 103 ms on the air at SF7; at 1600 bit/s: 35 bytes, about 144 ms at SF8). The receiver keeps a small
  buffer and plays what it has; a lost packet is a short gap of silence.
* **When the call ends**, a goodbye is sent (three times, in case one is missed) and both radios go back to the APRS channel and their normal
  settings.
* Every transmission begins and ends with your call sign.

## What we measured, and what we have not

* **Bench and house:** both devices in the same house, 0 lost packets over long transmissions in both directions. Voice delay is about the same as
  commercial digital voice radios; speech is clear but **robotic**, as with any 2400 bit/s codec.
* **Outdoors, short range:** about **116 metres** to a device indoors behind a window, with the built-in antennas at 2 dBm, no loss.
* **Not tested yet:** **range** with proper antennas or at the default 10 dBm, long calls, battery life during a call, other T-Deck or pager units,
  anything near other users of the same frequency.
* **Known limitations:** one to one only (no group or "CQ" call); only between these two device types; SF8 with 1600 bit/s is the longest reach that keeps up with real time, with very little margin; the T-Deck's
  keyboard and the processor run at full speed during a call, so a call costs battery (not measured).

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
* The rest of this project is **MIT**.
