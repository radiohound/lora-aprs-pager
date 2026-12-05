// LoRa APRS, RECEIVE ONLY, on the pager's channel: 433.775 MHz, SF12, 125 kHz, CR 4/5, 8 symbol preamble, private sync word.
// This test has no transmit call. Packets are read with the pager's code (src/aprs.h).
#pragma once
#include "radio.h"
#include "../aprs.h"
#include "../geo.h"
#include "heard.h"

static HeardTable heard;
static int loraState = -1;                            // RadioLib's answer to the set-up, 0 = listening
static uint32_t loraPackets = 0, loraBadCrc = 0, loraUnread = 0, loraNews = 0;   // loraUnread: good packets this version cannot read; loraNews: counts changes
static char loraLast[160] = "";                       // the last packet as text
static volatile bool loraFlag = false;
static void IRAM_ATTR loraIsr() { loraFlag = true; }

static void loraBegin() {
  loraState = boardRadio.begin(433.775, 125.0, 12, 5, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, 10, 8, BOARD_TCXO_VOLTS);
  if (loraState != RADIOLIB_ERR_NONE) return;
  boardRadio.setCRC(2);
  boardRadio.setRxBoostedGainMode(true);
  boardRadio.setPacketReceivedAction(loraIsr);
  loraState = boardRadio.startReceive();
}
static void loraPoll() {
  if (loraState != RADIOLIB_ERR_NONE || !loraFlag) return;
  loraFlag = false;
  uint8_t f[256]; size_t len = boardRadio.getPacketLength(); if (len > sizeof f - 1) len = sizeof f - 1;
  int st = len ? boardRadio.readData(f, len) : RADIOLIB_ERR_RX_TIMEOUT;
  float rssi = boardRadio.getRSSI(), snr = boardRadio.getSNR();
  boardRadio.startReceive();
  if (st == RADIOLIB_ERR_CRC_MISMATCH) { loraBadCrc++; loraNews++; Serial.printf("rx bad CRC, rssi %.0f snr %.1f\n", rssi, snr); return; }
  if (st != RADIOLIB_ERR_NONE) return;
  loraPackets++; loraNews++; f[len] = 0;
  size_t head = (len >= 3 && f[0] == 0x3C && f[1] == 0xFF) ? 3 : 0;
  bool plain = head == 0 || f[2] == 0x01;             // 3C FF 01 = plain APRS text; other kinds (compressed) are not read by this test
  if (plain) { size_t n = 0; for (size_t i = head; i < len && n < sizeof loraLast - 1; i++) loraLast[n++] = (f[i] >= 32 && f[i] < 127) ? (char)f[i] : '.'; loraLast[n] = 0; }
  else snprintf(loraLast, sizeof loraLast, "(not plain APRS: starts %02X %02X %02X, %u bytes)", f[0], f[1], f[2], (unsigned)len);
  Serial.printf("rx rssi %.0f snr %.1f (%u bytes): %s\n", rssi, snr, (unsigned)len, loraLast);
  char call[10] = "", path[40], via[10] = ""; AprsPos pos;
  bool havePos = plain && aprsParse(f, len, pos);
  if (plain) {
    const char *t = (const char *)f + head; const char *gt = (const char *)memchr(t, '>', len - head);
    if (gt && gt > t && gt - t <= 9) { memcpy(call, t, gt - t); call[gt - t] = 0; }
    aprsPathInfo(t, len - head, path, sizeof path, via, sizeof via);
  }
  if (!call[0]) { loraUnread++; return; }
  double at[2] = {havePos ? pos.lat : 0, havePos ? pos.lon : 0};
  Heard &h = heard.add(havePos && pos.object ? pos.call : call, via, havePos ? at : nullptr, rssi, snr, millis());
  if (havePos) { h.table = pos.table; h.sym = pos.sym; }
}
static void loraText(char *b, size_t n) {
  if (loraState != RADIOLIB_ERR_NONE) snprintf(b, n, "radio: set-up FAILED (%d)", loraState);
  else if (!loraPackets && !loraBadCrc) snprintf(b, n, "radio: listening 433.775, nothing heard yet");
  else snprintf(b, n, "radio: %lu packets, %lu bad CRC, last %s", (unsigned long)loraPackets, (unsigned long)loraBadCrc, loraLast[0] == '(' ? "other" : "APRS");
}
