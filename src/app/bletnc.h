// BLE TNC (KISS over Bluetooth LE) for the pager: a phone app (aprs.fi, PocketPacket...) sees every packet the pager hears and can have packets transmitted.
// Included by app.cpp after txFrame(). The standard: github.com/hessu/aprs-specs BLE-KISS-API.md; the conversions and rules are in ax25kiss.h, when it runs
// and the buffers in blelink.h (both tested on a PC). Design and measurements: docs/ble-tnc.md.
// One switch, On or Off. Built on our own SDK settings (PM, tickless idle, Bluetooth modem sleep) the pager sleeps with the phone link up whenever it runs
// on battery and the screen is dark (automatic light sleep, about 14 mA); lit or on USB it stays awake. With the stock Bluetooth libraries (no PM) it
// cannot sleep while Bluetooth runs: 56 mA.
#pragma once
#include "../psbss.h"
#include <esp_mac.h>
#include <string>
#include <map>
#include <vector>
#include <list>
#include <memory>
#include <functional>
#include <algorithm>
#include <sstream>
#include <Arduino.h>
#define private public                                       // only for these includes: the library never frees a service and its destructor is private (see bleStop)
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#undef private
#include "../ax25kiss.h"
#include "../blelink.h"
#include "../blesettings.h"
#include "../bleversion.h"
#include "../tbeam/voicemodem.h"

static const char *const BLE_SVC = "00000001-ba2a-46c9-ae49-01b0961f68bb", *const BLE_RX = "00000003-ba2a-46c9-ae49-01b0961f68bb", *const BLE_TX = "00000002-ba2a-46c9-ae49-01b0961f68bb";
static BLEServer *bleSrv = nullptr; static BLECharacteristic *bleRx = nullptr;
static bool bleRunning = false, bleSending = false;                    // bleSending: a packet from the phone is on the air (it is not echoed back to the phone)
static volatile bool bleSubscribed = false; static volatile uint32_t blePass = 0; static volatile uint32_t blePassAt = 0;
typedef bl::ByteRing<2048> BleRing; static BleRing *bleInP, *bleOutP; static PsClaim bleRingClaim([] { bleInP = psNew<BleRing>(); bleOutP = psNew<BleRing>(); });
#define bleIn (*bleInP)
#define bleOut (*bleOutP)   // what the phone wrote (Bluetooth task -> loop), KISS bytes for the phone (loop -> notifications)
static ax::KissDecoder bleDec; static bl::PhoneQueue *blePqP; static PsClaim blePqClaim([] { blePqP = psNew<bl::PhoneQueue>(); });
#define blePq (*blePqP)
static bl::SendLimiter bleLim;
static uint32_t bleToPhone = 0, bleFromPhone = 0, bleSent = 0, bleRefused = 0, bleLastStop = 0, bleAwakeAt = 0, bleConnPrev = 0;
static ax::Verdict bleLastVerdict = ax::V_OK;
// Voice from the phone (phonevoice.h).
static bool blePhoneCalls = false;     // the connected app answers voice calls itself ('H'); forgotten when it goes
static bool blePhoneReads = false;     // the connected app reads new messages aloud itself ('U'); forgotten when it goes
static bool pvOn = false, pvWant = false, pvRetune = false; static int pvSf = vm::SF; static uint32_t pvAt = 0, pvBlockUntil = 0, pvHeard = 0, pvSent = 0, pvRefused = 0;
static vm::Gate pvGate; static vm::Queue *pvQP; static PsClaim pvQClaim([] { pvQP = psNew<vm::Queue>(); });
#define pvQ (*pvQP)
static bool bleOn() { return bleRunning; }
static bool bleConnected() { return bleRunning && bleSrv && bleSrv->getConnectedCount() > 0; }

static BLEService *bleSvc = nullptr; static BLECharacteristic *bleTxCh = nullptr;      // kept so bleStop() can free them: the library never does
struct BleServerCb : BLEServerCallbacks {};
struct BleRxCb : BLECharacteristicCallbacks {
  void onSubscribe(BLECharacteristic *, ble_gap_conn_desc *, uint16_t sub) override { bleSubscribed = (sub & 1) != 0; }
};
struct BleTxCb : BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c, ble_gap_conn_desc *desc) override {                                // a write from the phone: only a link that was paired WITH the passkey (authenticated) is believed
    auto v = c->getValue();
    const bool ok = desc && desc->sec_state.encrypted && desc->sec_state.authenticated;
    Serial.printf("ble: write of %u bytes from the phone: link encrypted %d, authenticated %d, bonded %d: %s\n", (unsigned)v.length(), desc ? desc->sec_state.encrypted : -1, desc ? desc->sec_state.authenticated : -1, desc ? desc->sec_state.bonded : -1, ok ? "taken" : "DROPPED");
    if (ok) bleIn.push((const uint8_t *)v.c_str(), v.length());
  }
};
static volatile bool bleGentleDue = false; static volatile uint32_t bleGentleAt = 0;                   // the low power link interval is asked for once the phone is paired (or after 20 s without a pairing)
static volatile bool blePairing = false; static volatile uint8_t blePairResult = 0;                 // a pairing is under way (a passkey was shown); its result: 1 worked, 2 failed
struct BleSecCb : BLESecurityCallbacks {
  void onPassKeyNotify(uint32_t k) override { blePass = k; blePassAt = millis() | 1; blePairing = true; }    // the passkey the phone asks for: shown on the screen
  void onAuthenticationComplete(ble_gap_conn_desc *, int status) override {                           // a phone that is already paired reconnects silently: only a pairing that showed a passkey says how it ended
    Serial.printf("ble: pairing %s (status %d)%s\n", status == 0 ? "worked" : "failed", status, blePairing ? "" : ", no passkey was asked: a known phone");
    if (status == 0) bleGentleAt = millis() + 1500;                                                   // encrypted: the slow link can come now
    if (blePairing) { blePairing = false; blePairResult = status == 0 ? 1 : 2; }
  }
};
static BleSecCb bleSecCb; static BleServerCb bleServerCb; static BleRxCb bleRxCb; static BleTxCb bleTxCb;

static bool bleStart() {
  if (bleRunning) return true;
  const size_t big = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  if (big < 60000) { Serial.printf("ble: not started: largest free block %u B, free internal %u B\n", (unsigned)big, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL)); bleLastStop = millis() | 1; return false; }
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA); char name[28]; snprintf(name, sizeof name, SCREEN_NARROW ? "LoRa APRS TDeck %02X%02X" : "LoRa APRS Pager %02X%02X", mac[4], mac[5]);
  BLEDevice::init(name);
  BLESecurity::setAuthenticationMode(true, true, true);                                              // bonding, MITM (a passkey), secure connections
  BLESecurity::setCapability(ESP_IO_CAP_OUT);                                                        // the pager shows a passkey, the phone types it
  BLESecurity::setPassKey(false, 0);                                                                 // a RANDOM 6 digit passkey (the library's default is the fixed 123456)
  BLESecurity::regenPassKeyOnConnect(true);                                                          // a new one for every pairing attempt
  BLEDevice::setSecurityCallbacks(&bleSecCb);
  bleSrv = BLEDevice::createServer(); bleSrv->setCallbacks(&bleServerCb);
  BLEService *svc = bleSvc = bleSrv->createService(BLE_SVC);
  bleRx = svc->createCharacteristic(BLE_RX, BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
  bleRx->setCallbacks(&bleRxCb);
  BLECharacteristic *tx = svc->createCharacteristic(BLE_TX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_WRITE_ENC);   // writing needs an encrypted link; BleTxCb then drops a write from a link that was not paired with the passkey (authenticated)
  bleTxCh = tx; tx->setCallbacks(&bleTxCb);
  svc->start();
  BLEAdvertising *adv = BLEDevice::getAdvertising(); adv->addServiceUUID(BLE_SVC); adv->setMinInterval(1600); adv->setMaxInterval(1600); adv->setScanResponse(true);   // every 1 s
  BLEDevice::startAdvertising();
  bleIn.clear(); bleOut.clear(); bleDec.reset(); blePq.clear(); bleSubscribed = false; bleConnPrev = 0; bleRunning = true;
  Serial.printf("ble: on, advertising as %s (free internal %u B, largest block %u B)\n", name, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
  return true;
}
static void bleStop() {
  blePhoneCalls = false; blePhoneReads = false; blePairing = false; blePairResult = 0; bleGentleDue = false;
  if (!bleRunning) return;
  // The library deletes the server BEFORE it stops the stack, so a phone still connected would deliver its disconnect to a deleted server (heap corruption): hang up and wait first.
  BLEDevice::stopAdvertising();
  for (int w = 0; w < 40 && bleSrv && bleSrv->getConnectedCount() > 0; w++) { if (w % 10 == 0) bleSrv->disconnect(bleSrv->getConnId()); delay(50); }
  BLEDevice::deinit(false);                                  // true would free the controller's memory for good: Bluetooth could not start again until a restart
  delete bleRx; delete bleTxCh; delete bleSvc; bleSvc = nullptr; bleTxCh = nullptr;      // the library deletes the server but not its service and characteristics (1.6 KB lost on every restart)
  bleRunning = false; bleSrv = nullptr; bleRx = nullptr; bleSubscribed = false; bleLastStop = millis() | 1;
  Serial.printf("ble: off (free internal %u B, largest block %u B)\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}

// A packet the pager heard or sent: as KISS to the phone, if one is connected and listening. `f` is the LoRa frame (3C FF 01 + text) or plain text.
static void bleForwardFrame(const unsigned char *f, size_t n) {
  if (!bleRunning || !bleSubscribed || bleSending || !bleConnected()) return;
  if (n >= 3 && f[0] == 0x3C && f[1] == 0xFF && f[2] == 0x01) { f += 3; n -= 3; }
  uint8_t a[300], k[640]; const size_t an = ax::tnc2ToAx25((const char *)f, n, a, sizeof a); if (!an) return;
  const size_t kn = ax::kissEncode(a, an, k, sizeof k); if (!kn || !bleOut.push(k, kn)) return;
  bleToPhone++;
}

static uint32_t bleBurstAt = 0, bleNotN = 0, bleNotUs = 0, bleNotMax = 0, bleNotBytes = 0;
// serial Y: speed test, 20 packets to the phone at once; prints bytes per second and how long each notify call takes (needs a phone that is listening)
static void bleSpeedTest() {
  if (!bleRunning || !bleSubscribed) { Serial.println("ble: speed test needs a connected phone that is listening"); return; }
  bleNotN = bleNotUs = bleNotMax = bleNotBytes = 0; bleBurstAt = millis() | 1;
  for (int i = 0; i < 20; i++) { char t[100]; const int n = snprintf(t, sizeof t, "%s>APZPGR,WIDE1-1:>speed test frame %02d 0123456789012345678901234567890123456789", S.call, i); bleForwardFrame((const unsigned char *)t, n); }
}

#ifdef CONFIG_PM_ENABLE
#include "esp_pm.h"
// Phone connected + battery: automatic light sleep (esp_pm, 80 MHz while sleeping). Screen lit: a CPU_FREQ_MAX lock keeps 240 MHz and no sleep, as before.
// Anything else (USB power, phone gone, Bluetooth stopped): back to a fixed speed and the app's own naps. Only the Bluetooth part of the app may use it.
static esp_pm_lock_handle_t bleAsLock = nullptr, bleGpsLock = nullptr; static bool bleGpsHeld = false, bleAsHeld = false, bleAsBatt = false; static uint32_t bleAsCheck = 0;
static bool blePmSet(int maxMhz, int minMhz, bool sleep) { esp_pm_config_t c = {}; c.max_freq_mhz = maxMhz; c.min_freq_mhz = minMhz; c.light_sleep_enable = sleep; return esp_pm_configure(&c) == ESP_OK; }
#ifndef BOARD_TDECK
// The dial in the dark: its lines are armed as level wake pins on the opposite of their present level, so a turn wakes the chip (an edge interrupt cannot).
// The handler switches itself off at once (a level interrupt would fire without end) and the loop wakes the screen and arms the lines again.
static volatile bool bleKnobFlag = false; static bool bleKnobArmed = false;
static void IRAM_ATTR bleKnobWakeIsr() { bleKnobFlag = true; gpio_intr_disable((gpio_num_t)PIN_ROT_A); gpio_intr_disable((gpio_num_t)PIN_ROT_B); }
static void bleKnobArm() {
  detachInterrupt(PIN_ROT_A); detachInterrupt(PIN_ROT_B);
  attachInterrupt(PIN_ROT_A, bleKnobWakeIsr, digitalRead(PIN_ROT_A) ? ONLOW_WE : ONHIGH_WE);
  attachInterrupt(PIN_ROT_B, bleKnobWakeIsr, digitalRead(PIN_ROT_B) ? ONLOW_WE : ONHIGH_WE);
  esp_sleep_enable_gpio_wakeup(); bleKnobArmed = true;
}
static void bleKnobDisarm() {
  detachInterrupt(PIN_ROT_A); detachInterrupt(PIN_ROT_B);
  kLast = (digitalRead(PIN_ROT_A) << 1) | digitalRead(PIN_ROT_B); kAcc = 0; knobSteps = 0;
  attachInterrupt(PIN_ROT_A, knobIsr, CHANGE); attachInterrupt(PIN_ROT_B, knobIsr, CHANGE); bleKnobArmed = false;
}
#endif
#ifdef BOARD_TDECK
static bool bleOnBattery() { return !tdBat.usb && tdBat.mv > 0; }        // the T-Deck tells USB from the battery voltage (board_chips.h)
#else
static bool bleOnBattery() { return boardMayLightSleep(); }              // the pager: the charger chip says whether power is on VBUS
#endif
static void bleSleepTick() {
  if (millis() - bleAsCheck > 2000) { bleAsCheck = millis(); bleAsBatt = bleOnBattery(); }
  const bool want = bleConnected() && bleAsBatt && !demoMode && !setupMode && !pvOn;
  if (want && !bleAutoSleep) {
    if (!bleAsLock && esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "ui", &bleAsLock) != ESP_OK) return;
    if (!bleGpsLock && esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "gps", &bleGpsLock) != ESP_OK) return;
    if (!blePmSet(240, 80, true)) return;
    bleAutoSleep = true; bleAsHeld = false; Serial.println("ble: automatic light sleep ON (phone connected, battery)");
  } else if (!want && bleAutoSleep) {
    if (bleAsHeld) { esp_pm_lock_release(bleAsLock); bleAsHeld = false; }
    if (bleGpsHeld) { esp_pm_lock_release(bleGpsLock); bleGpsHeld = false; }
    blePmSet(240, 240, false); bleAutoSleep = false; Serial.println("ble: automatic light sleep off");
  }
  if (bleAutoSleep) {
    const bool lit = screenState != 2;
    if (lit && !bleAsHeld) { esp_pm_lock_acquire(bleAsLock); bleAsHeld = true; }
    else if (!lit && bleAsHeld) { esp_pm_lock_release(bleAsLock); bleAsHeld = false; }
  }
  if (bleAutoSleep) {                                          // the GPS talking while the chip sleeps loses characters (no fix in the dark): no sleep while it is awake
    if (!gpsSleeping && !bleGpsHeld) { esp_pm_lock_acquire(bleGpsLock); bleGpsHeld = true; }
    else if (gpsSleeping && bleGpsHeld) { esp_pm_lock_release(bleGpsLock); bleGpsHeld = false; }
  }
#ifndef BOARD_TDECK
  if (bleAutoSleep && screenState == 2) { if (bleKnobFlag) { bleKnobFlag = false; screenTouch(); bleKnobDisarm(); } else bleKnobArm(); }
  else if (bleKnobArmed) { bleKnobFlag = false; bleKnobDisarm(); }
#endif
}
#else
static void bleSleepTick() {}
#endif

// Settings over Bluetooth (blesettings.h). An answer to the phone: its letter and text.
static void bleTell(char what, const std::string &text) {
  if (!bleRunning || !bleSubscribed) return;
  const std::string r = what + text; static uint8_t (&k)[1500] = *psArray<uint8_t[1500]>();
  const size_t kn = ax::kissEncode((const uint8_t *)r.data(), r.size(), k, sizeof k); if (kn) k[1] = BLE_SETTINGS_CMD;
  if (!kn || !bleOut.push(k, kn)) Serial.printf("ble: an answer of %u bytes did not fit\n", (unsigned)r.size());
}
static void pvCommand(const uint8_t *p, size_t l);
static void bleSettingsFrame(const uint8_t *p, size_t l) {
  if (l >= 1 && (p[0] == 'V' || p[0] == 'T')) { pvCommand(p, l); return; }
  if (l >= 2 && p[0] == 'H') { blePhoneCalls = p[1] != 0; Serial.printf("ble: the phone %s voice calls\n", blePhoneCalls ? "answers" : "does not answer"); return; }
  if (l >= 2 && p[0] == 'U') { blePhoneReads = p[1] != 0; Serial.printf("ble: the phone %s messages aloud\n", blePhoneReads ? "reads" : "does not read"); return; }
  if (l >= 1 && p[0] == 'Q') { bleTell('Q', bleVersionText(SCREEN_NARROW ? "tdeck" : "pager", CAPS_PAGER)); return; }
  if (l >= 1 && ibx::isCommand(p[0])) {
    M.setCall(S.call);
    const std::string r = ibx::command(M, bleInbox, p, l, millis(), epochNow(), S.bleTx != ax::TX_OFF);
    if (p[0] == 'N') bleTell('N', r);
    if (p[0] != 'I') { dirty = true; ui.dirty = true; }
    return;
  }
  if (l >= 1 && p[0] == 'L') {                                             // the battery, for the phone's top line: "82", "82+" charging
    if (batPct >= 0) bleTell('L', std::to_string(batPct) + (batCharging ? "+" : ""));
    return;
  }
  if (l >= 1 && p[0] == 'B') {                                             // "send your beacon", with this radio's call sign and position
    static uint32_t asked = 0; static bool ever = false;
    if (S.bleTx == ax::TX_OFF) bleTell('M', "Not sent: Apps may transmit is Nothing");
    else if (ever && millis() - asked < 10000) bleTell('M', "Not sent: wait 10 seconds between beacons");
    else if (pvOn || vcOnVoice || vcCall.state() != vc::IDLE || setupMode) bleTell('M', "Not sent: the radio is busy");
    else {
      asked = millis(); ever = true;
      if (sendBeacon(false)) bleTell('M', "Beacon sent");
      else bleTell('M', !strcmp(S.call, "N0CALL") ? "Not sent: the radio has no call sign" : !gps.fix.valid ? "Not sent: the radio has no GPS fix yet" : "Not sent: see the radio's screen");
      dirty = true;
    }
    return;
  }
  if (l < 1 || (p[0] != 'G' && p[0] != 'P')) return;
  if (p[0] == 'P') {
    PagerSettings n; std::string err;
    if (!bleSettingsApply(std::string((const char *)p + 1, l - 1), S, n, err)) { bleTell('E', err); Serial.printf("ble: settings refused: %s\n", err.c_str()); return; }
    useSettings(n); dirty = true; ui.dirty = true; if (pvOn) pvRetune = true;      // saving put the radio back on APRS
    Serial.println("ble: settings saved from the phone");
    if (screenState != 2) say("Settings saved from the phone");
  }
  bleTell('C', bleSettingsText(S));
}

// At power-on and from the menu.
static bl::Window bleWindow;
static void bleApplyStart() {
  S.bleMode = S.bleStart ? (int)bl::ON : (int)bl::OFF;                  // also with no call sign, so a phone can set it; nothing transmits without one
  if (S.bleMode && S.bleStart == bl::AT_START) bleWindow.begin(millis()); else bleWindow.stop();
}
static void bleBoot() { bleApplyStart(); }
static void bleChoose(int start) {
  S.bleStart = start;
  Preferences p; p.begin("pgr-aprs", false); p.putString("blest", String(start)); p.end();
  bleLastStop = 0; bleApplyStart();
  if (!S.bleMode && bleRunning) bleStop();
  Serial.printf("ble: at start: %s, now %s\n", bl::startName(start), bl::modeName(S.bleMode));
}

// Called every pass of the main loop.
static void bleTick() {
  static bool lowLatched = false;                              // low battery stops Bluetooth at 10 % or less and lets it start again only above 15 % (or on charge): a gauge wobbling around 10 % must not cycle it
  if (batPct >= 0 && batPct <= 10 && !batCharging) lowLatched = true; else if (batPct < 0 || batPct > 15 || batCharging) lowLatched = false;
  const bool blocked = demoMode || setupMode || (vcOnVoice && !pvOn) || vcCall.state() != vc::IDLE || lowLatched;
  if (S.bleMode == bl::ON && bleWindow.expired(millis(), bleConnected())) { S.bleMode = bl::OFF; Serial.println("ble: no phone: off until it is chosen again or the next start"); }
  const bool want = bl::wanted(S.bleMode, blocked);
  if (want && !bleRunning && (!bleLastStop || millis() - bleLastStop > 3000)) bleStart();
  else if (!want && bleRunning) {
    Serial.printf("ble: stopping: %s%s%s%s%s (battery %d%%%s)\n", demoMode ? "demo mode " : "", setupMode ? "setup " : "", vcOnVoice ? "voice " : "", vcCall.state() != vc::IDLE ? "voice call " : "", S.bleMode == bl::OFF ? "switched off" : "", batPct, batCharging ? ", charging" : "");
    bleStop();
  }
  if (!bleRunning) { bleSleepTick(); return; }
  const uint32_t c = bleSrv->getConnectedCount();
  if (c != bleConnPrev) {
    Serial.printf("ble: a phone %s\n", c > bleConnPrev ? "connected" : "disconnected"); plog('C', (int)c, bleAutoSleep ? 1 : 0);      // in the event log (PW): when the link came and went, and whether it was in automatic sleep
    if (c > bleConnPrev) { bleGentleDue = true; bleGentleAt = millis() + 20000; }                  // the gentle link comes later (below): a passkey pairing needs about 20 quick rounds, and on a slow link it took 27 s of the 30 s the Bluetooth standard allows
    else { bleSubscribed = false; blePhoneCalls = false; blePhoneReads = false; bleOut.clear(); bleDec.reset(); delay(50); BLEDevice::startAdvertising(); }
    bleConnPrev = c; dirty = true;
  }
  if (bleGentleDue && (int32_t)(millis() - bleGentleAt) >= 0 && !blePairing && c) {                     // no pairing under way: ask for a gentle link: 200 ms interval, 2 skippable events, 6 s timeout (messages are not urgent)
    bleSrv->requestConnParams(bleSrv->getConnId(), 160, 160, 2, 600); bleGentleDue = false; Serial.println("ble: link set to the gentle (low power) interval");
  }
  static std::string pairSay;                                                                           // what the pager says aloud about the pairing (PicoTTS, whatever the message sound setting is: the pairing is something you started)
  if (blePassAt) {                                                                                      // the passkey, big, until the phone answers (30 s), and spoken digit by digit
    blePassAt = 0; screenTouch(); pairBox(1, blePass);
    char d[8]; snprintf(d, sizeof d, "%06lu", (unsigned long)blePass); pairSay = "Pair the phone. Passkey";
    for (int i = 0; i < 6; i++) { pairSay += i ? ", " : " "; pairSay += d[i]; }
  }
  if (blePairResult) { const uint8_t r = blePairResult; blePairResult = 0; screenTouch(); pairBox(r == 1 ? 2 : 3, 0); pairSay = r == 1 ? "Phone paired." : "Pairing failed. Try again.";
    if (r == 2 && bleSrv && bleSrv->getConnectedCount()) { bleSrv->disconnect(bleSrv->getConnId()); Serial.println("ble: pairing failed: hung up on the phone (a link that is not paired would look connected in the app and drop everything it writes)"); } }
  if (SCREEN_NARROW) pairSay.clear();                                                                  // the T-Deck does not speak the pairing: with a phone connected the speech took its internal memory down from 70 KB to 43 KB (Bluetooth needs 60 KB to start again); the boxes still show
  if (!pairSay.empty() && !speechOn && !msgSoundDue) { speakDue = speakText(pairSay); msgSoundDue = SOUND_SAY; pairSay.clear(); }   // waits while something is still being said      // shown big, for 30 s
  // what the phone wrote: KISS frames -> text -> the rules -> the queue for the radio
  uint8_t b[256]; size_t n;
  // the messages the phone has not been told of, one at a time
  if (!bleSrv->getConnectedCount()) bleInbox.stop();
  static uint32_t toldAt = 0; std::string told;
  if (millis() - toldAt >= 30 && bleInbox.next(M, told)) {
    toldAt = millis();
    const std::string r = "I" + told; static uint8_t k[300];
    const size_t kn = ax::kissEncode((const uint8_t *)r.data(), r.size(), k, sizeof k); if (kn) k[1] = BLE_SETTINGS_CMD;
    if (kn && bleOut.push(k, kn)) bleInbox.told();
  }
  while ((n = bleIn.pop(b, sizeof b)) > 0) {
    bleDec.feed(b, n, [](uint8_t cmd, const uint8_t *p, size_t l) {
      if ((cmd & 0x0F) == BLE_SETTINGS_CMD) { bleSettingsFrame(p, l); return; }
      if ((cmd & 0x0F) != 0) return;                                                               // not a data frame (TNC settings and the like): ignored, as the standard says
      char t[400]; const size_t tn = ax::ax25ToTnc2(p, l, t, sizeof t); bleFromPhone++;
      const ax::Verdict v = tn ? ax::phoneMayTransmit((ax::PhoneTx)S.bleTx, S.call, t, tn) : ax::V_NOT_PACKET;
      if (v != ax::V_OK) { bleRefused++; bleLastVerdict = v; Serial.printf("ble: refused: %s\n", ax::verdictText(v)); return; }
      bleInbox.fromApp(M, t, tn);
      if (!blePq.push(t, tn)) { bleRefused++; bleLastVerdict = ax::V_TOO_LONG; }
    });
  }
  // one packet from the phone on the air, when the radio, the channel and the limit allow it
  const char *t; size_t tn;
  static uint32_t busyUntil = 0; static uint8_t busyTries = 0;                                      // a busy channel: try again no sooner than every 3 s, give up after 5 tries; the rest of this pass (the phone's packets, the sleep) still runs
  if (blePq.peek(t, tn) && radioOk && !demoMode && !vcOnVoice && vcCall.state() == vc::IDLE && txBack.allowed(millis()) && bleLim.allow(millis()) && (int32_t)(millis() - busyUntil) >= 0) {
    unsigned char f[270]; f[0] = 0x3C; f[1] = 0xFF; f[2] = 0x01; memcpy(f + 3, t, tn);
    bleSending = true; const int r = txFrame(f, tn + 3); bleSending = false;
    if (r == 1) {                                                                                  // channel busy
      if (++busyTries >= 5) { Serial.printf("ble: from the phone, channel busy 5 times: dropped: %.*s\n", (int)tn, t); bleRefused++; blePq.pop(); busyTries = 0; }
      else busyUntil = millis() + 3000;
    } else {
      busyTries = 0;
      Serial.printf("ble: from the phone, %s: %.*s\n", r == 0 ? "sent" : "FAILED", (int)tn, t);
      if (r == 0) { bleSent++; bleLim.note(millis()); txCount++; if (screenState != 2) say("Sent for the phone"); }
      blePq.pop();
    }
  }
  // KISS bytes to the phone, in pieces that fit one notification
  if (bleOut.size() && bleSubscribed && bleConnected()) {
    uint16_t mtu = bleSrv->getPeerMTU(bleSrv->getConnId()); const size_t chunk = mtu > 23 ? std::min<size_t>(mtu - 3, 180) : 20;
    for (int i = 0; i < 3 && bleOut.size(); i++) { uint8_t o[180]; const size_t m = bleOut.pop(o, chunk); const uint32_t t0 = micros(); bleRx->setValue(o, m); bleRx->notify(); const uint32_t dt = micros() - t0; bleNotN++; bleNotUs += dt; if (dt > bleNotMax) bleNotMax = dt; bleNotBytes += m; }
    if (bleBurstAt && !bleOut.size()) { Serial.printf("ble: speed test: %u bytes in %lu ms = %.0f B/s; notify calls %lu, mean %lu us, max %lu us, MTU %u\n", (unsigned)bleNotBytes, (unsigned long)(millis() - bleBurstAt), bleNotBytes * 1000.0f / std::max<uint32_t>(1, millis() - bleBurstAt), (unsigned long)bleNotN, (unsigned long)(bleNotUs / std::max<uint32_t>(1, bleNotN)), (unsigned long)bleNotMax, (unsigned)mtu); bleBurstAt = 0; }
  }
  bleSleepTick();
}
static void bleSetMode(int m) { S.bleMode = m; bleLastStop = 0; if (!m && bleRunning) bleStop(); Serial.printf("ble: mode %s\n", bl::modeName(m)); }
static void bleInfo() {
  Serial.printf("ble: mode %s, %s, %u connected, %s, to phone %u, from phone %u, sent %u, refused %u (%s), in ring dropped %u, free internal %u B, largest block %u B\n", bl::modeName(S.bleMode), bleRunning ? "running" : "not running",
                bleRunning ? (unsigned)bleSrv->getConnectedCount() : 0u, bleSubscribed ? "phone listening" : "no listener", (unsigned)bleToPhone, (unsigned)bleFromPhone, (unsigned)bleSent, (unsigned)bleRefused,
                ax::verdictText(bleLastVerdict), (unsigned)bleIn.dropped(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
// serial q: as if the phone had written a message from my call sign (and then one position packet) in KISS: runs the decoder, the rules and the radio step without a phone app
static void bleInjectTest() {
  const char *kinds[2] = {":TESTCALL :phone test message{1", "!3700.00N/12100.00W-phone test position"};
  for (int k = 0; k < 2; k++) {
    char t[120]; const int n = snprintf(t, sizeof t, "%s>APZPGR,WIDE1-1:%s", S.call, kinds[k]);
    uint8_t a[300], kiss[640]; const size_t an = ax::tnc2ToAx25(t, n, a, sizeof a); const size_t kn = an ? ax::kissEncode(a, an, kiss, sizeof kiss) : 0;
    if (!kn || !bleIn.push(kiss, kn)) { Serial.println("ble: inject: could not build the test frame"); return; }
    Serial.printf("ble: inject %d: %s\n", k + 1, t);
  }
}
static void bleTestFrame() { char t[80]; const int n = snprintf(t, sizeof t, "%s>APZPGR,WIDE1-1:>BLE test frame %u", S.call, (unsigned)bleToPhone + 1); bleForwardFrame((const unsigned char *)t, n); Serial.println("ble: test frame queued"); }

// test: stop and start Bluetooth n times and print the memory each time (is anything lost on every round?)
static void bleCycleTest(int n) {
  if (!S.bleMode) bleSetMode(bl::ON);
  for (int i = 0; i < n; i++) { bleStop(); delay(300); bleStart(); delay(300); }
  Serial.println("ble: cycle test done");
}

// test: which step of the start-up keeps memory after the stop? stage 0 = init only ... 4 = server, service, characteristics, advertising
static void bleLeakStages() {
  if (bleRunning) bleStop(); delay(300);
  for (int stage = 0; stage <= 4; stage++) {
    uint32_t before = 0;
    for (int i = 0; i < 4; i++) {
      BLEDevice::init("leak");
      if (stage >= 1) { BLESecurity::setAuthenticationMode(true, true, true); BLESecurity::setCapability(ESP_IO_CAP_OUT); BLEDevice::setSecurityCallbacks(&bleSecCb); }
      BLEServer *sv = nullptr; BLEService *sc = nullptr;
      if (stage >= 2) sv = BLEDevice::createServer();
      if (stage >= 3) { sc = sv->createService(BLE_SVC); sc->createCharacteristic(BLE_RX, BLECharacteristic::PROPERTY_NOTIFY); sc->createCharacteristic(BLE_TX, BLECharacteristic::PROPERTY_WRITE); sc->start(); }
      if (stage >= 4) { BLEAdvertising *a = BLEDevice::getAdvertising(); a->addServiceUUID(BLE_SVC); BLEDevice::startAdvertising(); }
      delay(200);
      BLEDevice::deinit(false); delay(200);
      const uint32_t f = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
      if (i == 0) before = f; else if (i == 3) Serial.printf("ble: stage %d: lost %d B per round\n", stage, (int)((before - f) / 3));
    }
  }
  Serial.println("ble: leak stages done");
}
