// Auto-Garden ESP32 — 3-zone soil + valve test UI + OpenClaw /api/status + OTA
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <time.h>

#include "config.h"

#ifndef MDNS_HOSTNAME
#define MDNS_HOSTNAME "auto-garden"
#endif

#ifndef OTA_PASSWORD
#define OTA_PASSWORD "auto-garden"
#endif

#ifndef TIMEZONE
#define TIMEZONE "EST5EDT,M3.2.0,M11.1.0"
#endif
#ifndef WATER_HOUR_START
#define WATER_HOUR_START 6
#endif
#ifndef WATER_HOUR_END
#define WATER_HOUR_END 22
#endif
#ifndef VALVE_MAX_MINUTES
#define VALVE_MAX_MINUTES 20
#endif
#ifndef SENSOR_WET_RAW_THRESHOLD
#define SENSOR_WET_RAW_THRESHOLD 2400
#endif
#ifndef AUTO_WATER_ENABLED
#define AUTO_WATER_ENABLED 1
#endif
#ifndef MOISTURE_WATER_BELOW
#define MOISTURE_WATER_BELOW 45
#endif
#ifndef MOISTURE_STOP_AT
#define MOISTURE_STOP_AT 75
#endif
#ifndef AUTO_WATER_PULSE_MINUTES
#define AUTO_WATER_PULSE_MINUTES 5
#endif
#ifndef AUTO_WATER_INTERVAL_MIN
#define AUTO_WATER_INTERVAL_MIN 30
#endif
#ifndef AUTO_WATER_MORNING_START
#define AUTO_WATER_MORNING_START 8
#endif
#ifndef AUTO_WATER_MORNING_END
#define AUTO_WATER_MORNING_END 11
#endif
#ifndef AUTO_WATER_EVENING_START
#define AUTO_WATER_EVENING_START 19
#endif
#ifndef AUTO_WATER_EVENING_END
#define AUTO_WATER_EVENING_END 22
#endif
#ifndef AUTO_WATER_ZONE_GAP_MS
#define AUTO_WATER_ZONE_GAP_MS 2000
#endif
#ifndef SENSOR_SETTLE_MS
#define SENSOR_SETTLE_MS 3000  // ignore live ADC for N ms after valve OFF
#endif
#ifndef MAIN_VALVE_REQUIRED
#define MAIN_VALVE_REQUIRED 1  // auto-water blocked until main valve confirmed per period
#endif
#ifndef MOSFET_CH4_PIN
#define MOSFET_CH4_PIN 12
#endif
#ifndef COOL_FAN_PIN
#define COOL_FAN_PIN MOSFET_CH4_PIN
#endif
#ifndef COOL_FAN_ON_TEMP_C
#define COOL_FAN_ON_TEMP_C 55.0f
#endif
#ifndef COOL_FAN_OFF_TEMP_C
#define COOL_FAN_OFF_TEMP_C 50.0f
#endif
#ifndef WATER_LOG_MAX
#define WATER_LOG_MAX 48
#endif

#ifndef ZONE_A_NAME
#define ZONE_A_NAME "Peppers"
#endif
#ifndef ZONE_A_SENSOR_PIN
#define ZONE_A_SENSOR_PIN 32
#endif
#ifndef ZONE_A_VALVE_PIN
#define ZONE_A_VALVE_PIN 26
#endif
#ifndef ZONE_A_CAL_DRY
#define ZONE_A_CAL_DRY 3200
#endif
#ifndef ZONE_A_CAL_WET
#define ZONE_A_CAL_WET 1400
#endif

#ifndef ZONE_B_NAME
#define ZONE_B_NAME "Tomatoes"
#endif
#ifndef ZONE_B_SENSOR_PIN
#define ZONE_B_SENSOR_PIN 33
#endif
#ifndef ZONE_B_VALVE_PIN
#define ZONE_B_VALVE_PIN 27
#endif
#ifndef ZONE_B_CAL_DRY
#define ZONE_B_CAL_DRY 3200
#endif
#ifndef ZONE_B_CAL_WET
#define ZONE_B_CAL_WET 1400
#endif

#ifndef ZONE_C_NAME
#define ZONE_C_NAME "Beans"
#endif
#ifndef ZONE_C_SENSOR_PIN
#define ZONE_C_SENSOR_PIN 34
#endif
#ifndef ZONE_C_VALVE_PIN
#define ZONE_C_VALVE_PIN 14
#endif
#ifndef ZONE_C_CAL_DRY
#define ZONE_C_CAL_DRY 3200
#endif
#ifndef ZONE_C_CAL_WET
#define ZONE_C_CAL_WET 1400
#endif

static const uint8_t ZONE_COUNT = 3;

struct SensorReading {
  int raw;
  int millivolts;
  float moisturePercent;
  bool wetSensorWarning;
};

struct ZoneConfig {
  const char *id;
  const char *name;
  uint8_t sensorPin;
  uint8_t valvePin;
  int calDry;
  int calWet;
};

static ZoneConfig zones[ZONE_COUNT] = {
    {"a", ZONE_A_NAME, ZONE_A_SENSOR_PIN, ZONE_A_VALVE_PIN, ZONE_A_CAL_DRY, ZONE_A_CAL_WET},
    {"b", ZONE_B_NAME, ZONE_B_SENSOR_PIN, ZONE_B_VALVE_PIN, ZONE_B_CAL_DRY, ZONE_B_CAL_WET},
    {"c", ZONE_C_NAME, ZONE_C_SENSOR_PIN, ZONE_C_VALVE_PIN, ZONE_C_CAL_DRY, ZONE_C_CAL_WET},
};

static bool valveOn[ZONE_COUNT] = {false, false, false};
static uint32_t valveOnSinceMs[ZONE_COUNT] = {0, 0, 0};
static SensorReading lastStableReading[ZONE_COUNT];
static bool lastStableValid[ZONE_COUNT] = {false, false, false};
static uint32_t valveSettleUntilMs[ZONE_COUNT] = {0, 0, 0};
static bool coolFanOn = false;

struct WaterLogEntry {
  uint8_t zone;
  uint32_t endUnix;
  uint16_t durationSec;
};

static WaterLogEntry waterLog[WATER_LOG_MAX];
static uint8_t waterLogCount = 0;
static Preferences waterPrefs;

WebServer server(80);

static int clampInt(int v, int lo, int hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static float rawToPercent(int raw, int calDry, int calWet) {
  if (calDry == calWet) return 0.0f;
  float pct = (float)(calDry - raw) / (float)(calDry - calWet) * 100.0f;
  if (pct < 0.0f) pct = 0.0f;
  if (pct > 100.0f) pct = 100.0f;
  return pct;
}

static SensorReading readSoilSensor(uint8_t pin, int calDry, int calWet) {
  const int samples = 10;
  long sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(pin);
    delay(5);
  }
  const int raw = (int)(sum / samples);

  SensorReading r;
  r.raw = raw;
  r.millivolts = analogReadMilliVolts(pin);
  r.wetSensorWarning = raw > SENSOR_WET_RAW_THRESHOLD;
  if (r.wetSensorWarning) {
    r.moisturePercent = 100.0f;
  } else {
    r.moisturePercent = rawToPercent(raw, calDry, calWet);
  }
  return r;
}

static int zoneIndex(const String &id) {
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (id.equalsIgnoreCase(zones[i].id)) return (int)i;
  }
  return -1;
}

static void saveWaterLog() {
  waterPrefs.begin("garden", false);
  waterPrefs.putUChar("wl_n", waterLogCount);
  if (waterLogCount > 0) {
    waterPrefs.putBytes("wl_d", waterLog, waterLogCount * sizeof(WaterLogEntry));
  }
  waterPrefs.end();
}

static void pruneWaterLog() {
  const time_t now = time(nullptr);
  if (now < 100000) return;
  const time_t cutoff = now - 86400;
  uint8_t w = 0;
  for (uint8_t r = 0; r < waterLogCount; r++) {
    if (waterLog[r].endUnix >= (uint32_t)cutoff) {
      if (w != r) waterLog[w] = waterLog[r];
      w++;
    }
  }
  if (w != waterLogCount) {
    waterLogCount = w;
    saveWaterLog();
  }
}

static void loadWaterLog() {
  waterPrefs.begin("garden", true);
  waterLogCount = waterPrefs.getUChar("wl_n", 0);
  if (waterLogCount > WATER_LOG_MAX) waterLogCount = WATER_LOG_MAX;
  if (waterLogCount > 0) {
    waterPrefs.getBytes("wl_d", waterLog, waterLogCount * sizeof(WaterLogEntry));
  }
  waterPrefs.end();
  pruneWaterLog();
}

static uint32_t wateredSeconds24h(uint8_t zoneIdx) {
  if (zoneIdx >= ZONE_COUNT) return 0;
  pruneWaterLog();
  const time_t now = time(nullptr);
  if (now < 100000) return 0;
  const time_t cutoff = now - 86400;
  uint32_t sum = 0;
  for (uint8_t i = 0; i < waterLogCount; i++) {
    const WaterLogEntry &e = waterLog[i];
    if (e.zone == zoneIdx && e.endUnix >= (uint32_t)cutoff) sum += e.durationSec;
  }
  if (valveOn[zoneIdx] && valveOnSinceMs[zoneIdx] != 0) {
    sum += (uint32_t)((millis() - valveOnSinceMs[zoneIdx]) / 1000UL);
  }
  return sum;
}

static void recordWatering(uint8_t zoneIdx, uint32_t durationSec) {
  if (zoneIdx >= ZONE_COUNT || durationSec == 0) return;
  const time_t now = time(nullptr);
  if (now < 100000) return;
  pruneWaterLog();
  if (waterLogCount >= WATER_LOG_MAX) {
    memmove(waterLog, waterLog + 1, (WATER_LOG_MAX - 1) * sizeof(WaterLogEntry));
    waterLogCount = WATER_LOG_MAX - 1;
  }
  WaterLogEntry &e = waterLog[waterLogCount++];
  e.zone = zoneIdx;
  e.endUnix = (uint32_t)now;
  e.durationSec = (uint16_t)(durationSec > 65535UL ? 65535UL : durationSec);
  saveWaterLog();
  Serial.printf("Water log: zone %s +%us (24h total %us)\n", zones[zoneIdx].id, e.durationSec,
                wateredSeconds24h(zoneIdx));
}

static void setValveHardware(uint8_t idx, bool on) {
  if (!on && valveOn[idx] && valveOnSinceMs[idx] != 0) {
    const uint32_t durSec = (uint32_t)((millis() - valveOnSinceMs[idx]) / 1000UL);
    if (durSec > 0) recordWatering(idx, durSec);
  }
  if (on && !valveOn[idx] && lastStableValid[idx]) {
    /* keep lastStableReading — captured before energizing valve */
  } else if (!on && valveOn[idx]) {
    valveSettleUntilMs[idx] = millis() + (uint32_t)SENSOR_SETTLE_MS;
  }
  valveOn[idx] = on;
  digitalWrite(zones[idx].valvePin, on ? HIGH : LOW);
  if (on) {
    valveOnSinceMs[idx] = millis();
  } else {
    valveOnSinceMs[idx] = 0;
  }
}

static bool sensorValveInterference(uint8_t idx) {
  if (valveOn[idx]) return true;
  if (valveSettleUntilMs[idx] != 0 && millis() < valveSettleUntilMs[idx]) return true;
  return false;
}

// Use last stable reading while valve on/settling; otherwise fresh ADC.
static SensorReading readZoneSensor(uint8_t idx) {
  const ZoneConfig &z = zones[idx];
  const SensorReading live = readSoilSensor(z.sensorPin, z.calDry, z.calWet);
  if (!sensorValveInterference(idx)) {
    lastStableReading[idx] = live;
    lastStableValid[idx] = true;
    return live;
  }
  if (lastStableValid[idx]) return lastStableReading[idx];
  return live;
}

static float readMcuTempC() {
  // ESP32 internal junction temp — runs hot vs air in a sealed case; good for fan control trends.
  return temperatureRead();
}

static void tickCoolingFan() {
#if COOL_FAN_PIN >= 0
  const float t = readMcuTempC();
  if (!coolFanOn && t >= COOL_FAN_ON_TEMP_C) {
    coolFanOn = true;
    digitalWrite(COOL_FAN_PIN, HIGH);
    Serial.printf("Cooling fan ON (MCU %.1f C)\n", t);
  } else if (coolFanOn && t <= COOL_FAN_OFF_TEMP_C) {
    coolFanOn = false;
    digitalWrite(COOL_FAN_PIN, LOW);
    Serial.printf("Cooling fan OFF (MCU %.1f C)\n", t);
  }
#endif
}

static bool getLocalHour(int *hourOut) {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 50)) return false;
  *hourOut = timeinfo.tm_hour;
  return true;
}

static bool isWateringWindow() {
  int hour = 0;
  if (!getLocalHour(&hour)) return false;
  return hour >= WATER_HOUR_START && hour < WATER_HOUR_END;
}

enum ValveBlockReason : uint8_t { VB_NONE = 0, VB_NIGHT, VB_WET_SENSOR };

static ValveBlockReason lastValveBlockReason = VB_NONE;

// Returns false if ON was blocked (night window or wet sensor PCB).
static bool setValve(uint8_t idx, bool on) {
  if (idx >= ZONE_COUNT) return false;
  lastValveBlockReason = VB_NONE;

  if (on) {
    if (!isWateringWindow()) {
      lastValveBlockReason = VB_NIGHT;
      Serial.printf("Valve %s ON blocked: outside %d:00–%d:00\n", zones[idx].id, WATER_HOUR_START,
                    WATER_HOUR_END);
      return false;
    }
    const SensorReading r =
        readSoilSensor(zones[idx].sensorPin, zones[idx].calDry, zones[idx].calWet);
    if (r.wetSensorWarning) {
      lastValveBlockReason = VB_WET_SENSOR;
      Serial.printf("Valve %s ON blocked: wet sensor PCB (raw %d > %d)\n", zones[idx].id, r.raw,
                    SENSOR_WET_RAW_THRESHOLD);
      return false;
    }
    lastStableReading[idx] = r;
    lastStableValid[idx] = true;
    for (uint8_t i = 0; i < ZONE_COUNT; i++) {
      if (i != idx && valveOn[i]) {
        setValveHardware(i, false);
      }
    }
  }

  setValveHardware(idx, on);
  Serial.printf("Valve %s (%s) GPIO %d -> %s\n", zones[idx].id, zones[idx].name, zones[idx].valvePin,
                on ? "ON" : "OFF");
  return true;
}

static void enforceValveSafety() {
  const uint32_t maxMs = (uint32_t)VALVE_MAX_MINUTES * 60UL * 1000UL;
  const uint32_t wetCheckMs = 15UL * 1000UL;
  const bool windowOpen = isWateringWindow();
  static uint32_t lastWetCheckMs[ZONE_COUNT] = {0};

  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (!valveOn[i]) continue;

    if (!windowOpen) {
      Serial.printf("Valve %s auto-OFF: night window (%d:00–%d:00)\n", zones[i].id, WATER_HOUR_START,
                      WATER_HOUR_END);
      setValveHardware(i, false);
      continue;
    }

    if (valveOnSinceMs[i] != 0 && (millis() - valveOnSinceMs[i]) >= maxMs) {
      Serial.printf("Valve %s auto-OFF: max %d min\n", zones[i].id, VALVE_MAX_MINUTES);
      setValveHardware(i, false);
      continue;
    }

    const uint32_t now = millis();
    if (now - lastWetCheckMs[i] >= wetCheckMs) {
      lastWetCheckMs[i] = now;
      const SensorReading r =
          readSoilSensor(zones[i].sensorPin, zones[i].calDry, zones[i].calWet);
      if (r.wetSensorWarning) {
        Serial.printf("Valve %s auto-OFF: wet sensor PCB (raw %d)\n", zones[i].id, r.raw);
        setValveHardware(i, false);
      }
    }
  }
}

// --- On-device auto-watering (morning 8–11 AM, evening 7–10 PM) ---
enum AutoWaterState : uint8_t { AW_IDLE = 0, AW_PULSE, AW_GAP };

static AutoWaterState awState = AW_IDLE;
static uint8_t awQueue[ZONE_COUNT];
static uint8_t awQueueLen = 0;
static uint8_t awQueuePos = 0;
static uint32_t awPulseStartMs = 0;
static uint32_t awLastPollMs = 0;
static uint32_t awGapStartMs = 0;
static uint32_t awLastScanMs = 0;

static bool getLocalTimeInfo(struct tm *timeinfo) {
  return getLocalTime(timeinfo, 50);
}

static bool zoneNeedsWater(const SensorReading &r) {
  if (r.wetSensorWarning) return false;
  return r.moisturePercent < (float)MOISTURE_WATER_BELOW;
}

static bool anyValveOn() {
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (valveOn[i]) return true;
  }
  return false;
}

// Active watering periods: morning 8:00–10:59, evening 7:00–9:59 (local).
static bool inAutoWaterPeriod(const char **periodName = nullptr) {
  struct tm timeinfo;
  if (!getLocalTimeInfo(&timeinfo)) return false;
  const int h = timeinfo.tm_hour;
  if (h >= AUTO_WATER_MORNING_START && h < AUTO_WATER_MORNING_END) {
    if (periodName) *periodName = "morning";
    return true;
  }
  if (h >= AUTO_WATER_EVENING_START && h < AUTO_WATER_EVENING_END) {
    if (periodName) *periodName = "evening";
    return true;
  }
  return false;
}

// --- Main supply valve (manual hose valve — confirm once per morning/evening) ---
static uint32_t localDateYmd() {
  struct tm timeinfo;
  if (!getLocalTimeInfo(&timeinfo)) return 0;
  return (uint32_t)(timeinfo.tm_year + 1900) * 10000U + (uint32_t)(timeinfo.tm_mon + 1) * 100U +
         (uint32_t)timeinfo.tm_mday;
}

static bool isMainValveConfirmed(const char *period) {
#if !MAIN_VALVE_REQUIRED
  (void)period;
  return true;
#else
  if (!period || !period[0]) return false;
  const uint32_t today = localDateYmd();
  if (today == 0) return false;
  waterPrefs.begin("garden", true);
  uint32_t stored = 0;
  if (strcmp(period, "morning") == 0) {
    stored = waterPrefs.getUInt("mv_m", 0);
  } else if (strcmp(period, "evening") == 0) {
    stored = waterPrefs.getUInt("mv_e", 0);
  } else {
    waterPrefs.end();
    return false;
  }
  waterPrefs.end();
  return stored == today;
#endif
}

static bool confirmMainValve(const char *period) {
  if (!period || !period[0]) return false;
  if (strcmp(period, "morning") != 0 && strcmp(period, "evening") != 0) return false;
  const uint32_t today = localDateYmd();
  if (today == 0) return false;
  waterPrefs.begin("garden", false);
  if (strcmp(period, "morning") == 0) {
    waterPrefs.putUInt("mv_m", today);
  } else {
    waterPrefs.putUInt("mv_e", today);
  }
  waterPrefs.end();
  Serial.printf("Main valve confirmed for %s (date %u)\n", period, (unsigned)today);
  return true;
}

static const char *autoWaterStateName() {
  switch (awState) {
    case AW_PULSE:
      return "pulse";
    case AW_GAP:
      return "between_zones";
    default:
      return "idle";
  }
}

static void awStartPulse(uint8_t zoneIdx) {
  const SensorReading r = readZoneSensor(zoneIdx);
  lastStableReading[zoneIdx] = r;
  lastStableValid[zoneIdx] = true;
  setValve(zoneIdx, true);
  awPulseStartMs = millis();
  awLastPollMs = awPulseStartMs;
  awState = AW_PULSE;
  Serial.printf("Auto-water: ON zone %s (%s)\n", zones[zoneIdx].id, zones[zoneIdx].name);
}

static void awFinishPulse() {
  if (awQueuePos < awQueueLen) {
    setValve(awQueue[awQueuePos], false);
    Serial.printf("Auto-water: OFF zone %s\n", zones[awQueue[awQueuePos]].id);
  }
}

static void awAdvanceQueue() {
  awQueuePos++;
  if (awQueuePos >= awQueueLen) {
    Serial.println("Auto-water: run complete");
    awState = AW_IDLE;
    awQueueLen = 0;
    return;
  }
  awGapStartMs = millis();
  awState = AW_GAP;
}

static void tickAutoWater() {
#if !AUTO_WATER_ENABLED
  return;
#else
  if (awState == AW_PULSE) {
    const uint32_t pulseMaxMs = (uint32_t)AUTO_WATER_PULSE_MINUTES * 60UL * 1000UL;
    const uint32_t pollMs = 60UL * 1000UL;
    const uint8_t idx = awQueue[awQueuePos];
    const uint32_t now = millis();

    if (now - awLastPollMs >= pollMs) {
      awLastPollMs = now;
      // Skip moisture early-stop while valve is on — solenoid EMI skews ADC (esp. tomatoes).
    }

    if (now - awPulseStartMs >= pulseMaxMs) {
      Serial.printf("Auto-water %s: %d min pulse done\n", zones[idx].id, AUTO_WATER_PULSE_MINUTES);
      awFinishPulse();
      awAdvanceQueue();
    }
    return;
  }

  if (awState == AW_GAP) {
    if (millis() - awGapStartMs >= (uint32_t)AUTO_WATER_ZONE_GAP_MS) {
      awStartPulse(awQueue[awQueuePos]);
    }
    return;
  }

  // AW_IDLE — periodic scan during morning/evening watering periods
  const char *period = nullptr;
  if (!inAutoWaterPeriod(&period)) return;
  if (anyValveOn()) return;

  const bool mainOk =
#if MAIN_VALVE_REQUIRED
      period && isMainValveConfirmed(period);
#else
      true;
#endif
  const uint32_t now = millis();
  const uint32_t intervalMs = (uint32_t)AUTO_WATER_INTERVAL_MIN * 60UL * 1000UL;
  const uint32_t scanIntervalMs = mainOk ? intervalMs : 120000UL;

  if (awLastScanMs != 0 && (now - awLastScanMs) < scanIntervalMs) return;

#if MAIN_VALVE_REQUIRED
  if (!mainOk) {
    static uint32_t lastMainValveLog = 0;
    if (now - lastMainValveLog >= 60000UL) {
      lastMainValveLog = now;
      Serial.printf("Auto-water: waiting for main valve confirm (%s)\n", period ? period : "?");
    }
    return;
  }
#endif

  awLastScanMs = now;

  awQueueLen = 0;
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    const SensorReading r = readSoilSensor(zones[i].sensorPin, zones[i].calDry, zones[i].calWet);
    if (zoneNeedsWater(r)) awQueue[awQueueLen++] = i;
  }

  Serial.printf("Auto-water %s scan — %u zone(s) need water\n", period ? period : "?", awQueueLen);

  if (awQueueLen == 0) return;

  awQueuePos = 0;
  awStartPulse(awQueue[0]);
#endif
}

static bool syncClock() {
  // configTime(0,0,...) + setenv(TZ) often leaves getLocalTime() on UTC on ESP32.
  configTzTime(TIMEZONE, "pool.ntp.org", "time.nist.gov");
  for (uint8_t i = 0; i < 20; i++) {
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 1000)) return true;
    delay(500);
  }
  return false;
}

static String isoTimestampNow() {
  time_t now = time(nullptr);
  if (now < 100000) return "";
  struct tm timeinfo;
  gmtime_r(&now, &timeinfo);
  char buf[32];
  strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buf);
}

static void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(MDNS_HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.printf("Connecting to WiFi \"%s\"", WIFI_SSID);
  uint8_t attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print('.');
    attempts++;
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi failed — holding. Reboot to retry.");
    return;
  }

  Serial.print("Connected. IP: ");
  Serial.println(WiFi.localIP());

  if (syncClock()) {
    Serial.print("Time synced: ");
    Serial.println(isoTimestampNow());
    loadWaterLog();
  } else {
    Serial.println("NTP sync pending — updated timestamp may be empty briefly");
  }

  if (MDNS.begin(MDNS_HOSTNAME)) {
    Serial.printf("mDNS: http://%s.local/\n", MDNS_HOSTNAME);
  }
}

static void setupOta() {
  ArduinoOTA.setHostname(MDNS_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    for (uint8_t i = 0; i < ZONE_COUNT; i++) {
      setValveHardware(i, false);
    }
#if COOL_FAN_PIN >= 0
    coolFanOn = false;
    digitalWrite(COOL_FAN_PIN, LOW);
#endif
    Serial.println("OTA start — valves OFF, fan OFF");
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("OTA: %u%%\r", (progress * 100) / total);
  });
  ArduinoOTA.onEnd([]() { Serial.println("\nOTA end — rebooting"); });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("OTA error[%u]\n", error);
  });

  ArduinoOTA.begin();
  Serial.printf("OTA ready on %s.local (pio run -t upload -e esp32dev_ota)\n", MDNS_HOSTNAME);
}

static String jsonBool(bool v) {
  return v ? "true" : "false";
}

static void appendSensorJson(String &j, const SensorReading &r, uint8_t sensorPin, bool trailingComma) {
  j += "\"moisture_percent\":" + String(r.moisturePercent, 1);
  j += ",\"raw\":" + String(r.raw);
  j += ",\"millivolts\":" + String(r.millivolts);
  j += ",\"pin\":" + String(sensorPin);
  j += ",\"sensor_wet_warning\":" + jsonBool(r.wetSensorWarning);
  if (r.wetSensorWarning) {
    j += ",\"sensor_warning\":\"pcb_wet\"";
  }
  if (trailingComma) j += ",";
}

static String jsonStatus() {
  const bool wifiUp = WiFi.status() == WL_CONNECTED;
  const String updated = isoTimestampNow();
  SensorReading readings[ZONE_COUNT];
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    readings[i] = readZoneSensor(i);
  }

  const float mcuTempC = readMcuTempC();

  String activeValve = "null";
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (valveOn[i]) {
      activeValve = "\"" + String(zones[i].id) + "\"";
      break;
    }
  }

  String j = "{";
  j += "\"device\":\"auto-garden\",";
  j += "\"version\":\"2.6\",";
  j += "\"ota_enabled\":true,";
  j += "\"sensor_policy\":{";
  j += "\"wet_raw_threshold\":" + String(SENSOR_WET_RAW_THRESHOLD);
  j += "},";
  int localHour = -1;
  int localMinute = -1;
  getLocalHour(&localHour);
  struct tm timeinfo;
  if (getLocalTimeInfo(&timeinfo)) localMinute = timeinfo.tm_min;
  j += "\"watering_policy\":{";
  j += "\"one_valve_at_a_time\":true,";
  j += "\"max_minutes\":" + String(VALVE_MAX_MINUTES) + ",";
  j += "\"hour_start\":" + String(WATER_HOUR_START) + ",";
  j += "\"hour_end\":" + String(WATER_HOUR_END) + ",";
  j += "\"allowed_now\":" + jsonBool(isWateringWindow()) + ",";
  j += "\"local_hour\":" + String(localHour) + ",";
  j += "\"local_minute\":" + String(localMinute);
  j += "},";
  const char *awPeriod = nullptr;
  const bool inPeriod = inAutoWaterPeriod(&awPeriod);
  j += "\"auto_water\":{";
  j += "\"enabled\":" + jsonBool(AUTO_WATER_ENABLED != 0) + ",";
  j += "\"state\":\"" + String(autoWaterStateName()) + "\",";
  j += "\"in_period\":" + jsonBool(inPeriod) + ",";
  j += "\"period\":";
  j += awPeriod ? ("\"" + String(awPeriod) + "\"") : "null";
  j += ",\"periods\":{";
  j += "\"morning\":{\"start\":" + String(AUTO_WATER_MORNING_START) + ",\"end\":" +
       String(AUTO_WATER_MORNING_END) + "},";
  j += "\"evening\":{\"start\":" + String(AUTO_WATER_EVENING_START) + ",\"end\":" +
       String(AUTO_WATER_EVENING_END) + "}";
  j += "},";
  j += "\"interval_min\":" + String(AUTO_WATER_INTERVAL_MIN) + ",";
  j += "\"moisture_below\":" + String(MOISTURE_WATER_BELOW) + ",";
  j += "\"stop_at\":" + String(MOISTURE_STOP_AT) + ",";
  j += "\"pulse_minutes\":" + String(AUTO_WATER_PULSE_MINUTES) + ",";
  if (awState != AW_IDLE && awQueuePos < awQueueLen) {
    j += "\"active_zone\":\"" + String(zones[awQueue[awQueuePos]].id) + "\"";
  } else {
    j += "\"active_zone\":null";
  }
  j += "},";
  const char *mvPeriod = nullptr;
  const bool inMvPeriod = inAutoWaterPeriod(&mvPeriod);
  j += "\"main_valve\":{";
  j += "\"required\":" + jsonBool(MAIN_VALVE_REQUIRED != 0) + ",";
  j += "\"morning_confirmed\":" + jsonBool(isMainValveConfirmed("morning")) + ",";
  j += "\"evening_confirmed\":" + jsonBool(isMainValveConfirmed("evening")) + ",";
  j += "\"active_period\":";
  j += mvPeriod ? ("\"" + String(mvPeriod) + "\"") : "null";
  j += ",\"confirmed_for_period\":";
  j += (mvPeriod && isMainValveConfirmed(mvPeriod)) ? "true" : "false";
  j += ",\"confirm_path_morning\":\"/api/main-valve/confirm?period=morning\"";
  j += ",\"confirm_path_evening\":\"/api/main-valve/confirm?period=evening\"";
  j += "},";
  j += "\"updated\":";
  j += updated.length() ? ("\"" + updated + "\"") : "null";
  j += ",\"uptime_ms\":" + String(millis());
  j += ",\"healthy\":" + jsonBool(wifiUp);
  j += ",\"hostname\":\"" + String(MDNS_HOSTNAME) + "\",";
  j += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  j += "\"rssi\":" + String(WiFi.RSSI());
  j += ",\"mcu\":{";
  j += "\"temp_c\":" + String(mcuTempC, 1);
  j += ",\"source\":\"internal\"";
  j += "}";
  j += ",\"cooling\":{";
#if COOL_FAN_PIN >= 0
  j += "\"enabled\":true,";
  j += "\"pin\":" + String(COOL_FAN_PIN) + ",";
  j += "\"mosfet_channel\":4,";
  j += "\"role\":\"fan\",";
  j += "\"fan_on\":" + jsonBool(coolFanOn) + ",";
  j += "\"on_temp_c\":" + String(COOL_FAN_ON_TEMP_C, 1) + ",";
  j += "\"off_temp_c\":" + String(COOL_FAN_OFF_TEMP_C, 1);
#else
  j += "\"enabled\":false";
#endif
  j += "}";
  j += ",\"warnings\":[";
  bool firstWarning = true;
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (!readings[i].wetSensorWarning) continue;
    if (!firstWarning) j += ",";
    firstWarning = false;
    j += "{\"zone\":\"" + String(zones[i].id) + "\",";
    j += "\"name\":\"" + String(zones[i].name) + "\",";
    j += "\"kind\":\"sensor_wet\",";
    j += "\"message\":\"Wet sensor PCB (raw " + String(readings[i].raw) + " > " +
         String(SENSOR_WET_RAW_THRESHOLD) + ") — dry/cover the board\"}";
  }
  j += "]";
  j += ",\"wifi\":{";
  j += "\"connected\":" + jsonBool(wifiUp);
  j += ",\"hostname\":\"" + String(MDNS_HOSTNAME) + "\"";
  j += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
  j += ",\"rssi\":" + String(WiFi.RSSI());
  j += "}";
  j += ",\"relays\":{";
  j += "\"valve_a\":" + jsonBool(valveOn[0]);
  j += ",\"valve_b\":" + jsonBool(valveOn[1]);
  j += ",\"valve_c\":" + jsonBool(valveOn[2]);
#if COOL_FAN_PIN >= 0
  j += ",\"fan_ch4\":" + jsonBool(coolFanOn);
#endif
  j += "}";
  j += ",\"valve_active\":" + activeValve;
  j += ",\"sensors\":{";
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    if (i) j += ",";
    j += "\"";
    j += zones[i].id;
    j += "\":{";
    j += "\"name\":\"" + String(zones[i].name) + "\",";
    appendSensorJson(j, readings[i], zones[i].sensorPin, false);
    j += "}";
  }
  j += "}";
  j += ",\"zones\":[";
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    const SensorReading &r = readings[i];
    if (i) j += ",";
    j += "{";
    j += "\"id\":\"" + String(zones[i].id) + "\",";
    j += "\"name\":\"" + String(zones[i].name) + "\",";
    j += "\"sensor_pin\":" + String(zones[i].sensorPin) + ",";
    j += "\"valve_pin\":" + String(zones[i].valvePin) + ",";
    appendSensorJson(j, r, zones[i].sensorPin, true);
    j += "\"cal_dry\":" + String(zones[i].calDry) + ",";
    j += "\"cal_wet\":" + String(zones[i].calWet) + ",";
    j += "\"valve_on\":" + jsonBool(valveOn[i]) + ",";
    j += "\"sensor_valve_interference\":" + jsonBool(sensorValveInterference(i)) + ",";
    j += "\"valve_on_seconds\":";
    if (valveOn[i] && valveOnSinceMs[i] != 0) {
      j += String((millis() - valveOnSinceMs[i]) / 1000UL);
    } else {
      j += "0";
    }
    j += ",\"watered_seconds_24h\":" + String(wateredSeconds24h(i));
    j += "}";
  }
  j += "]}";
  return j;
}

static void handleApiHealth() {
  const bool wifiUp = WiFi.status() == WL_CONNECTED;
  String j = "{";
  j += "\"ok\":" + jsonBool(wifiUp);
  j += ",\"device\":\"auto-garden\"";
  j += ",\"updated\":";
  const String updated = isoTimestampNow();
  j += updated.length() ? ("\"" + updated + "\"") : "null";
  j += "}";
  server.send(wifiUp ? 200 : 503, "application/json", j);
}

static void handleApiStatus() {
  server.send(200, "application/json", jsonStatus());
}

static void handleApiReadings() {
  server.send(200, "application/json", jsonStatus());
}

static void handleApiValve() {
  if (!server.hasArg("plain") && server.args() == 0) {
    server.send(400, "application/json", "{\"error\":\"need JSON body or zone/on query params\"}");
    return;
  }

  String zoneId;
  bool hasOn = false;
  bool on = false;

  if (server.hasArg("plain")) {
    const String body = server.arg("plain");
    const int zPos = body.indexOf("\"id\"");
    if (zPos >= 0) {
      const int q1 = body.indexOf('"', body.indexOf(':', zPos) + 1);
      const int q2 = body.indexOf('"', q1 + 1);
      if (q1 >= 0 && q2 > q1) zoneId = body.substring(q1 + 1, q2);
    }
    if (body.indexOf("\"on\":true") >= 0 || body.indexOf("\"on\": true") >= 0) {
      hasOn = true;
      on = true;
    } else if (body.indexOf("\"on\":false") >= 0 || body.indexOf("\"on\": false") >= 0) {
      hasOn = true;
      on = false;
    } else if (body.indexOf("\"toggle\":true") >= 0 || body.indexOf("\"toggle\": true") >= 0) {
      hasOn = true;
    }
  }

  if (server.hasArg("zone")) zoneId = server.arg("zone");
  if (server.hasArg("on")) {
    hasOn = true;
    on = server.arg("on") == "1" || server.arg("on").equalsIgnoreCase("true");
  }
  if (server.hasArg("toggle")) {
    hasOn = true;
  }

  const int idx = zoneIndex(zoneId);
  if (idx < 0) {
    server.send(404, "application/json", "{\"error\":\"unknown zone id (use a, b, or c)\"}");
    return;
  }

  if (server.hasArg("toggle") || (server.hasArg("plain") && server.arg("plain").indexOf("\"toggle\"") >= 0)) {
    on = !valveOn[idx];
    hasOn = true;
  }

  if (!hasOn) {
    server.send(400, "application/json", "{\"error\":\"missing on or toggle\"}");
    return;
  }

  if (on && !setValve((uint8_t)idx, true)) {
    if (lastValveBlockReason == VB_WET_SENSOR) {
      server.send(403, "application/json",
                  "{\"error\":\"wet sensor — dry/cover PCB; this zone will not be watered\","
                  "\"sensor_wet_warning\":true,"
                  "\"wet_raw_threshold\":" +
                      String(SENSOR_WET_RAW_THRESHOLD) + "}");
    } else {
      server.send(403, "application/json",
                  "{\"error\":\"watering not allowed now (night window or no clock)\",\"policy\":{"
                  "\"hour_start\":" +
                      String(WATER_HOUR_START) + ",\"hour_end\":" + String(WATER_HOUR_END) + "}}");
    }
    return;
  }

  if (!on) {
    setValve((uint8_t)idx, false);
  }
  server.send(200, "application/json", jsonStatus());
}

static String parseMainValvePeriodArg() {
  String p;
  if (server.hasArg("period")) {
    p = server.arg("period");
  } else if (server.hasArg("plain")) {
    const String body = server.arg("plain");
    const int pos = body.indexOf("\"period\"");
    if (pos >= 0) {
      const int q1 = body.indexOf('"', body.indexOf(':', pos) + 1);
      const int q2 = body.indexOf('"', q1 + 1);
      if (q1 >= 0 && q2 > q1) p = body.substring(q1 + 1, q2);
    }
  }
  p.toLowerCase();
  if (p == "morning" || p == "evening") return p;
  const char *active = nullptr;
  if (inAutoWaterPeriod(&active) && active) return String(active);
  return "";
}

static void handleMainValveConfirm() {
  const String period = parseMainValvePeriodArg();
  const bool wantJson =
      server.method() == HTTP_POST ||
      (server.hasArg("format") && server.arg("format") == "json");

  if (period.length() == 0) {
    const char *err = "{\"error\":\"period required (morning or evening)\"}";
    if (wantJson) {
      server.send(400, "application/json", err);
    } else {
      server.send(400, "text/html",
                  "<!DOCTYPE html><html><body style='font-family:system-ui;padding:2rem'>"
                  "<p>Missing period. Use <code>?period=morning</code> or "
                  "<code>?period=evening</code>.</p><p><a href='/'>Back</a></p></body></html>");
    }
    return;
  }

  if (!confirmMainValve(period.c_str())) {
    const char *err = "{\"error\":\"could not confirm (clock not synced?)\"}";
    if (wantJson) {
      server.send(503, "application/json", err);
    } else {
      server.send(503, "text/html",
                  "<!DOCTYPE html><html><body style='font-family:system-ui;padding:2rem'>"
                  "<p>Could not save confirmation — check ESP clock (NTP).</p>"
                  "<p><a href='/'>Back</a></p></body></html>");
    }
    return;
  }

  if (wantJson) {
    server.send(200, "application/json", jsonStatus());
    return;
  }

  const String title = period == "morning" ? "Morning" : "Evening";
  String html = "<!DOCTYPE html><html><head><meta charset=utf-8><meta name=viewport "
                "content='width=device-width,initial-scale=1'><title>Main valve OK</title></head>";
  html += "<body style='font-family:system-ui;background:#1a1f16;color:#e8efe0;padding:1.5rem'>";
  html += "<h1>Main valve confirmed</h1>";
  html += "<p><strong>" + title +
          "</strong> watering is armed for today. Zone valves may open when beds are dry.</p>";
  html += "<p>Make sure the <strong>main hose valve</strong> is actually ON.</p>";
  html += "<p><a href='/' style='color:#8cf'>Back to garden dashboard</a></p>";
  html += "<script>setTimeout(()=>{location.href='/';},4000);</script></body></html>";
  server.send(200, "text/html", html);
}

static void handleRoot() {
  server.send(200, "text/html", R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Auto-Garden</title>
  <style>
    * { box-sizing: border-box; }
    body { font-family: system-ui, sans-serif; background: #1a1f16; color: #e8efe0; margin: 0; padding: 1.25rem; }
    h1 { font-size: 1.35rem; margin: 0 0 0.25rem; }
    .sub { color: #9aa892; font-size: 0.88rem; margin-bottom: 1.25rem; }
    .meta { color: #7a8574; font-size: 0.8rem; margin-bottom: 1rem; }
    .grid { display: grid; gap: 1rem; grid-template-columns: repeat(auto-fit, minmax(16rem, 1fr)); }
    .card { background: #252b20; border-radius: 10px; padding: 1rem 1.1rem; border: 1px solid #323a2e; }
    .card h2 { font-size: 1rem; margin: 0 0 0.75rem; color: #c5d0bc; }
    .big { font-size: 2rem; font-weight: 600; line-height: 1.1; }
    .row { display: flex; justify-content: space-between; margin: 0.35rem 0; color: #b8c4af; font-size: 0.9rem; }
    .bar { height: 8px; background: #3a4234; border-radius: 5px; margin: 0.75rem 0; overflow: hidden; }
    .fill { height: 100%; background: linear-gradient(90deg, #6b8f71, #3d7a5a); transition: width 0.35s; }
    .valve-row { display: flex; align-items: center; justify-content: space-between; gap: 0.75rem; margin-top: 0.75rem; padding-top: 0.75rem; border-top: 1px solid #3a4234; }
    .badge { font-size: 0.75rem; padding: 0.2rem 0.55rem; border-radius: 999px; font-weight: 600; }
    .badge-off { background: #3a4234; color: #9aa892; }
    .badge-on { background: #2d5a3a; color: #b8f0c0; }
    .badge-wet { background: #5a4a2d; color: #f0d8a8; margin-top: 0.35rem; display: inline-block; }
    .main-valve { margin: 1rem 0; padding: 1rem 1.1rem; background: #2a3224; border-radius: 10px; border: 1px solid #4a6a4a; }
    .main-valve.warn { border-color: #8a6a3a; background: #322a1a; }
    .main-valve.ok { border-color: #3d7a5a; }
    .main-valve p { margin: 0.5rem 0; color: #b8c4af; font-size: 0.9rem; line-height: 1.4; }
    .main-valve .actions { display: flex; flex-wrap: wrap; gap: 0.5rem; margin-top: 0.75rem; }
    button.secondary { background: #3a4234; }
    button.secondary:hover { background: #4a5244; }
    button:disabled { opacity: 0.45; cursor: not-allowed; }
    button { background: #3d7a5a; color: #fff; border: 0; border-radius: 8px; padding: 0.45rem 0.9rem; font-size: 0.85rem; cursor: pointer; }
    button:hover { background: #4a9068; }
    button:active { transform: scale(0.98); }
    .cal { margin-top: 1.25rem; padding: 0.9rem 1rem; background: #202619; border-radius: 8px; color: #9aa892; font-size: 0.82rem; line-height: 1.45; }
    .err { color: #e09090; }
  </style>
</head>
<body>
  <h1>Auto-Garden</h1>
  <p class="sub">3 zones · sensors + valve test panel</p>
  <div class="meta" id="meta">Loading…</div>
  <div id="mainValve"></div>
  <div class="grid" id="zones"></div>
  <div class="cal">
    <strong>Calibration:</strong> note each zone’s <em>raw</em> in dry air (high) and wet soil (low).
    Update <code>ZONE_*_CAL_DRY</code> / <code>ZONE_*_CAL_WET</code> in <code>config.h</code>, then re-flash.
    Raw above <strong id="wetThresh">2400</strong> = water on the PCB (not soil) — shows 100% with a warning.
    <strong>Safety:</strong> one valve at a time · max <span id="maxMin">20</span> min · watering
    <span id="winHours">6:00–22:00</span> local only.
    Turn OFF works anytime.
  </div>
  <script>
    const zonesEl = document.getElementById('zones');
    const metaEl = document.getElementById('meta');
    const mainValveEl = document.getElementById('mainValve');

    function renderMainValve(mv, aw) {
      if (!mv || !mv.required) { mainValveEl.innerHTML = ''; return; }
      const period = mv.active_period;
      const confirmed = mv.confirmed_for_period;
      const cls = confirmed ? 'main-valve ok' : (period ? 'main-valve warn' : 'main-valve');
      let html = `<div class="${cls}"><strong>Main hose valve</strong>`;
      if (period && !confirmed) {
        html += `<p>Turn on the <strong>main supply valve</strong>, then confirm once for <strong>${period}</strong> watering. Zone valves stay OFF until you confirm.</p>`;
        html += `<div class="actions">`;
        html += `<button type="button" id="mvConfirm" data-period="${period}">Main valve ON — enable ${period}</button>`;
        if (!mv.morning_confirmed) html += `<button type="button" class="secondary mv-alt" data-period="morning">Confirm morning</button>`;
        if (!mv.evening_confirmed) html += `<button type="button" class="secondary mv-alt" data-period="evening">Confirm evening</button>`;
        html += `</div>`;
      } else if (confirmed) {
        html += `<p>✓ <strong>${period}</strong> confirmed for today — auto-water may run when beds are dry.</p>`;
      } else if (mv.morning_confirmed && !mv.evening_confirmed) {
        html += `<p>✓ Morning confirmed. Evening confirm before 7 PM window.</p>`;
      } else if (mv.evening_confirmed && !mv.morning_confirmed) {
        html += `<p>✓ Evening confirmed.</p>`;
      } else {
        html += `<p>Confirm before each watering window (morning 8–11, evening 7–10).</p>`;
        html += `<div class="actions">`;
        html += `<button type="button" class="secondary mv-alt" data-period="morning">Confirm morning</button>`;
        html += `<button type="button" class="secondary mv-alt" data-period="evening">Confirm evening</button>`;
        html += `</div>`;
      }
      html += `</div>`;
      mainValveEl.innerHTML = html;
      mainValveEl.querySelectorAll('button[data-period]').forEach(btn => {
        btn.addEventListener('click', () => confirmMainValve(btn.dataset.period, btn));
      });
    }

    async function confirmMainValve(period, btn) {
      if (btn) btn.disabled = true;
      try {
        const r = await fetch('/api/main-valve/confirm?format=json', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ period }),
        });
        const data = await r.json();
        if (!r.ok) {
          metaEl.innerHTML = '<span class="err">' + (data.error || 'Confirm failed') + '</span>';
          return;
        }
        render(data);
      } catch (e) {
        metaEl.innerHTML = '<span class="err">Confirm failed</span>';
      } finally {
        if (btn) btn.disabled = false;
      }
    }

    function badge(on) {
      return on
        ? '<span class="badge badge-on">VALVE ON</span>'
        : '<span class="badge badge-off">VALVE OFF</span>';
    }

    function formatWater24(sec) {
      sec = Math.max(0, Math.floor(sec || 0));
      if (sec >= 3600) return (sec / 3600).toFixed(1) + ' h';
      if (sec >= 60) return Math.floor(sec / 60) + 'm ' + (sec % 60) + 's';
      return sec + ' s';
    }

    function render(data) {
      const p = data.watering_policy || {};
      const sp = data.sensor_policy || {};
      if (sp.wet_raw_threshold) document.getElementById('wetThresh').textContent = sp.wet_raw_threshold;
      if (p.max_minutes) document.getElementById('maxMin').textContent = p.max_minutes;
      if (p.hour_start != null && p.hour_end != null) {
        document.getElementById('winHours').textContent =
          `${p.hour_start}:00–${p.hour_end}:00`;
      }
      const allow = p.allowed_now !== false;
      const mcu = data.mcu || {};
      const cool = data.cooling || {};
      let tempNote = '';
      if (typeof mcu.temp_c === 'number') {
        tempNote = ` · MCU ${mcu.temp_c.toFixed(1)}°C`;
        if (cool.fan_on) tempNote += ' · fan ON';
      }
      metaEl.textContent =
        `${data.hostname}.local · ${data.ip} · RSSI ${data.rssi} dBm` + tempNote +
        ` · ` +
        (allow ? 'watering OK now' : 'night — valves OFF only') +
        ` · ${new Date().toLocaleTimeString()}`;
      renderMainValve(data.main_valve, data.auto_water);
      zonesEl.innerHTML = data.zones.map(z => `
        <div class="card">
          <h2>Zone ${z.id.toUpperCase()} — ${z.name}</h2>
          ${z.sensor_wet_warning ? '<span class="badge badge-wet">⚠ WET SENSOR — dry/cover PCB</span>' : ''}
          ${z.sensor_valve_interference ? '<span class="badge badge-wet">valve on — moisture held</span>' : ''}
          <div class="big">${z.moisture_percent.toFixed(1)}%</div>
          <div class="bar"><div class="fill" style="width:${Math.max(0, Math.min(100, z.moisture_percent))}%"></div></div>
          <div class="row"><span>ADC raw</span><span>${z.raw}</span></div>
          <div class="row"><span>Voltage</span><span>${z.millivolts} mV</span></div>
          <div class="row"><span>Sensor GPIO</span><span>${z.sensor_pin}</span></div>
          <div class="row"><span>Cal dry / wet</span><span>${z.cal_dry} / ${z.cal_wet}</span></div>
          <div class="row"><span>Watered (24h)</span><span>${formatWater24(z.watered_seconds_24h)}</span></div>
          <div class="valve-row">
            <div>${badge(z.valve_on)}<div class="row" style="margin-top:0.35rem"><span>Valve GPIO</span><span>${z.valve_pin}</span></div>
            ${z.valve_on && z.valve_on_seconds ? `<div class="row"><span>On for</span><span>${z.valve_on_seconds}s</span></div>` : ''}</div>
            <button type="button" data-zone="${z.id}" data-on="${z.valve_on}" ${!z.valve_on && !allow ? 'disabled title="Night window"' : ''} ${!z.valve_on && z.sensor_wet_warning ? 'disabled title="Wet sensor — dry/cover PCB"' : ''}>${z.valve_on ? 'Turn OFF' : 'Turn ON'}</button>
          </div>
        </div>
      `).join('');

      zonesEl.querySelectorAll('button[data-zone]').forEach(btn => {
        btn.addEventListener('click', () => toggleValve(btn.dataset.zone, btn));
      });
    }

    async function refresh() {
      try {
        const r = await fetch('/api/status');
        render(await r.json());
      } catch (e) {
        metaEl.innerHTML = '<span class="err">Could not reach ESP32 API</span>';
      }
    }

    async function toggleValve(id, btn) {
      btn.disabled = true;
      try {
        const r = await fetch('/api/valve', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ id, toggle: true })
        });
        const data = await r.json();
        if (!r.ok) {
          metaEl.innerHTML = '<span class="err">' + (data.error || 'Valve command failed') + '</span>';
          return;
        }
        render(data);
      } catch (e) {
        metaEl.innerHTML = '<span class="err">Valve command failed</span>';
      } finally {
        btn.disabled = false;
      }
    }

    refresh();
    setInterval(refresh, 3000);
  </script>
</body>
</html>
)rawliteral");
}

static void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nAuto-Garden — 3-zone monitor + valve test");

  analogReadResolution(12);
  for (uint8_t i = 0; i < ZONE_COUNT; i++) {
    analogSetPinAttenuation(zones[i].sensorPin, ADC_11db);
    pinMode(zones[i].sensorPin, INPUT);
    pinMode(zones[i].valvePin, OUTPUT);
    digitalWrite(zones[i].valvePin, LOW);
    Serial.printf("Zone %s %s: sensor GPIO %d, valve GPIO %d\n", zones[i].id, zones[i].name,
                  zones[i].sensorPin, zones[i].valvePin);
  }
#if COOL_FAN_PIN >= 0
  pinMode(COOL_FAN_PIN, OUTPUT);
  digitalWrite(COOL_FAN_PIN, LOW);
  Serial.printf("MOSFET ch4 GPIO %d: case fan (pump later), on >= %.0f C off <= %.0f C\n", COOL_FAN_PIN,
                COOL_FAN_ON_TEMP_C, COOL_FAN_OFF_TEMP_C);
#endif

  connectWiFi();
  setupOta();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/health", HTTP_GET, handleApiHealth);
  server.on("/api/status", HTTP_GET, handleApiStatus);
  server.on("/api/readings", HTTP_GET, handleApiReadings);
  server.on("/api/valve", HTTP_POST, handleApiValve);
  server.on("/api/main-valve/confirm", HTTP_GET, handleMainValveConfirm);
  server.on("/api/main-valve/confirm", HTTP_POST, handleMainValveConfirm);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("HTTP server started on port 80");
}

void loop() {
  ArduinoOTA.handle();
  server.handleClient();
  enforceValveSafety();
  tickAutoWater();
  tickCoolingFan();

  static uint32_t lastLog = 0;
  if (millis() - lastLog > 5000) {
    lastLog = millis();
    for (uint8_t i = 0; i < ZONE_COUNT; i++) {
      const SensorReading r = readZoneSensor(i);
      Serial.printf("[%s %s] raw=%d mV=%d moisture=%.1f%% valve=%s%s\n", zones[i].id, zones[i].name,
                    r.raw, r.millivolts, r.moisturePercent, valveOn[i] ? "ON" : "OFF",
                    r.wetSensorWarning ? " WET_SENSOR" : "");
    }
  }
}
