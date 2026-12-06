#include "node_core.h"

#include <WiFi.h>
#include <Wire.h>
#include <BH1750.h>
#include <Adafruit_SHT31.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <sys/time.h>
#include "secrets.h"

// Everything prints to Serial so the node's state is always visible.
// Printing doesn't change behaviour; it only costs a few microseconds per line.

// ---------- State that survives deep sleep ----------
// RTC_DATA_ATTR variables live in RTC memory, which keeps power during deep sleep.
// They reset to these values on power loss or the reset button.
static RTC_DATA_ATTR uint32_t   rtcWakeCount     = 0;
static RTC_DATA_ATTR bool       rtcHasReported   = false;
static RTC_DATA_ATTR int64_t    rtcLastReportSec = 0;
static RTC_DATA_ATTR AlertState rtcAlertStates[METRIC_COUNT] = {
  AlertState::Normal, AlertState::Normal, AlertState::Normal
};

static const char* METRIC_NAMES[METRIC_COUNT] = { "temp_c", "humidity", "lux" };

static Adafruit_SHT31 climateSensor;            // temp + humidity
static BH1750         lightSensor(BH1750_ADDRESS);
static bool           climateSensorReady = false;
static bool           lightSensorReady   = false;
static int64_t        cycleStartSec      = 0;

// The RTC timer keeps running through deep sleep, so this clock keeps counting too
static int64_t nowSeconds() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return tv.tv_sec;
}

static const char* resetReasonText(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "crash (panic)";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog";
    case ESP_RST_WDT:       return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep sleep wake";
    case ESP_RST_BROWNOUT:  return "brownout (supply dipped)";
    default:                return "other";
  }
}

static const char* wifiStatusText(wl_status_t status) {
  switch (status) {
    case WL_IDLE_STATUS:     return "idle";
    case WL_NO_SSID_AVAIL:   return "SSID not found";
    case WL_CONNECTED:       return "connected";
    case WL_CONNECT_FAILED:  return "connect failed (wrong password?)";
    case WL_CONNECTION_LOST: return "connection lost";
    case WL_DISCONNECTED:    return "disconnected";
    default:                 return "unknown";
  }
}

static void printThreshold(const char* name, const ThresholdConfig& limits, const char* unit) {
  if (!limits.enabled) {
    Serial.printf("  %-9s alerts off\n", name);
    return;
  }
  Serial.printf("  %-9s low %.1f  high %.1f  hysteresis %.1f %s\n",
                name, limits.low, limits.high, limits.hysteresis, unit);
}


// ===================== Setup / wake reason =====================

void coreBegin() {
  Serial.begin(115200);
  // USB re-attaches after every reset/deep sleep; give the serial monitor time to reconnect.
  // A plain delay on purpose: on the C3's built-in USB, `Serial` reports connected as soon as
  // the PC enumerates the port, even if no monitor has it open, so `while (!Serial)` doesn't wait.
  delay(SERIAL_WAIT_MS);
  rtcWakeCount++;

  Serial.printf("\n===== %s | wake #%lu | reset: %s | uptime %lu ms =====\n",
                NODE_ID, (unsigned long)rtcWakeCount,
                resetReasonText(esp_reset_reason()), millis());

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Serial.printf("I2C on SDA=%u SCL=%u | button pin %u reads %s\n",
                I2C_SDA_PIN, I2C_SCL_PIN, BUTTON_PIN,
                digitalRead(BUTTON_PIN) == LOW ? "LOW (pressed)" : "HIGH (released)");

  // I2C bus scan: lists every device that answers (expect 0x23 BH1750 and 0x44 SHT31)
  Serial.print("I2C scan:");
  int found = 0;
  for (uint8_t address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() == 0) {
      Serial.printf(" 0x%02X", address);
      found++;
    }
  }
  if (found == 0) {
    Serial.print(" nothing found (check 3V3/GND to the boards and SDA=D4, SCL=D5)");
  }
  Serial.println();

  // Full config only on a fresh boot, not every 60 s wake
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER &&
      esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_GPIO) {
    Serial.println("Config:");
    Serial.printf("  sample every %lu s, report every %lu s, Wi-Fi timeout %lu ms, MQTT attempts %u\n",
                  (unsigned long)SAMPLE_INTERVAL_S, (unsigned long)REPORT_INTERVAL_S,
                  (unsigned long)WIFI_TIMEOUT_MS, MQTT_ATTEMPTS);
    printThreshold("temp_c", TEMP_THRESHOLD, "C");
    printThreshold("humidity", HUMIDITY_THRESHOLD, "%RH");
    printThreshold("lux", LUX_THRESHOLD, "lux");
  }
}

WakeReason getWakeReason() {
  switch (esp_sleep_get_wakeup_cause()) {
    case ESP_SLEEP_WAKEUP_TIMER: return WakeReason::Timer;
    case ESP_SLEEP_WAKEUP_GPIO:  return WakeReason::Button;
    default:                     return WakeReason::Boot;   // power-on or reset
  }
}

const char* wakeReasonText(WakeReason reason) {
  switch (reason) {
    case WakeReason::Timer:  return "timer";
    case WakeReason::Button: return "button";
    default:                 return "boot";
  }
}

const char* alertStateText(AlertState state) {
  switch (state) {
    case AlertState::High: return "high";
    case AlertState::Low:  return "low";
    default:               return "normal";
  }
}

uint32_t wakeCount() { return rtcWakeCount; }

// ===================== Sensors =====================

Reading takeReading() {
  cycleStartSec = nowSeconds();
  Reading reading = { NAN, NAN, NAN, false, false };
  uint32_t start = millis();

  // BH1750 in one-time mode: takes one measurement (~180 ms), then powers itself down
  if (!lightSensorReady) {
    lightSensorReady = lightSensor.begin(BH1750::ONE_TIME_HIGH_RES_MODE, BH1750_ADDRESS, &Wire);
    Serial.printf("BH1750 @0x%02X init: %s\n", BH1750_ADDRESS, lightSensorReady ? "ok" : "FAILED (check wiring/address)");
  } else {
    lightSensorReady = lightSensor.configure(BH1750::ONE_TIME_HIGH_RES_MODE);
    if (!lightSensorReady) {
      Serial.println("BH1750 stopped responding");
    }
  }
  if (lightSensorReady) {
    uint32_t waitStart = millis();
    while (!lightSensor.measurementReady(true) && millis() - waitStart < 500) {
      delay(10);
    }
    float lux = lightSensor.readLightLevel();
    if (lux >= 0) {   // library returns negative numbers on error
      reading.lux = lux;
      reading.lightOk = true;
    } else {
      Serial.printf("BH1750 read error (%.0f)\n", lux);
    }
  }

  // SHT31 single-shot measurement; sits in idle (~0.2 uA) between reads
  // begin() also reads the SHT31's status register and fails if that read looks wrong.
  // Some SHT3x boards (clones especially) answer that badly but still measure fine, so if
  // begin() fails we still try a real measurement before giving up on the sensor.
  bool climateJustStarted = false;
  if (!climateSensorReady) {
    climateSensorReady = climateSensor.begin(SHT31_ADDRESS);
    climateJustStarted = true;
    Serial.printf("SHT31 @0x%02X init: %s\n", SHT31_ADDRESS,
                  climateSensorReady ? "ok" : "status check failed, trying a measurement anyway");
  }
  if (climateSensorReady || climateJustStarted) {
    float temperature;
    float humidity;
    if (climateSensor.readBoth(&temperature, &humidity)) {
      reading.temperatureC = temperature;
      reading.humidity = humidity;
      reading.climateOk = true;
      if (!climateSensorReady) {
        climateSensorReady = true;
        Serial.println("SHT31 measures fine without the status check, using it");
      }
    } else {
      Serial.println("SHT31 read error (CRC or no reply)");
    }
  }

  Serial.printf("Sensors read in %lu ms\n", millis() - start);
  return reading;
}

void printReading(const Reading& reading) {
  Serial.printf("Temp %.2f C  Humidity %.1f %%  Light %.1f lux%s%s\n",
                reading.temperatureC, reading.humidity, reading.lux,
                reading.climateOk ? "" : "  [SHT31 not responding]",
                reading.lightOk ? "" : "  [BH1750 not responding]");
}

// ===================== Thresholds =====================

// Works out the new alert state for one value
static AlertState evaluate(const ThresholdConfig& limits, AlertState current, float value) {
  if (!limits.enabled || isnan(value)) {
    return current;   // no reading: keep whatever state we had
  }
  // Already alerting: only clear once it's back inside by the hysteresis amount
  if (current == AlertState::High && value < limits.high - limits.hysteresis) {
    current = AlertState::Normal;
  }
  if (current == AlertState::Low && value > limits.low + limits.hysteresis) {
    current = AlertState::Normal;
  }
  // Normal: alert as soon as a limit is passed (comparisons with NAN are false = disabled)
  if (current == AlertState::Normal) {
    if (value > limits.high) {
      current = AlertState::High;
    } else if (value < limits.low) {
      current = AlertState::Low;
    }
  }
  return current;
}

int checkThresholds(const Reading& reading, AlertEvent* events, int maxEvents) {
  const ThresholdConfig* limits[METRIC_COUNT] = { &TEMP_THRESHOLD, &HUMIDITY_THRESHOLD, &LUX_THRESHOLD };
  const float            values[METRIC_COUNT] = { reading.temperatureC, reading.humidity, reading.lux };
  AlertState             newStates[METRIC_COUNT];

  int count = 0;
  for (int i = 0; i < METRIC_COUNT; i++) {
    AlertState oldState = rtcAlertStates[i];
    AlertState newState = evaluate(*limits[i], oldState, values[i]);
    newStates[i] = newState;
    if (newState == oldState || count >= maxEvents) {
      continue;
    }
    // Which limit was crossed: the one it went past, or the one it came back from
    AlertState side = (newState == AlertState::Normal) ? oldState : newState;
    float threshold = (side == AlertState::High) ? limits[i]->high : limits[i]->low;

    events[count++] = { (uint8_t)i, METRIC_NAMES[i], newState, values[i], threshold };
    Serial.printf("ALERT %s: %s -> %s (%.2f, limit %.2f)\n",
                  METRIC_NAMES[i], alertStateText(oldState), alertStateText(newState),
                  values[i], threshold);
  }

  Serial.printf("Alert states: temp_c=%s humidity=%s lux=%s (%d change%s)\n",
                alertStateText(newStates[0]), alertStateText(newStates[1]), alertStateText(newStates[2]),
                count, count == 1 ? "" : "s");
  return count;
}

void commitAlerts(const AlertEvent* events, int count) {
  for (int i = 0; i < count; i++) {
    rtcAlertStates[events[i].metricIndex] = events[i].newState;
  }
  if (count > 0) {
    Serial.printf("Saved %d alert state change%s\n", count, count == 1 ? "" : "s");
  }
}

// ===================== Report schedule =====================

bool reportDue() {
  if (!rtcHasReported) {
    Serial.println("Report due: yes (no successful report yet)");
    return true;
  }
  int64_t sinceLast = cycleStartSec - rtcLastReportSec;
  // 2 s slack: the sleep timer runs off an RC oscillator and can wake slightly early
  bool due = sinceLast >= (int64_t)REPORT_INTERVAL_S - 2;
  Serial.printf("Report due: %s (%lld s since last, every %lu s)\n",
                due ? "yes" : "no", (long long)sinceLast, (unsigned long)REPORT_INTERVAL_S);
  return due;
}

void markReported() {
  rtcHasReported = true;
  rtcLastReportSec = cycleStartSec;   // wake time, so connect time doesn't drift the schedule
  Serial.println("Report schedule updated");
}

// ===================== Wi-Fi =====================

bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi already connected");
    return true;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("WiFi connecting to \"%s\"", WIFI_SSID);

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_TIMEOUT_MS) {
      Serial.printf(" timed out after %lu ms (status: %s)\n",
                    (unsigned long)WIFI_TIMEOUT_MS, wifiStatusText(WiFi.status()));
      return false;
    }
    delay(250);
    Serial.print('.');
  }
  Serial.printf("\nWiFi connected in %lu ms: IP %s  gateway %s  RSSI %d dBm  channel %d\n",
                millis() - start, WiFi.localIP().toString().c_str(),
                WiFi.gatewayIP().toString().c_str(), (int)WiFi.RSSI(), WiFi.channel());
  return true;
}

void shutdownRadio() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  Serial.println("WiFi off");
}

// ===================== JSON =====================

// Writes a number, or null if the sensor didn't give one
static void jsonNumber(char* out, size_t size, float value, int decimals) {
  if (isnan(value)) {
    snprintf(out, size, "null");
  } else {
    snprintf(out, size, "%.*f", decimals, value);
  }
}

void formatReadingJson(char* out, size_t size, const Reading& reading, WakeReason reason) {
  char tempC[16], tempF[16], humidity[16], lux[16];
  jsonNumber(tempC, sizeof(tempC), reading.temperatureC, 2);
  jsonNumber(tempF, sizeof(tempF), reading.temperatureC * 9.0f / 5.0f + 32.0f, 2);
  jsonNumber(humidity, sizeof(humidity), reading.humidity, 1);
  jsonNumber(lux, sizeof(lux), reading.lux, 1);

  snprintf(out, size,
           "{\"temp_c\":%s,\"temp_f\":%s,\"humidity\":%s,\"lux\":%s,"
           "\"reason\":\"%s\",\"wake\":%lu,\"rssi\":%d}",
           tempC, tempF, humidity, lux,
           wakeReasonText(reason), (unsigned long)rtcWakeCount, (int)WiFi.RSSI());
}

void formatAlertJson(char* out, size_t size, const AlertEvent& alert) {
  char value[16];
  jsonNumber(value, sizeof(value), alert.value, 2);
  snprintf(out, size,
           "{\"metric\":\"%s\",\"state\":\"%s\",\"value\":%s,\"threshold\":%.2f}",
           alert.metric, alertStateText(alert.newState), value, alert.threshold);
}

// ===================== Sleep =====================

// Sleep until the next threshold check, or the report if that comes first
static uint32_t secondsUntilNextWake(const char** why) {
  int64_t seconds = SAMPLE_INTERVAL_S;
  *why = "next threshold check";
  if (rtcHasReported) {
    int64_t untilReport = (rtcLastReportSec + REPORT_INTERVAL_S) - nowSeconds();
    if (untilReport <= seconds) {
      seconds = untilReport;
      *why = "next report";
    }
  } else {
    *why = "retry report (none sent yet)";
  }
  if (seconds < 1) {
    seconds = 1;
  }
  return (uint32_t)seconds;
}

// If the button is still held, waking on LOW would wake us straight back up
static void waitForButtonRelease() {
  if (digitalRead(BUTTON_PIN) == HIGH) {
    return;
  }
  Serial.println("Button still held, waiting for release (max 5 s)...");
  uint32_t start = millis();
  while (digitalRead(BUTTON_PIN) == LOW && millis() - start < 5000) {
    delay(10);
  }
}

WakeReason sleepUntilNextWake() {
  const char* why;
  uint32_t sleepSeconds = secondsUntilNextWake(&why);
  waitForButtonRelease();

  // ===== SLEEP DISABLED FOR DEBUGGING: uncomment these lines and delete the
  // ===== "TEMP awake wait" block below to restore deep sleep =====
  // esp_sleep_enable_timer_wakeup((uint64_t)sleepSeconds * 1000000ULL);
  bool buttonArmed = digitalRead(BUTTON_PIN) == HIGH;
  // if (buttonArmed) {
  //   gpio_pullup_en((gpio_num_t)BUTTON_PIN);    // backup only; use the external 10k pull-up
  //   gpio_pulldown_dis((gpio_num_t)BUTTON_PIN);
  //   esp_deep_sleep_enable_gpio_wakeup(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  // }
  //
  // Serial.printf("Awake for %lu ms. Deep sleep for %lu s (%s), button wake %s\n",
  //               millis(), (unsigned long)sleepSeconds, why,
  //               buttonArmed ? "armed" : "NOT armed (button stuck low)");
  // Serial.flush();
  //
  // esp_deep_sleep_start();

  // ----- TEMP awake wait (stands in for deep sleep while debugging) -----
  // Same timing as deep sleep, but the chip stays on so USB/Serial never drop.
  Serial.printf("[SLEEP DISABLED] staying awake %lu s (%s), or press the button%s\n",
                (unsigned long)sleepSeconds, why, buttonArmed ? "" : " (button stuck low)");
  uint32_t waitStart = millis();
  while (millis() - waitStart < sleepSeconds * 1000UL) {
    if (digitalRead(BUTTON_PIN) == LOW) {
      delay(30);   // debounce
      if (digitalRead(BUTTON_PIN) == LOW) {
        return WakeReason::Button;
      }
    }
    delay(10);
  }
  return WakeReason::Timer;
  // ----- end TEMP awake wait -----

  // return WakeReason::Timer;   // never reached: waking from deep sleep restarts at setup()
}
