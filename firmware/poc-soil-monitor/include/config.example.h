#pragma once

// Copy to config.h and fill in WiFi + per-zone calibration.
// config.h is gitignored — do not commit passwords.

#define WIFI_SSID "YourNetworkName"
#define WIFI_PASSWORD "YourWiFiPassword"

#define MDNS_HOSTNAME "auto-garden"

// OTA upload password — must match platformio.ini esp32dev_ota upload_flags --auth=
#define OTA_PASSWORD "auto-garden"

// Local time (US Eastern with DST) for night watering window
#define TIMEZONE "EST5EDT,M3.2.0,M11.1.0"
#define WATER_HOUR_START 6   // earliest ON (6 AM)
#define WATER_HOUR_END 22    // latest ON before this hour (10 PM = off; full 9 PM hour OK)
#define VALVE_MAX_MINUTES 20 // auto shutoff per run (failsafe)
#define SENSOR_WET_RAW_THRESHOLD 2400 // raw above = PCB wet, not soil moisture

#define AUTO_WATER_ENABLED 1
#define MOISTURE_WATER_BELOW 45
#define MOISTURE_STOP_AT 75
#define AUTO_WATER_PULSE_MINUTES 5
#define AUTO_WATER_INTERVAL_MIN 30
#define AUTO_WATER_MORNING_START 8
#define AUTO_WATER_MORNING_END 11
#define AUTO_WATER_EVENING_START 19
#define AUTO_WATER_EVENING_END 22

// MOSFET ch4 (IN4): case fan; same pin reserved for future pump
#define MOSFET_CH4_PIN 12
#define COOL_FAN_PIN MOSFET_CH4_PIN
#define COOL_FAN_ON_TEMP_C 55.0f
#define COOL_FAN_OFF_TEMP_C 50.0f
#define SENSOR_SETTLE_MS 3000

#define MAIN_VALVE_REQUIRED 1  // block zone valves until main hose confirmed (morning/evening)

// --- Zone A: Peppers ---
#define ZONE_A_NAME "Peppers"
#define ZONE_A_SENSOR_PIN 32
#define ZONE_A_VALVE_PIN 26
// Per-zone CAL_WET from soaked soil; CAL_DRY = air-dry reference (2200)
#define ZONE_A_CAL_DRY 2200
#define ZONE_A_CAL_WET 1405

// --- Zone B: Tomatoes ---
#define ZONE_B_NAME "Tomatoes"
#define ZONE_B_SENSOR_PIN 33
#define ZONE_B_VALVE_PIN 27
#define ZONE_B_CAL_DRY 2200
#define ZONE_B_CAL_WET 1384

// --- Zone C: Beans ---
#define ZONE_C_NAME "Beans"
#define ZONE_C_SENSOR_PIN 34
#define ZONE_C_VALVE_PIN 14
#define ZONE_C_CAL_DRY 2200
#define ZONE_C_CAL_WET 1483
