// ESP32 DevKitC stand-in MQTT broker (substitute for Mosquitto on the Pi)
//
// Listens on port 1883 with no username/password, same as the Pi's anonymous setup,
// and prints every message it receives to Serial, like:  mosquitto_sub -t '#' -v
//
// To use it: flash, open the serial monitor, copy the "Broker at x.x.x.x" IP into
// MQTT_HOST in the node's include/secrets.h, and reflash the node.
//
// Not identical to Mosquitto: live publishing works the same, but retained
// messages / Last Will may not be supported (see the PicoMQTT README).

#include <Arduino.h>
#include <WiFi.h>
#include <PicoMQTT.h>
#include "secrets.h"

#ifndef USE_SOFT_AP
#define USE_SOFT_AP 0
#endif

constexpr uint32_t STATUS_PRINT_MS = 30000;

PicoMQTT::Server mqttBroker;   // port 1883
uint32_t lastStatusTime = 0;
uint32_t messageCount = 0;

IPAddress brokerIp() {
#if USE_SOFT_AP
  return WiFi.softAPIP();
#else
  return WiFi.localIP();
#endif
}

void startNetwork() {
#if USE_SOFT_AP
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("Access point \"%s\" started\n", AP_SSID);
#else
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("WiFi");
  // prints '.' until WiFi is connected
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print('.');
  }
  Serial.printf("\nRSSI %d dBm\n", WiFi.RSSI());
#endif
}

void printStatus() {
  Serial.printf("[%lus] Broker at %s:1883  messages so far: %lu\n",
                millis() / 1000, brokerIp().toString().c_str(), (unsigned long)messageCount);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n--- ESP32 MQTT broker ---");

  startNetwork();

  // Local subscription: print every topic + payload that any client publishes
  mqttBroker.subscribe("#", [](const char* topic, const char* payload) {
    messageCount++;
    Serial.printf("%s %s\n", topic, payload);
  });
  mqttBroker.begin();

  printStatus();
}

void loop() {
  mqttBroker.loop();

  // Re-print the IP now and then, in case the monitor was opened late
  if (millis() - lastStatusTime > STATUS_PRINT_MS) {
    lastStatusTime = millis();
    printStatus();
  }
}
