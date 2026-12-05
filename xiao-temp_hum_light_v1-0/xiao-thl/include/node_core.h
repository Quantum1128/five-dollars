#pragma once
// Shared by main_mqtt.cpp and main_udp.cpp: sensors, thresholds, Wi-Fi, deep sleep.
// Each main file only handles how the data gets sent.
#include <Arduino.h>
#include "config.h"

constexpr int METRIC_COUNT = 3;  // temperature, humidity, light

enum class WakeReason { Boot, Timer, Button };
enum class AlertState : uint8_t { Normal, Low, High };

struct Reading {
  float temperatureC;  // NAN if the SHT31 didn't answer
  float humidity;      // NAN if the SHT31 didn't answer
  float lux;           // NAN if the BH1750 didn't answer
  bool  climateOk;
  bool  lightOk;
};

// One threshold crossing (entering or leaving an alert)
struct AlertEvent {
  uint8_t     metricIndex;
  const char* metric;     // "temp_c", "humidity", "lux"
  AlertState  newState;   // High / Low = alert, Normal = back to normal
  float       value;
  float       threshold;  // the limit that was crossed
};

// Call once at the start of setup()
void coreBegin();

WakeReason  getWakeReason();
const char* wakeReasonText(WakeReason reason);
const char* alertStateText(AlertState state);
uint32_t    wakeCount();

// Sensors
Reading takeReading();
void    printReading(const Reading& reading);

// Thresholds: checkThresholds() only reports changes. Call commitAlerts()
// after they were sent, so a failed send gets retried on the next wake.
int  checkThresholds(const Reading& reading, AlertEvent* events, int maxEvents);
void commitAlerts(const AlertEvent* events, int count);

// 5-minute report schedule
bool reportDue();
void markReported();

// Wi-Fi
bool connectWiFi();
void shutdownRadio();

// JSON payloads
void formatReadingJson(char* out, size_t size, const Reading& reading, WakeReason reason);
void formatAlertJson(char* out, size_t size, const AlertEvent& alert);

// Deep sleep until the next sample/report or a button press.
// Never returns in normal mode; in DEBUG_NO_SLEEP mode it waits and returns why it woke.
WakeReason sleepUntilNextWake();
