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

// The MQTT topics this board publishes to, e.g. "home/xiao-pir/status"
#define STATUS_TOPIC BASE_TOPIC "/status"
#define MOTION_TOPIC BASE_TOPIC "/motion"
#define HEARTBEAT_TOPIC BASE_TOPIC "/heartbeat"
#define TEST_TOPIC BASE_TOPIC "/xiao"

constexpr uint32_t HEARTBEAT_MS = 60000;
constexpr uint32_t PIR_WARMUP_MS= 30000; //AM312 output fluxtuates on startup (may change based on testing)
constexpr uint32_t RECONNECT_MS = 5000;

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

// Set to true by the interrupt when the PIR pin changes
// volatile because the variable is changed inside an interrupt and read inside loop()
volatile bool pirPinChanged = false;
// The last motion state known(when detected will turn true for 2sec)
bool motionDetected = false;
// The time since last sent a heartbeat/last tried to reconnect
uint32_t lastHeartbeatTime = 0;
uint32_t lastReconnectTime = 0;

// interrupt function
void IRAM_ATTR onPirPinChange() {pirPinChanged = true;}

const char* motionText() {
  if (motionDetected) {
    return "ON";
  }
  return "OFF";
}

void connectWiFi(){
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("WiFi");

  // prints '.' until WiFi is connected
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print('.');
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
  // The last four values are: 
  // 1)the topic, 2)quality of service, 3)retained bool, and 4)message the broker sends for the node if it vanishes
  bool connected = mqttClient.connect(NODE_ID, mqttUser, mqttPass, STATUS_TOPIC, 1, true, "offline");
  if (connected){
    mqttClient.publish(STATUS_TOPIC, "online", true);
    mqttClient.publish(MOTION_TOPIC, motionText(), true);
    Serial.println("MQTT connected");
  } else{
    Serial.printf("MQTT failed, state=%d\n", mqttClient.state());
  }
  return connected;
}

void publishMotion() {
  mqttClient.publish(MOTION_TOPIC, motionText(), true);
  Serial.printf("[%lu] motion %s\n", millis(), motionText());
}

void publishHeartbeat() {
  // small JSON message
  char message[96];
  uint32_t uptimeSeconds = millis() / 1000;
  snprintf(message, sizeof(message), "{\"uptime_s\":%lu,\"rssi\":%d,\"motion\":%d}", uptimeSeconds, WiFi.RSSI(), motionDetected);
  mqttClient.publish(HEARTBEAT_TOPIC, message);
}

void publishTest(){
  mqttClient.publish("xiao", "hello");
  mqttClient.publish(TEST_TOPIC, "hi :3");
  delay(1000); 
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT_PULLDOWN); // holds the line low if the sensor is unplugged
  // pinMode(LED_PIN, OUTPUT);
  // digitalWrite(LED_PIN, LOW);

  connectWiFi();
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setKeepAlive(30);

  Serial.println("PIR warming up...");
  while (millis()< PIR_WARMUP_MS){
    delay(100);
  }

  // read starting state, interrupt whenever the pin changes
  motionDetected = digitalRead(PIR_PIN);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPirPinChange, CHANGE);
  connectMqtt();
}

void loop() {
  if (!mqttClient.connected()){
    uint32_t timeSinceReconnect = millis() - lastReconnectTime;
    if (timeSinceReconnect > RECONNECT_MS) {
      lastReconnectTime = millis();
      if (WiFi.status() == WL_CONNECTED) {
        connectMqtt();
      }
    }
  } else {
    mqttClient.loop();
  }


  publishTest();
  Serial.println("hello sent");
  if (pirPinChanged){
    pirPinChanged = false;
    bool currentReading = digitalRead(PIR_PIN);

    // determine if motion is detected
    if (currentReading != motionDetected){
      motionDetected = currentReading;
      Serial.println("MOTION DETECTED");
      Serial.printf("\nIP %s  RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      // digitalWrite(LED_PIN, motion);
      if (mqttClient.connected()) {// state is re-sent on reconnect
        publishMotion();
      }
    }
  }

  // Send a heartbeat once every HEARTBEAT_MS so we can tell the board is still alive
  uint32_t timeSinceHeartbeat=millis() -lastHeartbeatTime;
  if (mqttClient.connected() && timeSinceHeartbeat>HEARTBEAT_MS){
    lastHeartbeatTime = millis();
    publishHeartbeat();
  }
  
}