#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <PubSubClient.h>
#include "secrets.h"

#define NODE_ID "Overheat sensor"
#define STATUS_TOPIC "/status"

const char* ca = R"EOF(-----BEGIN CERTIFICATE-----
MIID2TCCAsGgAwIBAgIUOJ8X9RS4TVASQCae5qd1/ObkG2kwDQYJKoZIhvcNAQEL
BQAwfDELMAkGA1UEBhMCVVMxEzARBgNVBAgMCndhc2hpbmd0b24xETAPBgNVBAcM
CHJpY2hsYW5kMQwwCgYDVQQKDANXU1UxEDAOBgNVBAMMB1F1YW50dW0xJTAjBgkq
hkiG9w0BCQEWFmphY29iLmN1bGxpZ2FuQHdzdS5lZHUwHhcNMjYxMTE4MDYzNDU0
WhcNMjgwNDEzMDYzNDU0WjB8MQswCQYDVQQGEwJVUzETMBEGA1UECAwKd2FzaGlu
Z3RvbjERMA8GA1UEBwwIcmljaGxhbmQxDDAKBgNVBAoMA1dTVTEQMA4GA1UEAwwH
UXVhbnR1bTElMCMGCSqGSIb3DQEJARYWamFjb2IuY3VsbGlnYW5Ad3N1LmVkdTCC
ASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALDhbNBG3TiTujeRG9aLXIo5
dNj8aAZi9t4TrgNeEnquZKyRYBCOzjq/5Na4Jn6olOC4KALvaq+F4LuUREjZlf9R
054lHxI7uz0HzuM8SjpOJNdwwYWJRNKkrxGt9qHAUqDuB2T0QLSSQHJhSaIx/xm1
jfraP397Jk88k9CCC0TQf1RLJedZZcbQDkUJBsvv+cX1zzHpw5/K0PkQy0ac06Fd
xWQYVcR+wR1l4iGmgstXj0SoIgzvdtiy/0QEuUyLw6R3TVfgvmBB2mfyCARwc8W9
aWblz8viJ+2qNp4zp6JyOAIDd9YhRFhfwCFR0DXks8NTAM8xdeOQcT56pVQV40kC
AwEAAaNTMFEwHQYDVR0OBBYEFMpSTrDVi2MIUeIRZk3ef6LKE39pMB8GA1UdIwQY
MBaAFMpSTrDVi2MIUeIRZk3ef6LKE39pMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZI
hvcNAQELBQADggEBAJFn4VcLRrQYGEEmZn3pz91n+sm8TgC+nYZBV4YEZTKYCdQ7
fdgdVzWpCeF5iw7zYPOXg+ZItHuOfjRkeTIIKTBJ3X1k9N9nh4S3DEIzXzwMzZ3r
N6h6VhzaMnO4C731MlNxndSWzqgjZGbLqRCk17N2NVYtOcTdxYjCVBkmMd4Bl9UU
O0afwz5vd3TiyqG5POqGcRcIjkjOhvq1B13fCX3jMuPPX5lo8ADchbviC3opQhNS
s+RKZ/qXPaJr9yvf1Or+rBLeH93L4mnK+AiD9YcJCiVV29DDS1hImWIwlQoZZ0hl
tdVJ7+IzPWhEFFqpVBYOq5S1ghzs4JyW+BgQHzY=
-----END CERTIFICATE-----)EOF";

const char* NODE_CERT = R"EOF(-----BEGIN CERTIFICATE-----
MIIDZjCCAk6gAwIBAgIUY0BnLdJvSGL5QkkpobuHakxPhXowDQYJKoZIhvcNAQEL
BQAwfDELMAkGA1UEBhMCVVMxEzARBgNVBAgMCndhc2hpbmd0b24xETAPBgNVBAcM
CHJpY2hsYW5kMQwwCgYDVQQKDANXU1UxEDAOBgNVBAMMB1F1YW50dW0xJTAjBgkq
hkiG9w0BCQEWFmphY29iLmN1bGxpZ2FuQHdzdS5lZHUwHhcNMjYxMjA1MDUxNTU2
WhcNMjcxMjA1MDUxNTU2WjAaMRgwFgYDVQQDDA94aWFvLXBpci1Nc2Vuc2UwggEi
MA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDQvpIlALMPPV4CSXbZB5bFUQXb
vrnmhdWZ4Edo24VkE2aywWHSD8qckgd+pDI8bRn6PBBc3mliCzW8P3i9H5c8Y/7/
kPKZyKko8kds9R27dfEV94J5hCXDfUYIT7dSF3rttGwVjxDshigk+lbaHkJSfnjz
ZSwhdKxiFr/t3gjSLrwlBRrsuIQ6IeYtwmXv1hiCTR+03rqzyChKMaOCuHXujscX
8OHhVTknfPdMY0YF2yKM3gVZkpEjO9pAVjTwVjIdMO4RHA1nzhipd5voFkrgipnR
7SYwPKnGQCVzaLLX1UxltHw6BLGv90a5sWcNat+DUBlVXZu96MWVngORmCA7AgMB
AAGjQjBAMB0GA1UdDgQWBBRrgi3fSCg8DvM95FtUhepSn+tsGjAfBgNVHSMEGDAW
gBTKUk6w1YtjCFHiEWZN3n+iyhN/aTANBgkqhkiG9w0BAQsFAAOCAQEAp6Q9Ih2i
nzVKpj5AVadfl4qI7KTb9MNAVQK0R9g9b49tUOIFup1TsxYxau3qSfkNfSzJuo4t
O+4TbBsuNsu0Zxr1ALbKUpcm1UmUwQK4di0Tr/SnnR6/vgzypiGlnzb31bK7MIRD
G/wQD7WmxKVQ3T3KreY2Jf3wFzYg40063zk0g+8/2F7+tl3mw/Y4qtrdOw17vjlK
pxgmzkJFksDo9CrvNNXD9y5NASzahCm5zOe6KS+Or/uzcWmxa6OZ8u2ISvDSU7Yy
PUf6kntCEobiW1eifB9AiTEN9mUCVGIdPEawdYVfWlIzCpEYymxUVAl4hKcByPgC
Hf27Xar7BH3Guw==
-----END CERTIFICATE-----)EOF";

const char* NODE_KEY = R"EOF(-----BEGIN PRIVATE KEY-----
MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQDQvpIlALMPPV4C
SXbZB5bFUQXbvrnmhdWZ4Edo24VkE2aywWHSD8qckgd+pDI8bRn6PBBc3mliCzW8
P3i9H5c8Y/7/kPKZyKko8kds9R27dfEV94J5hCXDfUYIT7dSF3rttGwVjxDshigk
+lbaHkJSfnjzZSwhdKxiFr/t3gjSLrwlBRrsuIQ6IeYtwmXv1hiCTR+03rqzyChK
MaOCuHXujscX8OHhVTknfPdMY0YF2yKM3gVZkpEjO9pAVjTwVjIdMO4RHA1nzhip
d5voFkrgipnR7SYwPKnGQCVzaLLX1UxltHw6BLGv90a5sWcNat+DUBlVXZu96MWV
ngORmCA7AgMBAAECggEAM3eRM/NgsrS4PYscdPVEjMDl12DGmBpOaIKeSLG7SUnp
S9CXTEIdfA4bL/PO+QwTWBnAFQ23YPePl6r0m3izAq5K/Hsh/Z22a4SU7L3gx0wU
lYxxjIFzCCiWgE0bT2+/nOUbsxMToqWPN1LL4DqOsqVBMA21XEhWila+mqjgduWh
pK9f8u/ZZvDMD9bDJ5zd+oU4vRNJoxn1oGMBdCTUmTNCIoC71n6tNvpeXzckiIZ5
Yt1kleIGv+mwSVXUjxTUvGfNjbU/SpQ+ZwLdI8jkbkq9gM+xLbIYBglBKGza8HfO
6vFPXODaigsoHp9Mmx+DMhtsqtEiuI1zORkRSzjXwQKBgQD5m2nclPb36Qg5jgcY
uurXDwScNPaC8QQp71AgI2fhNMoNPI70wJbPqUk/V5zCDAiSREb1EEqs764B3auV
4sAFewJIviWFXTMGx4Cz3ed2lxeuTcF8GHwEE/JXfemf+T7xXHBr6BlchEjb1zoW
OL2Ufh80V4XNlvJ/zIr/LynA+wKBgQDWFzww5SB3Zj1cWluR7Y23gbJ/5gfwrsUn
iJYGBxKHHbFgVu3CdXzx/IJr3FJLfBuV7R2kqv24VTq+ymOdSbh+SO4Dw6x1DGEt
+/VuPGu178ZGBt9nb1YnmX1CYwDctnoJt73oaIorJge45DPB4U9UrLq5h756xGhW
lhQs5gV5wQKBgQDBD2YICOgkxAdqjOIMTLbLdIA6WfS5PrXbwZAV64yzceM97bMc
t8FuCR/wcFF8/VW73DeN4PYBYLkUFGJc4i9njccsgHYA+x82hSSU+nPHFAJq/RVE
aKOze8IbzfXfmCcJBFin/bNwDZlVANmaynRH4G0+TNvfMnuKQajYy5/d9QKBgHHI
cY4PCJ1Mskn2H/rDxXEFNmgxSoEJcfEb75gOhDNZfZ8VNFIIfTpjGLHYq8hAkqyx
E/MjiatBaPJjwGOk/a/odM99XJfs121IHt3SsPBGGhu3pV5k1uY+9kqlMZ0cQmoN
xJnTjbN3B92lMzjU1YPMNYVLdtnqrwVtyBVAvyJBAoGBAM0hFLl2cREZaBOhgmFW
l65M6BMED1PzH5W447jD8p7RLpXHVtqaB4K61zfXbAIVOMGO2vuz+zC1br6Pvgc1
DxDX8GzHbnGbmbj8ZC9xY+yElQcohttapQ8gaH+7w32Q+GpprPzZPFINsYjHQlEt
VtJ2tJcHcyBHT54JlPzG48pv
-----END PRIVATE KEY-----)EOF";


constexpr uint32_t PIR_WARMUP_MS= 30000;
constexpr uint32_t RECONNECT_MS = 5000;
constexpr uint8_t PIR_PIN = D2;

WiFiClientSecure wifiClient;
PubSubClient mqttClient(wifiClient);

uint32_t lastReconnectTime = 0;
bool motionDetected = false;
volatile bool pirPinChanged = false;

void IRAM_ATTR onPirPinChange() {pirPinChanged = true;}

const char* motionText() {
  if (motionDetected) {
    return "ON";
  }
  return "OFF";
}

void TimeProtocolCall()
{
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  int current = time(nullptr);
  Serial.print("waiting for da time");

  while (current < 1730937600)
  {
    delay(500);
    Serial.print(".");
    current = time(nullptr);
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
    mqttClient.publish(STATUS_TOPIC, "PIR online", true);
    mqttClient.publish("Motion", motionText(), true);
    Serial.println("MQTT connected");
    Serial.println(WiFi.localIP());
  } else{
    Serial.printf("MQTT failed, state=%d\n", mqttClient.state());
  }
  return connected;
}

void publishMotion() {
  mqttClient.publish("Motion", motionText(), true);
  Serial.printf("[%lu] motion %s\n", millis(), motionText());
}

void setup()
{
    Serial.begin(115200);
    wifiClient.setCACert(ca);
    wifiClient.setCertificate(NODE_CERT);
    wifiClient.setPrivateKey(NODE_KEY);

    connectWiFi();

    TimeProtocolCall();

    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setKeepAlive(30);

    Serial.println("PIR warming up...");
    while (millis()< PIR_WARMUP_MS){
        delay(100);
    }

    motionDetected = digitalRead(PIR_PIN);
    attachInterrupt(digitalPinToInterrupt(PIR_PIN), onPirPinChange, CHANGE);
}

void loop()
{
  if (!mqttClient.connected())
  {
    uint32_t timeSinceReconnect = millis() - lastReconnectTime;
    if (timeSinceReconnect > RECONNECT_MS) 
    {
      lastReconnectTime = millis();
      if (WiFi.status() == WL_CONNECTED) 
      {
        connectMqtt();
      }
      else {
        connectWiFi();
      }
    }
  } 
  else 
  {
    mqttClient.loop();
  }

  if (pirPinChanged)
    {
    pirPinChanged = false;
    bool currentReading = digitalRead(PIR_PIN);

    if (currentReading != motionDetected)
    {
      motionDetected = currentReading;
      Serial.println("MOTION DETECTED");
      Serial.printf("\nIP %s  RSSI %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      if (mqttClient.connected()) 
      {
        publishMotion();
      }
    }
  }
}