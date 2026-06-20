#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "sensors.h"
#include "alerts.h"
#include "config.h"

// 
String buildPayload(const SensorData &d, AlertLevel level) {
  // Size: 512 bytes is enough for this payload
  JsonDocument doc;

  //  Identification 
  doc["device_id"]        = d.device_id;
  // doc["worker_id"]        = d.worker_id;
  doc["firmware_version"] = FIRMWARE_VERSION;
  doc["timestamp"]        = d.timestamp;
  // doc["boot_count"]       = d.boot_count;
  doc["uptime_s"]         = d.uptime_s;
  // doc["local_alert"]      = alertLevelToString(level);

  //  DHT11 
  if (d.dht_valid) {
    doc["temperature_c"] = serialized(String(d.temperature_c, 1));
    doc["humidity_pct"]  = serialized(String(d.humidity_pct,  1));
    // doc["heat_index_c"]  = serialized(String(d.heat_index_c,  1));
  } else {
    doc["temperature_c"] = nullptr;
    doc["humidity_pct"]  = nullptr;
    // doc["heat_index_c"]  = nullptr;
  }

  // MQ-135 
  JsonObject aq = doc["air_quality"].to<JsonObject>();
  if (d.mq135_valid) {
    // aq["raw_adc"]       = d.gas_raw_adc;
    aq["ppm"]           = serialized(String(d.gas_ppm, 1));
    aq["quality_level"] = d.gas_level;
  } else {
    // aq["raw_adc"]       = nullptr;
    aq["ppm"]           = nullptr;
    aq["quality_level"] = "UNKNOWN";
  }

  //  MPU-6050 
  JsonObject motion = doc["motion"].to<JsonObject>();
  if (d.mpu_valid) {
    motion["accel_x"]         = serialized(String(d.accel_x, 3));
    motion["accel_y"]         = serialized(String(d.accel_y, 3));
    motion["accel_z"]         = serialized(String(d.accel_z, 3));
    motion["gyro_x"]          = serialized(String(d.gyro_x,  2));
    motion["gyro_y"]          = serialized(String(d.gyro_y,  2));
    motion["gyro_z"]          = serialized(String(d.gyro_z,  2));
    motion["accel_magnitude"] = serialized(String(d.accel_magnitude, 3));
    // motion["fall_detected"]   = d.fall_detected;
    motion["mpu_temp_c"]      = serialized(String(d.mpu_temp_c, 1));
  } else {
    // motion["fall_detected"]   = false;
    motion["accel_magnitude"] = nullptr;
  }

  //  NEO-6M GPS 
  JsonObject gpsObj = doc["gps"].to<JsonObject>();
  gpsObj["gps_valid"]  = d.gps_valid;
  gpsObj["satellites"] = d.satellites;
  if (d.gps_valid) {
    gpsObj["latitude"]   = serialized(String(d.latitude,   6));
    gpsObj["longitude"]  = serialized(String(d.longitude,  6));
    gpsObj["altitude_m"] = serialized(String(d.altitude_m, 1));
    gpsObj["speed_kmh"]  = serialized(String(d.speed_kmh,  1));
  } else {
    gpsObj["latitude"]   = nullptr;
    gpsObj["longitude"]  = nullptr;
    gpsObj["altitude_m"] = nullptr;
    gpsObj["speed_kmh"]  = nullptr;
  }

  //  System 
  doc["battery_pct"]  = d.battery_pct;
  doc["wifi_rssi_dbm"] = nullptr;  // injected later after WiFi connect

  // Serialize to string
  String output;
  serializeJson(doc, output);
  return output;
}

// Inject RSSI into existing JSON string after WiFi connects
String injectRSSI(const String &payload, int rssi) {
  JsonDocument doc;
  deserializeJson(doc, payload);
  doc["wifi_rssi_dbm"] = rssi;
  String out;
  serializeJson(doc, out);
  return out;
}
