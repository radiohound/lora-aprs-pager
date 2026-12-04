# Power tests: what was run, and what was programmed

The record behind the figures in [low-power.md](low-power.md): which firmware each measurement ran, what it switched, and what went
differently from the plan. This is practical bench work on one or two pagers, not laboratory certification. Use it to see what a figure
means, or to repeat a test.

**Two ways of quoting sleep current.** The pager wakes for a few milliseconds about once a second. *Average* includes those wakes; *between
wakes* leaves them out. The difference is about 0.14 mA at 80 MHz and about 0.2 mA at 40 MHz.

## Analyser set-up (all PPK2 runs)

A Nordic PPK2 in source mode at 3.7 V on the battery connection, the case open, the internal battery and USB disconnected, SD card and
antennas fitted, one pager (the first one). Connect with the analyser's output off, and never connect USB while it is wired in. The keyboard
was disconnected in every run except the two marked "with keyboard". The first capture was exported at 100,000 samples a second, the others at
10,000, as CSV with the columns `Timestamp(ms),Current(uA)`. The recordings are kept by the author; they are not in this repository.

Switching the power off at the end of a run clears the pager's logs (they are in memory that survives only a restart), so analyser runs
usually cannot say whether each GPS search got a fix.

Build flags `-DFORCE_SLOW40` and `-DFORCE_GPSOFF` switch on the 40 MHz and GPS-supply-off settings at each start without saving them. Until
both became the default (2026-11-28), a normal build installed afterwards had them off again.

In builds without the keyboard connected, the **normal firmware tried to set the keyboard up again once a second**. The automatic tests do not.
What those retries draw has not been measured, so the normal-firmware recordings without a keyboard include them.

## Analyser recordings

Commits are from this repository unless marked "local" (not in the public history; the public equivalent is given where there is one).

### 1. Normal firmware, earlier defaults (2026-11-25, 15 minutes)
* **Firmware:** `app`, commit 604d17f, no flags: GPS backup mode between searches, 80 MHz, haptic driver left enabled, SD card off with the
  screen off, radio receiving. The screen went off about a minute after the start. Saved brightness not noted.
* **Analysis:** reduced to 1 ms steps, then cut by hand-written scripts.
* **Figures:** sleep 19.45 mA average (19.31 between wakes); searches about 51.5 mA; screen on (start-up) about 96 mA and dimmed about 71;
  beacon with the screen off about 141 mA for 2.6 s; 26.0 mA average from the first sleep with about 19% of the time searching.
* **Also seen:** a beacon sent with the screen on at start-up drew about 192 mA for 2.7 s. Screen off but not yet sleeping drew about 49 to
  52 mA. In the search traces, 1 ms steps touch 80 mA often, but no search's 1 ms average reached 80.

### 2. Automatic processor and radio test (2026-11-25, 7.5 minutes)
* **Firmware:** `powertest`, commit 5a0de9f (`src/app/powertest.h`, unchanged since). It starts after 60 s on battery and waits up to 3
  minutes for a first fix. Screen off, panel asleep, SD off, GPS in backup unless a step turns it on, haptic left enabled, radio receiving
  unless stated. The backlight flashes at full brightness three times at each end to mark the recording.
* **Steps** (seconds at MHz): light sleep receiving 30 at 80; light sleep, radio asleep 30 at 80; light sleep receiving 30 at 20; awake, GPS
  in backup, 20 each at 80, 40, 20; GPS warm-up 20 at 80; GPS on 30 each at 80, 40, 20, 80; a beacon-sized status packet in a 20 s step at
  each of 80, 40, 20; light sleep receiving 30 at 80. "Awake" is a loop with 2 ms delays.
* **Analysis:** `tools/analyze_powertest.py`; the first 3 s and last 0.5 s of each step left out. All steps ran.
* **Figures:** the processor-speed table; radio receiving 6.1 mA; asleep radio off 13.22 mA, receiving 19.35 mA; transmit 150 / 137 / 132 mA for
  about 2.7 s (about 273 / 263 / 258 mA·s above idle per packet). All three packets reached aprs.fi. At 20 MHz about 10% of GPS lines were bad
  and fewer bytes arrived.
* **Note:** "GPS on against GPS asleep" (about 10 to 11 mA) compares with **backup mode**, which was later found to draw about 7.7 mA more
  than supply off. So the GPS searching draws more than that above a switched-off GPS; that has not been measured directly. The "awake, GPS
  asleep" rows include the backup-mode current too.

### 3. 40 MHz with the screen off (2026-11-25, 16 minutes)
* **Firmware:** `app`, commit 1ffef3d, `-DFORCE_SLOW40`; otherwise the earlier defaults.
* **Figures:** searches about 39 mA instead of 51.5. From the first sleep 25.9 mA average with 31.6% searching: two long searches (90 and
  65 s), and one beacon about 3 minutes late. The logs were lost at power-off.

### 4. Leak test, round 1: SD card and shared SPI lines (2026-11-25)
* **Firmware:** `leaktest`, commit 1e025d6. Radio asleep, GPS in backup, 80 MHz, card off and panel asleep as the baseline, haptic left
  enabled. 25 s a step (first 5 s left out); each step starts again from the normal state. The step number is flashed on the backlight
  (long = 5, short = 1). Pins that are "driven" use the **weakest drive strength**, so the leak with a normally driven pin may differ.
* **Steps** (card power / chip-select / SCK / MOSI / MISO / pull-up supply): 1 baseline; 2 powered, CS high; 3 powered, CS floating;
  4 baseline; 5 pull-up low; 6 pull-up high; 7 baseline; 8 SCK and MOSI low; 9 SCK and MOSI floating; 10 SCK and MOSI low, MISO pulled down;
  11 as 10 with pull-up low; 12 all floating, pull-up low; 13 CS, SCK, MOSI low, MISO pulled down, pull-up low; 14 SCK and MOSI high;
  15 CS high, SCK and MOSI low, MISO pulled down; 16 powered, CS high, SCK and MOSI low; 17 powered, CS high, pull-up high. "Powered" means
  the card started and closed again.
* **Result:** the test did not finish. Steps 1 to 14 are complete. **Step 15 was partly recorded**: about 13 s at 21.2 to 21.4 mA, about
  **8.4 mA above the 12.85 baseline** (card off with its chip-select driven high); a short window, so treat it as rough. Steps 16 and 17 are
  missing, as is the saved pin read-back.
* **Figures:** card powered and idle +0.38 / +0.77 mA; pull-up high +0.87; SCK and MOSI high with the card off **+16.4 mA**.

### 5. Leak test, round 2: other circuits (2026-11-25 to 26)
* **Firmware:** `leaktest`, commit 6c85907. Radio asleep, GPS in backup, 80 MHz, **haptic enabled** in the baseline. 28 s a step, 8 s left out;
  each change is undone at the next step.
* **Steps:** 1 baseline; 2 NFC chip-select floating; 3 low; 4 NFC powered, chip-select high; 5 baseline; 6 haptic off; 7 keyboard light low;
  8 keyboard off; 9 backlight pin low; 10 amplifier control low; 11 header control low; 12 baseline; 13 GPS supply off (RX, TX, PPS floating,
  **reset held low**); 14 baseline; 15 motion detectors off; 16 charger converter off; 17 baseline; 18 audio codec to sleep; 19 baseline
  with codec asleep; 20 codec, haptic off and NFC chip-select floating together. Then 30 s of deep sleep.
* **Figures:** baseline 13.17 mA; GPS supply off **5.52 mA** (-7.7); NFC powered +20.2; haptic off -0.47.
* **Differences from the plan:** the GPS step **held reset low**; the application since releases it (round 3, which does it that way, read
  4.78 mA with the haptic off and the keyboard connected, close to what round 2 would predict). After step 15 the baseline stayed about
  0.35 mA higher (step 15 itself read +0.27, the opposite way from the data sheet's 0.07 mA for the detectors). The charger converter was
  already off. The combined last step did not add up. One step number was misread. The deep sleep at the end read 25.4 mA.
* **Analysing it:** use `tools/analyze_leaktest.py` and `src/app/leaktest.h` as they were at 6c85907; the current script fails on this
  recording.

### 6. GPS supply off, on battery connection (2026-11-26, 19 minutes)
* **Firmware:** `app`, local 2b5bec7 (public equivalent in f6c90e1), `-DFORCE_GPSOFF`, 80 MHz, reset released, haptic enabled.
* **Figures:** sleep **11.9 mA** average (11.76 between wakes) against 19.45; 20.3 mA from the first sleep with 20.5% searching. Searches of
  30 to 67 s; whether each got a fix is not known. The second beacon was about 85 s late.
* **Before it (USB only, no current measured):** local 1fa9aa1 held GPS reset low while off: three 30 s searches missed, then fixes took 75 to
  82 s. With reset released: fixes in 19, 14 and 15 s, data about 245 ms after power-on, 12 bad lines of 1513, position moved up to 92 m.

### 7. 40 MHz, GPS supply off and the haptic change (2026-11-27, 28 minutes)
* **Firmware:** `app`, commit 0cacfad, `-DFORCE_SLOW40 -DFORCE_GPSOFF`, **plus a temporary, uncommitted USB test command** for the haptic
  driver. Motion wake and auto beacon on.
* **Figures:** sleep **10.9 mA between wakes; 11.1 mA average** (10.89 to 10.92 and 11.10 to 11.11 in four windows); searches 37.8 mA;
  17.8 mA from the first sleep with 24% searching. At the end, searches ran 30, 90 and 180 s and the due beacon was not sent.
* **Compared with run 6, like for like:** about **0.8 mA less** on average (11.9 to 11.1). Disabling the haptic driver accounts for 0.47; the
  rest is not explained.
* This was the last analyser recording of the normal application. Later changes (maps, speaker, gyro, GPS position checks) have not been
  recorded on the analyser.

### 8. Gyroscope cost, keyboard disconnected (2026-11-28, 20 minutes)
* **Firmware:** `gyropower` (`src/app/gyropower.h`; run from local 8138bbd, public equivalent 562f7d2). Screen off, panel asleep, SD off, GPS
  supply off, radio receiving, motion detectors on, 40 MHz light sleep, haptic off except for a buzz at each change; nothing transmitted
  while measuring. Seven 3 minute blocks, gyro off, on, off, on, off, on, off. "On" is the game rotation vector at 25 Hz, read at most every
  100 ms. This build is not the normal application (no keyboard retries, extra motion reads).
* **Analysis:** the first 20 s and last 2 s of each block left out. The end marker was not reached, so `tools/analyze_gyropower.py` cannot
  process this recording or run 9's; fixed 180 s blocks counted from the start marker give the figures.
* **Figures:** off 11.37, 11.35, 11.34 mA; on 12.84, 12.82, 12.81; **added 1.475, 1.473, 1.473 mA** (the median rises by only about 1.23, so part
  of the cost is short bursts of processor work).
* **Difference from the plan:** the scroll wheel was turned about 24 s into the last block, so only a few seconds of it are usable. The per-block
  count of gyro readings was never saved; the current steps show the gyro ran.

### 9. Gyroscope cost, with keyboard (2026-11-28, 7 minutes)
* Same program, stopped on purpose after one off and one on block: 10.98 and 12.46 mA, **1.48 added**. Against run 8, **the keyboard
  connected drew about 0.39 mA less** (cause unknown).

### 10. Leak test, round 3, with keyboard (2026-11-28)
* **Firmware:** `leaktest`, current `src/app/leaktest.h` (run from local 5cc7af2, public equivalent bb2d321). Radio asleep, GPS supply off
  with reset released, haptic disabled, motion firmware running, 80 MHz. 22 steps of 28 s; lines are only pulled with weak resistors. All
  step numbers read back. The steps are listed in `leaktest.h`.
* **Figures:** baseline 4.75 to 4.79 mA, later 4.96 to 5.04; motion chip without firmware +0.27 and +0.28 mA; deep sleep at the end 23.5 mA.
* **Differences from the plan:** the clock output was already off, so that step tested nothing. The audio lines were left floating when
  "restored", which is the likely (not proven) reason the baseline rose about 0.2 mA.

## Long battery runs (no analyser; figures from the pager's own logs)

| Run | Firmware | Result |
|---|---|---|
| 22 hours, still (2026-11-26) | 2b5bec7 with GPS supply off forced, 80 MHz | 0 crashes; 136 beacons, 0 failed, 7 held for no fix; GPS 317 searches with a fix, 35 without; 0.30% bad GPS lines. In the last 5.5 hours: 86 of 96 with a fix, median 21 s, 10.8% searching. Found the buzz waking the GPS |
| First 40 MHz overnight (2026-11-27) | 0ed903f, both settings forced | The pager restarted (power on or RST) about a minute before it was read, after 7.5 hours, so the counters were lost; no beacon slot was missed. Cause not established |
| Short 40 MHz test, USB re-plugged | same | 7 with a fix, 2 without; 5 bad of 1347 lines below 80 MHz; re-plugging USB did not restart it |
| 13 hours, still, by a window (2026-11-27) | 0cacfad, both settings forced | 0 restarts or crashes; 78 beacons, 0 failed, 5 held; 149 searches with a fix, 8 without (95%); in the last 8 hours median 17 s, longest 37 s, 5.9% searching; 0.32% bad lines below 80 MHz after the first 93 minutes (0.8% in those) |
| 11 hours, still (2026-11-29) | 054a5d9, **default** settings (both on); a small test map card in | 0 crashes; 66 beacons sent, 0 failed, 1 channel busy, 3 held; 124 with a fix, 7 without; 0.33% bad lines below 80 MHz; in the last 96 searches median 14.5 s, longest 33 s, 5.4% searching. **Fuel gauge average with the screen off: 12 mA** over 19,375 readings, a rough independent check of the 13 mA estimate |
| Second, new pager overnight (2026-11-28) | gyro test build 3ea2be2 (local): GPS supply off and turn beacons forced, 80 MHz, gyro on all night | **Much worse GPS:** first fix after about 14 minutes; in the last 58 searches 33 with a fix, 25 without, median 42 s, longest 124 s. 45 beacons, 9 held; no crashes. Why is not known (place, antenna and the unit itself are all possible). So "95% of searches" is one pager in one place |

All of these were before the GPS position checks added on 2026-11-29, which can make a search take longer.

## Fuel gauge (BQ27220)

* On the opened pager it reported a **full capacity of 3000 mAh** for the 1500 mAh battery in the readings after its battery had been
  disconnected for measuring (it read 1500 mAh before, and so did a second pager that had not been opened): the gauge forgets the setting
  without battery power, and the firmware then did not set it. After the 11 hour run it read 91%, 4197 mV and 2702 mAh, so treat the
  percentage and mAh figures from those days with caution. Newer firmware writes 1500 mAh at start-up when it finds another value. A
  "learned" capacity needs a full discharge without recharging, as the maker describes.
* **Charger (BQ25896).** Until this was found the firmware did not set the charger, which then ran on its own defaults: a fast charge limit
  of 2048 mA (what flows also depends on the USB supply; 1.08 A was seen once), above half the battery's 1500 mAh. Newer firmware sets
  704 mA, as LilyGO's pager code does, turns off the charger's 40 s watchdog (which would put the default back) and leaves the charge
  voltage at 4.208 V (LilyGO's code uses 4.288 V). A charge from low then takes about 3 hours (estimated).
* Its current readings are the battery's only with USB unplugged, and wander by about 3 mA between identical runs.
* The 30 minute deep-sleep test used its mAh counter.

### Early gauge experiments (2026-11-23 and 24)

Temporary builds stepped through the savings on their own, screen off, 45 to 80 s a step, and showed current and the share of time asleep.
Their code is not in this repository's public history. Currents in mA / share of time asleep. They are rough, and the early ones were
confused by the processor being woken constantly.

| Run | Steps and readings |
|---|---|
| First | Panel and SD off: no change (64 to 65). GPS power cycling: no change. Light sleep: 61, 32% |
| Second | Nothing 65 / 0%; NFC, amplifier, haptic off 65 / 0; also light sleep 56 / 34; also GPS cyclic 42 / 90; also panel and SD off 51 / 66; also radio asleep 54 / 21. The radio-asleep step was a **test bug**: the radio's DIO1 read high, so the code refused to sleep. A trap for any firmware: check the share of time asleep |
| Sleep floor | Sleep and cyclic 60 / 26; also GPS powered down 50 / 100; also radio standby 44 / 100; also panel and SD 44 / 100 |
| Supplies | Base 47; keyboard light low 47; keyboard off 47; backlight low 47; **radio supply off 65** (all 100%) |
| Floating pins | 47; SPI and chip-select floating 34; **GPS serial floating 6**; audio pins floating 6 |
| One at a time | 47; NFC CS 47; **SD CS 33**; SPI 33; display 33; GPS serial 68 / 50%; PPS 68 / 50% |
| Shipping check | 48 / 100; TX floating 74 / 49; RX and PPS 75 / 48; radio standby 69 / 48; SD off 81 / 46; keyboard off 81 / 50; panel sleep 68 / 50. This run **partly failed** (the processor slept only about half the time); the often quoted "panel asleep saves 13 mA" comes from its last step |

One step also read 37 mA because the gauge's averaging register still held charging current.

Later screen-off gauge averages on early builds, under different conditions, some with faults since fixed: 23, 17 (with restarts), 15 (1907
readings), 16 (6.2 hours), 21 (radio failing), 23 (SD kept powered), 22, 20, and 23 and 26 on walks with motion wake.

Menu readings: about **65 mA** at the start of the power work (80 MHz idle and no drawing with the screen off were already in); **108 mA**
with the screen on, read once on the first power build just after a key press; **65 mA** screen on and **12 mA** screen off on 2026-11-29
with the defaults (brightness not noted).

## Other findings from the logs

* GPS wake-up: before the fix, missed wake-ups received 0 bytes.
* SD card and radio: before the fix, 17 of 17 screen-off beacons failed in the comparison run; with the card kept powered 3 of 3 worked.
* Idea not built: the GPS sends about 520 to 590 bytes a second and only two sentence types are used. Turning the rest off might save a
  little (estimated about 0.4 mA).
