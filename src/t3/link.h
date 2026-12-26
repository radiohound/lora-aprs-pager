// Bluetooth LE (KISS, github.com/hessu/aprs-specs BLE-KISS-API.md) for the T3, with the pairing rules of the other radios: a random
// passkey shown on the screen, and nothing to or from a phone that has not typed it. The ESP32 of this board has the Bluedroid
// library, not the NimBLE one of the S3 radios, so this is its own file; the framing is shared (ax25kiss.h, blelink.h).
// A phone gets what is heard, reads and changes the settings, and may have packets sent, within the other radios' rules (ax25kiss.h).
#pragma once
#include <esp_mac.h>
#include <string>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLESecurity.h>
#include <BLE2902.h>
#include "../ax25kiss.h"
#include "../blelink.h"

static const char *const BLE_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb", *const BLE_NOTIFY = "00000003-ba2a-46c9-ae49-01b0961f68bb",
                  *const BLE_WRITE = "00000002-ba2a-46c9-ae49-01b0961f68bb";
static BLEServer *bleSrv = nullptr; static BLECharacteristic *bleOutCh = nullptr; static BLE2902 *bleCccd = nullptr;
static bl::ByteRing<2048> bleIn, bleOut;
static ax::KissDecoder bleDec;
static volatile uint32_t blePass = 0; static volatile bool blePairing = false; static volatile int blePairResult = 0;
static uint32_t bleWas = 0;
static bl::PhoneQueue blePq; static bl::SendLimiter bleLim;      // the phone's packets waiting for the radio; 8 a minute
static char bleName[28];

static void phoneCommand(const uint8_t *p, size_t l);      // main.cpp: a KISS command 6 frame
static void phonePacket(const uint8_t *p, size_t l);       // main.cpp: a packet to send, AX.25

struct BleWriteCb : BLECharacteristicCallbacks {           // the permission below lets only a paired link get here
  void onWrite(BLECharacteristic *c) override { auto v = c->getValue(); bleIn.push((const uint8_t *)v.c_str(), v.length()); }
};
struct BlePairCb : BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t k) override { blePass = k; blePairing = true; }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t r) override { if (blePairing) { blePairing = false; blePairResult = r.success ? 1 : 2; } }
};
static BleWriteCb bleWriteCb; static BlePairCb blePairCb;

static void bleStart() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); snprintf(bleName, sizeof bleName, "LoRa APRS T3 %02X%02X", mac[4], mac[5]);
  BLEDevice::init(bleName);
  BLEDevice::setMTU(247);                                   // speech does not fit through 20 bytes at a time
  BLESecurity::setAuthenticationMode(true, true, true);
  BLESecurity::setCapability(ESP_IO_CAP_OUT);
  BLESecurity::setPassKey(false, 0);
  BLESecurity::regenPassKeyOnConnect(true);
  BLEDevice::setSecurityCallbacks(&blePairCb);
  bleSrv = BLEDevice::createServer();
  BLEService *svc = bleSrv->createService(BLE_SVC);
  bleOutCh = svc->createCharacteristic(BLE_NOTIFY, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
  bleOutCh->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
  bleCccd = new BLE2902(); bleCccd->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM | ESP_GATT_PERM_WRITE_ENC_MITM);
  bleOutCh->addDescriptor(bleCccd);
  BLECharacteristic *in = svc->createCharacteristic(BLE_WRITE, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  in->setAccessPermissions(ESP_GATT_PERM_WRITE_ENC_MITM);
  in->setCallbacks(&bleWriteCb);
  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising(); adv->addServiceUUID(BLE_SVC); adv->setScanResponse(true);
  BLEDevice::startAdvertising();
  Serial.printf("ble: advertising as %s\n", bleName);
}
static bool blePhone() { return bleSrv && bleSrv->getConnectedCount() > 0; }
static bool bleListening() { return blePhone() && bleCccd->getNotifications(); }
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
    if (c < bleWas) { bleOut.clear(); bleIn.clear(); bleDec.reset(); blePq.clear(); blePairing = false; bleCccd->setNotifications(false); delay(50); BLEDevice::startAdvertising(); }
    bleWas = c;
  }
  uint8_t b[256]; size_t n;
  while ((n = bleIn.pop(b, sizeof b)) > 0) bleDec.feed(b, n, [](uint8_t cmd, const uint8_t *p, size_t l) {
    if ((cmd & 0x0F) == 0x06 && l) phoneCommand(p, l);
    else if ((cmd & 0x0F) == 0 && l) phonePacket(p, l);
  });
  if (bleOut.size() && bleListening()) {                   // a notification at a time
    const uint16_t mtu = bleSrv->getPeerMTU(bleSrv->getConnId()); const size_t chunk = mtu > 23 ? (mtu - 3 < 180 ? mtu - 3 : 180) : 20;
    for (int i = 0; i < 3 && bleOut.size(); i++) { uint8_t o[180]; const size_t m = bleOut.pop(o, chunk); bleOutCh->setValue(o, m); bleOutCh->notify(); delay(8); }
  }
}
