#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <PubSubClient.h>
#include "secrets2.h"

#define NODE_ID "LEDs"
#define STATUS_TOPIC "/status"

constexpr uint8_t GREEN_PIN = D8;
constexpr uint8_t RED_PIN = D4;
constexpr uint8_t YELLOW_PIN = D6;
constexpr uint32_t PIR_WARMUP_MS= 30000;
constexpr uint32_t RECONNECT_MS = 5000;

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

uint32_t lastReconnectTime = 0;

void onReceive(char* topic, byte* payload, unsigned int size)
{
    if(!strcmp(topic, "BrokerTemp"))
    {
        char buffer[64];
        char bufferS[16];
        unsigned int length = (size < sizeof(buffer) - 1) ?  size : (sizeof(buffer) - 1); 
        memcpy(buffer, payload, length);
        buffer[length] = '\0';

        float temp = atof(buffer);
        dtostrf(temp, 0, 2, bufferS);
        Serial.println(bufferS);

        if (temp < 50)
        {
            digitalWrite(GREEN_PIN, HIGH);
            delay(1000);
            digitalWrite(GREEN_PIN, LOW);
        }
        else
        {
            digitalWrite(RED_PIN, HIGH);
            delay(1000);
            digitalWrite(RED_PIN, LOW);
        }
    }

    if(!strcmp(topic, "Motion"))
    {
      digitalWrite(YELLOW_PIN, HIGH);
      delay(500);
      digitalWrite(YELLOW_PIN, LOW);
    }
}

void connectWiFi(){
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
 
  Serial.print("WiFi");

  WiFi.begin(WIFI_SSID, WIFI_PASS);

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(WiFi.status());
  }
  Serial.printf("\nIP %s RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

bool connectMqtt(){
  const char* mqttUser = nullptr;
  if (strlen(MQTT_USER) > 0) {
    mqttUser = MQTT_USER;
  }
  const char* mqttPass = nullptr;
  if (strlen(MQTT_PASS) > 0) {
    mqttPass = MQTT_PASS;
  }
  bool connected = mqttClient.connect(NODE_ID, mqttUser, mqttPass, STATUS_TOPIC, 1, true, "offline");
  if (connected){
    mqttClient.subscribe("BrokerTemp");
    mqttClient.subscribe("Motion");
    mqttClient.publish(STATUS_TOPIC, "Overheat sensor online", true);
    Serial.println("MQTT connected");
    Serial.println(WiFi.localIP());
  } else{
    Serial.printf("MQTT failed, state=%d\n", mqttClient.state());
  }
  return connected;
}

void setup()
{
    Serial.begin(115200);

    pinMode(RED_PIN, OUTPUT);
    pinMode(GREEN_PIN, OUTPUT);
    pinMode(YELLOW_PIN, OUTPUT);

    connectWiFi();
    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setKeepAlive(30);
    mqttClient.setCallback(onReceive);

    Serial.println("PIR warming up...");
    while (millis()< PIR_WARMUP_MS){
        delay(100);
    }
}

void loop()
{
  if (!mqttClient.connected()){
    uint32_t timeSinceReconnect = millis() - lastReconnectTime;
    if (timeSinceReconnect > RECONNECT_MS) {
      lastReconnectTime = millis();
      if (WiFi.status() == WL_CONNECTED) {
        connectMqtt();
      }
      else {
        connectWiFi();
      }
    }
  } else {
    mqttClient.loop();
  }
}