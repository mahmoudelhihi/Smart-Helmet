#pragma once

#include <Arduino.h>
#include "config.h"
#include "sensors.h"

enum AlertLevel {
  LEVEL_OK      ,
  LEVEL_WARNING ,
  LEVEL_ALERT   ,
  LEVEL_CRITICAL
};

void alertsInit() {
  // GPIO setup
  pinMode(PIN_LED_RED,   OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);

  // Buzzer PWM channel setup
  ledcAttach(PIN_BUZZER, BUZZER_FREQ_HZ, BUZZER_RESOLUTION);

  // Start with green LED ON (system booting)
  digitalWrite(PIN_LED_GREEN, HIGH);
  digitalWrite(PIN_LED_RED,   LOW);
  ledcWrite(PIN_BUZZER, 0);
  if (mode == MODE_DEV) {
    Serial.println("[ALERTS] GPIO initialized.");
  }
}

// Buzzer helpers
void beep(int freq, int durationMs, int pauseMs = 0) {
  ledcWriteTone(BUZZER_CHANNEL, freq);
  delay(durationMs);
  ledcWriteTone(BUZZER_CHANNEL, 0);
  if (pauseMs > 0) delay(pauseMs);
}

// SOS pattern: ... --- ...
void buzzSOS() {
  // S: dot dot dot
  for (int i = 0; i < 3; i++) beep(2000, 150, 100);
  delay(200);
  // O: dash dash dash
  for (int i = 0; i < 3; i++) beep(2000, 400, 100);
  delay(200);
  // S: dot dot dot
  for (int i = 0; i < 3; i++) beep(2000, 150, 100);
}

void buzzWarning() {
  // 1 short beep
  beep(1500, 200);
}

void buzzAlert() {
  // 3 fast beeps
  for (int i = 0; i < 3; i++) beep(2000, 200, 150);
}

// LED helpers
void blinkLED(int pin, int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(pin, HIGH);
    delay(onMs);
    digitalWrite(pin, LOW);
    delay(offMs);
  }
}

// Threshold evaluation
AlertLevel evaluateThresholds(const SensorData &d) {
  AlertLevel level = LEVEL_OK;

  // Fall detection (always CRITICAL) 
  if (d.fall_detected) {
    if (mode == MODE_DEV) {
      Serial.println("[ALERT]  CRITICAL  Fall detected!");
    }
    return LEVEL_CRITICAL;
  }

  // Gas / air quality 
  if (d.mq135_valid) {
    if (d.gas_ppm >= THRESH_GAS_CRITICAL) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT]  CRITICAL  Gas: %.1f ppm (≥%d)\n", d.gas_ppm, THRESH_GAS_CRITICAL);
      }
      level = LEVEL_CRITICAL;
    } else if (d.gas_ppm >= THRESH_GAS_ALERT && level < LEVEL_ALERT) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT]  ALERT  Gas: %.1f ppm (≥%d)\n", d.gas_ppm, THRESH_GAS_ALERT);
      }
      level = LEVEL_ALERT;
    } else if (d.gas_ppm >= THRESH_GAS_WARNING && level < LEVEL_WARNING) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT]  WARNING  Gas: %.1f ppm (≥%d)\n", d.gas_ppm, THRESH_GAS_WARNING);
      }
      level = LEVEL_WARNING;
    }
  }

  //  Temperature 
  if (d.dht_valid) {
    float t = d.temperature_c;  // use heat index, not raw temp
    if (t >= THRESH_TEMP_CRITICAL && level < LEVEL_CRITICAL) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT] CRITICAL Heat index: %.1f°C (≥%.0f)\n", t, THRESH_TEMP_CRITICAL);
      }
      level = LEVEL_CRITICAL;
    } else if (t >= THRESH_TEMP_ALERT && level < LEVEL_ALERT) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT] ALERT Heat index: %.1f°C (≥%.0f)\n", t, THRESH_TEMP_ALERT);
      }
      level = LEVEL_ALERT;
    } else if (t >= THRESH_TEMP_WARNING && level < LEVEL_WARNING) {
      if (mode == MODE_DEV) {
        Serial.printf("[ALERT] WARNING Temp: %.1f°C (≥%.0f)\n", t, THRESH_TEMP_WARNING);
      }
      level = LEVEL_WARNING;
    }
  }

  //  Battery 
  if (d.battery_pct <= THRESH_BATTERY_EMPTY && level < LEVEL_CRITICAL) {
    if (mode == MODE_DEV) {
      Serial.printf("[ALERT] CRITICAL Battery: %d%% (≤%d%%)\n", d.battery_pct, THRESH_BATTERY_EMPTY);
    }
    level = LEVEL_CRITICAL;
  } else if (d.battery_pct <= THRESH_BATTERY_LOW && level < LEVEL_WARNING) {
    if (mode == MODE_DEV) {
      Serial.printf("[ALERT] WARNING Battery: %d%% (≤%d%%)\n", d.battery_pct, THRESH_BATTERY_LOW);
    }
    level = LEVEL_WARNING;
  }

  if (level == LEVEL_OK) {
    if (mode == MODE_DEV) {
      Serial.println("[ALERT] All values within safe range.");
    }
  }

  return level;
}

// Trigger physical alert based on level
void triggerLocalAlert(AlertLevel level) {
  // Turn off everything first
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_RED,   LOW);
  ledcWrite(PIN_BUZZER, 0);

  switch (level) {
    case LEVEL_OK:
      // Green LED solid ON
      digitalWrite(PIN_LED_GREEN, HIGH);
      break;

    case LEVEL_WARNING:
      // Green LED blink x2, 1 short beep
      blinkLED(PIN_LED_GREEN, 2, 200, 200);
      digitalWrite(PIN_LED_GREEN, HIGH);
      buzzWarning();
      break;

    case LEVEL_ALERT:
      // Red LED solid ON, 3 fast beeps
      digitalWrite(PIN_LED_RED, HIGH);
      buzzAlert();
      break;

    case LEVEL_CRITICAL:
      // Red LED rapid blink + SOS buzzer
      blinkLED(PIN_LED_RED, 3, 150, 100);
      buzzSOS();
      // Keep red LED ON continuously after SOS
      digitalWrite(PIN_LED_RED, HIGH);
      break;
  }
  if (mode == MODE_DEV) {
    Serial.printf("[ALERTS] Local alert triggered: level %d\n", (int)level);
  }
}

// Turn off all actuators (called before deep sleep)
void alertsOff() {
  ledcWrite(BUZZER_CHANNEL, 0);
  ledcDetach(PIN_BUZZER);
  // Keep green LED on during sleep to show system is alive
  digitalWrite(PIN_LED_GREEN, HIGH);
  digitalWrite(PIN_LED_RED,   LOW);
}

// String helper for MQTT payload
String alertLevelToString(AlertLevel level) {
  switch (level) {
    case LEVEL_OK:       return "LOW";
    case LEVEL_WARNING:  return "WARNING";
    case LEVEL_ALERT:    return "ALERT";
    case LEVEL_CRITICAL: return "CRITICAL";
    default:             return "UNKNOWN";
  }
}
