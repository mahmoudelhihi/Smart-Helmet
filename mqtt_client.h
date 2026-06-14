#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "config.h"
// WiFi and MQTT clients
#include <WiFiClientSecure.h>
// 
static WiFiClientSecure   wifiClient;
static PubSubClient mqttClient(wifiClient);
// wifiClient.setInsecure();

// 
bool connectWiFi() {
  if (mode == MODE_DEV) {
    Serial.printf("[WiFi] Connecting to %s", WIFI_SSID);
    wifiClient.setInsecure();
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_TIMEOUT_MS) {
      if (mode == MODE_DEV) {
        Serial.println("\n[WiFi] Connection timeout.");
      }
      return false;
    }
    if (mode == MODE_DEV) {
      delay(250);
      Serial.print(".");
    }
  }

  if (mode == MODE_DEV) {
    Serial.printf("\n[WiFi] Connected. IP: %s  RSSI: %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }
  return true;
}

// 
bool connectMQTT() {
  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setBufferSize(1024);  // enough for our ~320 byte payload

  if (mode == MODE_DEV) {
    Serial.printf("[MQTT] Connecting to %s:%d as %s", MQTT_BROKER, MQTT_PORT, MQTT_CLIENT_ID);
  }

  unsigned long start = millis();
  while (!mqttClient.connected()) {
    if (millis() - start > MQTT_TIMEOUT_MS) {
      if (mode == MODE_DEV) {
        Serial.printf("\n[MQTT] Connection failed. State: %d\n", mqttClient.state());
      }
      return false;
    }
    if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
      if (mode == MODE_DEV) {
        Serial.println("\n[MQTT] Connected.");
      }
      return true;
    }
    
    if (mode == MODE_DEV) {
      delay(250);
      Serial.print(".");
    }
  }
  return true;
}

// 
bool publishMeasurement(const String &payload) {
  if (!mqttClient.connected()) {
    if (mode == MODE_DEV) {
      Serial.println("[MQTT] Not connected, cannot publish.");
    }
    return false;
  }

  // QoS 1 via retained = false, but PubSubClient only supports QoS 0/1
  // Use publish with retain=false, QoS=1 equivalent behavior
  bool ok = mqttClient.publish(
    MQTT_TOPIC,
    (const uint8_t*)payload.c_str(),
    payload.length(),
    false   // not retained
  );

  if (mode == MODE_DEV) {
    if (ok) {
      Serial.printf("[MQTT] Published %d bytes to %s\n", payload.length(), MQTT_TOPIC);
    } else {
      Serial.println("[MQTT] Publish failed.");
    }
  }

  mqttClient.loop();  // allow ACK processing
  return ok;
}
