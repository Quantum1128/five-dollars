#pragma once
//this file is in .gitignore
// ESP32-C3 is 2.4 GHz only

#define WIFI_SSID "Brelsford_WiFi" //"your-ssid"
#define WIFI_PASS "state297smiley" //"your-password"

// Pi's static/reserved IP. Plain DNS names work while .local (mDNS) may not.
#define MQTT_HOST "172.20.3.43"
#define MQTT_PORT 8883
#define MQTT_USER "" // leave "" for anonymous
#define MQTT_PASS ""

//old:  #define UDP_HOST "192.168.1.50"
// old: #define UDP_PORT 5005