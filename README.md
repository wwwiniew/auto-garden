# Auto-Garden

ESP32 irrigation controller for **3 drip zones**. The board reads soil sensors, keeps time via NTP, opens 12 V solenoid valves, and serves a web UI. **No Raspberry Pi** — watering runs on the ESP32 even if a PC is off.

Firmware: `firmware/poc-soil-monitor/` (PlatformIO, Arduino). Current version **2.6**.

Full project note (how it works, BOM, plumbing): [docs/auto-garden.md](docs/auto-garden.md). Parts links: [docs/SOURCING.md](docs/SOURCING.md). Wiring: [docs/WIRING.md](docs/WIRING.md).

WiFi passwords and other secrets live in **gitignored** `include/config.h` (copy from `config.example.h`). They are not in this repo.

| Zone | Crop | Sensor GPIO | Valve GPIO (MOSFET) |
|------|------|-------------|---------------------|
| A | Peppers | 32 | 26 (ch 1) |
| B | Tomatoes | 33 | 27 (ch 2) |
| C | Beans | 34 | 14 (ch 3) |
| — | Case fan (pump later) | — | 12 (ch 4) |

mDNS: `http://auto-garden.local/`

## How watering works

Local time (US Eastern in `config.example.h`; change `TIMEZONE` for your locale):

| Window | Hours | Behavior |
|--------|-------|----------|
| Morning | 8:00–10:59 | Scan every 30 min; water dry zones |
| Evening | 7:00–9:59 | Same |
| Lockout | 10:00 PM – 6:00 AM | No valve may open |

- A zone is dry if moisture **&lt; 45%**.
- Dry zones get a **5 min** pulse, **one at a time**, with a 2 s gap.
- Auto-water will not open zone valves until you confirm the **manual main hose valve** for that morning or evening (`/api/main-valve/confirm` or the banner on the web UI).
- Extra fail-safes: 20 min max per valve, wet-PCB raw **&gt; 2400** blocks that zone, one valve at a time.

MOSFET ch 4 runs a case fan from ESP32 internal temp (on ≥ 55 °C, off ≤ 50 °C).

## Wiring (v1.2 capacitive probe)

| Sensor label | Wire color (typical) | ESP32-D |
|--------------|----------------------|---------|
| **VCC** / **+** | Red | **3V3** (3.3 V) |
| **GND** / **-** | Black | **GND** |
| **AOUT** / **S** / **AO** | Yellow | GPIO **32 / 33 / 34** per zone |

See [docs/WIRING.md](docs/WIRING.md) for pin notes and troubleshooting.

**Important:** Use **3.3 V**, not 5 V. Use **ADC1** pins (32/33/34) so WiFi and analog reads work together. Keep the small PCB at the top of the probe above the soil and out of rain — v1.2 is not IP65.

## Setup

1. Install [PlatformIO](https://platformio.org/) (CLI or VS Code extension).

2. Copy WiFi config (this file is gitignored):
   ```bash
   cp firmware/poc-soil-monitor/include/config.example.h \
      firmware/poc-soil-monitor/include/config.h
   ```
   Edit `config.h` with your SSID and password. Change `OTA_PASSWORD` if you do not want the example default.

3. First flash over USB:
   ```bash
   cd firmware/poc-soil-monitor
   pio run -t upload
   ```

4. Later updates over WiFi:
   ```bash
   pio run -t upload -e esp32dev_ota
   ```
   OTA auth in `platformio.ini` must match `OTA_PASSWORD` in `config.h`.

5. Serial monitor (115200) prints the IP. Browser: `http://auto-garden.local/` or `http://<esp32-ip>/`.

### Calibration

Per-zone `ZONE_*_CAL_DRY` / `ZONE_*_CAL_WET` in `config.h`. Higher raw = drier.

1. Note **raw** in dry air and in soaked soil on the web UI.
2. Set `CAL_DRY` (high) and `CAL_WET` (low), then re-flash.
3. Raw **&gt; 2400** is treated as a wet PCB, not wet soil.

Example field values after a soak (v1.2 probes at 3.3 V):

| Zone | CAL_DRY | CAL_WET |
|------|---------|---------|
| A Peppers | 2200 | 1405 |
| B Tomatoes | 2200 | 1384 |
| C Beans | 2200 | 1483 |

## HTTP API

| Endpoint | Purpose |
|----------|---------|
| `GET /api/status` | Full state (zones, auto-water, main valve, MCU temp) |
| `GET /api/health` | `{ ok, device, updated }` |
| `GET /api/readings` | Same payload as `/api/status` |
| `POST /api/valve` | `{"id":"a","on":true}` or `{"id":"b","toggle":true}` |
| `GET` / `POST /api/main-valve/confirm?period=morning` | Confirm hose is on for that window |

Any HTTP client on the LAN can monitor or confirm; nothing in this repo calls a cloud API.

## Plumbing (hose phase)

```
Spigot → hose → [manual main valve] → 25 PSI regulator → 1/2" manifold
         → 3× 12 V NC solenoids → 1/4" drip → beds
```

One zone open at a time (firmware + plumbing). Pump/tank later can reuse MOSFET ch 4.
