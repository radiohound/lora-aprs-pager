// Voice from a phone over the Bluetooth link (the pager and T-Deck): the phone does microphone, codec and speaker; this moves voice
// packets between Bluetooth and the voice channel. The same protocol and rules as the T-Beam's (../tbeam/voicemodem.h, tested in
// test/host/test_tbeam_voice.cpp). Like the monitor, it takes over the main loop until it ends, so that nothing slow (a map redraw)
// stands between two packets. APRS is paused meanwhile. Included by app.cpp after bletnc.h.
#pragma once

static void pvTell(bool on, uint8_t why) {                              // 'S' on why, then this radio's call sign
  if (!bleRunning || !bleSubscribed) return;
  uint8_t r[16] = {'S', (uint8_t)on, why}, k[40];
  const size_t cl = strnlen(S.call, 9); memcpy(r + 3, S.call, cl);
  const size_t kn = vm::frame(r, 3 + cl, k, sizeof k); if (kn) bleOut.push(k, kn);
}

// 'V' on power sf, or 'T' packet, from the phone. The power step is the T-Beam's: here the radio's own "Voice power" setting is used.
static void pvCommand(const uint8_t *p, size_t l) {
  if (l >= 3 && p[0] == 'V') {
    vm::Why why = vm::OK;
    if (!radioOk || demoMode || setupMode || vmMonOn || vcCall.state() != vc::IDLE) why = vm::NO_RADIO;
    else if (!strcmp(S.call, "N0CALL")) why = vm::NO_CALL;
    else if (S.bleTx == ax::TX_OFF) why = vm::TX_OFF;                   // "Phone may send: nothing" holds for voice too
    else if ((int32_t)(millis() - pvBlockUntil) < 0) why = (vm::Why)4;             // 4: ended with Backspace on the radio
    if (p[1] && why == vm::OK) { pvAt = millis(); pvSf = l >= 4 && p[3] == 8 ? 8 : vm::SF; pvWant = true; }
    else pvWant = false;
    pvTell(pvWant, why);
  } else if (l > 1 && p[0] == 'T' && pvOn) {
    if (!pvGate.allow(p + 1, l - 1, S.call, millis()) || !pvQ.push(p + 1, l - 1)) pvRefused++;
  }
}

static bool pvRadio(int sf) {
  vc::Params p; p.mhz = S.voiceKHz / 1000.0f; p.sf = sf; p.rate = S.voiceRate;
  if (!voiceRadioOn(p)) return false;
  vsFlag = false;
  return true;
}

static void pvDraw() {
  const uint16_t BG = TFT_BLACK, GREY = tft.color565(150, 155, 165), CY = tft.color565(80, 210, 230);
  char t[48];
  tft.fillScreen(BG); tft.setTextDatum(lgfx::top_left);
  tft.setFont(&fonts::Font4); tft.setTextColor(CY, BG); tft.drawString("Phone voice", 12, 10);
  tft.setTextColor(TFT_WHITE, BG); snprintf(t, sizeof t, "%.3f MHz  SF%d", S.voiceKHz / 1000.0f, pvSf); tft.drawString(t, 12, 52);
  tft.setFont(&fonts::Font2); tft.setTextColor(GREY, BG);
  tft.drawString("The phone talks and listens. APRS is paused.", 12, 94);
  tft.drawString("Backspace ends it.", 12, SCREEN_H - 24);
}
static void pvDrawCounts() {
  const uint16_t BG = TFT_BLACK; char t[48];
  snprintf(t, sizeof t, "Heard %u   sent %u", (unsigned)pvHeard, (unsigned)pvSent);
  tft.fillRect(0, 122, SCREEN_W, 20, BG); tft.setFont(&fonts::Font2); tft.setTextDatum(lgfx::top_left); tft.setTextColor(tft.color565(50, 190, 90), BG); tft.drawString(t, 12, 122);
}

static void pvRun() {
  int sf = pvSf;
  screenTouch();
  vsKeys = VmKeys(); vsBackSeen = false; vsEndReq = false;
  if (!pvRadio(sf)) { Serial.println("voice: phone: the radio would not switch"); voiceRadioOff(); pvWant = false; pvTell(false, vm::NO_RADIO); return; }
  vcOnVoice = true; pvOn = true; pvGate = vm::Gate(); pvQ.clear(); pvHeard = pvSent = pvRefused = 0; pvRetune = false;
  vmKeysStart();
  const int cpuWas = (int)getCpuFrequencyMhz(); cpuSet(240);
  if (bleConnected()) bleSrv->requestConnParams(bleSrv->getConnId(), 24, 40, 0, 400);       // 30 to 50 ms: speech cannot wait for the slow link
  pvDraw(); pvDrawCounts();
  Serial.printf("voice: phone voice on, %.3f MHz SF%d\n", S.voiceKHz / 1000.0f, sf);
  uint32_t drawAt = millis(), lastRx = 0, lastTx = 0, gpsHold = 0;
  while (pvWant && bleConnected() && millis() - pvAt <= vm::KEEPALIVE_MS && !vsEndReq) {
    esp_task_wdt_reset();
    bleTick();                                                            // the phone's frames in, ours out
    if (!bleRunning) break;
    if (pvSf != sf || pvRetune) { sf = pvSf; pvRetune = false; if (!pvRadio(sf)) break; pvDraw(); pvDrawCounts(); }
    if (vsFlag) {                                                         // a packet is in
      vsFlag = false;
      uint8_t r[vm::MAX_PACKET + 3], k[2 * sizeof r + 3];
      const size_t n = radio->getPacketLength();
      if (n > 0 && n <= vm::MAX_PACKET) {
        const int st = radio->readData(r + 3, n);
        const bool damaged = st == RADIOLIB_ERR_CRC_MISMATCH && (n == vm::EC_BYTES || n == vm::EC_BYTES + 1);
        if ((st == RADIOLIB_ERR_NONE || damaged) && bleSubscribed) {
          const float rssi = radio->getRSSI(), snr = radio->getSNR();
          r[0] = damaged ? 'D' : 'R'; r[1] = (uint8_t)(int8_t)(rssi < -127 ? -127 : rssi > 0 ? 0 : rssi); r[2] = (uint8_t)(int8_t)(snr * 4);
          const size_t kn = vm::frame(r, n + 3, k, sizeof k); if (kn && bleOut.push(k, kn)) pvHeard++;
          lastRx = millis();
        }
      }
      radio->startReceive();
    }
    uint8_t p[vm::MAX_PACKET]; size_t n;
    if (pvQ.pop(p, n)) {                                                  // one packet of the phone's, without listening first: push-to-talk
      const uint32_t s0 = millis();
      const int st = radioSend(p, n);
      { static uint32_t was = 0; Serial.printf("voice: phone: packet %u bytes, %lu ms after the one before, sending took %lu ms, %u more waiting\n", (unsigned)n, (unsigned long)(s0 - was), (unsigned long)(millis() - s0), (unsigned)pvQ.count()); was = s0; }
      vsFlag = false; radio->startReceive();
      if (st == RADIOLIB_ERR_NONE) pvSent++; else Serial.printf("voice: phone: send error %d\n", st);
      gpsHold = millis() + 1500; lastTx = millis();
    }
    if ((int32_t)(millis() - gpsHold) < 0) { while (Serial1.available()) Serial1.read(); }        // what the GPS says while the radio sends is spoiled
    else gpsRead();
    vsPollKeys();
    if (millis() - drawAt >= 1000 && !pvQ.count() && (!lastRx || millis() - lastRx > 1500) && (!lastTx || millis() - lastTx > 1500)) { drawAt = millis(); pvDrawCounts(); }
    delay(2);
  }
  const bool fromKeys = vsEndReq;
  vmKeysStop(); cpuSet(cpuWas < 80 ? 80 : cpuWas);
  pvOn = false; pvWant = false; pvQ.clear(); vcOnVoice = false; voiceRadioOff(); vsEndReq = false;
  if (bleConnected()) bleSrv->requestConnParams(bleSrv->getConnId(), 160, 160, 2, 600);    // the low power link again
  pvTell(false, vm::OK);
  if (fromKeys) pvBlockUntil = millis() + 30000;                          // the app asks again every few seconds: stay off after Backspace
  tft.setFont(&lgfx::fonts::Font0); tft.setTextSize(1); tft.setTextDatum(lgfx::top_left);
  dirty = true;
  Serial.printf("voice: phone voice off, sent %u, heard %u, refused %u\n", (unsigned)pvSent, (unsigned)pvHeard, (unsigned)pvRefused);
}
