# Bluetooth LE TNC (pager)

Experimental, in release v0.1.0-alpha.15 (December 2026). Figures marked "measured" come from the battery gauge on two pagers; what is not yet
tried is listed at the end. It runs on the **T-LoRa Pager and the T-Deck Plus**; the figures for the T-Deck are in the section "T-Deck Plus".

The pager can act as a **Bluetooth LE TNC** (KISS over Bluetooth LE, the standard in github.com/hessu/aprs-specs, `BLE-KISS-API.md`). A phone APRS app that
speaks it (aprs.fi on iPhone and Android, PocketPacket, RadioMail) then sees every LoRa APRS packet the pager hears, and can have its own messages sent
through the pager. The pager is a modem; the phone does the map, the messages and the APRS-IS link. It is **not** classic Bluetooth (the ESP32-S3 has none):
choose "Bluetooth LE" or "BLE TNC" in the app.

## Switching it on

**Menu, Settings, Bluetooth LE TNC...**: **5 min at start** (the default: on for 5 minutes, off if no phone connects, and off again once a phone has been gone for 30 minutes), **On** or **Off**. The choice is saved. It starts without a call sign too,
so you can set yours from the app; nothing is transmitted until you have. The pager advertises as **LoRa APRS Pager XXXX** (the last four digits of its address). In the app choose that device. The first time,
the pager shows a **passkey** on its screen for the phone to ask for; after that the phone reconnects by itself, also after hours away or after the pager
has been asleep.

On the screen, a **Bluetooth icon** shows in the icon column while it is on: grey with a clock while it waits for a phone, blue once a phone is connected.
The icon column also holds the digipeater (relay tower) and the screen-kept-on padlock, and the bottom row always shows the spreading factor (SF7 or SF12 and so on) in a
white-on-black box next to the clock.

Not running while a voice call is on, in demo mode, in setup mode, or with the battery at 10 % or less (unless charging).

## Power

The pager does not stay awake just because Bluetooth is on:

| State | What happens | Current (measured) |
|---|---|---|
| USB power | awake, link up (the pager never sleeps on USB) | not measured, no point |
| Battery, screen lit | awake at full speed, link up | about 90 mA with the screen dim (stock libraries, earlier bench) |
| Battery, screen dark, phone connected | **automatic light sleep**: the chip sleeps between Bluetooth events and wakes for the radio, the keys and the dial | **about 15 mA** with the GPS asleep and a fix held; 30 to 35 mA in a minute when the GPS is awake and searching (55 mA in that minute on the antenna pager) |
| Battery, screen dark, Bluetooth off | normal light sleep | about 10 mA |

This needs the pager's own build of the ESP-IDF settings (power management, tickless idle, Bluetooth modem sleep): with the stock prebuilt libraries Bluetooth
keeps the pager awake at about 56 to 62 mA. The Bluetooth host's memory lives in the PSRAM (about 34 KB more internal RAM left over, and a large free block
for the next start).

**What the 15 mA means.** All the current figures on this page were measured on the **T-LoRa Pager**, not on the T-Deck. The T-Deck draws more (see "T-Deck Plus" below). On the pager the 15 mA is the current of the **whole pager** (processor, LoRa radio listening, GPS asleep with a fix held, screen off) **and** the Bluetooth LE link together, read from the battery
gauge. It is not the cost of Bluetooth alone: the same pager with Bluetooth off sleeps at about 10 mA, so the link adds about 5 mA. For comparison, the same pager on the stock libraries, where
the link keeps the processor awake, drew 56 to 62 mA (measured). A Bluetooth LE device that does not sleep between connection events draws more for the Bluetooth part alone than our figure for everything.

The sleeping link needs the main crystal as its sleep clock (the pager has no 32 kHz crystal), which is why it costs about 5 mA more than sleeping without
Bluetooth.

## What the phone may send

**Phone may send** (menu and phone setup page, `bletx`): nothing; **messages from my call sign** (the default); any packet from my call sign. Whatever the setting, a packet
from the phone goes on the air only if it carries **your call sign** (any SSID) as the source, is not a third-party packet, has no internet path (`TCPIP`,
`qA...`, `IGATE`), fits in one LoRa packet, and the channel is free. At most **8 packets a minute**. A refused packet is counted in the menu and the reason is
printed on the USB serial port. With the default, an app's position beacon is refused ("only messages are allowed") and its messages go out.

**Whose call sign.** The pager is only a modem for the phone. A message written in the app goes out under the **app's** call sign (for example `K6ATV`), not the
pager's own (for example `K6ATV-6`); replies to it come back to the phone, because the pager passes on every packet it hears. The pager accepts any SSID of its saved
call sign, so the two can differ. Giving the app its own SSID keeps replies for the phone apart from replies for the pager.

**aprs.fi on iPhone:** sending messages in that app is a paid in-app feature (a yearly or monthly subscription) and its login is the aprs.fi account (email), not the
APRS-IS passcode. Receiving needs neither. The app's "Transmit using" switch must be on TNC, and the app has to be open to transmit through the TNC.

## Checks you can do

USB serial commands (115200, never set DTR or RTS): `i` info line, `y` one test packet to the phone, `z` ten stop/start cycles, `Y` a 20-packet speed burst,
`PW` the event log (the log shows each connect and disconnect of a phone as a `C` entry with the time since power-on and whether the sleep was on), `PQ` the
battery-gauge log (measurement builds). **While the pager is in automatic light sleep the USB serial port is dead**; plugging in USB power ends the sleep
and the port comes back by itself.

## Tested so far

- aprs.fi on iPhone: pairing with the passkey, packets to the phone, a message from the phone to another station through the pager on the air (antenna pager,
  December 2026), refused position beacon.
- The link held for 33 minutes with the screen dark on battery, packets from a station 30 minutes apart arrived through the sleep, and the dial and a key
  press wake the screen. A first 20 minute run on the antenna pager ended with the phone not connected; the cause is not known. The event log now records every
  connect and disconnect with a time.
- A 4 hour run on the antenna pager, on battery with the screen dark: the phone stayed connected and received packets the whole time (watched through the run;
  the phone's packet list shows 70 minutes without a gap, including a packet through the sleeping link and the pager's own beacons coming back repeated by
  a digipeater). No restart. This does not explain the earlier 20 minute run that ended with the phone not connected.
- Ten start/stop cycles with no memory lost; the largest free block is 90 KB after a stop (the host's memory is in the PSRAM).

## T-Deck Plus

The same menu line (**Settings, Bluetooth LE TNC...**), the same switch and the same phone setup. It advertises as **LoRa APRS TDeck XXXX**. It needs the SDK build too
(the T-Deck release is built the same way as the pager's). Tested on the T-Deck (December 2026): pairing with a passkey, packets to the phone, a message from the phone
sent on the air (counted in the menu), 23 minutes on battery with the screen dark and the phone still connected, and ten stop/start cycles with no memory lost (117 KB
free internal RAM and a 73 KB largest block every time).

The T-Deck draws more than the pager while the phone is connected. Its keyboard has a processor of its own that stays awake unless it is reprogrammed with a low-power firmware, a
board-level job with a serial adapter that most owners will not have done (see [tdeck-keyboard.md](tdeck-keyboard.md) and [tdeck-low-power.md](tdeck-low-power.md)). It cannot read its own current, so **no figure is given for it with Bluetooth on, and the pager's figures do not apply**: the T-Deck draws more than the pager even with Bluetooth off (its GPS cannot be switched off completely, and with the stock keyboard firmware its keyboard processor stays awake; see [tdeck-low-power.md](tdeck-low-power.md)), and the Bluetooth link comes on top of that.

## Not yet tried

- Android, PocketPacket and RadioMail (aprs.fi on iPhone is the one tested).
- A whole night (8 hours or more) with the phone connected; 4 hours is done.
- A LoRa packet waking the pager by interrupt while the link is up: today the main loop looks at the radio every 100 ms; the dial wakes the pager at once. The delay
  from the radio to the phone is not measured.
- The T-Deck's current draw (it has no battery gauge, only the battery voltage) and a voice call with Bluetooth on (Bluetooth is stopped for the call).
