// LilyGO T-Deck / T-Deck Plus pin map.
// Radio, SD, power, I2C, GPS, battery and trackball pins: the board file of the CA2RXU LoRa APRS tracker (variants/ttgo_t_deck_plus_433),
// which runs on this hardware. Display pins: LilyGoLib variants/lilygo_tdeck/pins_arduino.h.
#pragma once

// The screen, in the application's landscape orientation
#define SCREEN_W 320
#define SCREEN_H 240
#define SCREEN_NARROW 1    // too narrow for the pager's side-by-side layouts

#define PIN_POWERON 10     // must be HIGH before the screen, keyboard, SD card and radio are used

#define PIN_SDA 18
#define PIN_SCL 8

// One SPI bus shared by display, SD and LoRa. Each has its own CS.
#define PIN_SCK  40
#define PIN_MISO 38
#define PIN_MOSI 41

#define PIN_DISP_CS 12
#define PIN_DISP_DC 11
#define PIN_DISP_BL 42
#define PIN_SD_CS   39

#define PIN_LORA_CS   9
#define PIN_LORA_RST  17
#define PIN_LORA_IRQ  45   // DIO1
#define PIN_LORA_BUSY 13

#define PIN_GPS_RX 44      // ESP32 receives on 44, sends on 43, as the CA2RXU firmware opens the port (its names "GPS_RX 43" are the GPS's side). Receiving on 44 confirmed on a T-Deck.
#define PIN_GPS_TX 43
#define PIN_TOUCH_INT 16   // the touch controller's interrupt line (schematic: ESP_TP_INT)
#define GPS_BAUD 38400

#define PIN_BATTERY 4      // battery voltage through a divider by 2

// Trackball: each direction is a line that pulses as the ball rolls; pressing it is the BOOT button
#define PIN_BALL_PRESS 0
#define PIN_BALL_UP    3
#define PIN_BALL_DOWN  15
#define PIN_BALL_LEFT  1
#define PIN_BALL_RIGHT 2

#define ADDR_KEYBOARD 0x55   // the keyboard has its own controller: reading 1 byte gives the typed character, 0 = none
