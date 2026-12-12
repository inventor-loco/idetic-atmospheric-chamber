# 03 — Per-module Electrical Design

Full detail in [`PROJECT_SEED.md` §4](../PROJECT_SEED.md). GPIO numbers for the
firmware live only in
[`firmware/esp32-module/include/board_config.h`](../firmware/esp32-module/include/board_config.h).
This page matches that file.

The map is the **ESP32 DevKit V1 (30-pin)** wiring. A different ESP32 module
may need different pins; change `board_config.h` only.

## Power rails
- **24 V (UHP-200-24):** heater circuit. Relay 4 (GPIO 27) switches this supply. Inline 10 A fuse + 85 °C thermal fuse on the heater leg.
- **12 V (TXN 35-112):** MCP1407 gate-driver supply. This rail is always on. It is not switched.
- Rails **share GND** (star-tied per module) so the MOSFET source and the ESP32 agree.

## Heater drive (confirmed)
GPIO 23 LEDC PWM → MCP1407 (VDD = 12 V, always on) → IRFZ44 low-side MOSFET on the 24 V NiChrome rail.

Path A (IRLB8721, 100 Ω, direct 3.3 V gate drive) was purchased and is not this wiring.

## Relays
Digital outputs. GPIO 25 is the inlet-fan relay, not the heater PWM pin.

| Relay | GPIO | Function |
|---|---|---|
| 1 | 33 | Unused / spare |
| 2 | 25 | Inlet fans |
| 3 | 26 | Outlet fans |
| 4 | 27 | 24 V supply for the heater circuit |

Coil polarity was not in the confirmed map. See [`PROJECT_SEED.md` §11](../PROJECT_SEED.md).

## Sensors
- DS18B20 1-Wire bus on GPIO 4, 4.7 kΩ pull-up to 3V3. The DFR0198 control sensor is on this bus.
- The Cn² array bus on GPIO 5 is still in `board_config.h`. It was not part of the confirmed map.

Schematics / wiring diagrams: [`wiring-diagrams/`](wiring-diagrams/).
