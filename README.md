# Auto-Garden

ESP32-based garden automation. This repo starts with a **soil moisture POC**: one capacitive sensor, WiFi, and a built-in web page.

Hardware plan and BOM live in the Obsidian vault: `billclaw/Agent-Projects/auto-garden.md`.

## POC firmware

Location: `firmware/poc-soil-monitor/`

- **3 zones** — sensors on GPIO **32 / 33 / 34**, valves on **26 / 27 / 14**
- Web UI: all sensors, valve status, **toggle buttons** for testing
- JSON: `GET /api/status`, `POST /api/valve` with `{"id":"a","toggle":true}`
- mDNS: `http://auto-garden.local/`

### Wiring (v1.2 sensor → ESP32-D)

| Sensor label | Wire color (typical) | ESP32-D |
|--------------|----------------------|---------|
| **VCC** / **+** | Red | **3V3** (3.3 V) |
| **GND** / **-** | Black | **GND** |
| **AOUT** / **S** / **AO** | Yellow | **GPIO 32** |

See [docs/WIRING.md](docs/WIRING.md) for photos, pin notes, and troubleshooting.

**Important:** Use **3.3 V**, not 5 V, on most DevKit boards when powering the sensor from the ESP32 pin. GPIO **32** is on **ADC1** (works while WiFi is on).

### Setup

1. Install [PlatformIO](https://platformio.org/) (CLI or VS Code extension).

2. Copy WiFi config:
   ```bash
   cp firmware/poc-soil-monitor/include/config.example.h \
      firmware/poc-soil-monitor/include/config.h
   ```
   Edit `config.h` with your SSID and password.

3. Build and upload (USB to ESP32):
   ```bash
   cd firmware/poc-soil-monitor
   pio run -t upload
   ```

### Next USB flash (TODO)

~~Enable OTA~~ **Done in v1.2** — future updates over WiFi:

```bash
cd firmware/poc-soil-monitor
pio run -t upload -e esp32dev_ota
```

Password: `OTA_PASSWORD` in `config.h` (default `auto-garden`, matches `platformio.ini`).

First flash after OTA was added still requires **USB** once; after that use `esp32dev_ota` only.

**Calibration (2026-06-29, soaked after rain):**

| Zone | CAL_DRY | CAL_WET | Soaked raw |
|------|---------|---------|------------|
| A Peppers | 2200 | 1405 | ~1405 |
| B Tomatoes | 2200 | 1384 | ~1384 |
| C Beans | 2200 | 1483 | ~1483 |

Raw &gt; **2400** = wet PCB warning (not soil). Re-calibrate CAL_WET when soaked; CAL_DRY when beds are dry.


4. Open serial monitor for the IP address:
   ```bash
   pio device monitor
   ```

5. In a browser: `http://<esp32-ip>/` or try `http://auto-garden.local/`

### Calibration

Per-zone values in `config.h`: `ZONE_A_CAL_DRY` / `ZONE_A_CAL_WET` (and B, C).

1. Open the web UI — note **raw** for each zone in air (dry) and wet soil.
2. Set `CAL_DRY` to the dry reading (higher) and `CAL_WET` to the wet reading (lower).
3. Re-flash. Unconnected zones will read ~0 raw until sensors are wired.

### API (OpenClaw + UI)

`GET /api/status` — full state for monitoring and web UI:

```json
{
  "device": "auto-garden",
  "version": "1.1",
  "updated": "2026-05-31T16:30:00Z",
  "uptime_ms": 123456,
  "healthy": true,
  "wifi": { "connected": true, "hostname": "auto-garden", "ip": "192.168.68.50", "rssi": -55 },
  "relays": { "valve_a": false, "valve_b": false, "valve_c": false },
  "valve_active": null,
  "sensors": {
    "a": { "name": "Peppers", "moisture_percent": 42.5, "raw": 2100, "millivolts": 1850, "pin": 32 }
  },
  "zones": [ "... full per-zone detail ..." ]
}
```

| Endpoint | Purpose |
|----------|---------|
| `GET /api/health` | Quick `{ ok, device, updated }` |
| `GET /api/readings` | Same payload as `/api/status` |
| `POST /api/valve` | `{"id":"a","on":true}` or `{"id":"b","toggle":true}` |

OpenClaw: `node ~/.openclaw/workspace/scripts/auto-garden-remote-health.mjs` with `GARDEN_BASE_URL=http://auto-garden.local` in `~/.openclaw/.env`.

**Main valve:** zone auto-water is blocked until you confirm the manual hose valve (`POST /api/main-valve/confirm`). OpenClaw prompts at 7:55 AM / 6:55 PM via `auto-garden-main-valve-prompt.mjs`.

## Next steps (full garden)

- Three zones (GPIO 32/33/34) + valves on GPIO 26/27/14
- Standalone logic on ESP32; optional OpenClaw/MQTT from the Pi
- Garden hose → regulator → solenoids (see vault docs)
