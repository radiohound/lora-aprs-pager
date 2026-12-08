// The pager's wiring as the application uses it: what has to be powered at start-up, the SPI bus the SD card shares with the radio, and
// switching the SD card, the GPS and the backlight.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <RadioLib.h>
#include <soc/gpio_struct.h>
#include <soc/gpio_sig_map.h>
#include "pins.h"
#include "xl9555.h"

// ---- The SD card shares the SPI bus with the radio. With the card's power off and its chip-select (CS) not driven high, the radio stops working
// (shown by serial command PX: floating, pulled up or low all fail; high works). Driving CS high all the time costs about 14 mA (it leaks into
// the unpowered card), so it is driven only while the radio is being talked to, and floats the rest of the time.
static bool sdUnpowered = false;
// The pause after driving CS high matters: with none the radio failed. In the PX test 0, 20 and 100 us failed; 500 us, 2 ms and 10 ms passed
// every check and reset (one pager, indoors). 2 ms leaves a margin.
static const uint32_t SD_SETTLE_US = 2000;
static uint32_t sdSettleUs = SD_SETTLE_US;           // PX tries other values and puts this one back
static bool sdParkLines = false;                    // test only (PX): also hold SCK and MOSI low between radio exchanges
static uint32_t busSaved[2];                        // their pin routing, put back before each exchange
static void busPark(bool park) {
  const int pins[2] = {PIN_SCK, PIN_MOSI};
  for (int i = 0; i < 2; i++) {
    if (park) { busSaved[i] = GPIO.func_out_sel_cfg[pins[i]].val; ::pinMode(pins[i], OUTPUT); ::digitalWrite(pins[i], LOW); GPIO.func_out_sel_cfg[pins[i]].func_sel = SIG_GPIO_OUT_IDX; }
    else GPIO.func_out_sel_cfg[pins[i]].val = busSaved[i];
  }
}
class RadioBusHal : public ArduinoHal {
public:
  explicit RadioBusHal(SPIClass &spi) : ArduinoHal(spi) {}
  void spiBeginTransaction() override { if (sdParkLines) busPark(false); if (sdUnpowered) { ::pinMode(PIN_SD_CS, OUTPUT); ::digitalWrite(PIN_SD_CS, HIGH); if (sdSettleUs) delayMicroseconds(sdSettleUs); } ArduinoHal::spiBeginTransaction(); }
  void spiEndTransaction() override { ArduinoHal::spiEndTransaction(); if (sdUnpowered) ::pinMode(PIN_SD_CS, INPUT); if (sdParkLines) busPark(true); }
};

// ---- Radio
static const float BOARD_TCXO_VOLTS = 3.0f;
static SX1262 *boardNewRadio() { return new SX1262(new Module(new RadioBusHal(SPI), PIN_LORA_CS, PIN_LORA_IRQ, PIN_LORA_RST, PIN_LORA_BUSY)); }
static void boardRadioReset() { digitalWrite(PIN_LORA_RST, LOW); delay(10); digitalWrite(PIN_LORA_RST, HIGH); delay(50); }
static void boardRadioAfterBegin(SX1262 &radio) { radio.setDio2AsRfSwitch(true); radio.setCurrentLimit(140.0); }

// ---- Start-up: power the parts through the I/O expander, set every chip-select idle, start the SPI bus. Call after Wire.begin().
// false: the expander did not answer.
static bool boardPowerOn(XL9555 &xp) {
  bool xpOk = xp.begin(ADDR_XL9555);
  if (xpOk) {
    const uint8_t on[] = {XP_LORA_EN, XP_GPS_EN, XP_GPS_RST, XP_KB_EN, XP_KB_RST, XP_SD_EN};   // header rail (XP_GPIO_EN) stays off: nothing uses it
    for (uint8_t p : on) { xp.output(p, HIGH); delay(2); }
    xp.input(XP_SD_PULLEN);
  }
  for (uint8_t p : {PIN_LORA_CS, PIN_LORA_RST, PIN_SD_CS, PIN_NFC_CS}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);
  return xpOk;
}

// ---- SD card
static bool boardSdMount() { return SD.begin(PIN_SD_CS, SPI, 20000000, "/sd", 8) || SD.begin(PIN_SD_CS, SPI, 4000000, "/sd", 8); }
static void boardSdSelectIdle() { pinMode(PIN_SD_CS, OUTPUT); digitalWrite(PIN_SD_CS, HIGH); }
static void boardSdPowerOn(XL9555 &xp) { sdUnpowered = false; xp.output(XP_SD_EN, HIGH); boardSdSelectIdle(); delay(10); }   // mount afterwards
static void boardSdPowerOff(XL9555 &xp) { xp.output(XP_SD_EN, LOW); pinMode(PIN_SD_CS, INPUT); sdUnpowered = true; }       // unmount first

// ---- GPS supply. With the supply off its lines must not be driven (u-blox hardware backup mode): all three are released.
// Close the serial port before cutting the power, and open it again only after restoring it.
static void boardGpsPowerCut(XL9555 &xp) {
  pinMode(PIN_GPS_RX, INPUT); pinMode(PIN_GPS_TX, INPUT); pinMode(PIN_GPS_PPS, INPUT);
  xp.input(XP_GPS_RST);                       // released, NOT driven low: a low pulse on RESET_N resets the receiver (and may drop its saved data)
  xp.output(XP_GPS_EN, LOW);
}
static void boardGpsPowerRestore(XL9555 &xp) { xp.output(XP_GPS_EN, HIGH); delay(5); xp.output(XP_GPS_RST, HIGH); delay(5); }   // reset goes straight to high, once powered

// ---- Backlight: its PWM channel is set up again after light sleep (it can stop there)
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void boardBacklightReattach() { ledcAttachChannel(PIN_DISP_BL, 12000, 8, 7); }   // Arduino-ESP32 3.x: pin, frequency, resolution, channel (to be checked on the pager: does the backlight survive light sleep?)
#else
static void boardBacklightReattach() { ledcSetup(7, 12000, 8); ledcAttachPin(PIN_DISP_BL, 7); }
#endif
