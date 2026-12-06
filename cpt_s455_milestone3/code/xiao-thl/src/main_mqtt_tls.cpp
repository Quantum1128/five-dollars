// XIAO ESP32-C3 + SHT31-D (temp/humidity), BH1750 (light), button -> MQTT over TLS
//
// sample every SAMPLE_INTERVAL_S, report every REPORT_INTERVAL_S, 
// alerts on threshold crossings, button = send now, deep sleep between

// The broker connection is encrypted:
//   - WiFiClientSecure instead of WiFiClient, MQTT_PORT should be 8883 in secrets.h
//   - the broker's certificate must be signed by CA_CERT (include/tls_certs.h)
//   - the clock is set from NTP so certificate dates can be checked

// NTP is only needed once: the ESP32's clock keeps running through deep sleep, so the
// node re-syncs on first boot, if the clock is ever invalid, and then once a day.
//
// Topics are the same as main_mqtt.cpp:
//   home/xiao-thl/status, home/xiao-thl/data, home/xiao-thl/alert

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <PubSubClient.h>
#include "secrets.h"
#include "config.h"
#include "node_core.h"
#include "tls_certs.h"

// ---------- Topics ----------
#define BASE_TOPIC "home/" NODE_ID
#define STATUS_TOPIC BASE_TOPIC "/status"
#define DATA_TOPIC BASE_TOPIC "/data"
#define ALERT_TOPIC BASE_TOPIC "/alert"

// ---------- Time sync ----------
constexpr time_t VALID_TIME_EPOCH = 1730937600;   // Nov 2024: anything earlier means "clock not set"
constexpr uint32_t NTP_TIMEOUT_MS = 10000;        // give up and sleep instead of waiting forever
constexpr time_t NTP_RESYNC_S = 24 * 60 * 60; // correct sleep-timer drift once a day

WiFiClientSecure wifiClient;
PubSubClient mqttClient(wifiClient);

// survives deep sleep: when the clock was last set from NTP
RTC_DATA_ATTR time_t lastTimeSync = 0;

bool clockIsValid() {
  return time(nullptr) > VALID_TIME_EPOCH;
}

bool timeSyncDue() {
  return !clockIsValid() || time(nullptr) - lastTimeSync > NTP_RESYNC_S;
}

// Prints the clock as UTC, e.g. "Clock: 2026-12-06 03:12:45 UTC"
void printClock(const char* label) {
  time_t now = time(nullptr);
  if (now <= VALID_TIME_EPOCH) {
    Serial.printf("%s: not set\n", label);
    return;
  }
  struct tm utc;
  gmtime_r(&now, &utc);
  char text[32];
  strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &utc);
  Serial.printf("%s: %s UTC\n", label, text);
}

// Same as the PIR's TimeProtocolCall(), but with a timeout
bool syncTime() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
  Serial.print("Waiting for NTP time");

  uint32_t start = millis();
  while (!clockIsValid()) {
    if (millis() - start > NTP_TIMEOUT_MS) {
      Serial.println(" timed out");
      return false;
    }
    delay(500);
    Serial.print('.');
  }
  lastTimeSync = time(nullptr);
  Serial.printf(" done in %lu ms\n", millis() - start);
  printClock("Time set");
  return true;
}

void setupTls() {
  wifiClient.setCACert(CA_CERT);
  wifiClient.setCertificate(NODE_CERT);
  wifiClient.setPrivateKey(NODE_KEY);
#if TLS_USE_CLIENT_CERT
  wifiClient.setCertificate(NODE_CERT);
  wifiClient.setPrivateKey(NODE_KEY);
#endif
  Serial.println("TLS: CA cert + client cert/key loaded");
}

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

  Serial.printf("MQTT connecting to %s:%d as \"%s\" (TLS)\n", MQTT_HOST, MQTT_PORT, NODE_ID);
  for (uint8_t attempt = 1; attempt <= MQTT_ATTEMPTS; attempt++) {
    uint32_t start = millis();
    // The last four values are:
    // 1)the topic, 2)quality of service, 3)retained bool, and 4)message the broker sends for the node if it vanishes
    if (mqttClient.connect(NODE_ID, mqttUser, mqttPass, STATUS_TOPIC, 1, true, "offline")) {
      mqttClient.publish(STATUS_TOPIC, "online", true);
      Serial.printf("MQTT (TLS) connected in %lu ms (handshake + login)\n", millis() - start);
      return true;
    }
    // state -2 here usually means the TLS handshake failed: wrong CA, wrong port,
    // clock not set, or broker cert doesn't match MQTT_HOST
    Serial.printf("MQTT failed, state=%d (attempt %u)\n", mqttClient.state(), attempt);
    char tlsError[100];
    if (wifiClient.lastError(tlsError, sizeof(tlsError)) != 0) {
      Serial.printf("TLS error: %s\n", tlsError);
    }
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
  wifiClient.stop();
  delay(50);
  Serial.println("MQTT disconnected (status: sleeping)");
}

void runCycle(WakeReason reason) {
  Serial.printf("\n--- wake #%lu (%s) ---\n", (unsigned long)wakeCount(), wakeReasonText(reason));

  printClock("Clock");

  // First boot (or clock lost): set the time before anything else, because the report
  // schedule also runs off this clock and it jumps from 1970 to now when NTP sets it
  if (timeSyncDue()) {
    Serial.printf("NTP sync needed (%s)\n", clockIsValid() ? "daily resync" : "clock not set");
    if (connectWiFi()) {
      syncTime();
    }
  }

  Reading reading = takeReading();
  printReading(reading);

  AlertEvent alerts[METRIC_COUNT];
  int alertCount = checkThresholds(reading, alerts, METRIC_COUNT);

  // Boot and button always send a reading; timer wakes only when the 5 min report is due
  bool sendReport = (reason != WakeReason::Timer) || reportDue();

  if (!sendReport && alertCount == 0) {
    Serial.println("Nothing to send");
    shutdownRadio();   // in case Wi-Fi was turned on for the time sync
    return;
  }

  if (!clockIsValid()) {
    Serial.println("Clock not set, TLS would fail; retrying next wake");
    shutdownRadio();
    return;
  }

  Serial.printf("Sending: %s%s%d alert(s)\n",
                sendReport ? "report" : "no report", ", ", alertCount);

  if (!connectWiFi() || !connectMqtt()) {
    Serial.println("Send failed, will retry next wake");
    shutdownRadio();
    return; // nothing was committed, so alerts/report are retried on the next wake
  }

  char message[192];

  bool alertsSent = true;
  for (int i = 0; i < alertCount; i++) {
    formatAlertJson(message, sizeof(message), alerts[i]);
    bool ok = mqttClient.publish(ALERT_TOPIC, message);
    alertsSent &= ok;
    Serial.printf("-> %s %s [%s]\n", ALERT_TOPIC, message, ok ? "sent" : "FAILED");
  }
  if (alertsSent) {
    commitAlerts(alerts, alertCount);
  } else {
    Serial.println("Alert publish failed, will resend next wake");
  }

  if (sendReport) {
    formatReadingJson(message, sizeof(message), reading, reason);
    bool sent = mqttClient.publish(DATA_TOPIC, message, true);
    Serial.printf("-> %s %s [%s]\n", DATA_TOPIC, message, sent ? "sent" : "FAILED");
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
  setupTls();
  runCycle(getWakeReason());
}

void loop() {
  // Deep sleeps here; the chip restarts at setup() on the next wake, so this never loops.
  WakeReason reason = sleepUntilNextWake();
  runCycle(reason);
}
