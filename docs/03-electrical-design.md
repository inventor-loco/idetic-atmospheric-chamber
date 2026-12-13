# 03 — Per-module Electrical Design

Full detail in [`PROJECT_SEED.md` §4](../PROJECT_SEED.md). GPIO numbers for the
firmware live only in
[`firmware/esp32-module/include/board_config.h`](../firmware/esp32-module/include/board_config.h).
This page matches that file.

The map is the **ESP32 DevKit V1 (30-pin)** wiring. A different ESP32 module
may need different pins; change `board_config.h` only.

## Power rails
- **24 V (UHP-200-24):** heater circuit, one supply per module. Relay 4 (GPIO 27) switches the 220 VAC mains input of that supply, not the 24 V output. A fuse of about 10 A sits on the 24 V output, at the supply, plus the 85 °C thermal fuse on the heater leg. Mains stays in its own covered section of the box; protective earth connects to the supply; the relay module is rated 250 VAC 10 A.
- **12 V (TXN 35-112):** MCP1407 gate-driver supply. This rail is always on. It is not switched.
- **ESP32:** its own supply (for example a USB hub). Not the 12 V rail and not 5 V from the control box.
- Rails **share GND** (star-tied per module) so the MOSFET source and the ESP32 agree.

## Heater drive (confirmed)
GPIO 23 LEDC PWM → MCP1407 (VDD = 12 V, always on) → IRFZ44 low-side MOSFET on the 24 V NiChrome rail.

Path A (IRLB8721, 100 Ω, direct 3.3 V gate drive) was purchased and is not this wiring.

## Relays
Digital outputs. GPIO 25 is the inlet-fan relay, not the heater PWM pin.

| Relay | GPIO | Function |
|---|---|---|
| 1 | 33 | Unused / spare |
| 2 | 25 | Inlet fans (`cmd/fan_in`, mix gases inside) |
| 3 | 26 | Outlet fans (`cmd/fan_out`, clear-up / discharge) |
| 4 | 27 | 220 VAC mains input of this module's 24 V supply |

Coil polarity was not in the confirmed map. See [`PROJECT_SEED.md` §11](../PROJECT_SEED.md).

## Sensors
- One DS18B20 bus on GPIO 4, 4.7 kΩ to 3V3. Every sensor is published with its ROM. There is no second bus and no control-sensor pin. Relays are active-low.
- GPIO 34 and GPIO 35 are not in the design (no thermal-fuse status input, no current-sense ADC). The series 85 °C thermal fuse remains a hardware part; the firmware does not read it.

Schematics / wiring diagrams: [`wiring-diagrams/`](wiring-diagrams/).
