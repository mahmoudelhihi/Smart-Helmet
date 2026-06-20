/*
 *  Smart Helmet Embedded System
 *  Main Firmware : ESP32 DevKit v1
 *  Version : 1.0.0
 */

#include "config.h"
#include "sensors.h"
#include "payload.h"
#include "mqtt_client.h"
#include "alerts.h"
#include "offline.h"
#include "display.h"

//  RTC memory : survives deep sleep
RTC_DATA_ATTR int    bootCount      = 0;
RTC_DATA_ATTR long   uptimeSeconds  = 0;

// 
void setup() {
  if (mode == MODE_DEV) {
    Serial.begin(115200);
    delay(200);
  }
  bootCount++;

  if (mode == MODE_DEV) {
    Serial.printf("\n╔══════════════════════════════╗\n");
    Serial.printf("║  Firmware v1.0.0              ║\n");
    Serial.printf("║  Boot #%d | Uptime: %lds      \n", bootCount, uptimeSeconds);
    Serial.printf("╚══════════════════════════════╝\n\n");
  }
  //  1. Init peripherals 
  alertsInit();       // GPIO buzzer + LEDs
  displayInit();      // OLED display
  sensorsInit();      // I2C (MPU6050), 1-Wire (DHT11), UART2 (GPS)
  offlineInit();      // SPIFFS

  connectWiFi();
  connectMQTT();
}

// 
void loop() {
  //  2. Read all sensors 
  SensorData data = readAllSensors();
  data.uptime_s    = millis() / 1000;
  data.boot_count  = bootCount;

  //  3. Evaluate thresholds => local alert 
  AlertLevel level = evaluateThresholds(data);
  triggerLocalAlert(level);  // buzzer + LED, non-blocking
  
  //  Display battery and sensor status on OLED
  displayBattery(data.battery_pct, data.battery_voltage);

  //  4. Build JSON payload 
  String jsonPayload = buildPayload(data, level);
  if (mode == MODE_DEV) {
    Serial.println("[PAYLOAD] " + jsonPayload);
  }
  //  5. Connect WiFi + MQTT and send 
  if (WiFi.status() == WL_CONNECTED) {
    int rssi = WiFi.RSSI();
    // Inject RSSI into payload
    jsonPayload = injectRSSI(jsonPayload, rssi);

    if (mqttClient.connected()) {
      // Send any buffered offline measurements first
      flushOfflineBuffer();
      // Send current measurement
      publishMeasurement(jsonPayload);
      if (mode == MODE_DEV) {
          Serial.println("[MQTT] Published successfully.");
      }
    } else {
      Serial.println("[OFFLINE] MQTT failed => buffering to SPIFFS.");
      if (mode == MODE_DEV) {
        saveToOfflineBuffer(jsonPayload);
      }
    }
  } else {
    if (mode == MODE_DEV) {
      Serial.println("[OFFLINE] WiFi failed => buffering to SPIFFS.");
    }
    saveToOfflineBuffer(jsonPayload);
  }
  delay(SLEEP_DURATION_SEC * 1000);
}
