#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "DHTesp.h"

// ----------------------------
// Abijith - Device & Wireless Firmware
// ESP32 + Wi-Fi + MQTT Telemetry
// ----------------------------

const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

const char* MQTT_SERVER = "broker.hivemq.com";
const int MQTT_PORT = 1883;

const char* TELEMETRY_TOPIC = "device/telemetry";
const char* COMMAND_TOPIC = "device/commands";

const int DHT_PIN = 15;
const int LIGHT_PIN = 34;

DHTesp dhtSensor;
WiFiClient espClient;
PubSubClient mqttClient(espClient);

int currentMode = 1;
unsigned long publishRateMs = 2000;
unsigned long lastPublish = 0;

void connectWiFi();
void connectMQTT();
void mqttCallback(char* topic, byte* payload, unsigned int length);
void publishTelemetry();
void applyMode(int newMode);
void applyRate(unsigned long newRate);

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(LIGHT_PIN, INPUT);
  dhtSensor.setup(DHT_PIN, DHTesp::DHT22);

  connectWiFi();
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);

  Serial.println("Device firmware started.");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!mqttClient.connected()) {
    connectMQTT();
  }

  mqttClient.loop();

  unsigned long now = millis();
  if (now - lastPublish >= publishRateMs) {
    lastPublish = now;
    publishTelemetry();
  }
}

void connectWiFi() {
  Serial.print("Connecting to Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 6);

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }

  Serial.println(" connected.");
  Serial.print("IP address: ");
  Serial.println(WiFi.localIP());
}

void connectMQTT() {
  while (!mqttClient.connected()) {
    String clientId = "esp32-abijith-" + String(random(0xffff), HEX);
    Serial.print("Connecting to MQTT broker...");

    if (mqttClient.connect(clientId.c_str())) {
      Serial.println(" connected.");
      mqttClient.subscribe(COMMAND_TOPIC);
      Serial.print("Subscribed to: ");
      Serial.println(COMMAND_TOPIC);
    } else {
      Serial.print(" failed, rc=");
      Serial.print(mqttClient.state());
      Serial.println(". Retrying in 2 seconds.");
      delay(2000);
    }
  }
}

void publishTelemetry() {
  TempAndHumidity reading = dhtSensor.getTempAndHumidity();
  int rawLight = analogRead(LIGHT_PIN);

  int lightPercent = map(rawLight, 0, 4095, 0, 100);
  lightPercent = constrain(lightPercent, 0, 100);

  StaticJsonDocument<160> doc;
  doc["temp"] = round(reading.temperature * 10) / 10.0;
  doc["light"] = lightPercent;
  doc["mode"] = currentMode;

  char message[160];
  serializeJson(doc, message);

  bool ok = mqttClient.publish(TELEMETRY_TOPIC, message);

  Serial.print("Telemetry published: ");
  Serial.print(message);
  Serial.print(" | publish=");
  Serial.println(ok ? "OK" : "FAILED");
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("Command received on ");
  Serial.print(topic);
  Serial.print(": ");

  String incoming = "";
  for (unsigned int i = 0; i < length; i++) {
    incoming += (char)payload[i];
  }
  Serial.println(incoming);

  StaticJsonDocument<160> doc;
  DeserializationError error = deserializeJson(doc, incoming);

  if (error) {
    Serial.println("Ignored malformed command JSON.");
    return;
  }

  const char* cmd = doc["cmd"];

  if (cmd == nullptr || !doc.containsKey("value")) {
    Serial.println("Ignored command: missing cmd or value.");
    return;
  }

  if (strcmp(cmd, "MODE") == 0) {
    int requestedMode = doc["value"];
    applyMode(requestedMode);
  } else if (strcmp(cmd, "RATE") == 0) {
    unsigned long requestedRate = doc["value"];
    applyRate(requestedRate);
  } else {
    Serial.println("Ignored command: unknown cmd.");
  }
}

void applyMode(int newMode) {
  if (newMode < 1 || newMode > 3) {
    Serial.println("Invalid MODE value. Allowed values: 1, 2, 3.");
    return;
  }

  currentMode = newMode;

  if (currentMode == 1) {
    publishRateMs = 2000;
  } else if (currentMode == 2) {
    publishRateMs = 1000;
  } else if (currentMode == 3) {
    publishRateMs = 5000;
  }

  Serial.print("Mode updated to ");
  Serial.print(currentMode);
  Serial.print(". New publish rate: ");
  Serial.print(publishRateMs);
  Serial.println(" ms.");
}

void applyRate(unsigned long newRate) {
  if (newRate < 500 || newRate > 10000) {
    Serial.println("Invalid RATE value. Allowed range: 500 to 10000 ms.");
    return;
  }

  publishRateMs = newRate;

  Serial.print("Publish rate updated to ");
  Serial.print(publishRateMs);
  Serial.println(" ms.");
}