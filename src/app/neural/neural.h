// EXPERIMENT: neural voice (2400 bit/s) heard by the voice monitor, decoded by the NeuralVoice library (the neural-voice-codec repo).
// The codec is not copied here: change it there. This folder holds only what is the radio's: packets, what was lost, the speaker.
#pragma once
#include "neural_voice_esp32.h"
static void speakerOn() {
  if (spkI2cLock) xSemaphoreTake(spkI2cLock, portMAX_DELAY);
  spkVolume = volumeRegister(S.volume);   // the radio's own volume setting
  if (!spkBegin(xp)) Serial.println("neural: the speaker did not start");
  if (spkI2cLock) xSemaphoreGive(spkI2cLock);
}
static void speakerOff() {
  delay(150);
  if (spkI2cLock) xSemaphoreTake(spkI2cLock, portMAX_DELAY);
  spkEnd(xp, true);
  if (spkI2cLock) xSemaphoreGive(spkI2cLock);
}
#include "rx.h"
static TaskHandle_t nrxTask = nullptr; static bool nrxReady = false;
static void nrxRun(void *) { for (;;) { if (nrx::active) nrx::run(); else vTaskDelay(pdMS_TO_TICKS(5)); } }
static void nrxStart() {
  static bool set = false; if (!set) set = nrx::setup();
  nrx::stop = false; nrx::active = false;
  nrxReady = set && nrx::startDecoder() && xTaskCreatePinnedToCore(nrxRun, "nrx", 4608, nullptr, 2, &nrxTask, 0) == pdPASS;
  Serial.printf("neural: %s, free internal %u, largest %u\n", nrxReady ? "ready" : "COULD NOT START", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
}
static void nrxStop() {
  nrx::stop = true; for (int i = 0; i < 1000 && nrx::active; i++) delay(5);
  if (nrxTask) vTaskDelete(nrxTask); nrxTask = nullptr; nrx::dec.end(); nrxReady = false;
  Serial.printf("neural: stopped, free internal %u\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
}
static bool nrxBusy() { return nrx::active; }
static void nrxSignal(float rssi, float snr) {
  if (!nrx::sigN || rssi < nrx::rssiMin) nrx::rssiMin = rssi;
  nrx::sigN++; nrx::rssiSum += rssi; nrx::snrSum += snr;
}
// Called by the session loop (the radio's task): the screen's receiving state, and the report once the sender has finished.
static void nrxPoll() {
  static bool was = false;
  if (nrx::active != was) {
    was = nrx::active; vsMode_(was ? 2 : 0);
    // While a transmission comes in, reading the radio goes ahead of the decoder's task on this core (priority 2): the radio holds one
    // packet only, and a wait of more than one packet's time loses it.
    vTaskPrioritySet(nullptr, was ? 4 : 1);
  }
  if (!nrx::reportDue || (nrx::active && !nrx::ended)) return;
  nrx::reportDue = false;
  if (vsMonitor) {                                    // the monitor's "last heard": shown now that nothing is on the air
    if (nrx::nGot > 0 && strcmp(nrx::who, "?")) { vsHeardAdd(nrx::who, "", false, nrx::ec ? "neural EC" : "neural"); vsUi.dataVer++; }
    return;
  }
  const int total = min(nrx::totalPackets >= 0 ? (int)nrx::totalPackets : nrx::maxSeq + 1, (int)vl::MAX_PACKETS);
  if (total <= 0) return;
  int got = 0; for (int i = 0; i < total; i++) got += nrx::heardPkt[i];
  const int n = nrx::sigN ? nrx::sigN : 1;
  uint8_t r[64]; const int m = vl::packResult(r, vsMode, got, total, nrx::rssiSum / n, nrx::rssiMin, nrx::snrSum / n, nrx::heardPkt, vsMe);
  delay(80); vsR->setOutputPower(10); vs.sendBlocking(r, m); vsR->setOutputPower(vsDbm); vsFlag = false; vsR->startReceive();
}
#include "tx.h"
// true: the packet was neural voice and has been taken.
static bool nrxPacket(const uint8_t *p, int n, bool crcGood) {
  if (!nrxReady || n < 3) return false;
  const bool ecLength = n == vf::PACKET_BYTES || n == vf::PACKET_BYTES + 1;
  const int kind = p[0] >> 4, mode = p[0] & 15;
  const bool plain = kind >= 1 && kind <= 3 && (mode == 5 || (mode == 6 && kind != 2)) && !(kind == 2 && n < 51);
  if (!plain && !ecLength) return false;
  return nrx::packet(p, n, crcGood);
}
