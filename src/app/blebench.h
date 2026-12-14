// BLE TNC bench (measurement build env:blebench, never transmits): starts the KISS-over-BLE service (see docs in ~/Desktop/ble-design/design.md) so that the
// memory it takes, the current it costs (battery gauge: serial PQ) and a phone app (aprs.fi, nRF Connect) can be tried. Serial, one character each:
//   j = light sleep on / off,   h = hold 80 MHz while Bluetooth runs, or not (then the screen-off 40 MHz applies),   u = start / stop Bluetooth (starting turns the light sleep off: PL1 afterwards tries it with Bluetooth on),   i = what it is doing, heap, counters.
// While a phone is connected a test packet goes to it every 10 s as a KISS frame; what the phone writes is decoded and printed with the verdict the
// transmit rules would give (nothing is ever sent on the radio).
#pragma once
#include <esp_mac.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include "../ax25kiss.h"

static const char *const BB_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb", *const BB_RX = "00000003-ba2a-46c9-ae49-01b0961f68bb", *const BB_TX = "00000002-ba2a-46c9-ae49-01b0961f68bb";
static BLEServer *bbSrv = nullptr; static BLECharacteristic *bbRx = nullptr;
static uint32_t bbSent = 0, bbGot = 0, bbNotifyAt = 0, bbConnPrev = 0, bbOnAt = 0;
static ax::KissDecoder bbDec;
static volatile bool bbHave = false; static uint8_t bbBuf[512]; static volatile size_t bbLen = 0;      // what the phone wrote, handed from the BLE task to the main loop

static void bbHeap(const char *what) {
  Serial.printf("ble: %-16s free internal %6u B, largest block %6u B, free PSRAM %7u B\n", what, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}
struct BbWrite : BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    auto v = c->getValue(); const size_t n = v.length();
    if (!bbHave && n <= sizeof bbBuf) { memcpy(bbBuf, v.c_str(), n); bbLen = n; bbHave = true; }
  }
};
static void bbStart() {
  if (bbOn) return;
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); char name[16]; snprintf(name, sizeof name, SCREEN_NARROW ? "TDeck-%02X%02X" : "Pager-%02X%02X", mac[4], mac[5]);
  bbHeap("before init");
  BLEDevice::init(name); bbHeap("after init");
  bbSrv = BLEDevice::createServer();
  BLEService *svc = bbSrv->createService(BB_SVC);
  bbRx = svc->createCharacteristic(BB_RX, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
  BLECharacteristic *tx = svc->createCharacteristic(BB_TX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  tx->setCallbacks(new BbWrite());
  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising(); adv->addServiceUUID(BB_SVC); adv->setMinInterval(1600); adv->setMaxInterval(1600); adv->setScanResponse(true);   // every 1 s
  BLEDevice::startAdvertising(); bbOn = true; bbOnAt = millis(); bbConnPrev = 0; pwrSleep = false;
  bbHeap("advertising"); Serial.printf("ble: advertising as %s every 1 s; light sleep turned OFF (PL1 tries it)\n", name);
}
static void bbStop() {
  if (!bbOn) return;
  BLEDevice::deinit(false); bbOn = false;       // true would free the controller's memory for good: Bluetooth could not start again until a restart (crash found on the bench)
  bbSrv = nullptr; bbRx = nullptr; pwrSleep = true; bbHeap("after deinit"); Serial.println("ble: off; light sleep back on");
}
static void bbInfo() {
  Serial.printf("ble: %s, %u connected, sent %u frames, got %u, up %lu s, light sleep %s\n", bbOn ? "ON" : "off", bbOn ? (unsigned)bbSrv->getConnectedCount() : 0u, (unsigned)bbSent, (unsigned)bbGot,
                bbOn ? (unsigned long)((millis() - bbOnAt) / 1000) : 0UL, pwrSleep ? "on" : "off");
  bbHeap("now");
}
static void bbTick() {
  if (!bbOn) return;
  const uint32_t c = bbSrv->getConnectedCount();
  if (c != bbConnPrev) {
    Serial.printf("ble: %s (%u connected)\n", c > bbConnPrev ? "a phone connected" : "a phone disconnected", (unsigned)c); bbHeap("connection change");
    if (c < bbConnPrev) { delay(100); BLEDevice::startAdvertising(); }                      // advertise again after a disconnect
    bbConnPrev = c; bbNotifyAt = millis() + 3000;
  }
  if (bbHave) {                                                                              // what the phone wrote
    uint8_t b[512]; const size_t n = bbLen; memcpy(b, bbBuf, n); bbHave = false;
    bbDec.feed(b, n, [](uint8_t cmd, const uint8_t *p, size_t l) {
      if ((cmd & 0x0F) != 0) { Serial.printf("ble: ignored KISS command %02X (%u bytes)\n", cmd, (unsigned)l); return; }
      char t[400]; const size_t tn = ax::ax25ToTnc2(p, l, t, sizeof t); bbGot++;
      if (!tn) { Serial.printf("ble: a frame of %u bytes that is not an AX.25 UI frame\n", (unsigned)l); return; }
      const ax::Verdict v = ax::phoneMayTransmit(ax::TX_MESSAGES, S.call, t, tn);
      Serial.printf("ble: from the phone: %.*s -> %s%s\n", (int)tn, t, ax::verdictText(v), v == ax::V_OK ? " (would be sent; the bench never transmits)" : "");
    });
  }
  if (c && bbRx && (int32_t)(millis() - bbNotifyAt) >= 0) {                                  // a test packet to the phone every 10 s
    bbNotifyAt = millis() + 10000;
    char t[100]; int tn = snprintf(t, sizeof t, "%s>APZPGR,WIDE1-1:>BLE bench frame %u", S.call, (unsigned)bbSent + 1);
    uint8_t f[200], k[420]; const size_t fn = ax::tnc2ToAx25(t, tn, f, sizeof f), kn = fn ? ax::kissEncode(f, fn, k, sizeof k) : 0;
    for (size_t o = 0; o < kn; o += 20) { bbRx->setValue(k + o, std::min<size_t>(20, kn - o)); bbRx->notify(); delay(8); }
    bbSent++; Serial.printf("ble: sent frame %u (%u bytes as KISS)\n", (unsigned)bbSent, (unsigned)kn);
  }
}
