#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <DHT.h>
#include <MPU6050.h>
#include <TinyGPSPlus.h>
#include <HardwareSerial.h>
#include "config.h"

// Sensor data structure
struct SensorData {
  // Identity 
  String  device_id        = DEVICE_ID;
  // String  worker_id        = WORKER_ID;
  long    timestamp        = 0;
  int     boot_count       = 0;
  long    uptime_s         = 0;

  // DHT22 
  float   temperature_c    = -999;
  float   humidity_pct     = -999;
  // float   heat_index_c     = -999;
  bool    dht_valid        = false;

  // MQ-135 
  // int     gas_raw_adc      = 0;
  float   gas_ppm          = 0;
  String  gas_level        = "UNKNOWN";
  bool    mq135_valid      = false;

  // MPU-6050 
  float   accel_x          = 0;
  float   accel_y          = 0;
  float   accel_z          = 0;
  float   gyro_x           = 0;
  float   gyro_y           = 0;
  float   gyro_z           = 0;
  float   accel_magnitude  = 0;
  bool    fall_detected    = false;
  float   mpu_temp_c       = 0;
  bool    mpu_valid        = false;

  // NEO-6M GPS 
  double  latitude         = 0;
  double  longitude        = 0;
  double  altitude_m       = 0;
  float   speed_kmh        = 0;
  int     satellites       = 0;
  bool    gps_valid        = false;

  // System 
  float   battery_voltage  = 0;
  int     battery_pct      = 0;
  int     wifi_rssi        = 0;
};

// Static instances (initialized once in sensorsInit)
static DHT           dht(PIN_DHT22, DHT22);
static MPU6050       mpu;
static TinyGPSPlus   gps;
static HardwareSerial gpsSerial(2);  // UART2

// Fall detection state stored in RTC memory to survive sleep
RTC_DATA_ATTR bool   _freeFallFlag     = false;
RTC_DATA_ATTR long   _freeFallTime     = 0;

// 
void sensorsInit() {
  if (mode == MODE_DEV) {
    Serial.println("[SENSORS] Initializing...");
  }
  // DHT22
  dht.begin();
  if (mode == MODE_DEV) {
    Serial.println("[DHT22] Ready on GPIO" + String(PIN_DHT22));
  }

  // MPU-6050 via I2C
  Wire.begin(PIN_MPU_SDA, PIN_MPU_SCL);
  mpu.initialize();
  if (mpu.testConnection()) {
    if (mode == MODE_DEV) {
      Serial.println("[MPU6050] Connected at 0x68");
    }
  } else {
    if (mode == MODE_DEV) {
      Serial.println("[MPU6050] ERROR: Not found on I2C bus!");
    }
  }

  // NEO-6M GPS via UART2
  gpsSerial.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  if (mode == MODE_DEV) {
    Serial.println("[NEO-6M] UART2 started at " + String(GPS_BAUD) + " baud");

    Serial.println("[SENSORS] Init complete.\n");
  }
}

// DHT22  Temperature and humidity
void readDHT22(SensorData &d) {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println("[DHT22] Read failed  NaN returned");
    d.dht_valid = false;
    return;
  }

  d.temperature_c = t;
  d.humidity_pct  = h;
  // d.heat_index_c  = dht.computeHeatIndex(t, h, false);
  d.dht_valid     = true;

  if (mode == MODE_DEV) {
    Serial.printf("[DHT22] Temp: %.1f°C  Humidity: %.1f%% ", t, h);
  }
}

// MQ-135  Gas / air quality
// Simplified conversion: Rs/R0 curve for NH3/CO2 mix
// For precise ppm, use MQUnifiedsensor library with full calibration
float adcToPPM(int rawADC) {
  if (rawADC <= 0) return 0;
  // Convert ADC to sensor voltage
  float voltage = (rawADC / BATT_ADC_MAX) * MQ135_VREF;
  // Calculate Rs (sensor resistance)
  float rs = MQ135_RL * (MQ135_VREF - voltage) / voltage;
  if (rs <= 0) return 0;
  // Rs/R0 ratio
  float ratio = rs / MQ135_R0;
  // Log-linear approximation from MQ-135 datasheet curve
  // ppm ≈ a * (Rs/R0)^b  (for air quality / CO2+NH3 combined)
  float ppm = 116.602 * pow(ratio, -2.769);
  return max(0.0f, ppm);
}

void readMQ135(SensorData &d) {
  // Take 5 samples and average to reduce ADC noise
  long sum = 0;
  for (int i = 0; i < 5; i++) {
    sum += analogRead(PIN_MQ135_ADC);
    delay(10);
  }
  long raw_adc = sum / 5;
  d.gas_ppm     = adcToPPM(raw_adc);
  d.mq135_valid = true;

  // Classify
  if      (d.gas_ppm <= 10)                   d.gas_level = "GOOD";
  else if (d.gas_ppm <= THRESH_GAS_WARNING)   d.gas_level = "MODERATE";
  else if (d.gas_ppm <= THRESH_GAS_ALERT)     d.gas_level = "BAD";
  else                                        d.gas_level = "DANGER";

  if (mode == MODE_DEV) {
    Serial.printf("[MQ-135] PPM: %.1f  Level: %s\n", d.gas_ppm, d.gas_level.c_str());
  }
}

// MPU-6050  Accelerometer + Gyroscope + Fall detection
void readMPU6050(SensorData &d) {
  if (!mpu.testConnection()) {
    if (mode == MODE_DEV) {
      Serial.println("[MPU6050] Not connected, skipping read.");
    }
    d.mpu_valid = false;
    return;
  }

  int16_t ax, ay, az, gx, gy, gz;
  mpu.getMotion6(&ax, &ay, &az, &gx, &gy, &gz);

  // Convert raw to physical units
  // Accelerometer: ±2g range => 16384 LSB/g
  d.accel_x = ax / 16384.0;
  d.accel_y = ay / 16384.0;
  d.accel_z = az / 16384.0;

  // Gyroscope: ±250°/s range => 131 LSB/(°/s)
  d.gyro_x  = gx / 131.0;
  d.gyro_y  = gy / 131.0;
  d.gyro_z  = gz / 131.0;

  // Magnitude: key feature for fall detection
  d.accel_magnitude = sqrt(d.accel_x * d.accel_x + d.accel_y * d.accel_y + d.accel_z * d.accel_z);

  // MPU internal temperature
  d.mpu_temp_c = mpu.getTemperature() / 340.0 + 36.53;

  // Fall detection algorithm 
  long now = millis();

  // Phase 1: Free-fall detected (magnitude drops below threshold)
  if (d.accel_magnitude < THRESH_FALL_FREEFALL && !_freeFallFlag) {
    _freeFallFlag = true;
    _freeFallTime = now;
    if (mode == MODE_DEV) {
      Serial.println("[MPU6050] FREE-FALL phase detected!");
    }
  }

  // Phase 2: Impact detected within the time window
  if (_freeFallFlag) {
    long t = now - _freeFallTime;
    if (d.accel_magnitude > THRESH_FALL_IMPACT &&
        t < THRESH_FALL_WINDOW_MS) {
      d.fall_detected = true;
      _freeFallFlag   = false;
      if (mode == MODE_DEV) {
        Serial.println("[MPU6050] FALL DETECTED! (impact confirmed)");
      }
    }
    // Time window expired  reset flag
    else if (t >= THRESH_FALL_WINDOW_MS) {
      _freeFallFlag = false;
    }
  }

  d.mpu_valid = true;

  if (mode == MODE_DEV) {
    Serial.printf("[MPU6050] Accel: (%.2f, %.2f, %.2f)g  Mag: %.3fg  Fall: %s\n", d.accel_x, d.accel_y, d.accel_z, d.accel_magnitude, d.fall_detected ? "YES" : "no");
    Serial.printf("[MPU6050] Gyro:  (%.1f, %.1f, %.1f)°/s  Temp: %.1f°C\n", d.gyro_x, d.gyro_y, d.gyro_z, d.mpu_temp_c);
  }
}

// NEO-6M GPS  Location, speed, altitude
void readNEO6M(SensorData &d) {
  unsigned long start = millis();
  bool newData = false;

  // Read NMEA sentences for up to GPS_TIMEOUT_MS
  while (millis() - start < GPS_TIMEOUT_MS) {
    while (gpsSerial.available()) {
      if (gps.encode(gpsSerial.read())) {
        newData = true;
      }
    }
  }

  if (!newData) {
    if (mode == MODE_DEV) {
      Serial.println("[NEO-6M] No new NMEA data in timeout window.");
    }
    d.gps_valid = false;
    return;
  }

  d.satellites = gps.satellites.isValid() ? gps.satellites.value() : 0;
  d.gps_valid  = gps.location.isValid() && d.satellites >= 4;

  if (d.gps_valid) {
    d.latitude   = gps.location.lat();
    d.longitude  = gps.location.lng();
    d.altitude_m = gps.altitude.isValid()  ? gps.altitude.meters()  : 0;
    d.speed_kmh  = gps.speed.isValid()     ? gps.speed.kmph()       : 0;

    // Use GPS time as Unix timestamp (approximate  no epoch conversion here)
    if (gps.time.isValid() && gps.date.isValid()) {
      d.timestamp = (long)gps.time.hour() * 3600 +
                    (long)gps.time.minute() * 60 +
                    (long)gps.time.second();
    }

    if (mode == MODE_DEV) {
      Serial.printf("[NEO-6M] Lat: %.6f  Lng: %.6f  Alt: %.1fm Speed: %.1fkm/h  Sats: %d\n", d.latitude, d.longitude, d.altitude_m, d.speed_kmh, d.satellites);
    }
  } else {
    if (mode == MODE_DEV) {
      Serial.printf("[NEO-6M] Fix invalid Satellites in view: %d\n", d.satellites);
    }
  }
}

// 
// Battery level estimation from ADC voltage
// 
void readBattery(SensorData &d) {
  int raw = analogRead(BATT_ADC_PIN);
  // Voltage divider: Vbatt * (R2 / (R1+R2)) => ESP32 ADC
  float vADC  = (raw / BATT_ADC_MAX) * BATT_VREF;
  float vBatt = vADC * (BATT_R1 + BATT_R2) / BATT_R2;
  // Clamp and map to percentage
  vBatt = constrain(vBatt, BATT_VMIN, BATT_VMAX);
  d.battery_voltage = vBatt;
  d.battery_pct = (int)((vBatt - BATT_VMIN) / (BATT_VMAX - BATT_VMIN) * 100.0);
  if (mode == MODE_DEV) {
    Serial.printf("[BATTERY] ADC: %d ,Voltage: %.2fV ,Level: %d%%\n", raw, vBatt, d.battery_pct);
  }
}

// 
// Master read function  calls all sensors
// 
SensorData readAllSensors() {
  if (mode == MODE_DEV) {
    Serial.println("[SENSORS] Reading all sensors...");
  }
  SensorData d;
  readDHT22(d);
  readMQ135(d);
  readMPU6050(d);
  readNEO6M(d);
  readBattery(d);
  if (mode == MODE_DEV) {
    Serial.println("[SENSORS] All reads complete.\n");
  }
  return d;
}
