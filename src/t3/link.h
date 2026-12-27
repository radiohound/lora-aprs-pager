// Bluetooth LE (KISS, github.com/hessu/aprs-specs BLE-KISS-API.md) for the T3, with the pairing rules of the other radios: a random
// passkey shown on the screen, and nothing to or from a phone that has not typed it. It uses NimBLE (the library NimBLE-Arduino):
// the Bluetooth library built into the older ESP32's core takes far more memory. The framing is shared (ax25kiss.h, blelink.h).
// A phone gets what is heard, reads and changes the settings, and may have packets sent, within the other radios' rules (ax25kiss.h).
#pragma once
#include <esp_mac.h>
#include <esp_random.h>
#include <string>
#include <NimBLEDevice.h>
#include "../ax25kiss.h"
#include "../blelink.h"

static const char *const BLE_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb", *const BLE_NOTIFY = "00000003-ba2a-46c9-ae49-01b0961f68bb",
                  *const BLE_WRITE = "00000002-ba2a-46c9-ae49-01b0961f68bb";
static NimBLEServer *bleSrv = nullptr; static NimBLECharacteristic *bleOutCh = nullptr;
static volatile bool bleSecure = false; static volatile uint16_t bleConn = 0;
static bl::ByteRing<2048> bleIn, bleOut;
static ax::KissDecoder bleDec;
static volatile uint32_t blePass = 0; static volatile bool blePairing = false; static volatile int blePairResult = 0;
static uint32_t bleWas = 0;
static bl::PhoneQueue blePq; static bl::SendLimiter bleLim;      // the phone's packets waiting for the radio; 8 a minute
static char bleName[28];

static void phoneCommand(const uint8_t *p, size_t l);      // main.cpp: a KISS command 6 frame
static void phonePacket(const uint8_t *p, size_t l);       // main.cpp: a packet to send, AX.25

// Only a link that was paired WITH the passkey is believed, both ways.
static bool bleTrusted(NimBLEConnInfo &c) { return c.isEncrypted() && c.isAuthenticated(); }
struct BleWriteCb : NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &who) override {
    if (!bleTrusted(who)) return;
    bleSecure = true; const NimBLEAttValue v = c->getValue(); bleIn.push(v.data(), v.size());
  }
};
struct BleNotifyCb : NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic *, NimBLEConnInfo &who, uint16_t sub) override { (void)sub; if (bleTrusted(who)) bleSecure = true; }
};
struct BleServerCb : NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &who) override { bleConn = who.getConnHandle(); bleSecure = false; }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override { bleSecure = false; }
  uint32_t onPassKeyDisplay() override { blePass = esp_random() % 1000000; blePairing = true; return blePass; }     // new for every attempt
  void onAuthenticationComplete(NimBLEConnInfo &who) override {
    bleSecure = bleTrusted(who);
    if (blePairing) { blePairing = false; blePairResult = bleSecure ? 1 : 2; }
  }
};
static BleWriteCb bleWriteCb; static BleNotifyCb bleNotifyCb; static BleServerCb bleServerCb;

static void bleStart() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); snprintf(bleName, sizeof bleName, "LoRa APRS T3 %02X%02X", mac[4], mac[5]);
  NimBLEDevice::init(bleName);
  NimBLEDevice::setMTU(247);                                // speech does not fit through 20 bytes at a time
  NimBLEDevice::setSecurityAuth(true, true, true);          // bonding, a passkey, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);   // the T3 shows the passkey, the phone types it
  bleSrv = NimBLEDevice::createServer();
  bleSrv->setCallbacks(&bleServerCb, false);
  NimBLEService *svc = bleSrv->createService(BLE_SVC);
  bleOutCh = svc->createCharacteristic(BLE_NOTIFY, NIMBLE_PROPERTY::NOTIFY | NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN);
  bleOutCh->setCallbacks(&bleNotifyCb);
  NimBLECharacteristic *in = svc->createCharacteristic(BLE_WRITE,
      NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN);
  in->setCallbacks(&bleWriteCb);
  svc->start();
  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising(); adv->addServiceUUID(BLE_SVC); adv->enableScanResponse(true); adv->setName(bleName);
  const bool on = adv->start();
  Serial.printf("ble: %s as %s\n", on ? "advertising" : "ADVERTISING FAILED", bleName);
}
static bool blePhone() { return bleSrv && bleSrv->getConnectedCount() > 0; }
// Not "has subscribed": a paired phone that reconnects after the T3 restarts keeps its subscription and does not send it again, so no
// callback comes and every answer was thrown away. A notification to a phone that has not subscribed is simply ignored by it.
static bool bleListening() { return blePhone() && bleSecure; }
static void bleHangUp() { if (blePhone()) bleSrv->disconnect(bleConn); }
// A packet heard, to the phone. f: the LoRa frame (3C FF 01 + text) or the text alone.
static void bleForward(const uint8_t *f, size_t n) {
  if (!bleListening()) return;
  if (n >= 3 && f[0] == 0x3C && f[1] == 0xFF && f[2] == 0x01) { f += 3; n -= 3; }
  static uint8_t a[300], k[640]; const size_t an = ax::tnc2ToAx25((const char *)f, n, a, sizeof a); if (!an) return;
  const size_t kn = ax::kissEncode(a, an, k, sizeof k); if (kn) bleOut.push(k, kn);
}
// An answer to the phone: its letter and text, as KISS command 6.
static void bleTell(char what, const std::string &text) {
  if (!bleListening()) return;
  const std::string r = what + text; static uint8_t k[1500];
  const size_t kn = ax::kissEncode((const uint8_t *)r.data(), r.size(), k, sizeof k);
  if (kn) { k[1] = 0x06; bleOut.push(k, kn); }
}
static void bleTick() {
  const uint32_t c = bleSrv->getConnectedCount();
  if (c != bleWas) {
    Serial.printf("ble: a phone %s\n", c > bleWas ? "connected" : "disconnected");
    if (c < bleWas) { bleOut.clear(); bleIn.clear(); bleDec.reset(); blePq.clear(); blePairing = false; delay(50); NimBLEDevice::startAdvertising(); }
    bleWas = c;
  }
  uint8_t b[256]; size_t n;
  while ((n = bleIn.pop(b, sizeof b)) > 0) bleDec.feed(b, n, [](uint8_t cmd, const uint8_t *p, size_t l) {
    if ((cmd & 0x0F) == 0x06 && l) phoneCommand(p, l);
    else if ((cmd & 0x0F) == 0 && l) phonePacket(p, l);
  });
  if (bleOut.size() && bleListening()) {                   // a notification at a time
    const uint16_t mtu = bleSrv->getPeerMTU(bleConn); const size_t chunk = mtu > 23 ? (mtu - 3 < 180 ? mtu - 3 : 180) : 20;
    for (int i = 0; i < 3 && bleOut.size(); i++) { uint8_t o[180]; const size_t m = bleOut.pop(o, chunk); bleOutCh->setValue(o, m); bleOutCh->notify(bleConn); delay(8); }
  }
}
