# The T-Deck Plus's keyboard processor: a low-power firmware

The T-Deck's keys are not read by the main processor. They have a **processor of their own, an ESP32-C3** (4 MB of flash, with WiFi and
Bluetooth it never uses), which scans the key matrix and hands typed characters to the main processor over I2C. This page is about replacing its
firmware with one that sleeps: what it saves, how to install it, how to go back, and how it works.

It has been done on **one T-Deck Plus**, once, on 2026-12-05. It worked, and the keys worked afterwards. It has not had long daily use.

## What it saves

Measured at the battery connector (3.95 V), whole T-Deck, screen off:

| | LilyGO's keyboard firmware | Ours | Saved |
|---|---|---|---|
| Asleep, radio listening | 32.5 mA | **19.5 mA** | **13 mA** |
| GPS awake | about 53 mA | about 42 mA | about 11 mA |
| Average, GPS wake-ups included | about 37 mA | **about 25 mA** | about 12 mA |
| On 2000 mAh (calculated) | about 46 hours | **about 69 hours** | about a day |

**What the keyboard processor itself draws** (it cannot be measured alone, so these two are worked out):

| | Current |
|---|---|
| Before: LilyGO's firmware, scanning without end at 80 MHz | **about 13 to 14 mA** |
| After: asleep, waking for a moment once a second | **probably under 1 mA** |

The first rests on the 13 mA saved. The second is an estimate from the chip's data sheet and how long it is awake; it was not measured.

## What you need

* A **3.3 V USB-to-serial adapter** (a CP2102 one was used here). If it has no voltage switch, measure its TX pin first: about 3.3 V is right.
  An ST-Link is not suitable.
* A way to make contact with **six small bare holes**. **Soldering a header is strongly advised.** Wires held in place by hand worked in the end,
  but cost most of an afternoon.
* `esptool.py` (`pip install esptool`; it also comes with PlatformIO).
* The **ready-made firmware** from the [Releases page](https://github.com/radiohound/lora-aprs-pager/releases), v0.1.0-alpha.8:
  `lora-aprs-pager-v0.1.0-alpha.8-tdeck-keyboard-c3.bin` for the first install over the wires. Nothing needs to be built.
  (To build it yourself instead you need [PlatformIO](https://platformio.org/install).)
* A logic analyser helps if nothing comes through, but is not needed.

**You do this at your own risk.** You are opening the T-Deck and reprogramming a chip. Save its firmware first (step 3) and you can go back.

## 1. Test the adapter by itself

Join its **TXD to its own RXD**, open its port in any serial terminal and type: what you type must come back. This takes a minute and rules out
the adapter, the cable, the driver and a misread pin before the T-Deck is involved.

## 2. Wire the header

The keyboard's header is a row of **six holes** at the board's edge, near the speaker and the small square ESP32-C3, beside the reset button.
LilyGO's order, from the reset button end (their README, and [their photograph of it](https://github.com/Xinyuan-LilyGO/T-Deck/blob/master/images/c3_boot.jpg)):

![The six holes and how the adapter connects to them](tdeck-keyboard/header.png)

| Hole | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| Label | TX | RX | BOOT (IO9) | RST | GND | VCC |
| To the adapter | **RXD** | **TXD** | jumper to ground | (see below) | **GND** | **nothing** |

* Connect with the T-Deck **off**. Never connect the adapter's 5 V or 3.3 V.
* If the adapter and the T-Deck's own USB are plugged into the same computer they already share a ground, and the USB-C socket's metal shell is
  a convenient ground point.
* The four-pin socket on the outside of the T-Deck is **not** this: it belongs to the main processor.
* The keyboard processor is on the **switched supply**: it only has power once the T-Deck's main firmware has started.

**Check TX first.** With only adapter RXD on hole 1 and a terminal open at 115200 baud, switch the T-Deck off and on. You should see the chip's
start-up message, ending (with LilyGO's firmware) `Starting keyboard work!`.

**Download mode:** hold **BOOT to ground while switching the T-Deck on**. The terminal shows `waiting for download`. The jumper may then come
off. The keys do nothing in this state. If you see the normal start-up message instead, BOOT is not touching; if nothing at all, check TX and
ground. (Touching RST to ground restarts only the keyboard chip.)

## 3. Save the original firmware

Close the terminal. With the chip in download mode (`<port>` is the adapter's):

    esptool.py --chip esp32c3 --port <port> --baud 230400 --before no_reset --after no_reset read_flash 0 0x400000 keyboard-backup.bin

It takes about three and a half minutes. Do it **twice and compare the two files** (`cmp`): the wiring is delicate, and this is your way back.

## 4. Write the new firmware

With the ready-made file, downloaded from the release (**for the keyboard chip only**: never put the T-Deck's or the pager's files on it, or
this one on them):

    esptool.py --chip esp32c3 --port <port> --baud 230400 --before no_reset --after no_reset write_flash 0x0 lora-aprs-pager-v0.1.0-alpha.8-tdeck-keyboard-c3.bin

Or built from the source:

    pio run -e tdeck_keyboard
    cd .pio/build/tdeck_keyboard
    esptool.py --chip esp32c3 --port <port> --baud 230400 --before no_reset --after no_reset write_flash \
        --flash_mode keep --flash_freq keep --flash_size keep \
        0x0 bootloader.bin  0x8000 partitions.bin \
        0xe000 ~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin \
        0x10000 firmware.bin

It (every part, if built) must report `Hash of data verified`. Switch off, **remove the BOOT jumper**, switch on. The chip should say
`Starting keyboard work! low power, version 1`. (You may see it twice: the T-Deck cycles the switched supply if the SD card does not answer.)

## 5. Close up and try the keys

Letters, Shift, symbols, Enter, Backspace. Leave it a minute and press a key.

## Later updates: no wires

With the T-Deck running this repository's firmware, plugged in by its own USB:

    python tools/kb_update.py <T-Deck's port> lora-aprs-pager-v0.1.0-alpha.8-tdeck-keyboard-c3-app-only.bin

(`tools/kb_update.py` is in this repository and needs `pip install pyserial`. Use the **app-only** file here, not the other. Without a file name
it sends what `pio run -e tdeck_keyboard` built.)

The computer sends the image to the main processor, which passes it to the keyboard processor over I2C (about 4,700 blocks of 64 bytes). The
USB link was seen to hold blocks back (83 had to be sent again in the run that worked); each is numbered and checked, and asked for again. The
whole image is verified (MD5) before the keyboard processor switches to it: an update that fails leaves the running firmware in place. If a new
firmware starts but does not work well enough to take another update, the wires are the way back.

Two commands on the T-Deck's USB serial port help: `&` asks the keyboard what firmware it runs and how often it has slept (a count that climbs
about once a second means it is sleeping); `^` is what `kb_update.py` uses.

## Going back

In download mode over the wires:

    esptool.py --chip esp32c3 --port <port> --before no_reset --after no_reset write_flash 0x0 keyboard-backup.bin

## How it works

LilyGO's firmware scans the matrix in an endless loop (about 35 ms a pass), so the processor never sleeps. Ours:

* **Sleeps** (ESP32 light sleep) when no key is down. Before sleeping it drives every column low and pulls every row up, so that **any key
  pulls its row low and wakes it**. It also wakes once a second.
* **Stays awake** while a key is held, until the typed character has been read (or 3 s), while the keyboard backlight is on, in raw mode, and
  for **20 s after power-on**, so that a program looking for the keyboard at start-up finds it.
* While asleep it **does not answer on I2C**. The main firmware here asks again later. **Other firmware has not been tried with it**; one that
  gives up on the keyboard after an unanswered read would lose it.
* Keeps LilyGO's key table, Shift, symbols, Alt+B (backlight), Alt+C, their I2C commands, and the one-byte read.

Going to sleep (`src/tdeck_keyboard/main.cpp`):

```cpp
static void nap() {
  // every column low, every row pulled up: any key pressed pulls its row low, which wakes
  for (uint8_t p : COLS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (uint8_t p : ROWS) pinMode(p, INPUT_PULLUP);
  delayMicroseconds(200);
  bool quiet = true; for (uint8_t p : ROWS) if (digitalRead(p) == LOW) quiet = false;
  if (quiet && digitalRead(PIN_SDA_KB) && digitalRead(PIN_SCL_KB)) {          // not in the middle of an exchange on the bus
    Serial.flush();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    for (uint8_t p : ROWS) gpio_wakeup_enable((gpio_num_t)p, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup(1000000ULL);
    esp_sleep_pd_config(ESP_PD_DOMAIN_VDDSDIO, ESP_PD_OPTION_ON);       // one column is on the flash supply's pin (GPIO11): it must stay driven
    esp_light_sleep_start();
    sleeps++;
    for (uint8_t p : ROWS) gpio_wakeup_disable((gpio_num_t)p);
    bool key = false; for (uint8_t p : ROWS) if (digitalRead(p) == LOW) key = true;       // looked at too, in case a wake was missed
    if (!key && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
      for (uint8_t p : ROWS) pinMode(p, INPUT); for (uint8_t p : COLS) pinMode(p, INPUT);
      delay(15);                                              // a moment in which the main processor can reach us
      return;
    }
  }
  for (uint8_t p : ROWS) pinMode(p, INPUT); for (uint8_t p : COLS) pinMode(p, INPUT);
  keys();                                                     // a key: read it at once
}
```

Keeping pins as they are through sleep matters here, because the I2C lines are shared with other parts:

```cpp
static void holdThroughSleep() {      // without this, sleep can change pins: the I2C lines are shared, and must stay released
  for (int p : {PIN_SDA_KB, PIN_SCL_KB, PIN_BL}) gpio_sleep_sel_dis((gpio_num_t)p);
  for (uint8_t p : ROWS) gpio_sleep_sel_dis((gpio_num_t)p);
  for (uint8_t p : COLS) gpio_sleep_sel_dis((gpio_num_t)p);
}
```

When it may sleep:

```cpp
void loop() {
  if (updating) { updateStep(); delay(1); return; }
  const uint32_t now = millis();
  const bool wanted = now < 20000 || anyDown() || backlight || rawMode || (typedWaiting && now - typedAt < 3000) || now - commandAt < 300 || inboxLen;
  if (wanted) { keys(); if (updating) upAt = millis(); }
  else { typedWaiting = false; nap(); }
}
```

## The code

| File | What it holds |
|---|---|
| [`src/tdeck_keyboard/main.cpp`](../src/tdeck_keyboard/main.cpp) | the whole keyboard firmware |
| [`src/boards/tdeck/kbproto.h`](../src/boards/tdeck/kbproto.h) | the I2C commands and the update's blocks (tested by `test/host/test_kbproto.cpp`) |
| [`src/boards/tdeck/app/kbtalk.h`](../src/boards/tdeck/app/kbtalk.h) | the main processor's side: asking, and passing an update on |
| [`tools/kb_update.py`](../tools/kb_update.py) | the computer's side of an update |
| `platformio.ini`, `[env:tdeck_keyboard]` | the build; **DIO flash mode is required** (two key lines are on pins a quad flash uses) |

## Traps

* **DIO flash mode.** The usual ESP32-C3 board setting is QIO, which takes over two of the keyboard's lines.
* **One column is on GPIO11**, the flash supply pin of other C3 designs; its power domain is kept on in sleep.
* **BOOT left grounded** means a keyboard that never starts.
* A key pressed while the chip is asleep wakes it; the character is then read within about half a second when the T-Deck itself is asleep.

## Credits

Based on LilyGO's `Keyboard_ESP32C3` example, MIT licence ([notice](LilyGO-keyboard-LICENSE.txt)).
