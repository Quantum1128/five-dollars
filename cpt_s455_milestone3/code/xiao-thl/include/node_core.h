#pragma once
// Node logic used by main_mqtt_tls.cpp: sensors, thresholds, Wi-Fi, JSON, deep sleep
// main_mqtt_tls.cpp only handles the TLS/MQTT side of sending the data
#include <Arduino.h>
#include "config.h"

constexpr int METRIC_COUNT = 3; // temperature, humidity, light
enum class WakeReason{ Boot, Timer, Button };
enum class AlertState:uint8_t{ Normal, Low, High };

struct Reading {
  float temperatureC;
  float humidity;
  float lux;
  bool climateOk;
  bool lightOk;
};

// One threshold crossing (entering or leaving an alert)
struct AlertEvent {
  uint8_t metricIndex;
  const char* metric; // "temp_c", "humidity", "lux"
  AlertState newState; // High / Low = alert, Normal = back to normal
  float value;
  float threshold; // the limit that was crossed
};

void coreBegin();

WakeReason getWakeReason();
const char* wakeReasonText(WakeReason reason);
const char* alertStateText(AlertState state);
uint32_t wakeCount();

// Sensors
Reading takeReading();
void printReading(const Reading& reading);

// Thresholds
int checkThresholds(const Reading& reading, AlertEvent* events, int maxEvents);
void commitAlerts(const AlertEvent* events, int count);

// report schedule
bool reportDue();
void markReported();

// Wi-Fi
bool connectWiFi();
void shutdownRadio();

// JSON
void formatReadingJson(char* out, size_t size, const Reading& reading, WakeReason reason);
void formatAlertJson(char* out, size_t size, const AlertEvent& alert);

WakeReason sleepUntilNextWake();
