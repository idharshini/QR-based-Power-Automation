#include <Arduino.h>
#include <WiFi.h>
#include <MQTT.h>
#include <ArduinoJson.h>
#include <HttpUpdate.h>

// ---- WiFi Credentials ----
const char* ssid = "DHA";
const char* password = "12345678";

// ---- MQTT Broker ----
//const char* mqtt_server = " 192.168.89.148";
IPAddress mqtt_server(192, 168, 89, 148);

String deviceId = "D0005";
String roomId   = "R0005";
String clientId = "clsrm-" + String(deviceId);

// ---- MQTT Topics ----
String subTopic    = "qrpower/" + String(roomId) + "/" + String(deviceId);
String pubTopic    = "qrpower/" + String(deviceId) + "/" + String(roomId);
String statusTopic = "qrpower/" + String(deviceId) + "/status";

// ---- Hardware Pins ----
const int outputPin     = 26;
const int buzzerPin     = 13;
const int warningLEDPin = 15;
const int wifiLEDPin    = 32;

// ---- Timers ----
const int warnDuration = 10;  // seconds before power off
float durationRemaining = 0;
unsigned long durationSetTime = 0;
int lastStatus = 0;

// ---- Global Objects ----
WiFiClient wifiClient;
MQTTClient mqtt;
JsonDocument json;

// ---- OTA Update ----
void update() {
  //String url = "http://cibikomberi.local:8080/thing/update/677367065ee782724fdba1a4?version=1";
  //httpUpdate.update(wifiClient, url);
}

// ---- Parse Incoming MQTT Message ----
void parseDataFromMessage(String message) {
  DeserializationError error = deserializeJson(json, message);
  if (!error) {
    durationRemaining = json["minutes"].as<float>() * 60;
    durationSetTime = millis();

    if (durationRemaining > 0) {
      JsonDocument publishDoc;
      publishDoc["device_id"] = deviceId;
      publishDoc["status"] = 1;
      mqtt.publish(pubTopic.c_str(), publishDoc.as<String>().c_str());
    }
  }
}

// ---- MQTT Message Callback ----
void MqttCallback(String &topic, String &payload) {
  Serial.print("Msg[");
  Serial.print(topic);
  Serial.print("] ");
  Serial.println(payload);

  parseDataFromMessage(payload);
}

// ---- Connect to MQTT ----
void connectMqtt() {
  int tries = 5;
  while (!mqtt.connected() && tries > 0) {
    Serial.print("MQTT..");
    mqtt.setWill(statusTopic.c_str(), "device disconnected", true, 1);

    if (mqtt.connect(clientId.c_str())) {
      Serial.println("MQTT ok");
      mqtt.publish(statusTopic.c_str(), "device connected", true, 1);
      mqtt.subscribe(subTopic);
      Serial.println("Subscribed to: " + subTopic);
    } else {
      Serial.println("fail");
    }
    tries--;
  }
}

// ---- Setup ----
void setup() {
  Serial.begin(9600);

  pinMode(outputPin, OUTPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(warningLEDPin, OUTPUT);
  pinMode(wifiLEDPin, OUTPUT);

  digitalWrite(outputPin, LOW);
  digitalWrite(buzzerPin, LOW);
  digitalWrite(warningLEDPin, LOW);
  digitalWrite(wifiLEDPin, LOW);

  // Connect WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected. IP: " + WiFi.localIP().toString());
  digitalWrite(wifiLEDPin, HIGH);

  // Connect MQTT
  mqtt.begin(mqtt_server, 1883, wifiClient);
  mqtt.onMessage(MqttCallback);
  connectMqtt();
}

// ---- Loop ----
void loop() {
  if (!mqtt.connected()) {
    connectMqtt();
  }
  mqtt.loop();

  if (WiFi.status() == WL_CONNECTED) {
    update();
  }

  float elapsedTimeSinceLastMessage = (millis() - durationSetTime) / 1000;
  if (elapsedTimeSinceLastMessage < durationRemaining) {
    lastStatus = 1;
    digitalWrite(outputPin, HIGH);
    Serial.println("Time left: " + String(durationRemaining - elapsedTimeSinceLastMessage));
  } else {
    digitalWrite(outputPin, LOW);
    Serial.println("off");
  }

  // Warning before power off
  if ((durationRemaining - elapsedTimeSinceLastMessage) < warnDuration &&
      (durationRemaining - elapsedTimeSinceLastMessage) > 0) {
    Serial.println("About to off");
    digitalWrite(buzzerPin, HIGH);
    digitalWrite(warningLEDPin, HIGH);
  } else {
    digitalWrite(buzzerPin, LOW);
    digitalWrite(warningLEDPin, LOW);
  }

  delay(500);

  // Send ack when switching OFF
  if (lastStatus == 1 && durationRemaining - elapsedTimeSinceLastMessage <= 0) {
    JsonDocument publishDoc;
    publishDoc["device_id"] = deviceId;
    publishDoc["status"] = 0;
    mqtt.publish(pubTopic.c_str(), publishDoc.as<String>().c_str());
    lastStatus = 0;
  }
}
