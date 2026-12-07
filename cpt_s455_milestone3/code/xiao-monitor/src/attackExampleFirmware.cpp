#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <time.h>
#include <PubSubClient.h>
#include "secrets.h"

#define NODE_ID "LEDs"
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
MIIDZTCCAk2gAwIBAgIUY0BnLdJvSGL5QkkpobuHakxPhXkwDQYJKoZIhvcNAQEL
BQAwfDELMAkGA1UEBhMCVVMxEzARBgNVBAgMCndhc2hpbmd0b24xETAPBgNVBAcM
CHJpY2hsYW5kMQwwCgYDVQQKDANXU1UxEDAOBgNVBAMMB1F1YW50dW0xJTAjBgkq
hkiG9w0BCQEWFmphY29iLmN1bGxpZ2FuQHdzdS5lZHUwHhcNMjYxMjA1MDUxMTQx
WhcNMjcxMjA1MDUxMTQxWjAZMRcwFQYDVQQDDA54aWFvLXBpci1zZW5zZTCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBANVBmozK1MN8rntv0ufj+HmFoG6O
siOSwW5yZyzTMgJuzh9PeqQ+CHwi+dAnlo3eXHSPDIxuhX2qKPg6denldz0/kCjm
krEp5i46p7jQtmImLdiFmvrQThw871y0ZDPjah+aerEccEPzaexAztVjAPH7zWu4
01ZqG3+QedsCaYFu47q6/XDvpfZZYOT5KRdBp55bb8Lq2XgVE7GHfITxHVv6lID8
dTCCTwhdLBIhVIM7X1MU5A7q+pWBb6KYBlLb4EHhiZyiviag0AZ2tT8fltJKevhn
Pi+HP4jl1sEtHLqlUQhJI64sAHY4OfQNJgWiWmucR6HaiCSE5y/FJG0aXUECAwEA
AaNCMEAwHQYDVR0OBBYEFDcRN9qLomne6dm6gR1m78uDEUWeMB8GA1UdIwQYMBaA
FMpSTrDVi2MIUeIRZk3ef6LKE39pMA0GCSqGSIb3DQEBCwUAA4IBAQCWAzdCPTAz
3Cmvx4LyG6xM9FkXD4wG4sd6RUsLWiP/UKIrGTaKUOFE0URtrW0J7fx0ok2ItC5S
GrlnfJauK66yTa9I1AsyexKqL/ynCrFo7pS4kl7BiIM00IoCcqJcKzNWX/QFp8Um
zUOxYJm/+Mq06Xt6GsmqU/svhHdnUCF8oQ6R/Ldn4gxfVVyJk+7tAREjPRw5nzP6
KQg9xYgDNrMxbEFwvrigtIbWmGgKhgQUvw1Kd68UCs95f440iu+6xxxI1bWGNvZD
zL5Pe+okw6kTqCO92AXGpatstmb0lN2vdnq7bslTJM0NmMSn47P08DTiTMW8JHB+
BGoKL5gXnVV/
-----END CERTIFICATE-----)EOF";

const char* NODE_KEY = R"EOF(-----BEGIN PRIVATE KEY-----
MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQDVQZqMytTDfK57
b9Ln4/h5haBujrIjksFucmcs0zICbs4fT3qkPgh8IvnQJ5aN3lx0jwyMboV9qij4
OnXp5Xc9P5Ao5pKxKeYuOqe40LZiJi3YhZr60E4cPO9ctGQz42ofmnqxHHBD82ns
QM7VYwDx+81ruNNWaht/kHnbAmmBbuO6uv1w76X2WWDk+SkXQaeeW2/C6tl4FROx
h3yE8R1b+pSA/HUwgk8IXSwSIVSDO19TFOQO6vqVgW+imAZS2+BB4Ymcor4moNAG
drU/H5bSSnr4Zz4vhz+I5dbBLRy6pVEISSOuLAB2ODn0DSYFolprnEeh2ogkhOcv
xSRtGl1BAgMBAAECggEABJYkHkoQeGHamNIHXbBj/C0ZDbeo8iXqXhc8y9SA+1dp
vHenohepdA4GhGkNjmCNaX5YHT8VROYfenM7bPvf7CPNVGvdFM1bY3wkdk+a1JKQ
otsAwcswGuBen4ZLr2gBNMvMPrnnWjbGfOvJ5wH5l7q8KMhxVybyD3TKgiDTpxJy
5o28CBYqE15O6EXMPv9I/9PvMDxsKu5nNGcWiOnDmWlyF5dXUzbngPFgI/yAspwR
T61zJ8Om+mWL/qXa957Ci95SfXGwwnLWp5Qs67T3t7WurhJEF+b6UOgJSYynbPZ0
/XmJI/GkNGT/97N6oRPJ3NcZkTo0oI6I837oKJAwCQKBgQD4kH6KhrZAZKAGDapP
UNnBvs4/9co7mHFetAYBrBoRZFJeXdS1GCJF9y2GO//BOtUWo13ZP2iCIe1jEgp7
9bmuHSWvEDIFkpELLPrL091jXWjvDOem99rnhFpTlWSufphCOErgsC+ipaST+vWw
pchcyShnjcMYF7Q8uX/kemtOXQKBgQDborg16+n/Tv+AsfJmewajeAmYv9lBdAOU
g8OaRJR6or1Hec1oRQNeASJfwSCiPxan520mve1QB/YOKfZRKA7SlejsHilONjwR
Dl4gG//r9H2VC78hIYCIWdg2sQPqztM4Db2sVpFFj7MYLa6Cn29jUi5rsD099v2d
1WB3KtV0NQKBgQDIhZjwG/kPPZ4zA/cvAWSKfmlZA+pf5X0gD08BLlvhR/ODGWMt
rQiJNPzO27xZoCKjnqtpRVQEF2awk69NjVB7/BuYfRI9mJ3WTDUPFh31uTecEecX
tcAtIYLVByIv+wTN9yfA16G2Lrb0gnKOTU+0OruTvrNyzjyi+GsKYRAMKQKBgQCg
U8fklLHbjO82Iq+v316ZNabLuj/9Z5K1dvnyQt2gJ+vDoUYwNzCeDnXpMDGCPktr
haRIA5yYLzeOX1NPKs6nKoc81UeRsEVorfRHvCi1NWP2yPxcUvhgkDUkt1MEtLW6
1Uz/4LFq9drma3JYJ8pH1lXMhnouIX5BGOGyG7J1gQKBgBGdysXejZoA4XsjcOyg
Z2Xmem7VEhnWX9KnqI9FCDHpwAIt43Y14TX+WOCrsCUMhg1EWCjM+abFP9NkT/BG
FkANIECTzBI4OCMG1E3LgrnQHoTINZ2kV1mWQ8XzrXmo3DSk4z1DlgM+l6P5UNIO
dZPUJVtmcObctanawdCb6PgS
-----END PRIVATE KEY-----)EOF";



constexpr uint8_t GREEN_PIN = D8;
constexpr uint8_t RED_PIN = D4;
constexpr uint8_t YELLOW_PIN = D6;
constexpr uint32_t PIR_WARMUP_MS= 30000;
constexpr uint32_t RECONNECT_MS = 5000;

WiFiClientSecure wifiClient;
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
    wifiClient.setCACert(ca);
    wifiClient.setCertificate(NODE_CERT);
    wifiClient.setPrivateKey(NODE_KEY);

    connectWiFi();

    TimeProtocolCall();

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