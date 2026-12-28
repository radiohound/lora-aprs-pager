// BLE TNC: KISS over Bluetooth LE (github.com/hessu/aprs-specs, BLE-KISS-API.md), so that a phone app such as aprs.fi sees what the T-Beam
// hears and can have packets sent. The same conversions, limits and pairing rules as the pager's (src/app/bletnc.h, ax25kiss.h, blelink.h),
// without its speech and sleep parts. Included once, from main.cpp, which provides S, menu, view and radioState.
#pragma once
#include <esp_mac.h>
#include <string>
#include <map>
#include <vector>
#include <list>
#include <memory>
#include <functional>
#include <algorithm>
#include <sstream>
#define private public                  // only for these includes: the library never frees a service and its destructor is private (bleStop)
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#undef private
#include "../blelink.h"
#include "../inbox.h"
#include "../bleversion.h"
#include "btrules.h"
#include "voice.h"

static const char *const BLE_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb", *const BLE_RX = "00000003-ba2a-46c9-ae49-01b0961f68bb",
                  *const BLE_TX = "00000002-ba2a-46c9-ae49-01b0961f68bb";
static BLEServer *bleSrv = nullptr; static BLEService *bleSvc = nullptr; static BLECharacteristic *bleRx = nullptr, *bleTxCh = nullptr;
static bool bleRunning = false;
static volatile bool bleSubscribed = false, blePairingNow = false; static volatile uint32_t blePass = 0; static volatile uint8_t blePairResult = 0;
static bl::ByteRing<2048> bleIn, bleOut;               // what the phone wrote (Bluetooth task -> loop), KISS bytes for it (loop -> notifications)
static ax::KissDecoder bleDec; static bl::PhoneQueue blePq; static bl::SendLimiter bleLim;
static uint32_t bleToPhone = 0, bleFromPhone = 0, bleSent = 0, bleRefused = 0, bleStopped = 0, bleConnPrev = 0;

struct BleRxCb : BLECharacteristicCallbacks {
  void onSubscribe(BLECharacteristic *, ble_gap_conn_desc *, uint16_t sub) override { bleSubscribed = (sub & 1) != 0; }
};
struct BleTxCb : BLECharacteristicCallbacks {          // only a link that was paired WITH the passkey is believed
  void onWrite(BLECharacteristic *c, ble_gap_conn_desc *desc) override {
    auto v = c->getValue();
    if (desc && desc->sec_state.encrypted && desc->sec_state.authenticated) bleIn.push((const uint8_t *)v.c_str(), v.length());
    else Serial.println("ble: a write from a link that is not paired was dropped");
  }
};
struct BleSecCb : BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t k) override { blePass = k; blePairingNow = true; }
  void onAuthenticationComplete(ble_gap_conn_desc *, int status) override {       // a known phone reconnects without a passkey: nothing to say
    Serial.printf("ble: pairing %s (%d)\n", status == 0 ? "worked" : "failed", status);
    if (blePairingNow) { blePairingNow = false; blePairResult = status == 0 ? 1 : 2; }
  }
};
static BleSecCb bleSecCb; static BLEServerCallbacks bleServerCb; static BleRxCb bleRxCb; static BleTxCb bleTxCb;

static void bleStart() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); char name[28]; snprintf(name, sizeof name, "LoRa APRS TBeam %02X%02X", mac[4], mac[5]);
  BLEDevice::init(name);
  BLESecurity::setAuthenticationMode(true, true, true);              // bonding, a passkey, secure connections
  BLESecurity::setCapability(ESP_IO_CAP_OUT);                        // the T-Beam shows the passkey, the phone types it
  BLESecurity::setPassKey(false, 0);                                 // a random one (the library's default is 123456),
  BLESecurity::regenPassKeyOnConnect(true);                          // new for every attempt
  BLEDevice::setSecurityCallbacks(&bleSecCb);
  bleSrv = BLEDevice::createServer(); bleSrv->setCallbacks(&bleServerCb);
  bleSvc = bleSrv->createService(BLE_SVC);
  bleRx = bleSvc->createCharacteristic(BLE_RX, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
  bleRx->setCallbacks(&bleRxCb);
  bleTxCh = bleSvc->createCharacteristic(BLE_TX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_WRITE_ENC);
  bleTxCh->setCallbacks(&bleTxCb);
  bleSvc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising(); adv->addServiceUUID(BLE_SVC); adv->setMinInterval(1600); adv->setMaxInterval(1600); adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  bleIn.clear(); bleOut.clear(); bleDec.reset(); blePq.clear(); bleSubscribed = blePairingNow = false; blePairResult = 0; blePass = 0; bleConnPrev = 0; bleRunning = true;
  Serial.printf("ble: on, advertising as %s\n", name);
}
static void bleStop() {
  voiceStop(S);
  if (!bleRunning) return;
  BLEDevice::stopAdvertising();                                      // hang up first: the library deletes the server before it stops the stack
  for (int w = 0; w < 40 && bleSrv->getConnectedCount() > 0; w++) { if (w % 10 == 0) bleSrv->disconnect(bleSrv->getConnId()); delay(50); }
  BLEDevice::deinit(false);                                          // true would free the controller for good: no Bluetooth again until a restart
  delete bleRx; delete bleTxCh; delete bleSvc; bleSvc = nullptr; bleTxCh = bleRx = nullptr; bleSrv = nullptr;
  bleRunning = bleSubscribed = false; bleStopped = millis(); view.btPhone = false;
  Serial.println("ble: off");
}
// A packet heard or sent, to the phone if the chosen mode wants it. f: the LoRa frame (3C FF 01 + text) or the text alone.
static ibx::Feed bleInbox;                 // the messages, shared with a phone that asks for them (inbox.h); msgs.h fills it
static void bleForward(const unsigned char *f, size_t n) {
  if (!bleRunning || !bleSubscribed || !bleSrv->getConnectedCount()) return;
  if (n >= 3 && f[0] == 0x3C && f[1] == 0xFF && f[2] == 0x01) { f += 3; n -= 3; }
  if (!btToPhone(menu.val[SET_BT], S.call, (const char *)f, n)) return;
  uint8_t a[300], k[640]; const size_t an = ax::tnc2ToAx25((const char *)f, n, a, sizeof a); if (!an) return;
  const size_t kn = ax::kissEncode(a, an, k, sizeof k); if (kn && bleOut.push(k, kn)) bleToPhone++;
}
// A settings frame from the phone ('G', 'P', 'B'): main.cpp has the settings.
static void phoneSettings(const uint8_t *p, size_t l);
// An answer to the phone: its letter and text.
static void bleTell(char what, const std::string &text) {
  if (!bleRunning || !bleSubscribed) return;
  std::string r = what + text; static uint8_t k[1500];
  const size_t kn = vm::frame((const uint8_t *)r.data(), r.size(), k, sizeof k);
  if (!kn || !bleOut.push(k, kn)) Serial.printf("ble: an answer of %u bytes did not fit\n", (unsigned)r.size());
}
// A command-6 frame from the phone: the voice modem (voicemodem.h) and the settings.
static void bleVoice(const uint8_t *p, size_t l) {
  if (l >= 1 && p[0] == 'Q') bleTell('Q', bleVersionText("tbeam", CAPS_TBEAM));
  else if (l >= 3 && p[0] == 'V') {
    vm::Why why = vm::OK;
    if (radioState != RADIOLIB_ERR_NONE) why = vm::NO_RADIO;
    else if (!strcmp(S.call, "N0CALL")) why = vm::NO_CALL;
    else if (S.bleTx == ax::TX_OFF) why = vm::TX_OFF;                  // "Phone may send: nothing" holds for voice too
    if (p[1] && why == vm::OK) { voiceAt = millis(); voicePower = p[2] <= 2 ? p[2] : 0; voiceStart(l >= 4 && p[3] == 8 ? 8 : vm::SF); }
    else voiceStop(S);
    uint8_t r[16] = {'S', (uint8_t)voiceOn, (uint8_t)why}, k[36];          // then this radio's call sign: the phone's must match
    const size_t cl = strnlen(S.call, 9); memcpy(r + 3, S.call, cl);
    const size_t kn = vm::frame(r, 3 + cl, k, sizeof k); if (kn) bleOut.push(k, kn);
  } else if (l >= 1 && (p[0] == 'G' || p[0] == 'P' || p[0] == 'B' || p[0] == 'L' || ibx::isCommand(p[0]))) {
    phoneSettings(p, l);
  } else if (l > 1 && p[0] == 'T' && voiceOn) {
    if (!voiceGate.allow(p + 1, l - 1, S.call, millis()) || !voiceQ.push(p + 1, l - 1)) voiceRefused++;
  }
}
// A packet heard on the voice channel, for the phone.
static void bleVoiceHeard(const uint8_t *d, size_t n, float rssi, float snr, bool damaged = false) {
  if (!bleRunning || !bleSubscribed || n > vm::MAX_PACKET) return;
  uint8_t r[vm::MAX_PACKET + 3], k[2 * sizeof r + 3];
  r[0] = damaged ? 'D' : 'R'; r[1] = (uint8_t)(int8_t)(rssi < -127 ? -127 : rssi > 0 ? 0 : rssi); r[2] = (uint8_t)(int8_t)(snr * 4); memcpy(r + 3, d, n);
  const size_t kn = vm::frame(r, n + 3, k, sizeof k); if (kn && bleOut.push(k, kn)) voiceHeard++;
}
// Every pass of the loop. Returns 1 when a passkey or a pairing result is to be shown, 2 when a packet of the phone's has just been sent
// (view.tx2 says to whom), else 0.
static int bleTick(bool blocked) {
  const bool want = menu.val[SET_BT] != BT_OFF && !blocked;
  if (want && !bleRunning && millis() - bleStopped > 3000) bleStart();
  else if (!want && bleRunning) bleStop();
  if (!bleRunning) return 0;
  int tell = 0;
  const uint32_t c = bleSrv->getConnectedCount();
  if (!c) bleInbox.stop();
  if (c != bleConnPrev) {
    Serial.printf("ble: a phone %s\n", c > bleConnPrev ? "connected" : "disconnected");
    if (c < bleConnPrev) { bleSubscribed = false; bleOut.clear(); bleDec.reset(); delay(50); BLEDevice::startAdvertising(); }
    bleConnPrev = c;
  }
  view.btPhone = c > 0;
  static uint32_t shown = 0;
  if (blePairingNow && blePass != shown) { shown = blePass; view.passkey = blePass; view.pairState = 1; tell = 1; }
  if (blePairResult) {
    view.pairState = blePairResult == 1 ? 2 : 3; tell = 1;
    if (blePairResult == 2 && c) bleSrv->disconnect(bleSrv->getConnId());        // an unpaired link would look connected and drop all it writes
    blePairResult = 0;
  }
  // what the phone wrote: KISS frames -> text -> the rules -> the queue for the radio
  uint8_t b[256]; size_t n;
  while ((n = bleIn.pop(b, sizeof b)) > 0) bleDec.feed(b, n, [](uint8_t cmd, const uint8_t *p, size_t l) {
    if ((cmd & 0x0F) == vm::KISS_CMD) { bleVoice(p, l); return; }
    if ((cmd & 0x0F) != 0) return;                                               // otherwise only data frames
    char t[400]; const size_t tn = ax::ax25ToTnc2(p, l, t, sizeof t); bleFromPhone++;
    const ax::Verdict v = tn ? ax::phoneMayTransmit((ax::PhoneTx)S.bleTx, S.call, t, tn) : ax::V_NOT_PACKET;
    if (v != ax::V_OK) { bleRefused++; Serial.printf("ble: refused: %s\n", ax::verdictText(v)); return; }
    bleInbox.fromApp(M, t, tn);
    if (!blePq.push(t, tn)) bleRefused++;
  });
  if (voiceOn && (!c || millis() - voiceAt > vm::KEEPALIVE_MS)) voiceStop(S);
  voiceSend(thermal);
  // one packet of the phone's on the air, when the channel and the limit (8 a minute) allow it
  const char *t; size_t tn;
  static uint32_t busyAt = 0; static int busy = 0;
  if (!voiceOn && blePq.peek(t, tn) && radioState == RADIOLIB_ERR_NONE && bleLim.allow(millis()) && (!busy || millis() - busyAt >= 3000)) {
    unsigned char f[270]; f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, t, tn);
    const int r = radioSendAprs(f, tn + 3, POWER_CHIP_DBM[thermalLevel(thermal, menu.val[SET_POWER])], 1);
    if (r == RADIO_BUSY && ++busy < 5) busyAt = millis();
    else {
      Serial.printf("ble: from the phone, %s: %.*s\n", r == 0 ? "sent" : "NOT sent", (int)tn, t);
      if (r == 0) {
        bleSent++; bleLim.note(millis()); tell = 2; view.tx2[0] = 0;
        const char *m = (const char *)memchr(t, ':', tn);                        // a message: say to whom
        if (m && tn - (m - t) > 11 && m[1] == ':') { int len = 9; while (len && m[1 + len] == ' ') len--; snprintf(view.tx2, sizeof view.tx2, "To %.*s", len, m + 2); }
      } else bleRefused++;
      blePq.pop(); busy = 0;
    }
  }
  if (bleOut.size() && bleSubscribed && c) {                                     // KISS bytes to the phone, a notification at a time
    const uint16_t mtu = bleSrv->getPeerMTU(bleSrv->getConnId()); const size_t chunk = mtu > 23 ? std::min<size_t>(mtu - 3, 180) : 20;
    for (int i = 0; i < 3 && bleOut.size(); i++) { uint8_t o[180]; const size_t m = bleOut.pop(o, chunk); bleRx->setValue(o, m); bleRx->notify(); }
  }
  return tell;
}
static void bleInfo() {
  Serial.printf("ble: mode %d, %s, phone %s, to phone %lu, from phone %lu, sent %lu, refused %lu, free memory %u B\n", menu.val[SET_BT], bleRunning ? "running" : "off",
                view.btPhone ? (bleSubscribed ? "listening" : "connected") : "none", (unsigned long)bleToPhone, (unsigned long)bleFromPhone, (unsigned long)bleSent,
                (unsigned long)bleRefused, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  Serial.printf("voice: %s, sent %lu, heard %lu, refused %lu\n", voiceOn ? "on" : "off", (unsigned long)voiceSent, (unsigned long)voiceHeard, (unsigned long)voiceRefused);
}
