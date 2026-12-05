// XIAO ESP32-C3 + AM312 PIR -> plain UDP (no broker)
//
// Sends one JSON datagram per motion edge plus a heartbeat every 60 s:
//   {"node":"xiao-pir","event":"motion","motion":1,"seq":12,"uptime_s":345,"rssi":-58}
// UDP is fire-and-forget; each motion event is sent 3x (same seq) so the
// listener can de-duplicate. Run pi/udp_listener.py on the Pi to receive.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "secrets.h"

constexpr uint8_t PIR_PIN = D2;   // GPIO4  (AM312 OUT)
constexpr uint8_t LED_PIN = D3;   // GPIO5  (optional status LED)

#define NODE_ID "xiao-pir"
constexpr uint32_t HEARTBEAT_MS  = 60000;
constexpr uint32_t PIR_WARMUP_MS = 30000;
constexpr uint8_t  REPEATS       = 3;

WiFiUDP udp;
IPAddress target;

volatile bool pirChanged = false;
bool     motion        = false;
uint32_t seq           = 0;
uint32_t lastHeartbeat = 0;

void IRAM_ATTR onPir() { pirChanged = true; }

void sendPacket(const char* event, uint8_t repeats) {
  if (WiFi.status() != WL_CONNECTED) return;
  char buf[160];
  int n = snprintf(buf, sizeof(buf),
      "{\"node\":\"%s\",\"event\":\"%s\",\"motion\":%d,\"seq\":%lu,\"uptime_s\":%lu,\"rssi\":%d}",
      NODE_ID, event, motion, seq, millis() / 1000, WiFi.RSSI());
  for (uint8_t i = 0; i < repeats; i++) {
    udp.beginPacket(target, UDP_PORT);
    udp.write(reinterpret_cast<const uint8_t*>(buf), n);
    udp.endPacket();
    if (i + 1 < repeats) delay(20);
  }
  Serial.println(buf);
  seq++;
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT_PULLDOWN);
  pinMode(LED_PIN, OUTPUT);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(250); Serial.print('.'); }
  Serial.printf("\nIP %s\n", WiFi.localIP().toString().c_str());

  if (!target.fromString(UDP_HOST)) WiFi.hostByName(UDP_HOST, target);
  udp.begin(UDP_PORT);  // local port; not strictly needed for sending

  Serial.println("PIR warming up...");
  while (millis() < PIR_WARMUP_MS) delay(100);

  motion = digitalRead(PIR_PIN);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPir, CHANGE);
  sendPacket("boot", 1);
}

void loop() {
  if (pirChanged) {
    pirChanged = false;
    bool now = digitalRead(PIR_PIN);
    if (now != motion) {
      motion = now;
      digitalWrite(LED_PIN, motion);
      sendPacket("motion", REPEATS);
    }
  }

  if (millis() - lastHeartbeat > HEARTBEAT_MS) {
    lastHeartbeat = millis();
    sendPacket("heartbeat", 1);
  }
  delay(5);
}
