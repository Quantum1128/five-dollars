/* ===== THIS VERSION IS UNENCRYPTED ===== */
// XIAO ESP32-C3 + SHT31-D (temp/humidity) + BH1750 (light) + test button -> MQTT
//
// Each wake (timer every SAMPLE_INTERVAL_S, or the button):
//   1. read the sensors (Wi-Fi still off)
//   2. if a threshold was crossed, a report is due, or the button woke us:
//        connect, publish, disconnect
//   3. deep sleep again
//
// Topics:
//   home/xiao-thl/status  "online" / "sleeping" (retained), LWT "offline" if it drops mid-send
//   home/xiao-thl/data    JSON reading (retained), every REPORT_INTERVAL_S, on boot, and on button press
//   home/xiao-thl/alert   JSON, once when a value crosses a limit and once when it's back to normal
//
// Test on the Pi:  mosquitto_sub -h localhost -t 'home/xiao-thl/#' -v

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"
#include "config.h"
#include "node_core.h"

// ---------- Topics ----------
#define BASE_TOPIC "home/" NODE_ID
#define STATUS_TOPIC BASE_TOPIC "/status"
#define DATA_TOPIC BASE_TOPIC "/data"
#define ALERT_TOPIC BASE_TOPIC "/alert"

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

bool connectMqtt() {
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setKeepAlive(30);

  const char* mqttUser = nullptr;
  if (strlen(MQTT_USER) > 0) {
    mqttUser = MQTT_USER;
  }
  const char* mqttPass = nullptr;
  if (strlen(MQTT_PASS) > 0) {
    mqttPass = MQTT_PASS;
  }

  for (uint8_t attempt = 1; attempt <= MQTT_ATTEMPTS; attempt++) {
    // The last four values are:
    // 1)the topic, 2)quality of service, 3)retained bool, and 4)message the broker sends for the node if it vanishes
    if (mqttClient.connect(NODE_ID, mqttUser, mqttPass, STATUS_TOPIC, 1, true, "offline")) {
      mqttClient.publish(STATUS_TOPIC, "online", true);
      Serial.println("MQTT connected");
      return true;
    }
    Serial.printf("MQTT failed, state=%d (attempt %u)\n", mqttClient.state(), attempt);
    delay(500);
  }
  return false;
}

// Say we're going to sleep (not "offline"), give the packets time to leave, then hang up cleanly.
// A clean disconnect means the broker does NOT publish the "offline" LWT.
void disconnectMqtt() {
  mqttClient.publish(STATUS_TOPIC, "sleeping", true);
  for (int i = 0; i < 10; i++) {
    mqttClient.loop();
    delay(10);
  }
  mqttClient.disconnect();
  delay(50);
}

void runCycle(WakeReason reason) {
  Serial.printf("\n--- wake #%lu (%s) ---\n", (unsigned long)wakeCount(), wakeReasonText(reason));

  Reading reading = takeReading();
  printReading(reading);

  AlertEvent alerts[METRIC_COUNT];
  int alertCount = checkThresholds(reading, alerts, METRIC_COUNT);

  // Boot and button always send a reading; timer wakes only when the 5 min report is due
  bool sendReport = (reason != WakeReason::Timer) || reportDue();

  if (!sendReport && alertCount == 0) {
    Serial.println("Nothing to send");
    return;   // straight back to sleep, Wi-Fi never turned on
  }

  if (!connectWiFi() || !connectMqtt()) {
    shutdownRadio();
    return;   // nothing was committed, so alerts/report are retried on the next wake
  }

  char message[192];

  bool alertsSent = true;
  for (int i = 0; i < alertCount; i++) {
    formatAlertJson(message, sizeof(message), alerts[i]);
    alertsSent &= mqttClient.publish(ALERT_TOPIC, message);
    Serial.printf("-> %s %s\n", ALERT_TOPIC, message);
  }
  if (alertsSent) {
    commitAlerts(alerts, alertCount);
  }

  if (sendReport) {
    formatReadingJson(message, sizeof(message), reading, reason);
    bool sent = mqttClient.publish(DATA_TOPIC, message, true);
    Serial.printf("-> %s %s\n", DATA_TOPIC, message);
    // Button presses are just for testing, so they don't move the 5-minute schedule
    if (sent && reason != WakeReason::Button) {
      markReported();
    }
  }

  disconnectMqtt();
  shutdownRadio();
}

void setup() {
  coreBegin();
  runCycle(getWakeReason());
}

void loop() {
  // Normal build: deep sleeps here and the chip restarts at setup() on wake.
  // DEBUG_NO_SLEEP build: waits here instead, then runs the next cycle.
  WakeReason reason = sleepUntilNextWake();
  runCycle(reason);
}
