#pragma once
#include <Arduino.h>
#include <math.h>

// used as the MQTT client ID
#define NODE_ID "xiao-thl"

// Pins
constexpr uint8_t I2C_SDA_PIN = D4; // GPIO6 -> SDA on both sensor boards
constexpr uint8_t I2C_SCL_PIN = D5; // GPIO7 -> SCL on both sensor boards
constexpr uint8_t BUTTON_PIN = D1; // GPIO3 -> test button


// I2C addresses to differentiate between sensors sharing SDA/SCL
constexpr uint8_t BH1750_ADDRESS = 0x23; // ADDR pin low, 0x5C if ADDR high
constexpr uint8_t SHT31_ADDRESS = 0x44; // ADR pin low, 0x45 if ADR high

// Reports to the broker this often in milliseconds
constexpr uint32_t REPORT_INTERVAL_S = 300;

// wake to check thresholds w/o turning on Wi-Fi
constexpr uint32_t SAMPLE_INTERVAL_S = 60;

constexpr uint32_t WIFI_TIMEOUT_MS = 15000;
constexpr uint8_t MQTT_ATTEMPTS = 3;
constexpr uint32_t SERIAL_WAIT_MS = 1500;

// ---------- Alert thresholds ----------
// Set low or high to NAN to disable just that side; enabled=false disables both
struct ThresholdConfig {
  bool enabled;
  float low; //value drops below this
  float high; //value rises above this
  float hysteresis;
};
constexpr ThresholdConfig TEMP_THRESHOLD = { true, 10.0f, 30.0f, 0.5f }; // deg C
constexpr ThresholdConfig HUMIDITY_THRESHOLD = { true, 20.0f, 70.0f, 2.0f }; // %humidity
constexpr ThresholdConfig LUX_THRESHOLD= { true, NAN, 10000.0f, 500.0f }; // lux
