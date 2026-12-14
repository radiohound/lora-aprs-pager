# Digipeater

The pager and the T-Deck Plus can **repeat other stations' LoRa APRS packets**, as a small digipeater (a "fill-in" or a "wide" one). It is **off at every
power-on**: you switch it on each time you want it, in **Menu, Settings, Digipeater...** (the phone setup page holds only saved settings, so it is not there). Plain LoRa APRS packets only
(the ones every LoRa APRS tracker sends); it never repeats LACF frames, LoRa Voice or anything else.

**It transmits.** It needs your call sign (it will not turn on with `N0CALL`) and the same licence as your beacons. It uses your transmit power setting.
Think about where it is: a handheld indoors is a poor digipeater, and a digipeater that repeats everything on a busy channel makes it busier.

## Settings

| Setting | Values | What it does |
|---|---|---|
| **Digipeater** | off, fill-in, wide | **Fill-in** repeats a packet whose next hop is `WIDE1-1`, or this station's own call sign. **Wide** also repeats `WIDE2-1` and `WIDE2-2`. Off at every power-on and not saved; menu only. While it is on, a green relay tower shows under the envelope on the map. |
| **Moving stations only** | on (default), off | A position is repeated only from a station that has moved since the last position the pager kept for it ("Moved means" in the beacon settings: 200 m by default). A station heard for the first time counts as moved. Messages, acknowledgements and status have no position and are always repeated. Saved; in the menu and in the **Digipeater** card of the phone page. |

In the menu the group shows how many packets were repeated and how many were not since power-on.

## The rules

They are the ones of the Pi digipeater (`lora-aprs-pi`):

- **The first hop not yet used decides:** `WIDE1-1` becomes `YOURCALL*`, `WIDE2-1` becomes `YOURCALL*`, `WIDE2-2` becomes `YOURCALL*,WIDE2-1`, and a path that names
  your call sign becomes `YOURCALL*`. Any other hop is not served.
- **Never:** a path that breaks the `WIDEn-N` rule (1 <= N <= n <= 7), a packet that already carries your call sign, your own packets, a sender that is not
  a valid call sign, a packet with no hops left, a path of more than 8 entries. `NOGATE` and `RFONLY` do not stop a repeat: they mean "keep it on RF".
- **The same packet is not repeated twice within 30 s** (judged on sender, destination and content, not on the path).
- **It waits 3.5 s after it finished hearing the packet** (plus up to 0.5 s at random), so that a higher digipeater, which goes first, can be heard. If another
  station repeats the packet during the wait, **the pager's own repeat is cancelled**. If it did not hear that repeat, it repeats anyway.
- **It listens first** (channel activity detection, like a beacon) and tries again a few times if the channel is busy.
- **At most 8 repeats a minute.**
- **It stops** on `N0CALL`, in demo mode, during a LoRa Voice call, and at 10% battery or lower (unless charging).
- **It never wakes the screen, plays a sound or buzzes.** If the screen is on already, a "Repeated CALL" note shows. The USB log says what it decided
  (`digi: queued`, `digi: repeated`, `digi: not repeated: ...`).

## What was tried

On 2026-12-11 the T-Deck (K6ATV-4, path `WIDE1-1`) beaconed and the pager (fill-in) repeated it: the repeat began about 3.8 to 4.2 s after the pager finished
hearing the packet (about 6 s after it began, at SF12 where this packet lasts 2.3 s), and the T-Deck heard it at -37 and -40 dBm. When a hill digipeater repeated a
packet during the wait, the pager cancelled its own repeat. **Moving stations only** was tried on the air on 2026-12-13 with a pager driven around: the first beacon heard was repeated, a second one from the same spot
(19 m away) was skipped ("station has not moved"), and beacons from 600 m to 3.8 km away were all repeated. Between 19 m and 600 m was not tried, so the 200 m limit itself was not
seen. **Not yet tried on the air:** the 30 s duplicate check (tested on a PC), a long run, and what it does to the battery.

## Not done

- No LACF frames (they stay with the draft specification), no APRS-IS, no relay of messages addressed to you.
- Moving stations only keeps the last positions of 48 stations for 2 hours.

The code is `src/digipeat.h` (plain C++, tested in `test/host/test_digipeat.cpp`).
