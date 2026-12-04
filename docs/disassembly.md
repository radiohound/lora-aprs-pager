# Taking the T-LoRa Pager apart

How the author took apart **one** LilyGO T-LoRa Pager. **Step 3, removing the screen, is difficult and not for everyone:** you can break the
display. Yours may differ. You do this at your own risk. Reassembly is not covered here.

You do not need to open the pager to use this firmware.

**Before you start:** unplug USB and switch the pager off.

## 1. Open the case

1. Remove the **two screws holding the back on**.
2. Remove the **two screws holding the antennas on**.
3. **Pry lightly near the USB connector** until the front face comes off.

![The front face off](disassembly/IMG_7773.jpg)

*The front face off: the screen, and below it the keyboard board still in place.*

## 2. Remove the keyboard

The plastic guard is held by **four screws: two under the keyboard and two under the screen.**

Lift off the **keyboard board**. Under it are **two** of the guard's screws, one on the right and one at the lower left. **Not all pagers have
the same tape:** on the one in the picture below, red double-sided tape **covers the lower left screw**. If you can see only one screw,
look under the tape.

![The keyboard board removed](disassembly/IMG_7771.jpg)

*The keyboard board lifted off, showing the plastic guard under it, with several red tape pads. On this pager one screw is in view on the
right, and **the other is hidden under the red double-sided tape at the lower left**. Not all pagers have tape like this.*

## 3. Loosen the screen (the difficult part), then remove the guard

The screen is held down to the plastic guard with **very strong double-sided tape**, over the guard's other two screws.

* What worked, eventually: **prying gently and sliding a small craft knife (X-Acto) under the screen to cut the tape**.
* Even then I had to **force the display much more than was comfortable** to get it loose.

![Screen folded out of the way, the plastic guard still in place](disassembly/IMG_7761.jpg)

*After the double-sided tape has been cut or pulled loose: the screen lifted and folded to the left (tape residue on its back), **uncovering two
more screws underneath**. The keyboard board is already off here. The white connector at the lower left, with the red and black wires, is the
**speaker**. The wide orange ribbon still joins the screen to the board.*

With the screen loose, remove all **four screws**. The **plastic guard** then comes off. At least that was so on the pager the author took apart.
The two strips of tape that held the screen are on the guard.

## 4. Free the main board

The main board is now almost free of the back of the case.

* If you want to take the board out of the back cover, **unplug the battery's three-wire connector**. It is **behind the top of the board**.
* Disconnect the **GPS antenna** cable and the **WiFi antenna** cable (small push-on connectors).
* **Leave the LoRa antenna cable connected if you can.**

> **Disconnecting the battery resets the battery gauge.** The fuel gauge chip (BQ27220) keeps the battery's capacity only while it has power.
> After the battery has been unplugged (or run completely flat) it is back at the chip's default of **3000 mAh**, although the pager's battery
> is **1500 mAh**: the percentage and the low battery warnings are then wrong. On the author's opened pager the gauge read 1500 mAh before and
> 3000 mAh after the battery had been disconnected for power measurements. Firmware from this project that includes the gauge check (newer
> than release v0.1.0-alpha.4) writes 1500 mAh back at start-up when it finds another value; the percentage may need a full charge and some
> use to settle. With other firmware, check that it sets the capacity.

![The board lifted in the case](disassembly/IMG_7750.jpg)

*The board partly lifted, with the screen still attached to it. It is **still connected to the GPS antenna, and probably to the battery**. The
white connector on the left, with the red and black wires, is the **speaker**. The black cable on top goes to the connector marked LORA.*

## 5. The battery, in the back of the case

![The back of the case with the battery](disassembly/IMG_7760.jpg)

*The back of the case with the board out: the battery and its three-wire connector, the GPS antenna (the small square patch, bottom left) and
the antenna cables.*

## The parts laid out

![All the parts laid out](disassembly/IMG_7749.jpg)

*What you end up with, among other things: the front face with the key pad (bottom left), the keyboard board, the plastic guard (bottom right),
and the main board with the screen, still in the back of the case.*

## The main board, up close

Extra pictures of the board, for those who would like to see it without opening their own pager. Click one for the larger picture.

| | |
|---|---|
| <a href="disassembly/IMG_7751.jpg"><img src="disassembly/IMG_7751.jpg" width="400" alt="The screen side of the board"></a> | <a href="disassembly/IMG_7753.jpg"><img src="disassembly/IMG_7753.jpg" width="400" alt="The other side of the board"></a> |
| One side: USB, SD card socket, vibration motor, screen connector, the knob on its ribbon | The other side: headphone socket, the pins of the expansion connector, the radio module |
| <a href="disassembly/IMG_7754.jpg"><img src="disassembly/IMG_7754.jpg" width="400" alt="Headphone socket and expansion pins"></a> | <a href="disassembly/IMG_7755.jpg"><img src="disassembly/IMG_7755.jpg" width="400" alt="The GPS connector"></a> |
| Headphone socket and the labelled expansion pins | The antenna connector marked GPS, and the knob's ribbon |
| <a href="disassembly/IMG_7756.jpg"><img src="disassembly/IMG_7756.jpg" width="400" alt="The radio module and LORA connector"></a> | <a href="disassembly/IMG_7757.jpg"><img src="disassembly/IMG_7757.jpg" width="400" alt="Expansion connector and screen connector"></a> |
| The radio module and the antenna connector marked LORA | The expansion connector from the other side, and the screen's ribbon connector |
| <a href="disassembly/IMG_7758.jpg"><img src="disassembly/IMG_7758.jpg" width="400" alt="USB and SD card socket"></a> | <a href="disassembly/IMG_7759.jpg"><img src="disassembly/IMG_7759.jpg" width="400" alt="ESP32-S3, vibration motor and WiFi connector"></a> |
| USB-C and the SD card socket | The ESP32-S3, the vibration motor, the microphone, and by the WIFI label an antenna connector |
