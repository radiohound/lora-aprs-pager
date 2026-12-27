# Low power on the LilyGO T-Deck Plus

Where a T-Deck spends its battery, what we changed, and what did not help. Measured on **one T-Deck Plus** (433 MHz, SX1262, u-blox GPS, 2000 mAh) with a power
analyser on the battery connector at 3.95 V, on 2026-12-05. The pager has [its own page](low-power.md).

## What we ended up with

**The averages below are with "GPS sleeps (screen off)" switched on, which is the default again (from the release after alpha.12, waking every minute even when still).** **They are for a T-Deck that is standing still.** While it is moving it now stays awake with the GPS on (it has no motion sensor to tell it about turns), so count on about 42 mA (our keyboard firmware) or 53 mA (LilyGO's) then, and the same all the time with GPS sleep off. A unit that saved a choice earlier keeps it.

| Screen off, still listening | With our keyboard firmware | With LilyGO's keyboard firmware |
|---|---|---|
| **Asleep** (between wake-ups) | **19.5 mA** | 32.5 mA |
| **GPS awake**, looking for a position | about 42 mA | about 53 mA |
| **Average**, GPS wake-ups included | **about 25 mA** | about 37 mA |
| **On the 2000 mAh battery** (calculated) | **about 69 hours, nearly 3 days** | about 46 hours |

| Screen on | Current | Hours on 2000 mAh (calculated) |
|---|---|---|
| Full brightness | about 100 to 106 mA | about 16 |
| Dimmed | about 75 mA | about 23 |

The averages had the GPS awake about a quarter of the time (a window seat, indoors); under open sky its searches should be shorter and the
average lower. Hours use 85 % of the rated capacity and do not count transmissions or screen use. **The battery has not been run down** to
check them.

## Before and after

Screen off, asleep (GPS asleep too), each step added to the ones above it:

| | Current | Saved by this step |
|---|---|---|
| **Before:** only the screen off | **53 mA** | |
| Processor at 40 MHz | about 45 mA | 7.5 mA |
| Light sleep between events | 32.5 mA | about 12 mA |
| Our keyboard firmware | **19.5 mA** | 13 mA |

With the GPS wake-ups averaged in, the screen-off figure went from about **54 mA to about 25 mA**: from roughly **31 hours to 69 hours** on
2000 mAh (calculated).

## Where the 19.5 mA goes now

| Part | About | How known |
|---|---|---|
| Main processor in light sleep, the screen's logic, the sleeping GPS and touch controller | 10.7 mA | measured, with the switched supply off |
| Radio listening | 5.5 mA | measured, radio on against radio asleep |
| Keyboard processor asleep, SD card (about 1 mA), microphone converter, trackball sensors, and the twice-a-second wake-ups' share | about 3 mA | what is left; not measured apart |

On top of that: **GPS awake**, about 22 mA more while it searches (it wakes the main processor as well: 19.5 becomes about 42); **screen
dimmed**, about 55 mA more; **screen full**, about 80 to 85 mA more. Transmissions were not measured.

## How to get the most from it (nothing to set up)

* **Let the screen go off.** It dims after 30 seconds and goes off after a minute by default. A dimmed screen costs about 50 mA more than a
  dark one. **Menu, Lock screen** switches it off at once.
* **Leave GPS sleep on** (Menu, Settings, GPS, power and clock; it is the default from the release after alpha.12, with a 1 minute wake even when still). Switching it off keeps the GPS
  running: the processor then does not light-sleep (its sentences would be lost) and the screen-off current is about 42 mA with our keyboard firmware, 53 mA with LilyGO's, instead of
  the 25 mA average above (about 17 mA saved with the 1 minute wake, calculated from the 5 December PPK2 readings, not yet measured on a unit). The T-Deck has no motion sensor, so a
  long wake interval can take minutes to notice that you have set off: that is why the still wake is 1 minute here and 5 minutes on the pager (Menu: "GPS wake, still"; phone setup page too).
* **Unplug USB** when you care about the current: on USB the T-Deck does not light-sleep.
* **Give the GPS some sky.** Every second it searches costs about as much as two seconds asleep.

## What saves the power

| Change | Effect measured |
|---|---|
| **GPS sleeps** while the screen is off and the T-Deck is still, waking every minute | awake it costs about 7 to 9 mA more |
| **Time and position told to the GPS after every wake** (this board gives it no clock of its own) | by a window: wakes of 13 to 180 s, some with no fix, became 6 s in a short test |
| **40 MHz** processor with the screen dark | 7.5 mA |
| **Light sleep** between events: wakes for a packet, the trackball press, and twice a second for the keyboard | from about 44 mA to 32.5 mA |
| **Our keyboard firmware** (optional, see below) | 13 mA asleep, 11 mA while the GPS is awake |
| **Screen panel and touch controller asleep** | the touch controller alone: 1.5 mA |

## The two supplies, and what was found with LilyGO's keyboard firmware

The T-Deck has two supplies. One is **switched** by the main processor and feeds the radio, the keyboard's own processor, the SD card, the
microphone converter and the trackball sensors. The other is **always on**: the main processor, the screen's logic, the touch controller and
the GPS.

With the main processor in light sleep (LilyGO's keyboard firmware):

| Part | Current |
|---|---|
| Main processor asleep, screen logic, sleeping GPS and touch controller (switched supply off) | 10.7 mA |
| Radio listening | about 5.5 mA |
| Keyboard processor, SD card, microphone, trackball sensors | about 15.5 mA |
| of which the SD card | only about 1 mA |

The radio shares the switched supply with the keyboard, so the keyboard cannot simply be powered off while listening. Its own firmware has to
sleep.

## The keyboard firmware

The keys are read by a **second processor**, an ESP32-C3. LilyGO's example firmware for it scans the keys without ever sleeping; ours
(`src/tdeck_keyboard`, based on theirs) sleeps until a key is pressed, and saved **13 mA**. The first install needs a few wires, once; later
updates go over the T-Deck's own USB. It is optional, and new. Everything about it, from the wiring to the code, is on
**[the keyboard page](tdeck-keyboard.md)**.

## What did not help

* Switching the **radio's boosted receive gain** off: no measurable change, so it stays on.
* **Powering down the microphone converter** by command: no change.
* Driving the lines into unpowered parts **low rather than leaving them as inputs**: no difference.

## Traps we met

* **Sleep from 80 MHz, not 40.** On the pager, entering light sleep at 40 MHz left its memory slow until a restart.
* **A change on the GPS's receive line wakes it.** One test "found" 9 mA of mystery current that was only the GPS woken up.
* **Switching the switched supply back on abruptly can brown the processor out.** The firmware now cycles it only when the SD card does not
  answer.
* **The keyboard chip needs DIO flash mode**; two of its key lines are on pins a quad flash would use.

## Not tried yet

Running the battery down; current while driving; the radio listening in bursts; a lower screen brightness; letting the keyboard signal the main
processor instead of being asked twice a second.

## Measuring it yourself

`pio run -e tdeck_power` is a test build: on battery, after the screen goes off, it steps through the power states by itself (30 s each, marked
by short spikes) and then restarts. The steps are listed at the top of `src/app/tdeckmeasure.h`.
