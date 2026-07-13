# Wiring — POC soil sensor (v1.2) + ESP32-D

## Parts

- **ESP32-D** — ESP32-DevKitC with **ESP32-WROOM-32D** (dual-core, 38-pin or 30-pin dev board)
- **Capacitive soil moisture sensor v1.2** — 3-pin analog module (NOT the resistive two-prong type)

## Sensor connector (3-pin)

Most v1.2 boards use a **3-pin header** on the small PCB at the top of the probe:

```
  [ VCC ] [ GND ] [ AOUT ]
    +       -        S
```

Some ship with a **3-wire cable** already soldered:

| Wire (typical) | Sensor pin | Connect to ESP32 |
|----------------|------------|------------------|
| **Red** | VCC / + | **3V3** |
| **Black** | GND / - | **GND** |
| **Yellow** (or white) | AOUT / S / AO | **GPIO 32** |

### Which ESP32 pins?

For this POC we use **GPIO 32** (ADC1 channel — safe with WiFi enabled).

Later, for three beds:

| Bed | Sensor GPIO | Valve GPIO (MOSFET ch) |
|-----|-------------|-------------------------|
| Peppers | 32 | 26 (ch 1) |
| Tomatoes | 33 | 27 (ch 2) |
| Beans | 34 | 14 (ch 3) |
| *(aux)* | — | **12 (ch 4)** — case fan now; reservoir pump later |

Set `MOSFET_CH4_PIN` in `config.h` to match your **IN4** wire if not GPIO 12.

## Case fan / pump (MOSFET channel 4)

Firmware drives **ch 4** from ESP32 **internal temperature** (`temperatureRead()`):

- Fan **ON** when MCU ≥ **55°C**
- Fan **OFF** when MCU ≤ **50°C**

This is **chip junction temp**, not air in the box — it runs hotter than ambient but is good for “cool the enclosure” control. `/api/status` exposes `mcu.temp_c` and `cooling.fan_on`.

When you add the pump, reuse the same GPIO; change firmware role from fan to pump (or share with rules).

## Physical install

- Push the **probe** into the soil; keep the **small PCB at the top** above the soil line when possible.
- v1.2 is **not IP65** — rain on the PCB will shorten its life. For permanent outdoor use, upgrade to DFRobot SEN0308 later.

## Power notes (v1.2 vs v2.0)

- **v1.2** often behaves best at **3.3 V** from the ESP32 (some units work on 5 V — check your module).
- If readings are stuck at 0 or 4095: check VCC/GND, confirm **GPIO 32**, and try re-seating wires.

## Sanity check

1. Flash the POC firmware and open Serial Monitor (115200 baud).
2. WiFi connects → note the IP.
3. Open `http://<ip>/` — moisture % should change when you touch the probe or dip it in water.
4. Dry air ≈ higher raw; wet soil ≈ lower raw (typical for v1.2 at 3.3 V).

## Breadboard layout (text)

```
ESP32-D                         Soil sensor v1.2
─────────                       ────────────────
3V3 ─────────────────────────── VCC
GND ─────────────────────────── GND
GPIO32 ──────────────────────── AOUT
```

No extra resistors required for this POC.
