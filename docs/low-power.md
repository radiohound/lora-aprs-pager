# Low power on the LilyGO T-LoRa Pager

What we measured and learned about where this device spends its battery, what we changed because of it, and what did not work.
**Start with "What we ended up with".** Then comes advice on saving energy, then **the power figures we measured**, then the history. What each
test ran and switched is in **[power-tests.md](power-tests.md)**. These are practical bench measurements on one pager, to show where the power goes.

## What we ended up with

| Pager state (default settings) | Current |
|---|---|
| **Asleep:** screen off, still listening (between the once-a-second wake-ups) | **10.5 mA** |
| **Average,** screen off, pager still, including GPS wakes and a beacon every 10 minutes | **about 13 mA** |
| **Screen on, normal brightness** (not dimmed) | **about 96 mA** |
| **Screen dimmed** | **about 71 mA** |

On the 1500 mAh battery that is **about 4 to 5 days** with the screen off (3 to 4 days with weak GPS reception, searching about 20% of the time
instead of 6%). Before any power work the pager used about 65 mA all the time (fuel gauge), about 1 day. We are **mostly done** looking for
further savings.

**Driving (estimates, not measured as a whole):** with the **screen kept on**, plan on **about 11 hours**; it may reach about 15. With the
**screen off**, roughly **2.5 days** of non-stop driving.
(How these were worked out is below.)

**How the default saves power (nothing to set up):** light sleep between events; a slower processor when idle (80 MHz instead of 240) and
**40 MHz while the screen is off**\*; the display panel put to sleep; the SD card switched off, without leaking into it; the GPS asleep between
searches, longer while the pager is still, with **its power switched off**\*; the haptic driver off between buzzes; the NFC chip never powered.

\* These two can be switched off under **Troubleshooting** on the phone setup page. They have run for 13 hours on battery with the pager still (no restarts or crashes,
95% of GPS searches got a fix) and have been road tested with the screen off, but **not on long drives**.

Turning the brightness to the top costs a lot more: the backlight at its highest level adds about **80 mA** over backlight off.

These figures were measured before the **GPS position checks** and the **gyro check** added on 2026-11-29. A GPS search now lasts until a
position passes the checks, so searches may take longer, above all with weak signals; that has not been re-measured. The gyro and
acceleration sensors run only while the screen is on or dimmed; their cost then has not been measured.

**About the four figures.** One pager (SX1262, 433 MHz), the firmware in this repository, a power analyser, whose measurements are precise:
repeats of the same state within one automatic test mostly agreed within about 0.1 mA.

* **Asleep, 10.5 mA:** between wake-ups the analyser read 10.9 mA with the keyboard disconnected (11.1 average including the wake-ups); with
  the keyboard connected the pager drew 0.39 mA less in a test build (11.37 and 10.98 mA). So 10.5 is worked out from those two; averaged with
  the wake-ups it is about 10.7. Measured on the 2026-11-27 firmware.
* **Average, about 13 mA:** calculated from the sleep current, GPS searches for about 6% of the time (what a 13 hour battery run showed in its
  last 8 hours) and the beacons.
* **Screen, 96 and 71 mA:** read during start-up with the keyboard disconnected, not adjusted, at the brightness the pager was set to (not noted;
  the default is 160 of 255). They depend strongly on brightness.
* **Battery life:** calculated from the average, using 85% to 100% of the rated capacity.
* **Driving, screen on:** 11 hours assumes about 112 mA (108 mA read once on an early build, just after a key press, plus about 4 mA for beacons
  about once a minute) and 85% of the capacity. The analyser's 96 mA plus those beacons would give about 13 to 15 hours, and one later menu
  reading on the default settings showed 65 mA with the screen on (brightness not noted). So brightness makes the biggest difference, and
  11 hours is the careful figure to plan on. Drawing the moving map has not been measured on its own.
* **Driving, screen off:** about 19 mA: the 10.5 mA sleep, about 4 mA of GPS searching (13% of the time, as in an earlier drive log) and about
  4.5 mA of beacons about every 68 s; 85% to 100% of the capacity gives about 2.8 to 3.3 days, rounded down here. The least certain figure:
  with the GPS supply switched off between searches, searching while moving may take a different share of the time.

## How to save energy

### If you use the pager

What follows is measured where a number is given. Where there is none, the advice is reasonable but we did not measure it.

* **Let the screen go off.** On the power analyser the screen on read about 96 mA bright and 71 mA dimmed (during start-up);
  with it off the pager sleeps at about 10.5 mA, plus GPS searches.
  The screen timeouts are on the phone setup page (Enter key, "Pager" card): the screen dims after one minute and goes off after five by
  default. A shorter "off" time is the single cheapest saving. Any key or knob turn wakes it at once; there is no lock screen.
* **Keep USB unplugged when you want to know the real current.** On USB the charger supplies everything, so the pager does not use
  light sleep (the serial port would disappear). Battery life figures only apply on battery.
* **Turn the brightness down** (Menu, **Options**, Brightness, or the setup page). The backlight is a large part of the screen-on current: at
  its highest level it alone added about 80 mA.
* **Beacon less often.** Each beacon is a transmission and wakes the GPS. The moving and standing-still intervals and the distance
  that counts as "moved" are on the setup page. Longer intervals cost less. (Not measured separately.)
* **Lower the transmit power** if your contacts hear you well. The setup page has a power setting. (Not measured separately.)
* **Switch auto-beacon off** if you only want to listen: Backspace menu, "Auto-beacon". The pager still receives, and the GPS still wakes
  on its usual schedule while the screen is off.
* **Power off** (Backspace menu) when you will not use it for days. The pager refuses to power off while USB is connected.
* **Leave the SD card in.** Reading tiles is cheap; the firmware powers the card down while the screen is off (a saving of only about 0.4 mA).
  The pager also runs without a card (positions only); what it draws that way has not been measured.

### If you write firmware for this board

The order that mattered, biggest first:

1. **Use light sleep when idle, and do it properly.** Wake on the radio's DIO1 (high), the keyboard interrupt (low), the knob (level
   opposite to the current one) and a timer of about a second. After waking, undo the wake setup and restore each pin's edge interrupt
   type. Skip the sleep if DIO1 is already high. Never sleep with USB attached. Verify it with a counter of the time actually spent asleep.
2. **Power down only what you can power down cleanly.** When you switch a chip's supply off, also stop driving every signal line to it
   (make the pins inputs). Otherwise the chip lives off the pins and you save nothing, or lose current. Then check the chips that share
   those lines: on this board the radio needs the SD card's chip-select (see "The SD card also stops the radio"). Check each one with a gauge reading:
   cutting the SD rail alone saved nothing, cutting the radio rail made things 18 mA worse.
3. **Put the display panel itself to sleep**, not just the backlight (about 13 mA, from one rough gauge test).
4. **Do not stream the GPS to a sleeping processor.** The continuous serial data keeps waking it. Put the GPS to sleep and wake it on a
   schedule. On this board, switching its supply off (backup supply kept, signal pins released) drew 7.7 mA less than its backup mode, and is
   now the default, with the reset line released too (see "GPS"). Cyclic tracking is unreliable without a good sky view.
5. **Drive the pins you depend on.** `GPS_RST` (expander pin 7) must be set high or the GPS never starts.
6. **Mind the knob on battery.** Switch its interrupts off during a transmission.
7. **Measure with the instantaneous gauge register, on battery, and log the time spent asleep.** If the processor is being woken half the
   time, no other saving will show.

Small or no gain here (power analyser): the amplifier control, keyboard supply and light (keyboard disconnected), and backlight pin (within 0.11 mA). **Keep NFC off**
(powering it added 20 mA). Disabling the haptic driver saved 0.47 mA; the firmware now disables it between buzzes.

**Processor speed** also counts while it is awake: 40 MHz instead of 80 saved about 9.5 mA (now on by default with the screen off).

## Everything we measured

The power figures from the work, in one place. **A** = power analyser (precise). **G** = the pager's fuel gauge (earlier work, good to about
3 mA). Unless noted, analyser runs had the **keyboard disconnected**. "Whole pager" is the total draw; "change" is what one thing added or
saved. The conditions of each test are in the history below.

### The whole pager, by state

| State (whole pager) | Current | How |
|---|---|---|
| Before any power work | about 65 mA | G |
| Screen on, normal brightness / dimmed (during start-up) | about 96 / 71 mA | A |
| Asleep, default settings (GPS supply off, 40 MHz, haptic off between buzzes), 2026-11-27 firmware | **10.9 mA between wakes, 11.1 average** | A |
| The same with the keyboard connected | about 10.5 between wakes, 10.7 average | worked out |
| The same settings in the gyroscope test build, keyboard disconnected / connected | 11.37 / 10.98 mA | A |
| Asleep, GPS supply off, 80 MHz, haptic left enabled | 11.9 mA average (11.76 between wakes) | A |
| Asleep, GPS backup mode, 80 MHz, haptic left enabled (the earlier default) | 19.45 mA average (19.31 between wakes) | A |
| Radio asleep, GPS in backup mode | 13.17 and 13.22 mA | A |
| Radio asleep, GPS supply off, haptic enabled | 5.52 mA | A |
| Radio asleep, GPS supply off, haptic disabled, keyboard connected | 4.75 to 4.79 mA at the start; 4.96 to 5.04 later in the same test | A |
| Light sleep, GPS and SD off, radio in standby | about 5 to 6 mA | G |
| Deep sleep | 16 mA (30 minute test, average 19 mA on the gauge) | G |
| Deep sleep, processor pins released | 25 mA and 23.5 mA (two tests) | A |
| GPS search with the screen off, 80 MHz | about 51.5 mA | A |
| GPS search with the screen off, 40 MHz | about 39 mA; 37.8 in a later run | A |
| Sending a beacon with the screen off | about 141 mA for about 2.5 s | A |
| Average from first sleep, earlier default (19.2% of the time searching) | 26.0 mA | A |
| Average from first sleep, GPS supply off (20.5% searching) | 20.3 mA | A |
| Average from first sleep, today's default (24% searching) | 17.8 mA | A |
| Earlier builds, screen off: GPS waking every minute / adaptive | 24 / 14 mA (the 14 mA build had faults found later) | G |

### Processor

| What | Current | How |
|---|---|---|
| Awake, GPS asleep (whole pager): 80 / 40 / 20 MHz | 40.8 / 31.3 / 28.1 mA | A |
| Awake, GPS on (whole pager): 80 / 40 / 20 MHz | 51.9 / 42.4 / 38.4 mA | A |
| While transmitting (whole pager): 80 / 40 / 20 MHz | 150 / 137 / 132 mA | A |
| Light sleep instead of staying awake | saves about 22 mA | G |
| One wake a second while asleep, 80 / 40 MHz | about 0.14 / 0.2 mA | A |

20 MHz is not used: about 10% of the GPS lines were bad. 80 MHz instead of 240 helps too, but is a small part of the picture (G).

### Radio

| What | Current | How |
|---|---|---|
| Receiving (against radio asleep) | **6.1 mA** | A |
| Transmitting a beacon (whole pager) | about 130 to 150 mA for about 2.5 s | A |
| Beacon every 10 minutes at SF12, averaged | about 0.5 mA (calculated) | |
| Cutting the radio's supply while its lines were still driven | **18 mA worse** (65 against 47) | G |
| Listening in short bursts (setting, SF11 and SF12) | about 2 mA saving expected, **not measured** | |

### GPS

| What | Current | How |
|---|---|---|
| GPS on, against GPS in backup mode (so more than this against a switched-off GPS) | about 10 to 11 mA | A |
| Backup mode instead of switching its supply off | **7.7 mA more** (data sheet standby: about 0.05 mA) | A |
| Supply off but its serial lines still driven | about 28 mA leak | G |
| Cutting its supply while the processor was awake and driving the lines | no saving (64 against 65 mA) | G |
| Cyclic tracking: with a good view / indoors | 42 / 60 mA (whole pager, not used) | G |

### Display, SD card and the other parts

| Part or change | Current | How |
|---|---|---|
| Display panel asleep, not only the backlight off | saves about 13 mA (one rough test) | G |
| SD card powered and idle, chip-select high / floating | 0.38 / 0.77 mA | A |
| SD card off with its chip-select still driven high | about 14 mA leak | G |
| SD card off with SCK and MOSI driven high (weakest pin strength) | **16.4 mA more** | A |
| SD card off with its chip-select driven high (weakest pin strength; a short reading) | about 8.4 mA more | A |
| SPI pull-up supply driven high / low | 0.87 mA more / no change | A |
| NFC chip powered | **20.2 mA more** | A |
| Haptic driver left enabled | 0.47 mA | A |
| **Gyroscope** on, 25 readings a second, asleep (with the screen off the app runs it only while moving) | **1.47 to 1.48 mA more** | A |
| Motion sensor's tilt and movement detectors | about 0.07 mA | data sheet only |
| Motion chip without its firmware, against running it | 0.27 to 0.28 mA **more** | A |
| Keyboard connected, against disconnected | **0.39 mA less** (cause unknown) | A |

### Tried, with no saving found

| What | Change | How |
|---|---|---|
| Keyboard supply and light, speaker amplifier control, backlight pin, header pin | within 0.11 mA (keyboard disconnected) | A |
| NFC chip-select floating or low | within 0.11 mA | A |
| Audio chip put to sleep | no change | A |
| Charger's converter | no change (already off) | A |
| SD card lines floating, pulled down or driven low, card off (6 combinations) | within 0.02 mA | A |
| Five unused audio lines pulled low / high | -0.03 / +0.02 mA | A |
| Display chip-select and data/command lines pulled | +0.03 to +0.06 mA | A |
| Shared MISO line pulled low / high | 0.00 / +0.08 mA | A |
| Clock and NFC interrupt lines pulled high; unused UART0 pins pulled high | +0.04 / -0.02 mA | A |
| Haptic, amplifier and NFC control lines driven low, keyboard off, backlight pins held low | no change beyond noise | G |
| Clock chip's 32 kHz output off | **not tested:** it was already off | |

### Not explained or not measured

* **About 4.6 mA of the sleep current has not been traced** (about 4.8 to 5 mA with the radio asleep and GPS off, keyboard connected).
* Why GPS backup mode and deep sleep draw so much, and why the keyboard lowers the current.
* Not measured: drawing the close-up maps with the screen on; the gyro and acceleration sensor with the screen on; sounds, and sleep after one
  has played; search time with the new GPS position checks; the effect of transmit power or beacon interval on their own; running without an
  SD card. All transmit figures are at the transmit power the pager was set to (default 20 dBm; not noted for each run).

---

# Details and test history

## The first big savings (earlier work, fuel gauge)

These are the main things that were drawing power in that 65 mA starting point, and what stopping each one saved in our experiments. Much of
it was not the processor, the GPS or the radio doing their jobs:

| What | Saves about | How |
|---|---|---|
| Processor in **light sleep** between events | 22 mA | stop the CPU; wake on radio, key, knob, the motion sensor or a 1 s timer (not on GPS data, see below) |
| **SD card** chip-select floated while its supply is off | 14 mA *against the leaking state* | not a saving against a card left powered: that is about 0.4 mA, see "Power analyser measurements" |
| **Display panel** put to sleep (not just the backlight) | 13 mA | panel sleep command |
| **GPS** unpowered *and its serial pins floated* | 28 mA | against the leaking state; the firmware now switches the supply off this way by default |
| Radio in standby instead of receiving | 6 mA | not used: receiving is the job |

The pieces add up: 47 mA (light sleep, GPS off, SD off) - 14 (SD chip-select) - 28 (GPS pins) = about 5-6 mA, which is what we
measured with the radio in standby. With the radio receiving that is about 12 mA.

What the firmware does today while the screen is off: light sleep, SD rail off with the chip-select floated, panel sleep, and the GPS
asleep between searches (at that time in its backup mode; today its supply is switched off by default), searching on an adaptive interval (a minute at first,
then 5 minutes while the pager sits still). An earlier build (2026-11-24) read **14 mA** on the fuel gauge with the pager still.

## How we measured

**Power analyser (2026-11-25/26).** A Nordic PPK2 in source mode at 3.7 V in place of the battery (the case opened, the keyboard not
connected, an SD card and antennas fitted, no USB; some runs on 2026-11-28 had it connected, as noted there). Exports at 10,000 or 100,000 samples a second. The automatic test builds below mark their
steps with the backlight, and `tools/analyze_powertest.py` and `tools/analyze_leaktest.py` cut a recording into steps; the leak test numbers
each step in flashes (long = 5, short = 1) and the script checks them. One pager, indoors; differences between recordings made at different
times also include differences in GPS reception.

**Fuel gauge (the earlier work).** The rest of this file's readings, unless they say otherwise, come from the BQ27220 fuel gauge on the pager's I2C bus (address 0x55). That is a measurement of the **battery**, so it
only means something with USB unplugged.

* **USB plugged in makes the gauge useless.** The charger feeds the system and the gauge reports the charge current (about +700 mA,
  flat, whatever the load).
* **Register 0x0C (instantaneous current)** has no averaging lag. Average it yourself over many one-second samples.
* **Register 0x14 (average current)** has a window of well over 30 seconds. Right after unplugging USB it still contains the charging
  current, which made our first results nonsense (a "nothing saved" step read 37 mA, lower than every other step). Do not use it for
  short steps.
* **Remaining capacity (0x10)** counts whole mAh. Over 30 minutes at 16 mA that is 8 mAh, an error of about +/-12%. Longer is better.
* The gauge wanders by roughly +/-3 mA between identical runs. Read every gauge figure with that in mind.
* We found no current offset or overall accuracy figure in mA in the BQ27220 data sheet's specification tables, so the absolute values at
  around 20 mA are unverified. Comparing runs on the same pager is likely to be more reliable than any single value. Later analyser measurements (about
  19.5 mA between searches) agreed with the about 19 mA we had estimated from gauge runs; they were not taken at the same time.
* To know whether light sleep was really sleeping, the experiment code also logged the share of each step spent inside
  `esp_light_sleep_start()`. A reading is only meaningful if that is near 100%. Many early "no saving" results turned out to be the
  processor being woken constantly (GPS streaming, a floating wake pin).

## Where the power goes: the board

The schematic is LilyGO's: `schematic/T-Lora Pager V1.0 SCH 25-06-13.pdf` in
[Xinyuan-LilyGO/LilyGoLib](https://github.com/Xinyuan-LilyGO/LilyGoLib). It is not copied here.

* The battery feeds the BQ25896 charger, which makes the system rail `VSYS`.
* A buck converter (SY8089) makes **`VDD3V3`, always on**. It feeds the ESP32-S3 and its flash and PSRAM, the display module, the audio
  codec (ES8311), the motion sensor (BHI260AP, with a 1.8 V LDO), the RTC, the haptic driver, the expander and the fuel gauge.
* Four **switched LDOs** (RT9080, enabled from the XL9555 expander) feed only: the radio (`LORA_EN`), the GPS (`GPS_EN`), the SD card
  (`SD_EN`) and the keyboard (`KEY_EN`).
* The GPS backup supply (`V_BCKP`) is tied to the always-powered RTC supply (`VRTC`). The GPS therefore keeps its satellite data even
  with its main rail off, and restarts hot.
* The NFC chip has its own P-channel switch, driven by an NPN transistor from `RF_EN`. A pull-down keeps it off by default.

### Expander pin names, from the schematic

`src/boards/tpager/pins.h` was taken from other firmware. The schematic agrees on every pin we use; the names worth knowing:

| Expander pin | Schematic net | Our name | Notes |
|---|---|---|---|
| P00 | `M_EN` | `XP_DRV_EN` | haptic driver enable |
| P01 | `SHUTDOWN` | `XP_AMP_EN` | speaker amplifier control, pulled down: off by default |
| P02 | `KEY_RST` | `XP_KB_RST` | |
| P03 | `LORA_EN` | `XP_LORA_EN` | radio LDO |
| P04 | `GPS_EN` | `XP_GPS_EN` | GPS LDO |
| P05 | `RF_EN` | `XP_NFC_EN` | **powers the NFC chip**, not an RF amplifier |
| P07 | `GPS_RST` | `XP_GPS_RST` | must be driven high or the GPS stays in reset |
| P10 | `KEY_EN` | `XP_KB_EN` | keyboard LDO |
| P11 | `NRF_CE` | `XP_GPIO_EN` | header pin, nothing on the board uses it |
| P12 | `SD_DET` | `XP_SD_DET` | |
| P13 | `SPI_PULLUP_EN` | `XP_SD_PULLEN` | |
| P14 | `SD_EN` | `XP_SD_EN` | SD card LDO |

Direct ESP32 pins that control power: `BL_EN` (IO42, screen backlight driver) and `LED_EN` (IO46, keyboard backlight). Neither was a
problem.

## The leaks

This was the big finding, and it is the one most likely to help other firmware on this board.

**When a chip's supply is switched off but the ESP32 keeps driving its signal pins, current flows in through the chip's protection
diodes and partly powers it.** The chip then draws current from the pin instead of from its rail.

* **SD card.** With `SD_EN` low and the chip-select (GPIO 21) driven high, the pager drew about 14 mA more than with the chip-select
  floating. Floating just that one pin took the "SD off" configuration from 47 mA to 33 mA. Cutting the SD rail *without* floating the
  chip-select saved nothing. The same applies to the first test of "panel sleep + SD off", which read no change: the panel saved about
  13 mA and the SD leak cost about 14 mA.
* **The SD card also stops the radio.** They share the SPI bus. With the card's power off and CS floating, the radio stopped answering (error -20),
  so beacons failed with the screen off. CS held high all the time works but leaks (above). The firmware drives CS high only while it talks to the
  radio and waits 2 ms before each exchange; without that wait it still failed (in `PX`: 0, 20 and 100 us failed; 500 us, 2 ms and 10 ms
  passed). Confirmed on battery on one pager: before the fix every screen-off beacon failed; with it, the scheduled beacons went out and
  stations were received with the screen off. Later measurements put the saving at only about 0.4 mA (see "Power analyser measurements").
* **GPS.** With `GPS_EN` low and the ESP32 still driving the serial lines, the GPS leak was about 28 mA. Floating GPIO 4, 12 and 13
  (permanently, as plain inputs) took the configuration from 34 mA to 6 mA.
* **Radio.** Cutting `LORA_EN` made things *worse* by 18 mA (65 mA vs 47 mA), for the same reason: the SPI and control lines kept
  driving an unpowered radio. Do not cut the radio's rail without floating every line to it.
* **NFC.** The chip-select (GPIO 39) did not matter (47 mA either way).

In deep sleep the ESP32's pins are released, which is why deep sleep does not show these leaks.

## What did not help

Measured with the fuel gauge in the earlier work, no change beyond noise (the later analyser leak tests are more precise, see
"Power analyser measurements"):

* Driving `XP_NFC_EN` (NFC power), `XP_AMP_EN` (amp) and `XP_DRV_EN` (haptic) low. They are already off by default.
* Keyboard rail off (`XP_KB_EN`), keyboard backlight pin (GPIO 46) held low, screen backlight pin (GPIO 42) held low through sleep.
* Cutting the GPS rail (`XP_GPS_EN`) while the processor was awake: 64 mA vs 65 mA. The ESP32 was leaking into it (see above).
* Panel sleep and SD rail together, measured as a pair in the first test (the two effects cancelled).
* CPU at 80 MHz instead of 240 MHz is worth having, but is a small part of the picture.

## GPS

* **Cyclic tracking** (`CFG-PM-OPERATEMODE` = cyclic, one fix per 10 s) works when the receiver has a good view. The pager was asleep 90%
  of the time and read 42 mA. **Indoors it cannot hold a fix** and falls back to streaming continuously: 26% asleep, 60 mA. It is
  unreliable and we do not use it.
* **Today's default** is switching the supply off between searches (below). **Backup mode** is what it does with that setting off.
* **Backup mode** (`UBX-RXM-PMREQ`, backup flag, wake on UART RX edge). It is woken by sending it `0x00` bytes (see "A wake-up can go
  unheard"). The firmware wakes it, waits for a new fix (at least 6 s), then puts it back. How long it may search (`src/gpsduty.h`): up to 5 minutes until the first
  fix since start-up; after that 30 s, then 90 s and 3 minutes after misses. After a miss it retries after 1 minute twice, then every 5 minutes
  (15 minutes after five misses if it has had a fix). The earlier fixed 30 s limit is the one the 14 and 24 mA figures were measured with; searching longer
  costs more, as the processor does not light-sleep meanwhile (not yet measured). While the screen is on it runs
  continuously.
* **Backup mode costs much more than expected on this board: switching the supply off saved 7.7 mA** (leak test, radio asleep: 13.17 mA with
  the GPS in backup mode, 5.52 mA with its supply off and its serial lines released; in that test the reset line was held low, which later builds
  release. The MIA-M10Q data sheet gives about 0.05 mA for software standby).
  Why is not known. One guess is that the antenna supply (`VCC_RF`) stays on.
* **Option "Switch GPS power off between searches"** (phone setup; **on by default** since 2026-11-28; test builds can force it with `-DFORCE_GPSOFF`). The supply
  is cut and `GPS_RX`, `GPS_TX`, `PPS` and the reset line are released (the data sheet says not to drive the pins in hardware backup). The
  backup supply stays on. **Do not hold reset low while it is off:** the first version did, and every fix then took 75 to 82 s with the 30 s
  searches all missing. With reset released, the searches after power-off took 19, 14 and 15 s (USB test), data arriving about 250 ms after
  power-on. On battery (analyser, 19 minutes) sleep was 11.9 mA, both expected beacons were received (the second about 85 s late), and there
  were no restarts; searches there lasted 30 to 67 s and whether each got a fix is not known (the log was lost with the power). A 22 hour run
  followed with no crashes (317 searches with a fix, 35 without), and the 13 and 11 hour runs below. It has been road tested with the screen
  off, not on long drives. After a power-off the position moved up to 92 m, which the 150 m filter for a quiet motion sensor ignored; without
  the sensor the limit is 40 m.
* **The GPS position checks** (added 2026-11-29; see the README) also apply while the screen is off: a search ends only on a position that
  passes them, a refused one counts as no fix, and a jump being checked can keep the GPS on up to 40 s longer. Switching the GPS off on
  purpose does not count as losing the fix. Their effect on power has not been measured.
* **The pager's own buzz woke the GPS.** In a 22 hour run with the pager still, 34 of 35 motion wakes in the saved log came within seconds
  after a beacon (nearly all about 0.23 s after it): the pager buzzes after a beacon, and the motion sensor reported steps. Each caused extra
  GPS searches. Motion reports are now ignored for 3 s from the start of any buzz (`src/buzzquiet.h`). Confirmed in a 13 hour battery run: 52 reports ignored, and the only 2 motion wakes were from picking the pager up.
* **Haptic driver** (not part of the GPS, noted here with the other change): it is now enabled only around a buzz and disabled 2 s after the
  latest one (`src/hapticpower.h`). Left enabled it cost 0.47 mA in the leak test. With the change, buzzes were felt from the disabled state (beacons, a USB test and five single knob clicks). In the analyser run below, sleep averaged 11.1 mA, about 0.8 mA under the run before (11.9); more than the 0.47 expected, and the rest is not explained.
* **Position and time hint at boot** (the receiver accepts both: checked with the acknowledgments of `CFG-NAVSPG-ACKAIDING`, which a
  development check in the firmware turns on, `GPS_HINT_CHECK`; how much they speed up a fix has not been measured): the last good fix (saved to flash after a move of 3 km or more, at most every 10 minutes) and the
  RTC time are sent as `UBX-MGA-INI-POS_LLH` and `UBX-MGA-INI-TIME_UTC`. They shorten the first fix after a cold start. The M10's backup
  supply keeps satellite data through normal operation, so this mostly helps after the pager has been fully off.
* **Motion wake** (setting "Wake the GPS when the pager moves"): the BHI260AP's tilt, significant-motion and step reports cut the long sleep
  short. Tested walking: the GPS woke as the pager was picked up. While the sensor is quiet, a GPS position change under 150 m counts as wander,
  not movement (an indoor position moved 40 to 48 m with the pager lying still). Motion wake is on by default. Driving with it is not yet tested, so the 5 minute check while still stays. While walking the step reports arrived about twice
  a second, so the sensor wakes the processor from light sleep only during the long GPS sleep; otherwise the one-second timer wake reads it.
* **A wake-up can go unheard.** Waking with `0xFF` bytes (the line low for one bit time) often failed: in one run 12 of 16 searches got no
  data until the wake bytes had been sent again 2 to 12 times, and 2 got none at all. With `0x00` bytes (low for nine bit times) 7 of 7 and
  then 18 of 18 searches in the next two runs got data, one of them after one retry. The retry is kept: if nothing arrives after 1.5 s the
  firmware wakes the receiver again (reopening the serial port from the third try). `PW` shows the retries for each search.
* **A restart can catch the GPS in backup.** Start-up therefore always sends the wake bytes.
* The M10 key IDs and message layouts in `src/ubx.h` are from the u-blox M10 SPG 5.10 interface description (UBX-21035062) and are
  unit-tested in `test/host/test_ubx.cpp`.
* **The wake interval is adaptive and a setting** (phone setup, "Battery, screen off"). While the pager is moving it wakes the GPS every
  `gpsmv` seconds (default 60). Once enough wake-ups in a row find it within 40 m of the previous fix (150 m while the motion sensor is running
  and has reported nothing), it backs off to `gpsst` minutes (default 5; 1 on the T-Deck). "Enough" covers a hold of 4 minutes after the last movement (4 wake-ups at the 60 s default,
  8 at 30 s, never fewer than 2), so a stop light does not start the long sleep. A fix that shows movement brings the short interval back at once.
  Searches that find no fix have their own pauses (above). The logic is
  `src/gpsduty.h`, tested in `test/host/test_gpsduty.cpp`. "GPS sleeps while the screen is off" can be switched off to keep the GPS running.
* Beacons use the most recent fix, so a beacon sent while the screen is off can be a little old. Without motion wake, a move that starts
  during the long interval is noticed at the next wake (up to `gpsst` minutes; on a drive this left an 8 minute gap in the beacons).

## Radio: listening in short bursts (setting, off by default)

The SX1262 can sleep between short listening windows and wake when it hears the start of a packet (the preamble). LoRa APRS stations send an
8-symbol preamble, so the radio has to decide after seeing only 3 of those 8 symbols. RadioLib's default of 8 minimum symbols leaves no time
to sleep at all, which is why `startReceiveDutyCycleAuto()` with its defaults does nothing here. The timing is in `src/rxduty.h`
(host-tested), mirroring RadioLib's formula:

| Spreading factor (125 kHz) | Symbol | Sleeps | Awake | Asleep after the wake-up overhead | Used? |
|---|---|---|---|---|---|
| SF12 | 32.8 ms | 65.5 ms | 131 ms | about 30% | yes |
| SF11 | 16.4 ms | 32.8 ms | 65.5 ms | about 27% | yes |
| SF10 | 8.2 ms | 16.4 ms | 32.8 ms | about 21% | no, too little |
| SF9 and lower | 4.1 ms or less | 8.2 ms or less | | under 10% | no: the radio's start-up (TCXO 5 ms + 1 ms) eats it |

So it does something at SF11 and SF12 only; the firmware is fixed at SF12. Expected saving about 2 mA (30% of the 6 mA receive current).
**Not tested on air yet.** The risk is missing packets whose preamble is short or weak. Test it beside a second receiver for an hour and compare
packet counts before relying on it. Only with the screen off; with the screen on the radio listens continuously.

## Light sleep: things that bit us

* **`gpio_wakeup_enable()` changes a pin's interrupt type to level-triggered.** If the pin is still at its wake level when the
  processor wakes (a packet still pending on DIO1, a knob line held), its interrupt fires continuously and the interrupt watchdog
  resets the chip (`Interrupt wdt timeout on CPU1`). After waking, the firmware calls `gpio_wakeup_disable()` and restores each pin's
  edge type. Meshtastic's `sleep.cpp` handles the same trap (it masks the radio interrupt while the level wake is armed).
* **Do not wake on the GPS serial line while the GPS is talking.** An overnight soak test of the adaptive-GPS build restarted 26 times, all
  interrupt-watchdog resets inside `esp_light_sleep_start()`, soon after a GPS wake-up. The GPS line's level wake fired in a storm. The firmware
  now has no wake on that line and does not light-sleep while the GPS is awake (at least 6 s, and up to 5 minutes while it searches). The restart list in `PW` (reason and
  stage of each restart, kept in RTC memory) is what found this.
* **Do not sleep with a packet already latched.** If DIO1 is high before sleeping, skip the sleep and service the radio.
* **Never sleep with USB attached.** The serial port disappears. The firmware reads the charger's VBUS status and stays awake.
* **The sleep-only pad setting (`gpio_sleep_set_direction`) worked for the SD chip-select but made the processor wake constantly when
  applied to the GPS serial pins.** (Asleep fell to 50% and the current rose.) The cause was not found; leaving the GPS powered and using
  its backup mode avoids the question.
* **Knob noise during a transmission.** Reported by the Meshtastic project on this pager: on battery the encoder lines pick up
  transmitter noise, the pin-change interrupts fire thousands of times a second, and the watchdog trips. The firmware switches the knob
  interrupts off around each transmission.
* **After light sleep the display stayed dark although the pager had woken** (the haptic buzzed, the key presses registered, the SD card
  remounted). The panel's "sleep out" command, sent at the moment of waking, did not take. Sent again a minute later by hand it did, and
  the screen came back; the backlight PWM was not the problem (re-attaching it alone changed nothing). We did not pin down why. The fix that
  works: on waking, remount the SD card first, then wake the panel (sleep-out, 130 ms wait, display-on), and keep repeating the sleep-out
  every half second for the first 3 seconds (it is harmless when the panel is already awake). A full display re-initialisation was not
  needed. Earlier tests never exposed this because they either did not use light sleep or ended with an automatic restart.
* **A pager that "will not wake" on battery works fine on USB**, because USB disables light sleep. Debugging it needs the pager to stay
  unplugged. The firmware keeps a small in-memory event log (serial `PW`): every sleep stretch, wake cause, key press and power change with
  the time. Plug USB in afterwards **without resetting** and read it. The log only survives while the app keeps running.
* A key press or knob turn while the screen is off only wakes the screen; it is not acted on. There is no lock screen.

## What Meshtastic does

From their `variants/esp32s3/tlora-pager` and `src/sleep.cpp` (read 2026-11-23, nothing measured):

* `USE_POWERSAVE` with `SLEEP_TIME 120` and light sleep in their power state machine, using the same wake sources as ours.
* Their pager init leaves the GPS, keyboard, SD, header and haptic rails on and keeps the amplifier off. The large leaks described above
  came from driving the pins of a chip whose supply was switched off, so leaving these supplies on does not by itself cause them. We have
  not measured their firmware on this pager, so we make no claim about how much it draws.
* Related pager issues: [#12074](https://github.com/meshtastic/firmware/pull/12074) (encoder noise causing watchdog resets on
  battery) and [#11929](https://github.com/meshtastic/firmware/pull/11929) (the GPS reset line must be driven).

## Open questions

* **Deep sleep read 16 mA, higher than the 6 mA light-sleep result.** In a 30-minute deep-sleep test (capacity 1160 to 1152 mAh,
  gauge average 19 mA) the board used more than in the best light-sleep configuration. Possible explanations: pins left in a leaking
  state during deep sleep, or the +/-1 mAh error. Not resolved, so we do not treat 6 mA as exact.
* **Real listening configuration.** The 6 mA figure has the GPS off and the radio in standby. Receiving adds about 6 mA, and the GPS
  duty cycle adds more. What the real build draws is in "What we ended up with".
* **About 4.8 to 5 mA remains with the GPS supply off and the radio asleep** (keyboard connected; it was 5.5 mA with the keyboard
  disconnected and the haptic driver still enabled) and has not been traced. Three rounds of leak tests did not find it (see below). Finding
  it may need parts of the board measured separately.
* **Deep sleep with the processor's pins released read about 23.5 mA** at the end of the third leak test (25 mA in the second), far above
  light sleep. Not explained.
* **40 MHz with the GPS supply option** has had battery runs of 13 and 11 hours with the pager still, and road tests with the screen off, but no
  long drives.
* **Radio, GPS and beacons on battery** have run up to 22 hours with the pager still, and on drives including a 40 minute one (27 beacons sent,
  none failed; the 26 in the compared period were all heard). A battery has not been run all the way down.
* **Restarts in light sleep.** Two causes were found and fixed: interrupt-watchdog resets from a storm of level interrupts on the wake pins
  (every wake pin's processor interrupt is now switched off before sleeping), and task-watchdog resets with the main loop stuck in the radio
  library's channel check, which waits with no time limit (the firmware now limits it, resets the radio, and backs off if it keeps failing).
  Why the channel check stuck on that occasion is not known. Later runs, up to 22 hours, had no crashes. `PW` keeps a restart list in memory
  that survives such resets.

## Reproducing and testing

USB serial commands (115200 baud). Open the port without setting DTR or RTS, which reset this chip.

| Command | Does |
|---|---|
| `P` + `S0/1` | SD rail saving off / on |
| `PX` | development test, USB: which SD card and chip-select states stop the radio (receive only; takes a few minutes, restores afterwards) |
| `P` + `D0/1` | panel sleep off / on |
| `P` + `G0/1` | GPS backup cycle off / on |
| `P` + `L0/1` | light sleep off / on |
| `PW` | print the logs: restarts and restart history, power events, beacons, GPS searches (retries, motion, metres moved, next sleep), lost fixes, GPS signal and position checks, direction changes, map timings, stuck channel checks |
| `I` | print the motion record (one line every 5 s with the screen on); `I9` restarts the GPS receiver (a test) |
| `PT` | pretend the next channel check never finishes (tests the recovery) |
| `PB0`..`PB3` | screen repairs for diagnosing a dark screen: backlight PWM, panel sleep-out, display-on, full re-init |
| `PO<seconds>` | set the screen-off time (dim comes at half of it) and save it |
| `PA` | print the stored screen-off current readings: how many, average, minimum, maximum (readings with USB in are skipped) |
| `PN` | count the bytes the GPS sends, per second, for 12 s |
| `PR` | in the test builds only: print the saved results of the automatic test |
| `B` | dump the fuel gauge registers |

For real numbers, use the menu: with USB unplugged and the screen off for a few minutes, wake it and read the screen-off battery line
in the Backspace menu.

What each test build ran, step by step, and what went differently: [power-tests.md](power-tests.md).

**Automatic test builds** (`pio run -e powertest -t upload`, `-e leaktest` or `-e gyropower`): each runs once, 60 s after start-up, only without USB power.
`powertest` steps through sleep, 80/40/20 MHz awake, GPS on, and three short status transmissions under the saved call sign. `leaktest`
changes one circuit or pin at a time with the radio and GPS asleep (the code is now round 3; to analyse a recording of round 2, use
`tools/analyze_leaktest.py` and `src/app/leaktest.h` from the earlier commit in the git history). `gyropower` takes about 23 minutes (a start-up
minute, then seven 3 minute blocks); `tools/analyze_gyropower.py` measures a recording that includes both end markers (`--selftest` checks the
script), and the USB command `Z` prints how many readings arrived in each block. Never connect USB while an analyser is wired in place of the battery.
Flash the normal build again afterwards.

The experiment code that produced the earlier tables (a self-running test that stepped through the savings while the screen was off,
logged the average current and the share of time asleep, and a 30-minute deep-sleep capacity test) is not in this repository's public history;
its results are in [power-tests.md](power-tests.md#early-gauge-experiments-2026-11-23-and-24).

## Power analyser measurements (2026-11-25 to 27)

**Normal firmware, screen off** (15 minutes): sleeping **19.45 mA** on average and very steady (the one-second timer wakes add only about
0.14 mA); GPS searches about **51.5 mA** with the processor at 80 MHz. During start-up the screen read about 96 mA bright and 71 mA dimmed,
and a beacon with the screen off about 141 mA for 2.5 s. Brief peaks of 80 to 100 mA during searches look solid on a zoomed-out graph but
barely change the average.

**Processor speed** (automatic test; the two 80 MHz repeats with the GPS on agreed within about 0.1 mA):

| Awake | 80 MHz | 40 MHz | 20 MHz |
|---|---|---|---|
| GPS asleep | 40.8 mA | 31.3 mA | 28.1 mA |
| GPS on | 51.9 mA | 42.4 mA | 38.4 mA |
| GPS lines read (good / bad) | 514 and 552 / 0 | 540 / 0 | 379 / 43 |
| During a transmission | 150 mA | 137 mA | 132 mA |

GPS on drew about 10 to 11 mA more than GPS in backup mode. Radio receiving costs **6.1 mA** (asleep 13.22 mA, receiving 19.35 mA, both in light sleep). At 20 MHz
about 10% of GPS lines were bad, so it is not used. A packet was sent at each speed and all three were received; a few packets were read
without errors, too few to judge reception. **Option "Slower processor (40 MHz) while the screen is off"** (**on by default** since 2026-11-28; `-DFORCE_SLOW40`):
in a 16 minute recording of the normal firmware, searches drew about **39 mA instead of 51.5**, sleep unchanged. In the 13 hour run below about
0.32% of GPS lines were bad at 40 MHz, about the same as at 80 MHz (`PW` counts good and bad GPS lines at each speed).

**Leak test 1: the SD card and the shared SPI lines** (radio and GPS asleep; baseline 12.85 mA, repeats within 0.02; the last three steps
were not recorded). From LilyGO's schematic: 10 k pull-ups on MOSI, SCK and MISO go to `SPI_PULLUP_EN` (expander P13, which the firmware
leaves as an input); the card's chip-select has none.

| Change | Against the baseline |
|---|---|
| Card powered, started and closed; chip-select high / floating | +0.38 / +0.77 mA |
| Pull-up supply driven low / high | 0.00 / +0.87 mA |
| Card off: lines floating, pulled down or driven low (6 combinations) | no change (within 0.02 mA) |
| Card off: SCK and MOSI driven high | **+16.4 mA** (never leave them high with the card off) |

So switching the card off saves about **0.4 mA** against an idle card, and the states tried do not explain the sleep current.

**Leak test 2: the other circuits** (baseline 13.17 mA):

| Change | Against the baseline |
|---|---|
| **GPS supply off, serial lines released, reset held low** (instead of backup mode) | **-7.7 mA** |
| NFC chip powered | **+20.2 mA** (keep it off) |
| Haptic driver disabled | -0.47 mA |
| NFC chip-select floating or low, keyboard light and supply, backlight pin, amplifier control, header pin | within 0.11 mA |
| Audio codec put to sleep (LilyGoLib's sequence; all writes acknowledged) | no change |
| Charger converter (it was already off) | no change |

Not to be relied on: after the motion detectors were switched off and on again the baseline stayed about 0.35 mA higher; the final combined step
did not add up with the single steps; one step's number did not read back; the deep-sleep reference at the end (25 mA, all pins released) is
not a useful floor. The keyboard was not connected.

**GPS supply option on battery:** sleep **11.9 mA** (median; 11.76 between wakes), against 19.46 mA before. From the first sleep to the end
the average was 20.3 mA with 20.5% of the time in searches; the normal-settings recording above was 26.0 mA with 19.2%. Different recordings,
so treat the comparison as approximate.

**40 MHz and GPS supply option together, with the haptic change (2026-11-27).** Analyser, 28 minutes: sleep **10.9 mA**, GPS searching **37.8 mA**,
17.8 mA on average from the first sleep, with 24% of the time searching. At the end three searches ran to their 30, 90 and 180 s limits (so
very likely three misses) and the beacon due then was not sent; the logs were lost with the power. On battery, 13 hours, still, by a window:
no restarts or crashes, 78 beacons with no radio failures (5 held a short while for a fix), GPS searches 149 with a fix and 8 without (95%),
no two misses in a row in the 96 searches the log keeps (the last 8 hours: median 17 s, longest 37 s, searching 5.9% of the time). At 40 MHz
0.32% of GPS lines were bad after the first 93 minutes (0.8% in those), about what 80 MHz gave. From these two runs together, an estimate of
about **13 mA** on average with the pager still (about 4.7 days from 1500 mAh, 4 days from 85% of it); the battery was not run down.

**Other long runs** (details in [power-tests.md](power-tests.md#long-battery-runs-no-analyser-figures-from-the-pagers-own-logs)): 11 hours still
on the default settings gave 124 searches with a fix and 7 without, no crashes, and a **fuel gauge average of 12 mA with the screen off**, a
rough independent check of the 13 mA. A **second, new pager** left overnight in a test build did much worse: 33 searches with a fix and 25
without in the last 58; why is not known. So the 95% is one pager in one place. All these were before the new GPS position checks.

**Earlier fuel gauge comparison** (2026-11-25, 20 minute runs, pager still): 21 mA with the SD card switched off and 21 mA with it left
powered, searching 6% and 4% of the time. That fits the analyser's 0.4 mA. How the 2026-11-24 build read as low as 14 mA has not been
established; it also had the radio and GPS wake faults described above, so it is not certain that everything in it was working.

## Where the sleep current goes (what adds up, and what does not)

For the lowest sleep measured with the radio receiving, **10.9 mA** (keyboard disconnected, both power options, 2026-11-27):

| Part | About | How it is known |
|---|---|---|
| Radio receiving | 6.1 mA | analyser: radio asleep against receiving |
| Wakes once a second | about 0.14 to 0.2 mA | analyser; the 10.9 mA figure leaves them out |
| Motion sensor's tilt and movement detectors | 0.07 mA | data sheet; our test could not measure it reliably |
| **Not traced** | **about 4.6 mA** | what is left |

The larger measurements are consistent: with the GPS supply off and the radio asleep the leak test read 5.52 mA, and 5.52 + 6.1 = 11.6 mA, close
to the 11.9 mA measured with that option. One gap is not explained: disabling the haptic driver between buzzes should have saved about
0.47 mA, but the average fell about 0.8 mA between the two runs (separate recordings). With the pager still, the 13 mA average estimate is the
10.5 to 10.9 mA sleep, about 1.6 mA of GPS searching (6% of the time) and about 0.5 mA of beacons; it was built from these figures, so it does
not check them (the 11 hour run's gauge reading of 12 mA is the rough outside check).
Candidates for the untraced part, none measured: the processor and its memories in light sleep, the sleeping display panel, other chips on the
always-on supply, the power converters, or a signal line that still leaks.

## The gyroscope's cost (2026-11-28)

`env:gyropower`, automatic: the screen and SD card off, GPS supply off, the radio receiving, the motion detectors on, 40 MHz light sleep, all
the same throughout; blocks of 3 minutes with the gyroscope off and on in turn. "On" is the motion chip's **game rotation vector 25 times a
second**, its readings collected each time the processor wakes (about once a second), so the figure is the chip **and** the processor's extra
work (the test does not separate them). The data sheet gives 1.07 mA for the chip in this mode. Averages, the first 20 s of each block left out:

| Run | Gyro off | Gyro on | Added |
|---|---|---|---|
| Keyboard disconnected (three on blocks) | 11.37, 11.35, 11.34 mA | 12.84, 12.82, 12.81 mA | **1.475, 1.473, 1.473 mA** |
| Keyboard connected (one off and one on block) | 10.98 mA | 12.46 mA | **1.48 mA** |

In the first run the scroll wheel was turned early in the last off block, leaving only a few seconds of it usable (the three on blocks were complete).
**With the keyboard connected the pager used about 0.39 mA less**, gyroscope off or on. One run each; why is not known. All the analyser
figures before this day were taken with the keyboard disconnected; whether the same difference applies to the normal firmware has not been
checked, so they have not been corrected.

The application runs the gyroscope while the screen is on or dimmed, to check the direction arrow after a stop, together with an
acceleration sensor for the motion record (USB `I`). Their cost with the screen on has not been measured. With the screen off it runs the
gyroscope alone, and only while moving with auto beacon and smart beaconing on, to notice turns for turn beacons while the GPS sleeps
(`src/app/turnwake.h`, `src/gyrohead.h`). The about 1.5 mA above is what that should add while moving; the extra GPS searches it causes
have not been measured, and it has not been driven with the screen off. In the `PW` beacon log `G` is a wake after a turn and `X` a wake
that led to no beacon.

## Leak test, round 3 (2026-11-28)

Keyboard connected, radio asleep, GPS supply off, haptic driver disabled. 28 s a step, each compared with the baseline before it. The
baseline began at **4.75 to 4.79 mA** and from the sixth step on was **4.96 to 5.04 mA** (see the note on the audio lines). All 22 step
numbers read back.

| Change | Against the baseline |
|---|---|
| **Motion chip reset, no firmware running** (its boot loader answered: confirmed) | **+0.27 and +0.28 mA**: running Bosch's firmware used *less* |
| Five audio lines (I2S: 18, 11, 10, 45, 17) pulled low / high, before the baseline rose | -0.03 / +0.02 mA |
| Clock chip's 32 kHz output off | 0.00 mA, **but it was already off** (control register 2 read 0x07 before the test), so this tested nothing |
| Display chip-select and data/command lines pulled high or low | +0.03 to +0.06 mA |
| Shared MISO line pulled low / high | 0.00 / +0.08 mA |
| Clock and NFC interrupt lines pulled high; unused UART0 pins pulled high | +0.04 / -0.02 mA |

**No new saving was found.** About the audio lines: the baseline rose by about 0.2 mA after they had been pulled and released. Our likely explanation, not proven, is that the
test did not put them back as they started but left them floating; in the last, combined step, pulling them low again gave back about 0.23 mA.
The application now plays sounds, and releases these lines afterwards; **sleep current after a sound has not been measured.**

The motion chip result (it drew less running its firmware than without) matters less now: since the gyro check was added, the application loads
the firmware shortly after start-up even with motion wake off, and the chip's movement detectors stay on. The effect on sleep current has not
been measured.

## Result of the earlier build (2026-11-24)

**14 mA** with the screen off, USB unplugged: the average of 2,524 gauge readings (one every 2 s, readings taken with USB present are
skipped), minimum -68 mA, maximum -10 mA, over about 1.4 hours with the pager still, the GPS in backup mode on a 5-minute interval (30 s
awake per wake), the radio receiving continuously, and nothing else changed. Read with the serial command `PA`. The earlier build, with the
GPS waking every minute, read 24 mA.

Compared with 65 mA before the work, that is a reduction of about 78%. The pieces add up to about 12 mA in the best case (radio
receiving, GPS off), so only about 2 mA was left to explain, thought at the time to be the GPS wakes. Estimates made then for later work (never
measured): receiving in short bursts at SF11/SF12 about 1 to 2 mA, waking the GPS on motion instead of a timer about 1.5 to 2 mA, both
together about 10 to 11.5 mA. The list of things to try at that time (kept as history):
* measuring the adaptive build while moving, and outdoors,
* the cost of the longer GPS searches, and of motion wake, with everything else the same,
* switching the GPS off completely while the screen is off (since tried as an option, with the GPS pins released: see "GPS"),
* once motion wake is proven in a car, a much longer GPS sleep while still.
