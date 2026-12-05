/* ===== THIS VERSION IS UNENCRYPTED ===== */
// XIAO ESP32-C3 + SHT31-D (temp/humidity) + BH1750 (light) + test button -> plain UDP (no broker)
//
// Same wake/sleep/threshold behaviour as main_mqtt.cpp, but sends JSON datagrams to UDP_HOST:UDP_PORT:
//   {"node":"xiao-thl","event":"data","seq":4,"data":{"temp_c":21.4,...}}
//   {"node":"xiao-thl","event":"alert","seq":5,"data":{"metric":"temp_c","state":"high",...}}
// UDP is fire-and-forget, so each datagram is sent REPEATS times with the same seq;
// the listener should ignore repeats of a seq it has already seen.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "secrets.h"
#include "config.h"
#include "node_core.h"

constexpr uint8_t REPEATS = 3;

WiFiUDP udp;
RTC_DATA_ATTR uint32_t packetSeq = 0;   // keeps counting across deep sleep

void sendPacket(const char* event, const char* json) {
  IPAddress target;
  if (!target.fromString(UDP_HOST)) {
    WiFi.hostByName(UDP_HOST, target);
  }

  char packet[256];
  int length = snprintf(packet, sizeof(packet),
                        "{\"node\":\"%s\",\"event\":\"%s\",\"seq\":%lu,\"data\":%s}",
                        NODE_ID, event, (unsigned long)packetSeq, json);

  for (uint8_t i = 0; i < REPEATS; i++) {
    udp.beginPacket(target, UDP_PORT);
    udp.write(reinterpret_cast<const uint8_t*>(packet), length);
    udp.endPacket();
    delay(20);
  }
  Serial.printf("-> udp %s\n", packet);
  packetSeq++;
}

void runCycle(WakeReason reason) {
  Serial.printf("\n--- wake #%lu (%s) ---\n", (unsigned long)wakeCount(), wakeReasonText(reason));

  Reading reading = takeReading();
  printReading(reading);

  AlertEvent alerts[METRIC_COUNT];
  int alertCount = checkThresholds(reading, alerts, METRIC_COUNT);
  bool sendReport = (reason != WakeReason::Timer) || reportDue();

  if (!sendReport && alertCount == 0) {
    Serial.println("Nothing to send");
    return;
  }

  if (!connectWiFi()) {
    shutdownRadio();
    return;   // retried next wake
  }

  char json[192];
  for (int i = 0; i < alertCount; i++) {
    formatAlertJson(json, sizeof(json), alerts[i]);
    sendPacket("alert", json);
  }
  // UDP has no delivery confirmation, so "sent" is the best we can know
  commitAlerts(alerts, alertCount);

  if (sendReport) {
    formatReadingJson(json, sizeof(json), reading, reason);
    sendPacket("data", json);
    if (reason != WakeReason::Button) {
      markReported();
    }
  }

  delay(100);   // let the last datagrams leave before the radio turns off
  shutdownRadio();
}

void setup() {
  coreBegin();
  runCycle(getWakeReason());
}

void loop() {
  WakeReason reason = sleepUntilNextWake();
  runCycle(reason);
}
