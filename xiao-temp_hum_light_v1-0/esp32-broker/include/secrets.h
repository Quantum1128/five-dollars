#pragma once
// this file is in .gitignore
// ESP32 is 2.4 GHz only

// ---------- Station mode (default) ----------
// Broker joins the same Wi-Fi as the XIAO nodes
#define WIFI_SSID "Brelsford_WiFi"
#define WIFI_PASS "tiger046olive"

// ---------- Access point mode ----------
// Use if the Wi-Fi blocks device-to-device traffic (nodes get MQTT state=-2).
// Build the "broker_ap" env; the broker makes its own network and is always at 192.168.4.1.
// Then set the nodes' WIFI_SSID/WIFI_PASS to these and MQTT_HOST to "192.168.4.1".
#define AP_SSID "mqtt-test"
#define AP_PASS "mqtt-test-123"   // 8+ characters
