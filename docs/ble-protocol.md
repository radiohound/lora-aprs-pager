# Bluetooth LE protocol between a phone app and the radios

For anyone writing a phone app for the LilyGO pager, T-Deck Plus, T-Beam 1W, T3, or a Raspberry Pi running
[lora-aprs-pi](https://github.com/radiohound/lora-aprs-pi).

This describes what the code did on 2026-12-27. It was written from the source, not from a capture, and is not a test report. Where this and
the code differ, the code is right.

## 1. The service

The radios are BLE-KISS TNCs ([BLE-KISS-API.md](https://github.com/hessu/aprs-specs)), with extra commands of our own.

| | UUID | Use |
|---|---|---|
| Service | `00000001-ba2a-46c9-ae49-01b0961f68bb` | advertised |
| Write characteristic | `00000002-ba2a-46c9-ae49-01b0961f68bb` | phone to radio |
| Notify characteristic | `00000003-ba2a-46c9-ae49-01b0961f68bb` | radio to phone |

Advertised name (XXXX = four hex digits of the address):

| Name | Radio |
|---|---|
| `LoRa APRS Pager XXXX` | T-LoRa Pager |
| `LoRa APRS TDeck XXXX` | T-Deck Plus |
| `LoRa APRS TBeam XXXX` | T-Beam 1W |
| `LoRa APRS T3 XXXX` | T3 |
| `LoRa APRS Pi XXXX` | Raspberry Pi |

Ask with `Q` (section 5) what the radio is and can do. Firmware from before 2026-12-27 does not answer; fall back to the name then.

## 2. Connecting and pairing

1. Scan for the service UUID. A radio that another app on the phone already holds does not advertise.
2. Connect, discover the two characteristics, and subscribe to notifications.
3. Write an empty KISS frame (`C0 C0`), with response, to the write characteristic. This makes the phone start pairing.
4. The radio shows a random six-digit passkey (the Pi shows it on its web page). The user types it on the phone.
5. When the write succeeds, the link is ready.

Writes are only accepted over a link paired with the passkey ("authenticated"). "Just works" pairing is not enough. A paired phone reconnects
without a passkey.

A radio takes one phone at a time as far as this protocol goes. After a lost link, keep a connection request pending.

**MTU.** Ask for a large one (247 is what the T3 offers). The radio sends notifications of at most `min(MTU - 3, 180)` bytes, or 20 if the
MTU is unknown.

## 3. Framing

Both directions are a byte stream of KISS frames: `C0`, command byte, data, `C0`, with `C0` sent as `DB DC` and `DB` as `DB DD`.

A frame may span several writes or notifications, and one notification may hold several frames. Never assume one notification is one frame.

| Command byte | Meaning |
|---|---|
| `00` | a packet (AX.25) |
| `06` | our own commands (KISS "set hardware"; other KISS programs ignore it) |

The other command values are ignored. The longest frame taken is 700 bytes after unescaping.

## 4. Packets (command `00`)

The data is an AX.25 UI frame: destination, source, up to 8 digipeaters (7 bytes each), control `03`, PID `F0`, then the information field
(up to 255 bytes). The radio converts it to and from the LoRa APRS text form `SRC>DST,PATH:info`, sent on the air after `3C FF 01`.

**Radio to phone:** packets the radio hears, and packets it sends itself. The T-Beam has a menu choice between all packets and only messages
to its call sign.

**Phone to radio:** transmitted only if all of these hold:

- the radio's "what apps may transmit" setting (`bletx`) allows it
- the radio has a call sign, and the source is that call sign (any SSID)
- the whole text is at most 252 bytes
- the path holds no `TCPIP`, `TCPXX`, `qA…` or `IGATE`
- it is not a third-party packet (`}`), except a gated message in iGate mode

| `bletx` | Allows |
|---|---|
| 0 | nothing (also blocks voice and beacons) |
| 1 | messages only (the factory setting) |
| 2 | any packet |
| 3 | any packet, plus messages passed from the internet (iGate) |

A gated message is `}SENDER>DEST,TCPIP,MYCALL*::ADDRESSEE:text`, where `ADDRESSEE` is padded to 9 characters.

**A refused packet gets no answer.** The phone is not told. An app should read `bletx` and `call` first and not offer what will be refused.

At most 8 packets from the phone go on the air in any minute. The radio firmware holds 4 waiting (the Pi 16). A busy channel is retried after
3 seconds.

## 5. Commands (command `06`)

The first data byte is a letter. Text is ASCII or UTF-8 with no terminator. `⇥` below is a tab.

### Phone to radio

| Letter | Data after it | Meaning | Answer | Radios |
|---|---|---|---|---|
| `Q` | | what are you? | `Q` | all |
| `H` | 1 or 0 (byte) | this app answers voice calls itself: a radio that handles calls then stays quiet (until disconnect) | none | pager, T-Deck, Pi; others ignore it |
| `U` | 1 or 0 (byte) | this app reads new messages aloud itself: a radio that would speak them stays quiet (until disconnect) | none | pager, T-Deck; others ignore it |
| `G` | | send the settings | `C` | all |
| `P` | `name=value` lines | change these settings | `C` or `E` | all (the Pi always answers `E`) |
| `B` | | send a position beacon now | `M` | all |
| `L` | | battery level | `L` | pager, T-Deck, T-Beam, T3 |
| `V` | on, power, sf (bytes) | voice on or off | `S` | all |
| `T` | a voice packet | transmit it on the voice channel | none | all |
| `F` | `lat⇥lon` in degrees | where the phone is | none | T3 |
| `I` | | share the messages from now on | `I` lines | pager, T-Deck, T-Beam |
| `N` | `ref⇥peer⇥text` | send this message | `N` | pager, T-Deck, T-Beam |
| `A` | `seq` | send that one again | none | pager, T-Deck, T-Beam |
| `K` | `peer⇥number⇥1` or `0` | its ack (1) or reject (0) came over the internet | none | pager, T-Deck, T-Beam |
| `O` | `peer` | conversation read | none | pager, T-Deck, T-Beam |
| `D` | `peer` | delete the conversation | none | pager, T-Deck, T-Beam |
| `X` | `seq` | delete one message, stop sending it | none | pager, T-Deck, T-Beam |

A radio that does not know a letter ignores it, so give up on an answer after a time-out.

### Radio to phone

| Letter | Data after it |
|---|---|
| `Q` | version and abilities, `name=value` lines (below) |
| `C` | the settings, `name=value` lines |
| `E` | why a `P` was refused; nothing was changed |
| `M` | what became of a `B`, as text to show |
| `L` | percent as text, `82`; the pager and T-Deck add `+` while charging |
| `S` | on (1 byte), why (1 byte), the radio's call sign |
| `R` | RSSI (signed byte, dBm), SNR (signed byte, quarter dB), packet heard on the voice channel |
| `D` | as `R`, but the packet failed its checksum; for the phone's error correction |
| `I` | one message line, or nothing at all, meaning "that was all of them" |
| `N` | `ref⇥seq⇥why`; `seq` 0 means not taken |

### The version query

Send `Q` once the link is ready. The answer:

| Line | Meaning |
|---|---|
| `proto=1` | protocol version. It goes up only if something here changes its meaning |
| `radio=` | `pager`, `tdeck`, `tbeam`, `t3` or `pi` |
| `fw=` | the firmware or software version, for showing only; may be empty |
| `caps=` | what this radio can do, comma separated |

| Cap | Meaning | Pager, T-Deck | T-Beam | T3 | Pi |
|---|---|:-:|:-:|:-:|:-:|
| `get` | answers `G` | ✓ | ✓ | ✓ | ✓ |
| `set` | takes `P` | ✓ | ✓ | ✓ | |
| `beacon` | takes `B` | ✓ | ✓ | ✓ | ✓ |
| `voice` | takes `V` and `T` | ✓ | ✓ | ✓ | ✓ |
| `gate` | `bletx` 3, internet messages to RF | ✓ | ✓ | ✓ | |
| `inbox` | shared messages (section 7) | ✓ | ✓ | | |
| `battery` | answers `L` | ✓ | ✓ | ✓ | |
| `position` | wants the phone's position (`F`) | | | ✓ | |
| `station` | fixed station settings | | | ✓ | |

Ignore lines and caps you do not know. A cap says the radio has the ability, not that it will work now: `V` can still answer "not available".

### How often the iPhone app asks

- `L`: every 60 seconds.
- `F` (T3): every 30 seconds. The T3 forgets a phone's position after 2 minutes.
- `V` while voice is on: every 5 seconds (every second until the first `S`).

## 6. Settings

`P` carries only what is to change, one `name=value` per line. It is all or nothing: one bad or unknown name refuses the lot. Send it with
response, in pieces that fit the MTU.

Show what `C` returns and offer only those names, because each radio has its own set.

| Name | Meaning and range | Pager, T-Deck | T-Beam | T3 | Pi (read only) |
|---|---|:-:|:-:|:-:|:-:|
| `call` | like `W1AW-7`, SSID 0 to 15; `N0CALL` = not set | ✓ | ✓ | ✓ | ✓ |
| `comment` | up to 43 characters, no `\|` or `~` | ✓ | ✓ | ✓ | ✓ |
| `status` | up to 62 characters, may be empty | ✓ | ✓ | ✓ | |
| `path` | up to 3 hops, such as `WIDE1-1,WIDE2-1`; may be empty | ✓ | ✓ | ✓ | ✓ |
| `table`, `sym` | APRS symbol, one character each | ✓ | ✓ | ✓ | ✓ |
| `sf` | 5 to 12 | ✓ | ✓ | ✓ | ✓ |
| `bw` | 31.25, 62.5, 125, 250 or 500 (kHz) | ✓ | ✓ | ✓ | ✓ |
| `freq` | 420 to 450 (MHz), steps of 0.0025 | ✓ | ✓ | ✓ | ✓ |
| `txdbm` | transmit power, 2 to 22 dBm (T3: at most 20) | ✓ | | ✓ | ✓ |
| `tbpwr` | 0, 1, 2 = 10, 22, 30 dBm | | ✓ | | |
| `auto`, `smart` | 0 or 1: beacon at start, smart beaconing | ✓ | ✓ | ✓ | |
| `moving` | 30 to 3600 seconds | ✓ | ✓ | ✓ | |
| `stationary` | 1 to 120 minutes | ✓ | ✓ | ✓ | |
| `movem` | 20 to 5000 metres | ✓ | ✓ | ✓ | |
| `comev` | comment every 1 to 100 beacons | ✓ | ✓ | ✓ | |
| `stmin` | status at most every 10 to 1440 minutes | ✓ | ✓ | ✓ | |
| `bfmt` | 0 plain, 1 compressed | ✓ | ✓ | ✓ | |
| `balt` | 0 or 1: send altitude | ✓ | ✓ | ✓ | |
| `bletx` | section 4 | ✓ | ✓ | ✓ | |
| `vkhz` | voice channel, 420000 to 450000 kHz | ✓ | | | |
| `vfreq` | voice channel in MHz | | ✓ | ✓ | ✓ |
| `vdbm` | voice power, 2 to 22 dBm | ✓ | | | ✓ |
| `off`, `tz`, `dst`, `bright` | screen off (seconds), time zone, daylight saving, brightness | | ✓ | ✓ | |
| `digimov` | 0 or 1: repeat only moving stations | | | ✓ | |

### T3 fixed station

| Name | Meaning |
|---|---|
| `fix`, `fixlat`, `fixlon`, `fixmin` | beacon from a set place (`fixmin` 10 to 1440 minutes) |
| `digi` | 0 off, 1 fill-in, 2 wide |
| `wssid`, `wpass` | Wi-Fi network; the password is never sent back |
| `igate`, `igtx`, `igsrv` | iGate, internet messages to RF, server name |
| `bleonly` | 1 = Wi-Fi stays off |

The T3 also adds these read-only status lines to `C`: `wip` (its IP address), `igst` (empty, `not connected`, `not verified`, `connected`),
`rpt` (packets repeated) and `igsent`.

## 7. Messages held by the radio

On a pager, T-Deck or T-Beam the radio and phone can share one inbox. The radio then numbers, sends, retries and acks.

Use it only when the radio's `call` is the user's own call sign. Otherwise the phone handles its messages itself, as it does with a T3 or a Pi.

After `I`, the radio sends every message, then an empty `I`, then each message again whenever it changes:

`I` + `seq⇥state⇥flags⇥epoch⇥number⇥peer⇥text`

| Field | Meaning |
|---|---|
| `seq` | the radio's own number for the message; used by `A` and `X` |
| `state` | 0 queued, 1 waiting for ack, 2 acked, 3 rejected, 4 failed, 5 cancelled, 6 received |
| `flags` | 1 = mine, 2 = read (add them) |
| `epoch` | Unix time; 0 if the radio had no clock |
| `number` | the APRS message number |
| `peer` | the other station, up to 9 characters |
| `text` | the message |

- To send, use `N`. `ref` is any short text of the app's, returned in the answer so it can be matched. `peer` is up to 9 characters and
  `text` up to 67; the iPhone app hands over printable ASCII only.
- **Once you have sent `I`, do not ack messages yourself.** The radio does it.
- `seq` is per radio. Store the radio's identity with it, and remember what the user deleted so the list does not bring it back.

## 8. Voice

The phone does microphone, codec and speaker. The radio only moves packets between Bluetooth and the voice channel (125 kHz, by default
433.200 MHz). While voice is on, APRS is not heard or sent.

**On and off:** `V`, on (1 or 0), power, spreading factor (7 or 8). Repeat it as a keepalive: after 20 seconds without one the radio returns
to APRS.

The power byte is an index: T-Beam 0 to 2, T3 0 to 3 (10, 14, 17, 20 dBm). The pager, T-Deck and Pi ignore it and use their own setting.

**Answer** `S`, "why": 0 OK, 1 the radio has no call sign, 2 apps may not transmit, 3 radio not available, 4 ended with a key on the pager or
T-Deck (stays off for 30 seconds). The pager and T-Deck also send `S` with "off" when voice ends.

**Sending:** one voice packet per `T`, at most 100 bytes. The radio checks only this:

- A transmission starts with an opening packet of 7 to 15 bytes: `(1<<4 | mode), 0, 0, sf, flags, mode, call sign`. The call sign must be the
  radio's (any SSID).
- Then voice packets: the first byte's high four bits are 2. In the error-corrected modes (4 and 6) they are 53 bytes (54 for the last one).
- Then a closing packet of up to 15 bytes, high four bits 3: `(3<<4 | mode), 0, 0, count low, count high, call sign`.
- A voice call's two notices need no opening packet: `(5<<4), 0, 0, call sign` (goodbye) and `(6<<4), 0, 0, call sign` (on the voice channel).
  Radios from alpha.16 and earlier drop them.
- A gap of 2 seconds or a transmission over 35 seconds needs a new opening packet.

Anything else is dropped without an answer. The inside of the voice packets (modes, codec frames, slow data, error correction) is defined in
[`src/voicelink.h`](../src/voicelink.h) and `src/voicefec.h`. An app must match it exactly to talk to the other stations.

## 9. Gaps to settle before a second app

1. **Refusals are silent** for packets and voice packets.
2. **Notifications are not protected the same way everywhere.** The T3 requires the passkey pairing to read. The T-Beam, pager, T-Deck and Pi
   code does not require it to subscribe, so an unpaired device could receive the forwarded packets. Writes are protected on all of them. Not
   tried with a device.
3. **The Pi has no iGate mode** (`bletx` 3), and no `L` or shared inbox.
4. **Settings names differ** between radios (`txdbm` / `tbpwr`, `vkhz` / `vfreq`).

## 10. Notes for Android

Not tried: there is no Android app yet.

- Call `requestMtu` after connecting. The default of 23 is too small for comfortable voice.
- Enable notifications by writing the client configuration descriptor, not only by calling `setCharacteristicNotification`.
- Android allows one GATT operation at a time. Queue writes and wait for each callback.
- Ask for a high connection priority while voice is on.
- Keeping the link and voice alive with the screen off needs a foreground service.

## Source

| Part | File |
|---|---|
| Framing, AX.25, transmit rules | `src/ax25kiss.h` |
| Limits and queues | `src/blelink.h` |
| Pager and T-Deck | `src/app/bletnc.h`, `src/app/phonevoice.h`, `src/blesettings.h` |
| T-Beam | `src/tbeam/tnc.h`, `src/tbeam/voicemodem.h`, `src/tbeam/webform.h` |
| T3 | `src/t3/link.h`, `src/t3/phone.h`, `src/t3/station.h`, `src/t3/voice.h` |
| Shared inbox | `src/inbox.h` |
| Version query | `src/bleversion.h` |
| Setting ranges | `src/settings_core.h` |
| Pi | lora-aprs-pi: `ble_tnc.py`, `phonelink.py`, `ax25kiss.py` |
