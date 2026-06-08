#pragma once

#include <Arduino.h>
#include <SPIFFS.h>
#include "config.h"
#include "mqtt_client.h"

// 
void offlineInit() {
  if (!SPIFFS.begin(true)) {  // true = format if mount fails
    if (mode == MODE_DEV) {
      Serial.println("[SPIFFS] Mount failed!");
    }
    return;
  }
  
  if (mode == MODE_DEV) {
    Serial.printf("[SPIFFS] Mounted. Free: %d bytes / Total: %d bytes\n", SPIFFS.totalBytes() - SPIFFS.usedBytes(), SPIFFS.totalBytes());
  }

  // Count buffered entries
  if (SPIFFS.exists(OFFLINE_FILE)) {
    File f = SPIFFS.open(OFFLINE_FILE, "r");
    int count = 0;
    while (f.available()) {
      String line = f.readStringUntil('\n');
      if (line.length() > 2) count++;
    }
    f.close();
    if (mode == MODE_DEV) {
      if (count > 0) {
        Serial.printf("[SPIFFS] %d buffered measurements pending.\n", count);
      }
    }
  }
}

// Count lines in the buffer file
int offlineBufferCount() {
  if (!SPIFFS.exists(OFFLINE_FILE)) return 0;
  File f = SPIFFS.open(OFFLINE_FILE, "r");
  int count = 0;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    if (line.length() > 2) count++;
  }
  f.close();
  return count;
}

// Save one JSON payload to buffer
void saveToOfflineBuffer(const String &payload) {
  int count = offlineBufferCount();

  if (count >= OFFLINE_MAX_ENTRIES) {
    if (mode == MODE_DEV) {
      Serial.printf("[SPIFFS] Buffer full (%d entries). Dropping oldest.\n", OFFLINE_MAX_ENTRIES);
    }
    // Read all, drop first entry, rewrite
    File f = SPIFFS.open(OFFLINE_FILE, "r");
    String all = "";
    bool first = true;
    while (f.available()) {
      String line = f.readStringUntil('\n');
      if (line.length() > 2) {
        if (first) { first = false; continue; }  // skip oldest
        all += line + "\n";
      }
    }
    f.close();
    File fw = SPIFFS.open(OFFLINE_FILE, "w");
    fw.print(all);
    fw.close();
  }

  // Append new entry
  File f = SPIFFS.open(OFFLINE_FILE, "a");
  if (!f) {
    if (mode == MODE_DEV) {
      Serial.println("[SPIFFS] Cannot open buffer file for writing.");
    }
    return;
  }
  f.println(payload);
  f.close();
  if (mode == MODE_DEV) {
    Serial.printf("[SPIFFS] Buffered. Total entries: %d\n", offlineBufferCount());
  }
}

// Flush all buffered payloads to MQTT when connection restored
void flushOfflineBuffer() {
  if (!SPIFFS.exists(OFFLINE_FILE)) return;

  int count = offlineBufferCount();
  if (count == 0) return;

  if (mode == MODE_DEV) {
    Serial.printf("[SPIFFS] Flushing %d buffered measurements...\n", count);
  }

  File f = SPIFFS.open(OFFLINE_FILE, "r");
  int sent = 0;
  int failed = 0;

  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() < 2) continue;

    if (publishMeasurement(line)) {
      sent++;
      delay(50);  // small gap between publishes
    } else {
      failed++;
      if (mode == MODE_DEV) {
        Serial.println("[SPIFFS] Failed to publish buffered entry.");
      }
      break;  // stop if MQTT lost again
    }
  }
  f.close();

  if (failed == 0) {
    // All sent => delete buffer file
    SPIFFS.remove(OFFLINE_FILE);
    if (mode == MODE_DEV) {
      Serial.printf("[SPIFFS] Flushed %d entries. Buffer cleared.\n", sent);
    }
  } else {
    if (mode == MODE_DEV) {
      Serial.printf("[SPIFFS] Sent %d, %d remaining in buffer.\n", sent, count - sent);
    }
    // TODO: rewrite file without the sent entries
  }
}
