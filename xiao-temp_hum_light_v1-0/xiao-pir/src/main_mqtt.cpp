/* ===== THIS VERSION IS UNENCRYPTED ===== */
// XIAO ESP32-C3 + AM312 PIR

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"

// Pins
constexpr uint8_t PIR_PIN = D2;
// constexpr uint8_t LED_PIN = D3;

// ---------- Config ----------
#define NODE_ID "xiao-pir"
#define BASE_TOPIC "home/" NODE_ID
constexpr uint32_t HEARTBEAT_MS = 60000;
constexpr uint32_t PIR_WARMUP_MS= 30000; //AM312 output fluxtuates on startup
constexpr uint32_t RECONNECT_MS = 5000;

WiFiClient net;
PubSubClient mqtt(net);

volatile bool pirChanged = false;
bool motion = false;
uint32_t lastHeartbeat = 0;
uint32_t lastReconnect = 0;

void IRAM_ATTR onPir() {pirChanged = true;}

void connectWiFi(){
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print('.');
  }
  Serial.printf("\nIP %s RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

bool connectMqtt(){
  const char* user = strlen(MQTT_USER) ? MQTT_USER : nullptr;
  const char* pass = strlen(MQTT_PASS) ? MQTT_PASS : nullptr;
  // broker publishes "offline" if disconnected to node without saying goodbye
  bool ok = mqtt.connect(NODE_ID, user, pass, BASE_TOPIC "/status", 1, true, "offline");
  if (ok){
    mqtt.publish(BASE_TOPIC "/status", "online", true);
    mqtt.publish(BASE_TOPIC "/motion", motion ? "ON" : "OFF", true);
    Serial.println("MQTT connected");
  } else{
    Serial.printf("MQTT failed, state=%d\n", mqtt.state());
  }
  return ok;
}

void publishMotion() {
  mqtt.publish(BASE_TOPIC "/motion", motion ? "ON" : "OFF", true);
  Serial.printf("[%lu] motion %s\n", millis(), motion ? "ON" : "OFF");
}

void publishHeartbeat() {
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"uptime_s\":%lu,\"rssi\":%d,\"motion\":%d}", millis() / 1000, WiFi.RSSI(), motion);
  mqtt.publish(BASE_TOPIC "/heartbeat", buf);
}

void publishTest(){
  mqtt.publish("xiao", "hello");
  mqtt.publish(BASE_TOPIC "/xiao", "hi :3");
  delay(1000); 
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT_PULLDOWN); // holds the line low if the sensor is unplugged
  // pinMode(LED_PIN, OUTPUT);
  // digitalWrite(LED_PIN, LOW);

  connectWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setKeepAlive(30);

  Serial.println("PIR warming up...");
  while (millis() < PIR_WARMUP_MS) delay(100);

  motion = digitalRead(PIR_PIN);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPir, CHANGE);
  connectMqtt();
}

void loop() {
  if (!mqtt.connected()) {
    if (millis() - lastReconnect > RECONNECT_MS) {
      lastReconnect = millis();
      if (WiFi.status() == WL_CONNECTED) connectMqtt();
    }
  } else {
    mqtt.loop();
  }


  publishTest();
  Serial.println("hello sent");
  if (pirChanged) {
    pirChanged = false;
    bool now = digitalRead(PIR_PIN);

    if (now != motion){
      motion = now;
      Serial.println("MOTION DETECTED");
      Serial.printf("\nIP %s  RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      // digitalWrite(LED_PIN, motion);
      if (mqtt.connected()) publishMotion();// state is re-sent on reconnect
    }
  }

  if (mqtt.connected() && millis() - lastHeartbeat > HEARTBEAT_MS){
    lastHeartbeat = millis();
    publishHeartbeat();
  }
  
}
