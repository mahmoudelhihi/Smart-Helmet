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
  uptimeSeconds += SLEEP_DURATION_SEC;

  if (mode == MODE_DEV) {
    Serial.printf("\n╔══════════════════════════════╗\n");
    Serial.printf("║  Firmware v1.0.0              ║\n");
    Serial.printf("║  Boot #%d | Uptime: %lds      \n", bootCount, uptimeSeconds);
    Serial.printf("╚══════════════════════════════╝\n\n");
  }
  //  1. Init peripherals 
  alertsInit();       // GPIO buzzer + LEDs
  displayInit();      // OLED display
  sensorsInit();      // I2C (MPU6050), 1-Wire (DHT22), UART2 (GPS)
  offlineInit();      // SPIFFS

  //  2. Read all sensors 
  SensorData data = readAllSensors();
  data.uptime_s    = uptimeSeconds;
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
  if (connectWiFi()) {
    int rssi = WiFi.RSSI();
    // Inject RSSI into payload
    jsonPayload = injectRSSI(jsonPayload, rssi);

    if (connectMQTT()) {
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
    WiFi.disconnect(true);
  } else {
    if (mode == MODE_DEV) {
      Serial.println("[OFFLINE] WiFi failed => buffering to SPIFFS.");
    }
    saveToOfflineBuffer(jsonPayload);
  }

  //  6. Deep sleep 
  alertsOff();   // ensure buzzer/LED are off before sleep
  displayOff();  // turn off OLED display for power saving
                 // (critical alerts keep LED on via GPIO hold)
  if (mode == MODE_DEV) {
    Serial.printf("[SLEEP] Going to deep sleep for %d seconds...\n\n", SLEEP_DURATION_SEC);
    Serial.flush();
  }
  esp_sleep_enable_timer_wakeup((uint64_t)SLEEP_DURATION_SEC * 1000000ULL);
  esp_deep_sleep_start();
}

// 
void loop() {
  // Never reached => ESP32 restarts after deep sleep wakeup
}
