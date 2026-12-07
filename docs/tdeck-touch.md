# Touch screen on the T-Deck Plus

The T-Deck Plus has a capacitive touch screen (a GT911 controller). It is used on the menus, the station lists and the map, after a one-time
**calibration**. Everything below was measured and tried on **one T-Deck Plus**. The pager has no touch screen and is not changed by any of it.

## What a tap does

| Where | Tap |
|---|---|
| A **menu row** | the same as pressing the trackball on it |
| A **station in a list** | selects it; tapping the selected station in the full list opens a message to it |
| A **station's icon on the map** | selects it (its label turns yellow and its details show) |
| The map credits, a refusal or a new-message box | closes it |
| The Help pages | turns the page |
| The GPS screen | closes it |

Every tap shows a small ring and a red dot for about half a second **where the T-Deck read your finger**, so you can see how well your presses and the
screen agree.

## Moving the map with your fingers (from v0.1.0-alpha.11)

On the plain map screen (no menu, help page or message screen open):

| Gesture | What it does |
|---|---|
| **Drag one finger** | the map follows your finger, as if you slid the paper. A drag that begins on the station list does not move the map |
| **Pinch two fingers apart** | zoom in, one level for each time the distance between your fingers grows by about a quarter; a big spread can take up to three levels at once |
| **Pinch two fingers together** | zoom out in the same way |

The zoom goes level by level, as the **I** and **O** keys do, not smoothly: the map has fixed zoom levels. Each step gives a small click. Dragging
pauses the map following your position for a while, as the trackball does (**C** or a long press on the trackball centres on you again). Where there is no
close-up map, zooming stops at the last level that has one. A finger that moves more than a few millimetres is a drag, not a tap, so it does not select anything.
These were tried by the author on one T-Deck Plus; they have not been tried with the map turned to your heading.

**Not touchable yet:** the message screens, typing and editing text, and the frequency window. Use the keys and trackball there. The touch works
whenever the screen is on, also after it has dimmed.

## Calibration

The first time you start it, after the set-up, a **calibration** runs and cannot be skipped: touch each of nine crosses. It is saved in flash. If
you update from an earlier version that never asked, it asks once. Later you can run it again from **Menu, Settings, Screen and sound, Calibrate
touch screen** (it then has a **Not now** button). At the end it reports how far off its crosses were and says if you should do it again. On the
author's unit it was **3 px at best and 6 px at worst**.

## What the hardware does not do

* The sensor does not line up with the display: its window is shifted about **18 px up and 9 px to the left**. The bottom **19 px** and the right
  **9 to 12 px** of the display cannot be touched; the top and left edges reach slightly past the glass. The calibration allows for the shift. The
  menus and lists keep their touch targets clear of the untouchable edges.
* Fingers scatter: in our tests a press landed within about **4 to 5 px** of the aim on average and **90 % within 8 px**. Squares 18 px wide were hit
  8 times out of 8, and two dots 16 px apart were told apart 8 times out of 8, with no dropped touches in 96.
* Widening the controller's reported range does not give more coverage; it only rescales the readings, so the firmware does not do it.
