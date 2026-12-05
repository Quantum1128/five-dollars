/* ===== THIS VERSION IS UNENCRYPTED ===== */
// XIAO ESP32-C3 + AM312 PIR + test button
// v1-3: pressing the button on D1 counts as motion for BUTTON_MOTION_MS (publishes ON, then OFF),
//       so the whole MQTT path can be tested without waving at the sensor.

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"

// Pins
constexpr uint8_t PIR_PIN = D2;
constexpr uint8_t BUTTON_PIN = D1; // button to GND, 10k pull-up to 3V3 (same wiring as the temp/hum/light node)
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
constexpr uint32_t BUTTON_MOTION_MS = 2000; // how long a button press counts as motion (about the AM312's hold time)

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

// Set to true by the interrupt when the PIR pin changes
// volatile because the variable is changed inside an interrupt and read inside loop()
volatile bool pirPinChanged = false;
// Set to true by the interrupt when the button is pressed
volatile bool buttonPressed = false;
// The last motion state published (PIR OR button)
bool motionDetected = false;
// What the PIR pin currently reads (high for ~2sec when it sees motion)
bool pirActive = false;
// True for BUTTON_MOTION_MS after the last button press
bool buttonActive = false;
uint32_t buttonPressTime = 0;
// The time since last sent a heartbeat/last tried to reconnect
uint32_t lastHeartbeatTime = 0;
uint32_t lastReconnectTime = 0;

// interrupt function
void IRAM_ATTR onPirPinChange() {pirPinChanged = true;}
void IRAM_ATTR onButtonPress() {buttonPressed = true;}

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
  pinMode(BUTTON_PIN, INPUT_PULLUP); // backup for the external 10k pull-up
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
  pirActive = digitalRead(PIR_PIN);
  motionDetected = pirActive;
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPirPinChange, CHANGE);
  // button pulls the pin LOW when pressed
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButtonPress, FALLING);
  connectMqtt();
}

void loop() {
  if (!mqttClient.connected()){
    // not connected, try again
    uint32_t timeSinceReconnect = millis() - lastReconnectTime;
    if (timeSinceReconnect > RECONNECT_MS) {
      lastReconnectTime = millis();
      if (WiFi.status() == WL_CONNECTED) {
        connectMqtt();
      }
    }
  } else {
    // connected, let the MQTT loop in background
    mqttClient.loop();
  }


  publishTest();
  Serial.println("hello sent");
  if (pirPinChanged){
    pirPinChanged = false;
    pirActive = digitalRead(PIR_PIN);
  }

  if (buttonPressed){
    buttonPressed = false;
    // each press (and any contact bounce) just restarts the window, so no debounce needed
    buttonActive = true;
    buttonPressTime = millis();
    Serial.println("BUTTON PRESSED (test trigger)");
  }
  if (buttonActive && millis() - buttonPressTime > BUTTON_MOTION_MS){
    buttonActive = false;
  }

  // motion = the PIR sees something OR the button was pressed recently
  bool currentMotion = pirActive || buttonActive;
  if (currentMotion != motionDetected){
    motionDetected = currentMotion;
    if (motionDetected) {
      Serial.printf("MOTION DETECTED (%s)\n", pirActive ? "PIR" : "button");
    } else {
      Serial.println("MOTION ENDED");
    }
    // digitalWrite(LED_PIN, motion);
    if (mqttClient.connected()) {// state is re-sent on reconnect
      publishMotion();
    }
  }

  // Send a heartbeat once every HEARTBEAT_MS so we can tell the board is still alive
  uint32_t timeSinceHeartbeat=millis() -lastHeartbeatTime;
  if (mqttClient.connected() && timeSinceHeartbeat>HEARTBEAT_MS){
    lastHeartbeatTime = millis();
    publishHeartbeat();
  }
  
}