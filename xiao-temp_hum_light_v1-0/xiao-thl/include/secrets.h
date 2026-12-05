#pragma once
//this file is in .gitignore
// ESP32-C3 is 2.4 GHz only

#define WIFI_SSID "Brelsford_WiFi" //"your-ssid"
#define WIFI_PASS "tiger046olive" //"your-password"

// Pi's static/reserved IP. Plain DNS names work while .local (mDNS) may not.
#define MQTT_HOST "172.20.6.180" //"172.20.3.43" jake's
#define MQTT_PORT 1883
#define MQTT_USER "" // leave "" for anonymous
#define MQTT_PASS ""

#define UDP_HOST "192.168.1.50"
#define UDP_PORT 5005
