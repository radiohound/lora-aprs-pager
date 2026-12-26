// Wi-Fi and the APRS-IS connection. The connection runs in its own task: a slow name lookup or server must not keep the radio
// waiting. Wi-Fi shares the antenna with Bluetooth, so its power saving stays on (the ESP32 requires it).
#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include "gate.h"

struct IsOut { uint32_t at; char line[300]; };
struct IsIn { char line[400]; };
static QueueHandle_t isOutQ = nullptr, isInQ = nullptr;
static SemaphoreHandle_t isLock = nullptr;
static char isServer[64], isCall[10];                     // guarded by isLock
static volatile bool isWanted = false, isAgain = false, isUp = false, isVerified = false;
static volatile uint32_t isSent = 0;

static void isTask(void *) {
  static WiFiClient c; static char in[400]; static size_t n = 0; static IsOut o;
  uint32_t heardAt = 0, waitUntil = 0, wait = 5000;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (!isWanted || isAgain || WiFi.status() != WL_CONNECTED) {
      if (c.connected()) c.stop();
      isUp = false; isVerified = false; if (isAgain) { isAgain = false; wait = 5000; waitUntil = 0; }
      xQueueReset(isOutQ); continue;
    }
    if (!c.connected()) {
      isUp = false; isVerified = false;
      if ((int32_t)(millis() - waitUntil) < 0) continue;
      char server[64], call[10]; xSemaphoreTake(isLock, portMAX_DELAY); strcpy(server, isServer); strcpy(call, isCall); xSemaphoreGive(isLock);
      waitUntil = millis() + wait; wait = wait < 150000 ? wait * 2 : 300000;
      if (!c.connect(server, 14580, 8000)) { Serial.printf("igate: can't reach %s\n", server); continue; }
      c.printf("user %s pass %d vers K6ATVT3 0.5\r\n", call, gate::passcode(call));
      heardAt = millis(); n = 0; xQueueReset(isOutQ);
    }
    while (c.available()) {
      const char ch = (char)c.read(); heardAt = millis();
      if (ch != '\n') { if (ch != '\r' && n < sizeof in - 1) in[n++] = ch; continue; }
      in[n] = 0; n = 0;
      if (!strncmp(in, "# logresp", 9)) { isUp = true; wait = 5000; isVerified = strstr(in, " verified") != nullptr; Serial.printf("igate: %s\n", in); }
      else if (in[0] && in[0] != '#') { IsIn m; strcpy(m.line, in); xQueueSend(isInQ, &m, 0); }
    }
    if (millis() - heardAt > 120000) { Serial.println("igate: nothing from the server for 2 minutes"); c.stop(); continue; }
    while (isUp && xQueueReceive(isOutQ, &o, 0) == pdTRUE)
      if (millis() - o.at <= 5000) { c.print(o.line); c.print("\r\n"); isSent = isSent + 1; }     // a late copy makes a moving station jump back
  }
}
static void isStart() {
  isOutQ = xQueueCreate(6, sizeof(IsOut)); isInQ = xQueueCreate(3, sizeof(IsIn)); isLock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(isTask, "aprsis", 4096, nullptr, 1, nullptr, 0);
}
static void isUse(bool wanted, const char *server, const char *call) {
  xSemaphoreTake(isLock, portMAX_DELAY);
  const bool changed = strcmp(server, isServer) || strcmp(call, isCall);
  snprintf(isServer, sizeof isServer, "%s", server); snprintf(isCall, sizeof isCall, "%s", call);
  xSemaphoreGive(isLock);
  if (changed) isAgain = true;
  isWanted = wanted;
}
static void isSend(const std::string &line) {
  if (!isUp || line.size() >= sizeof(IsOut::line)) return;                                // nothing is kept for later
  static IsOut o; o.at = millis(); strcpy(o.line, line.c_str()); xQueueSend(isOutQ, &o, 0);
}
