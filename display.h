#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "config.h"
#include "sensors.h"

// OLED display instance
static Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET);

// Helper function to map float values
float mapfloat(float x, float in_min, float in_max, float out_min, float out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

// Initialize OLED display
void displayInit() {
  if (mode == MODE_DEV) {
    Serial.println("[DISPLAY] Initializing SSD1306 OLED...");
  }
  
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    if (mode == MODE_DEV) {
      Serial.println("[DISPLAY] ERROR: SSD1306 not found at 0x" + String(OLED_ADDRESS, HEX));
    }
    return;
  }
  
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(20, 25);
  display.println("Battery Monitor");
  display.setCursor(30, 38);
  display.println("Starting...");
  display.display();
  
  if (mode == MODE_DEV) {
    Serial.println("[DISPLAY] SSD1306 initialized at 0x" + String(OLED_ADDRESS, HEX));
  }
}

// Display battery information on OLED
void displayBattery(int battery_pct, float voltage) {
  display.clearDisplay();

  // Title
  display.setTextSize(1);
  display.setCursor(25, 0);
  display.println("Battery Monitor");
  display.drawLine(0, 10, 128, 10, SSD1306_WHITE);

  // Voltage
  display.setTextSize(1);
  display.setCursor(0, 14);
  display.print("Voltage : ");
  display.print(voltage, 2);
  display.println(" V");

  // Battery percentage
  display.setTextSize(2);
  display.setCursor(18, 28);
  display.print("Bat: ");
  display.print(battery_pct);
  display.println("%");

  // Battery bar outline + tip
  display.drawRect(14, 52, 104, 12, SSD1306_WHITE);
  display.fillRect(118, 55, 4, 6, SSD1306_WHITE);

  // Battery fill (proportional to percentage)
  int barWidth = map(battery_pct, 0, 100, 0, 100);
  display.fillRect(15, 53, barWidth, 10, SSD1306_WHITE);

  display.display();
}

// Display startup screen
void displayStartup() {
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(10, 15);
  display.println("SMART HELMET");
  display.setCursor(15, 35);
  display.println("v1.0.0");
  display.display();
  delay(1000);
}

// Turn off display (for power saving)
void displayOff() {
  display.clearDisplay();
  display.display();
}
