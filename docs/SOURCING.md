# Auto-Garden — sourcing & BOM

Companion to [auto-garden.md](auto-garden.md). Hardware as built (ESP32 controller, no Pi).

**Last reviewed:** 2026-08-12

**Beds:** Peppers · Tomatoes · Beans (3 zones)

**Water supply (now):** Garden hose · **Later:** reservoir + pump

---

## 1. Sensing

### Installed — capacitive v1.2 (analog, 3-pin)

Cheap probes. PCB at the top is **not IP65**. Power from ESP32 **3.3 V**. GPIO 32 / 33 / 34.

Search: `capacitive soil moisture sensor v1.2`

### Upgrade — DFRobot SEN0308 IP65

Same analog wiring; weatherproof probe + 1.5 m cable.

| Part | Qty | Link | Notes |
| :-- | :-- | :-- | :-- |
| Gravity SEN0308 IP65 | 3 | [product-2054](https://www.dfrobot.com/product-2054.html) | ~$14.50 ea at 3+ qty (~$43.50) |

---

## 2. Valves (12 V NC, 1/2")

**Specs:** 12 V DC · normally closed · ~320 mA · min ~3 PSI · 1/2" port · water only.

### Same part (Adafruit 997) — distributors

| Source | Price | Link | Stock |
| :-- | :-- | :-- | :-- |
| **PiShop.us** | $6.95 ea | [Adafruit 997](https://www.pishop.us/product/plastic-water-solenoid-valve-12v-1-2-nominal/) | In stock |
| **Newegg** | $6.95 ea | [ADA-997](https://www.newegg.com/adafruit-industries-adaid-997-other/p/2CS-0018-00040) | Verify |
| **Abra Electronics** | $12.17 ea | [997-ADA](https://www.abra-electronics.com/electromechanical/solenoids/liquid-solenoids/997-plastic-water-solenoid-valve-12v-1-2-npt-997-ada.html) | In stock |

### Amazon equivalents

| Link | Notes |
| :-- | :-- |
| [B07KCGYQVD](https://www.amazon.com/Ximimark-Electric-Solenoid-Magnetic-Normally/dp/B07KCGYQVD) | 2-pack ~$10; two packs = 4 valves |
| [B08KS6WHM2](https://www.amazon.com/GREDIA-Solenoid-Normally-Closed-Switch/dp/B08KS6WHM2) | ~$11 ea, single |
| [B07MY7D1GT](https://www.amazon.com/GRODIA-Solenoid-Normally-Closed-Switch/dp/B07MY7D1GT) | GREDIA alt ASIN |

---

## 3. Water supply

### Option A — Garden hose (current, no tank)

You provide the hose from the spigot. Order:

| Part | Qty | Search / notes |
| :-- | :-- | :-- |
| Hose → 1/2" NPT adapter | 1 | `garden hose 3/4 female to 1/2 NPT adapter` |
| Drip pressure regulator | 1 | `25 PSI drip irrigation pressure regulator` (or 30 PSI) |
| 1/2" barbed tee(s) | 2 | Split to 3 valve inlets; or a small 1/2" 4-way manifold |
| 1/2" NPT → 1/4" barb | 3 | One per valve outlet |
| 1/4" inline check valve | 0–3 | Optional if beds are uphill |

**Skip for now:** pump, reservoir, suction hose, 12 V 5 A PSU (2 A is enough for valves + fan).

```
Spigot → hose → [manual main valve] → adapter → regulator → 1/2" main → 3× NC valve → 1/4" drip → beds
```

### Option B — Reservoir + self-priming pump (defer until tank)

| Part | Link | Notes |
| :-- | :-- | :-- |
| Nodehawk 12 V diaphragm | [B0D1FR3RFK](https://www.amazon.com/nodehawk-Diaphragm-Adjustable-Pressure-Suitable/dp/B0D1FR3RFK) | **Not submersible**; dry mount + suction hose |
| Suction hose + strainer | Search | Reservoir → pump inlet |
| 12 V 5 A PSU | [B08GCR1GD8](https://www.amazon.com/Chanzon-Supply-Bundle-Adapter-Charger/dp/B08GCR1GD8) | Pump + valves |

Reuse MOSFET **ch 4 / GPIO 12** (today: case fan).

### Option C — Submersible in tank (defer)

| Part | Link | Notes |
| :-- | :-- | :-- |
| SEAFLO submersible inline | [B074G2V8YC](https://www.amazon.com/SEAFLO-Submersible-Inline-Transfer-Gallons/dp/B074G2V8YC) | Verify pressure for NC valves |
| HiLetgo 12 V submersible | [B01MRR4HGK](https://www.amazon.com/HiLetgo-Water-Submersible-Aquarium-Fountain/dp/B01MRR4HGK) | Budget; may lack pressure |

---

## 4. Logic & control (Amazon)

No Raspberry Pi. The ESP32 is the controller.

| Part | Qty | Link / search | Notes |
| :-- | :-- | :-- | :-- |
| ESP32-D Dev Board | 1 | [B08D5ZD528](https://www.amazon.com/ESP-WROOM-32-Development-Microcontroller-Integrated-Compatible/dp/B08D5ZD528) | ESP-WROOM-32; first flash USB, then OTA |
| 4-channel MOSFET | 1 | [B08SJQTQ4Y](https://www.amazon.com/ANMBEST-Trigger-Channel-Adjustment-Electronic/dp/B08SJQTQ4Y) | IN1–3 valves; IN4 fan (pump later) |
| 12 V PSU | 1 | **2 A** now; **5 A** with pump | [Chanzon 5A](https://www.amazon.com/Chanzon-Supply-Bundle-Adapter-Charger/dp/B08GCR1GD8) for pump phase |
| USB cable | 1 | `USB A to Micro USB` (or USB-C, match the board) | First flash only |
| Hookup wire | 1 | `22 AWG silicone wire kit` | Sensors + MOSFET inputs |
| 12 V case fan | 1 | Size to the enclosure | MOSFET ch 4 |

**GPIO:** sensors 32 / 33 / 34 · valves 26 / 27 / 14 · fan 12.

---

## 5. Enclosure & irrigation (Amazon)

| Part | Link / search |
| :-- | :-- |
| IP65 box | [B00FD04JD6](https://www.amazon.com/Polycarbonate-Water-Tight-Rust-Proof-Non-Metallic-Enclosure/dp/B00FD04JD6) |
| PG7 glands | [PG7 search](https://www.amazon.com/cable-gland-pg7/s?k=cable+gland+pg7) |
| Drip kit | [B0C9W2DPNL](https://www.amazon.com/Irrigation-Distribution-Watering-Automatic-Greenhouse/dp/B0C9W2DPNL) |
| Check valve (optional) | [B087PFHNTZ](https://www.amazon.com/Quickun-Inline-Resistance-Plastic-One-Way/dp/B087PFHNTZ) |

---

## 6. Cost summary

| Group | Garden hose (now) | + Pump later |
| :-- | :-- | :-- |
| Sensors (3× v1.2; or SEN0308 ~$44) | ~$10–44 | — |
| Valves (3×) | ~$21 | — |
| Hose adapters + regulator + tees | ~$32 | — |
| ESP32, MOSFET, 2 A PSU, box, drip, wire, USB, fan | ~$100 | — |
| **Subtotal** | **~$160–200** | +~$55 (pump, hose, 5 A PSU) |

No Pi in the budget.

---

## 7. Build checklist

- [x] ESP32 is the brain (no Pi / no USB serial control)
- [x] 3 zones: GPIO 32/33/34 sensors; 26/27/14 valves; 12 fan
- [x] Firmware: on-device auto-water 8–11 AM and 7–10 PM; main-valve confirm required
- [x] One zone valve open at a time
- [x] 12 V **2 A** PSU for valves + fan
- [ ] SEN0308 when v1.2 probes fail outdoors
- [ ] Pump + 5 A PSU when a tank exists
