#include "node_core.h"

#include <WiFi.h>
#include <Wire.h>
#include <BH1750.h>
#include <Adafruit_SHT31.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <sys/time.h>
#include "secrets.h"

// ---------- State that survives deep sleep ----------
// RTC_DATA_ATTR variables live in RTC memory, which keeps power during deep sleep.
// They reset to these values on power loss or the reset button.
static RTC_DATA_ATTR uint32_t   rtcWakeCount     = 0;
static RTC_DATA_ATTR bool       rtcHasReported   = false;
static RTC_DATA_ATTR int64_t    rtcLastReportSec = 0;
static RTC_DATA_ATTR AlertState rtcAlertStates[METRIC_COUNT] = {
  AlertState::Normal, AlertState::Normal, AlertState::Normal
};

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

// ===================== Setup / wake reason =====================

void coreBegin() {
  Serial.begin(115200);
  uint32_t start = millis();
  while (!Serial && millis() - start < SERIAL_WAIT_MS) {
    delay(10);
  }
  rtcWakeCount++;
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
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

  // BH1750 in one-time mode: takes one measurement (~180 ms), then powers itself down
  if (!lightSensorReady) {
    lightSensorReady = lightSensor.begin(BH1750::ONE_TIME_HIGH_RES_MODE, BH1750_ADDRESS, &Wire);
  } else {
    lightSensorReady = lightSensor.configure(BH1750::ONE_TIME_HIGH_RES_MODE);
  }
  if (lightSensorReady) {
    uint32_t start = millis();
    while (!lightSensor.measurementReady(true) && millis() - start < 500) {
      delay(10);
    }
    float lux = lightSensor.readLightLevel();
    if (lux >= 0) {   // library returns negative numbers on error
      reading.lux = lux;
      reading.lightOk = true;
    }
  }

  // SHT31 single-shot measurement; sits in idle (~0.2 uA) between reads
  if (!climateSensorReady) {
    climateSensorReady = climateSensor.begin(SHT31_ADDRESS);
  }
  if (climateSensorReady) {
    float temperature;
    float humidity;
    if (climateSensor.readBoth(&temperature, &humidity)) {
      reading.temperatureC = temperature;
      reading.humidity = humidity;
      reading.climateOk = true;
    }
  }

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
  const char*            names[METRIC_COUNT]  = { "temp_c", "humidity", "lux" };
  const ThresholdConfig* limits[METRIC_COUNT] = { &TEMP_THRESHOLD, &HUMIDITY_THRESHOLD, &LUX_THRESHOLD };
  const float            values[METRIC_COUNT] = { reading.temperatureC, reading.humidity, reading.lux };

  int count = 0;
  for (int i = 0; i < METRIC_COUNT && count < maxEvents; i++) {
    AlertState oldState = rtcAlertStates[i];
    AlertState newState = evaluate(*limits[i], oldState, values[i]);
    if (newState == oldState) {
      continue;
    }
    // Which limit was crossed: the one it went past, or the one it came back from
    AlertState side = (newState == AlertState::Normal) ? oldState : newState;
    float threshold = (side == AlertState::High) ? limits[i]->high : limits[i]->low;

    events[count++] = { (uint8_t)i, names[i], newState, values[i], threshold };
    Serial.printf("ALERT %s -> %s (%.2f, limit %.2f)\n",
                  names[i], alertStateText(newState), values[i], threshold);
  }
  return count;
}

void commitAlerts(const AlertEvent* events, int count) {
  for (int i = 0; i < count; i++) {
    rtcAlertStates[events[i].metricIndex] = events[i].newState;
  }
}

// ===================== Report schedule =====================

bool reportDue() {
  if (!rtcHasReported) {
    return true;
  }
  // 2 s slack: the sleep timer runs off an RC oscillator and can wake slightly early
  return cycleStartSec - rtcLastReportSec >= (int64_t)REPORT_INTERVAL_S - 2;
}

void markReported() {
  rtcHasReported = true;
  rtcLastReportSec = cycleStartSec;   // wake time, so connect time doesn't drift the schedule
}

// ===================== Wi-Fi =====================

bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("WiFi");

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_TIMEOUT_MS) {
      Serial.println(" timed out");
      return false;
    }
    delay(250);
    Serial.print('.');
  }
  Serial.printf("\nIP %s RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  return true;
}

void shutdownRadio() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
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
           wakeReasonText(reason), (unsigned long)rtcWakeCount, WiFi.RSSI());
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
static uint32_t secondsUntilNextWake() {
  int64_t seconds = SAMPLE_INTERVAL_S;
  if (rtcHasReported) {
    int64_t untilReport = (rtcLastReportSec + REPORT_INTERVAL_S) - nowSeconds();
    if (untilReport < seconds) {
      seconds = untilReport;
    }
  }
  if (seconds < 1) {
    seconds = 1;
  }
  return (uint32_t)seconds;
}

// If the button is still held, waking on LOW would wake us straight back up
static void waitForButtonRelease() {
  uint32_t start = millis();
  while (digitalRead(BUTTON_PIN) == LOW && millis() - start < 5000) {
    delay(10);
  }
}

WakeReason sleepUntilNextWake() {
  uint32_t sleepSeconds = secondsUntilNextWake();
  waitForButtonRelease();

#if DEBUG_NO_SLEEP
  Serial.printf("[debug] awake, next cycle in %lu s (or press the button)\n", (unsigned long)sleepSeconds);
  uint32_t start = millis();
  while (millis() - start < sleepSeconds * 1000UL) {
    if (digitalRead(BUTTON_PIN) == LOW) {
      delay(30);   // debounce
      if (digitalRead(BUTTON_PIN) == LOW) {
        return WakeReason::Button;
      }
    }
    delay(10);
  }
  return WakeReason::Timer;
#else
  Serial.printf("Deep sleep for %lu s\n", (unsigned long)sleepSeconds);
  Serial.flush();

  esp_sleep_enable_timer_wakeup((uint64_t)sleepSeconds * 1000000ULL);
  if (digitalRead(BUTTON_PIN) == HIGH) {
    gpio_pullup_en((gpio_num_t)BUTTON_PIN);    // backup only; use the external 10k pull-up
    gpio_pulldown_dis((gpio_num_t)BUTTON_PIN);
    esp_deep_sleep_enable_gpio_wakeup(1ULL << BUTTON_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  }
  esp_deep_sleep_start();
  return WakeReason::Timer;   // never reached: waking from deep sleep restarts at setup()
#endif
}
