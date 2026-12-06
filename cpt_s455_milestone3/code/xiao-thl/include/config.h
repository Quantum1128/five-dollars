#pragma once
// ===== Node configuration: everything you'd normally tune lives here =====
#include <Arduino.h>
#include <math.h>

// ---------- Identity ----------
// used as the MQTT client ID
#define NODE_ID "xiao-thl"

// ---------- Pins ----------
constexpr uint8_t I2C_SDA_PIN = D4; // GPIO6 -> SDA on both sensor boards
constexpr uint8_t I2C_SCL_PIN = D5; // GPIO7 -> SCL on both sensor boards
constexpr uint8_t BUTTON_PIN  = D1; // GPIO3 -> test button to GND (10k pull-up to 3V3)
// Only GPIO D0-D3 can wake the ESP32-C3 from deep sleep
// D0 is a strapping pin, so the button connected on D1

// ---------- I2C addresses ----------
constexpr uint8_t BH1750_ADDRESS = 0x23;// ADDR pin low/floating (0x5C if ADDR high)
constexpr uint8_t SHT31_ADDRESS  = 0x44;// ADR pin low (0x45 if ADR high)

// ---------- Timing ----------
// Full temp/humidity/light report is published this often
constexpr uint32_t REPORT_INTERVAL_S = 300; // 5 minutes

// The node wakes this often to check thresholds WITHOUT turning on Wi-Fi
// Wi-Fi only comes on if an alert changed or a report is due.
// Set equal to REPORT_INTERVAL_S to only check thresholds at report time.
constexpr uint32_t SAMPLE_INTERVAL_S = 60;

constexpr uint32_t WIFI_TIMEOUT_MS = 15000;   // give up and sleep if Wi-Fi won't connect
constexpr uint8_t  MQTT_ATTEMPTS = 3;

// How long to wait for the USB serial monitor to reconnect after each wake, so the log
// isn't lost while the PC re-attaches the port after deep sleep. On battery (no USB host)
// the node waits the full time every wake, so set to 0 for long battery deployments.
constexpr uint32_t SERIAL_WAIT_MS = 5000;

// ---------- Alert thresholds ----------
// An alert is sent ONCE when a value crosses a limit, and a "normal" message once
// it comes back inside by `hysteresis` (stops it spamming when hovering at the limit).
// Set low or high to NAN to disable just that side; enabled=false disables both.
struct ThresholdConfig {
  bool  enabled;
  float low;         // alert when the value drops below this
  float high;        // alert when the value rises above this
  float hysteresis;  // how far back inside the limit it must come to clear
};

constexpr ThresholdConfig TEMP_THRESHOLD = { true,  10.0f, 30.0f,   0.5f  };  // deg C
constexpr ThresholdConfig HUMIDITY_THRESHOLD = { true,  20.0f, 70.0f,   2.0f  };  // % RH
constexpr ThresholdConfig LUX_THRESHOLD= { true,  NAN,   10000.0f, 500.0f };  // lux
