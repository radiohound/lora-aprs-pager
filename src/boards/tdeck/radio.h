// The T-Deck's SX1262 radio: wiring and the settings the CA2RXU firmware uses on this board.
#pragma once
#include <RadioLib.h>
#include "pins.h"

static const float BOARD_TCXO_VOLTS = 1.6f;      // RadioLib's default, which the other firmware leaves in place
static SX1262 boardRadio = new Module(PIN_LORA_CS, PIN_LORA_IRQ, PIN_LORA_RST, PIN_LORA_BUSY);   // on the SPI bus boardPowerOn() starts
