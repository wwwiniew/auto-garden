# Auto-Garden — ESP32 irrigation controller

**Status:** Operational — firmware **v2.6** on ESP32-D  
**Last updated:** 2026-08-12

Standalone 3-zone drip irrigation. The **ESP32 is the controller** — it reads soil sensors, keeps time via NTP, opens valves, and serves a web UI. No Raspberry Pi is required.

Optional LAN scripts only prompt for the manual hose valve and alert if a watering window finished with beds still dry.

| Zone | Bed | Crop |
| :-- | :-- | :-- |
| A | Bed 1 | Peppers |
| B | Bed 2 | Tomatoes |
| C | Bed 3 | Beans |

**Water supply:** garden hose at the spigot (house pressure). No pump or tank. A **manual main hose valve** stays off until you confirm it for that morning or evening window.

**Later:** reservoir + 12V pump on MOSFET channel 4 (same pin as the case fan today).

WiFi passwords stay in gitignored `firmware/poc-soil-monitor/include/config.h` (copy from `config.example.h`). They are not in this repo.

---

## Architecture

```
Spigot → hose → [manual main valve] → 25 PSI regulator → 1/2" manifold
                                              │
                    ┌─────────────────────────┼─────────────────────────┐
                    ▼                         ▼                         ▼
              Valve A (NC)              Valve B (NC)              Valve C (NC)
                    │                         │                         │
              Peppers drip            Tomatoes drip              Beans drip
                    ▲                         ▲                         ▲
              Sensor A GPIO32           Sensor B GPIO33           Sensor C GPIO34

ESP32-D  ──GPIO──► 4-ch MOSFET (IN1–IN3 = valves, IN4 = case fan)
         ──WiFi──► http://auto-garden.local/   (UI + JSON API + OTA)
         ──NTP──►  local clock (US Eastern)
```

**Who does what**

| Piece | Role |
| :-- | :-- |
| **ESP32-D** | Brain. Moisture, schedule, valve GPIO, fail-safes, web UI, OTA. Works if the house PC is off. |
| **4-ch MOSFET** | Switches 12 V to the three solenoids + enclosure fan. |
| **Capacitive probes** | Analog moisture per bed (ADC1 pins, safe with WiFi). |
| **Manual hose valve** | Physical supply. Firmware will not auto-open zone valves until you confirm it for that period. |
| **Optional LAN client** | Reminder to confirm the hose; post-window check that only alerts on failure. |

---

## How the ESP32 waters

Firmware lives in `firmware/poc-soil-monitor/` (PlatformIO, Arduino). Loop: OTA → HTTP → valve safety → auto-water → case fan.

### Daily windows (local time)

| Window | Hours | What happens |
| :-- | :-- | :-- |
| **Morning auto-water** | 8:00–10:59 AM | Every **30 min**, scan all zones; water any that are dry |
| **Evening auto-water** | 7:00–9:59 PM | Same |
| **Hard lockout** | 10:00 PM – 6:00 AM | No valve may open (auto, API, or web UI) |

A scan only runs after the **main hose valve is confirmed** for that period (once per morning, once per evening). Confirm from the web UI banner or `GET/POST /api/main-valve/confirm?period=morning`. Confirmation is stored in ESP32 flash (NVS) as today’s date.

### Per-zone pulse

1. Moisture **&lt; 45%** → zone is queued (wet-PCB sensors are skipped).
2. Zones run **one at a time** (avoids starving drip lines).
3. Each dry zone gets a **5 minute** pulse, then **2 s** gap, then the next.
4. Pulse length is fixed. Live ADC while a solenoid is on is noisy (especially tomatoes), so the firmware does **not** stop early at 75% during a pulse. It holds the last stable reading until **3 s** after the valve closes.

If every zone is already ≥ 45%, the scan does nothing.

### Safety (always on)

| Rule | Detail |
| :-- | :-- |
| One valve at a time | Opening B or C closes the others first |
| Max run | **20 min** auto-off per valve (failsafe) |
| Wet sensor PCB | Raw **&gt; 2400** means rain on the electronics, not wet soil — that zone will not water (auto, API, or UI) |
| Night lockout | 10 PM–6 AM |
| OTA | Valves and fan forced OFF before a WiFi flash |

### Case fan (MOSFET ch 4)

ESP32 **internal** junction temp (`temperatureRead()`), not air in the box:

- Fan **ON** at ≥ **55 °C**
- Fan **OFF** at ≤ **50 °C**

Same GPIO is reserved for a future reservoir pump.

---

## Web UI and API

mDNS: [http://auto-garden.local/](http://auto-garden.local/)

The page shows moisture, raw ADC, valve state, main-valve confirm, and per-zone toggle buttons (still subject to night lockout and wet-sensor block).

| Endpoint | Purpose |
| :-- | :-- |
| `GET /api/status` | Full state (zones, auto-water, main valve, MCU temp, fan) |
| `GET /api/health` | `{ ok, device, updated }` |
| `GET /api/readings` | Same payload as `/api/status` |
| `POST /api/valve` | `{"id":"a","on":true}` or `{"id":"b","toggle":true}` |
| `GET` / `POST /api/main-valve/confirm?period=morning` | Confirm hose is on for that window |

Firmware version is in `/api/status` → `version` (currently `"2.6"`).

---

## GPIO map

| Function | ESP32 GPIO | MOSFET |
| :-- | :-- | :-- |
| Peppers sensor | **32** (ADC1) | — |
| Tomatoes sensor | **33** (ADC1) | — |
| Beans sensor | **34** (ADC1) | — |
| Peppers valve | **26** | IN1 / ch 1 |
| Tomatoes valve | **27** | IN2 / ch 2 |
| Beans valve | **14** | IN3 / ch 3 |
| Case fan (pump later) | **12** | IN4 / ch 4 |

Sensors: **3.3 V** and GND from the ESP32. Do not use 5 V on these v1.2 modules. Use ADC1 pins only (ADC2 conflicts with WiFi).

Wiring photos and troubleshooting: [WIRING.md](WIRING.md).

---

## Sensors and calibration

**Installed:** cheap capacitive soil probes **v1.2** (3-pin analog). The small PCB at the top of the probe is **not weatherproof** — keep it above the soil line and out of rain. Raw **&gt; 2400** is treated as a wet PCB, not wet soil.

**Upgrade path:** DFRobot [SEN0308](https://www.dfrobot.com/product-2054.html) IP65 probes with 1.5 m cable (same analog wiring).

Moisture % is a linear map of raw ADC between per-zone dry and wet points in `config.h`. Higher raw = drier.

**Field cal (2026-06-29, soaked after rain):**

| Zone | `CAL_DRY` | `CAL_WET` | Soaked raw |
| :-- | :-- | :-- | :-- |
| A Peppers | 2200 | 1405 | ~1405 |
| B Tomatoes | 2200 | 1384 | ~1384 |
| C Beans | 2200 | 1483 | ~1483 |

Re-set `CAL_WET` after a full soak; `CAL_DRY` when beds are air-dry. Then OTA re-flash.

---

## Firmware flash

1. Copy `firmware/poc-soil-monitor/include/config.example.h` → `config.h` (gitignored). Fill WiFi SSID/password.
2. First flash over USB:

```bash
cd firmware/poc-soil-monitor
pio run -t upload
```

3. Later updates over WiFi (host `auto-garden.local`):

```bash
pio run -t upload -e esp32dev_ota
```

OTA password is `OTA_PASSWORD` in `config.h` (must match `platformio.ini` `--auth=`).

Timezone is US Eastern with DST (`EST5EDT,M3.2.0,M11.1.0`). Change `TIMEZONE` in `config.h` for another locale.

---

## Plumbing

```
Spigot → garden hose → [3/4" GHT F to 1/2" NPT M] → 25 PSI drip regulator
         → 1/2" main → tee/split → ┬─ Valve A (NC) → 1/2" M NPT to 1/4" barb → Peppers
                                  ├─ Valve B (NC) → 1/2" M NPT to 1/4" barb → Tomatoes
                                  └─ Valve C (NC) → 1/2" M NPT to 1/4" barb → Beans
```

- **Teflon tape** on all 1/2" NPT threads.
- **One zone open at a time** is also a firmware rule.
- Pressure regulator is strongly recommended so drip fittings don’t blow apart.

Sourcing links and cost: [SOURCING.md](SOURCING.md).

---

## Bill of materials (what was built)

### Phase 1 — garden hose (current)

| Category | Component | Qty | Why |
| :-- | :-- | :-- | :-- |
| **Controller** | ESP32-D DevKit (ESP-WROOM-32) | 1 | Sensors, valves, schedule, web UI, OTA |
| **Sensing** | Capacitive soil probe v1.2 | 3 | One per bed (upgrade to SEN0308 when replacing) |
| **Valves** | 12 V solenoid, NC, 1/2" NPT | 3 | Zone on/off (~320 mA each) |
| **Control** | 4-channel MOSFET (IRLZ44N) | 1 | 3 valves + fan |
| **Power** | 12 V 2 A PSU + barrel-to-screw adapter | 1 | Valve + fan power |
| **Plumbing** | 3/4" GHT F → 1/2" NPT M | 1 | Hose → manifold |
| **Plumbing** | 25 PSI drip pressure regulator | 1 | Protect drip |
| **Plumbing** | 1/2" barbed tees / small manifold | 2 | Split to three valves |
| **Plumbing** | 1/2" NPT M → 1/4" barb | 3 | Valve outlet → drip |
| **Irrigation** | 1/4" drip kit | 1 | Tubing, tees, stakes, drippers |
| **Housing** | IP65 box (~10×8×4") | 1 | ESP32 + MOSFET + PSU |
| **Sealing** | PG7 cable glands | ~10 | Sensor and valve cable entries |
| **Cooling** | 12 V case fan | 1 | MOSFET ch 4 |

Amazon / vendor links: [SOURCING.md](SOURCING.md).

**Not used:** Raspberry Pi, USB serial “brain,” MQTT broker, or a pump.

### Later (deferred)

- DFRobot SEN0308 IP65 sensors
- Reservoir + 12 V diaphragm pump (swap fan role on GPIO 12; upgrade PSU to 5 A)

---

## Optional: LAN monitoring

Watering does **not** depend on a PC. Any HTTP client on the LAN can:

| Job | When | Purpose |
| :-- | :-- | :-- |
| Main-valve prompt | 7:55 AM / 6:55 PM | Remind to turn on the hose and hit the confirm URL |
| Post-water check | 11:00 AM / 10:00 PM | Alert **only** if irrigable zones are still &lt; 45% |

Point the client at `http://auto-garden.local` (`GET /api/status`, `GET/POST /api/main-valve/confirm`).

---

## What changed from the original plan

The first notes treated a **Raspberry Pi 3B as the brain** and the ESP32 as USB I/O. That split was dropped:

- Scheduling, thresholds, and logging run **on the ESP32**.
- The Pi is unused for this project.
- Cheap v1.2 probes shipped first; SEN0308 remains the outdoor-rated replacement.
- Main hose confirm was added so zone valves cannot dump water if the spigot is still shut (or left open overnight).
