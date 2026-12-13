# Atmospheric Turbulence Chamber — Project Seed

> **Purpose of this document.** This is the entry-point context for Claude Code (and any new collaborator). It captures the locked-in architectural decisions, the current hardware state, and the immediate roadmap. Read this first before touching any subdirectory.

---

## 1. What we are building

A **5-module atmospheric turbulence chamber** for Free-Space Optical (FSO), Visible Light Communication (VLC), and Optical Camera Communication (OCC) experiments at IDeTIC / ULPGC.

- **Geometry.** 5 modules × 1 m each, total 5 m optical path. Cross-section 50 × 50 cm. Walls in PMMA.
- **Turbulence generation.** Each module has a 200 cm loop of 20 swg 80/20 NiChrome (RS 714-1723) on M8 screws with ceramic caps. Heater PWM is GPIO 23 (LEDC) into an MCP1407 gate driver and an IRFZ44 low-side MOSFET on the 24 V rail. About 3.3 Ω, about 7.2 A / 175 W at 24 V full duty (calculated, not yet measured). That creates thermal convection and refractive-index fluctuations.
- **Turbulence characterization.** Each module has a vertical array of 5 DS18B20 sensors on the side wall to estimate Cn² from the temperature structure function D_T(r).
- **Fans.** Inlet fans (relay 2, GPIO 25) mix the gases inside the chamber. Outlet fans (relay 3, GPIO 26) clear the chamber and discharge gases. On/off only, no PWM. Each group has its own MQTT command.
- **Orchestration.** Each module runs an ESP32 talking MQTT over WiFi to a central Raspberry Pi 5 with touchscreen. The Pi runs the broker, the control loops, the UI, and data logging.

**Scientific targets.**
- Heater surface temperature: 300–400 °C (hot but not glowing).
- Air temperature gradient: ΔT 30–60 K between heater zone and upper sensor.
- PMMA inner wall: stay below 60 °C (HDT ≈ 95 °C, with margin).
- Continuous operation for multi-hour experiments without supervision.

---

## 2. System architecture (one paragraph)

Each chamber **module** has an ESP32 that only executes commands and streams temperatures. A Meanwell UHP-200-24 feeds the NiChrome heater. Relay 4 (GPIO 27, active-low, rated 250 VAC 10 A) switches the 220 VAC mains input of that module's own supply, not the 24 V output. GPIO 23 PWM (open loop) drives an MCP1407 into an IRFZ44 low-side MOSFET. The MCP1407's 12 V rail (Traco TXN 35-112) is always on. Inlet fans (relay 2, GPIO 25) and outlet fans (relay 3, GPIO 26) move only when commanded. The ESP32 has its own supply (for example a USB hub). It publishes every DS18B20 on GPIO 4, tagged by ROM, as one array per module. The **Raspberry Pi 5** runs Mosquitto, the heartbeat, session sequences, Cn², logs, soft limits, and an HTML site. Each module has its own supply, so heaters may run together. Fog fill is manual. A PC is only a browser on that site.

```mermaid
flowchart LR
  esp["ESP32 modules"]
  pi["Raspberry Pi<br/>Mosquitto, orchestrator, HTML"]
  pc["PC browser"]
  esp <-->|"MQTT"| pi
  pc -->|"HTTPS"| pi
```

```
                      ┌──────────────────────────────────────────┐
                      │  Raspberry Pi 5 + 7" touchscreen          │
                      │  - Mosquitto broker                       │
                      │  - Python orchestrator (asyncio)          │
                      │  - Touch UI (Qt or web)                   │
                      │  - HDF5 / InfluxDB / CSV logging          │
                      └─────────────────┬────────────────────────┘
                                        │  WiFi (MQTT)
              ┌─────────────────┬───────┴──────────┬─────────────────┬─────────────────┐
              │                 │                  │                 │                 │
        ┌─────▼─────┐     ┌─────▼─────┐      ┌─────▼─────┐    ┌─────▼─────┐    ┌─────▼─────┐
        │ Module 1  │     │ Module 2  │      │ Module 3  │    │ Module 4  │    │ Module 5  │
        │  ESP32    │     │  ESP32    │      │  ESP32    │    │  ESP32    │    │  ESP32    │
        │  + heater │     │  + heater │      │  + heater │    │  + heater │    │  + heater │
        │  + fans   │     │  + fans   │      │  + fans   │    │  + fans   │    │  + fans   │
        │  + 6×T    │     │  + 6×T    │      │  + 6×T    │    │  + 6×T    │    │  + 6×T    │
        └───────────┘     └───────────┘      └───────────┘    └───────────┘    └───────────┘
```

---

## 3. Bill of Materials — current state

### 3.1 Received (per the April 2026 RS order)

| Item | Part | Qty | Use |
|---|---|---|---|
| 24 V heater PSU | Meanwell **UHP-200-24** | 6 (5 + 1 spare) | One per module |
| 12 V auxiliary PSU | TRACOPOWER **TXN 35-112** | 6 | One per module (MCP1407 gate driver and fans). The ESP32 has its own supply. |
| MCU | **ESP32-DEV-38P** (Seeit) | 3 | Chamber modules |
| MCU (alt) | **ESP32-DEV-30P** (Seeit) | 3 | Earmarked for chamber too (TBC) |
| Heater MOSFET (direct 3.3 V drive) | Infineon **IRLB8721PBF** TO-220 | 20 | Path A, purchased. Not the wired module. |
| Heater MOSFET (driver-paired) | Infineon **IRFZ44NPBF** TO-220 | 20 | Confirmed low-side MOSFET, driven by the MCP1407 |
| Gate driver | Microchip **MCP1407-E/P** DIP-8 | 20 | Confirmed. VDD is the 12 V rail, always on |
| Fan | RND **460-00033** 120 × 25 mm 12 V, 2-wire | 24 | 2 per module + spares |
| Fan switch (alt 1) | Reuse IRLB8721 (MOSFET) | — | Not the confirmed module wiring |
| Fan switch (alt 2) | Seeit **TTL-RELAY04** 4-ch relay board, contacts rated 250 VAC 10 A | 6 | Confirmed: relay 1 spare (GPIO 33), relay 2 inlet fans (GPIO 25), relay 3 outlet fans (GPIO 26), relay 4 mains input of the 24 V supply (GPIO 27) |
| Heater control sensor | DFRobot **DFR0198** DS18B20 waterproof | 6 | Closed-loop control of the NiChrome wire |
| NiChrome standoffs | Goodfellow ceramic beads 1200 °C, 4.5 mm | 2 packs | Wire suspension |
| Shielding | 3M 1182 antistatic copper foil tape, 19.1 mm × 16 m | 1 | EMI shielding around sensitive optics |
| Control cable | RS PRO shielded reels (98 m + 36 m + 623 m) | 1 each | Distribution + signal |
| Raspberry Pi 5 4 GB | Raspberry Pi | 2 | Central controller + spare |

### 3.2 To be sourced separately

| Item | Notes |
|---|---|
| **DS18B20 bare sensors × 25+** | For the Rytov/Cn² array (5 per module × 5 modules). Could not source single-element sensors without cap/wires at RS Spain; must order from another distributor (Mouser, Digikey, AliExpress for prototype). |
| **NiChrome wire** | 20 swg 80/20 NiChrome, RS 714-1723, about 1.66 Ω/m. One 200 cm loop per module (6 diagonals of 30 cm plus 10 cm ends). Decided 13 Dec 2026; resistance and power below are calculated, not measured. |
| **Thermal fuses** | 85 °C axial cutoff (Thermodisc / Cantherm), one per module, inline with heater. **Safety-critical — do not power chamber without these.** |
| **Input fuses** | About 10 A on the 24 V output, at the supply, one per module. |
| **TO-220 heatsinks** | About 15 °C/W or better, one per heater MOSFET. Tab is drain: insulating pad and shoulder washer. Final part waits on a plate-temperature measurement near the screws. |
| **Resistors** | Wired module: 10 Ω series between MCP1407 OUT and the IRFZ44 gate, 10 kΩ pulldowns, 4.7 kΩ 1-Wire pull-up to 3V3. The 100 Ω figure was the Path A gate resistor and is not this wiring. |
| **Flyback diodes** | 1N4148 or SS14, one per fan if using MOSFET switching. |
| **Connectors** | High-current ring lugs / WAGO 221 for heater wiring (8 A). JST or screw terminals for sensor buses. |
| **Enclosures** | Per-module electronics bay or shared central enclosure for PSUs + MCUs. Mechanical design TBD. |
| **Aluminum mounting plate** | UHP-200-24 requires aluminum backing (≥2 mm, ≥300 × 300 mm equivalent) to hit full rated output. Could be the enclosure wall itself. |

---

## 4. Per-module electrical design

### 4.1 Power rails

- **24 V rail (UHP-200-24):** heater circuit. One supply per module, 8.4 A rating. The calculated load is about 7.2 A. A fuse of about 10 A sits on the 24 V output, at the supply, plus the 85 °C thermal fuse on the heater leg. Relay 4 (GPIO 27) does not switch this rail. It switches the supply's 220 VAC mains input.
- **12 V rail (TXN 35-112):** MCP1407 gate-driver supply. Always on, not switched. The fan relays switch the fans; they do not switch this rail.
- **ESP32 supply:** independent of the control box. A USB hub is one way to power the board and still read it over the cable. It is not taken from the 12 V rail or from a 5 V output of the control box. Grounds are still common with the power rails.

The 12 V ground and the ESP32 ground join the 24 V ground at the MOSFET source. The heater return, about 7.2 A, goes straight to the supply. Gate drive needs that common reference.

**Mains.** Mains stays in its own covered section of the box. Protective earth is connected to the supply. The relay module is rated 250 VAC 10 A. An NTC inrush limiter is optional if the contacts stick. Closing relay 4 power-cycles the switching supply (inrush and start-up); the firmware warm-up, holdoff, and minimum off-time exist so that does not happen on every PWM change.

### 4.2 Heater drive

The wired ESP32 DevKit V1 module is **Path B**. Path A parts were purchased and are not this wiring.

**Path A — Direct 3.3 V drive (not the wired module):**
```
ESP32 GPIO ──[100 Ω]── G(IRLB8721)
                       │
                       └──[10 kΩ to GND]
                       D ── NiChrome ── +24 V
                       S ── GND
```
- One part, no driver chip. R_DS(on) at 3.3 V V_GS is ~30–40 mΩ → ~2 W dissipation at 8 A. Needs a small heatsink.
- Risk: marginal saturation, MOSFET runs warm.

**Path B — MCP1407 gate driver + IRFZ44N (confirmed wiring):**
```
ESP32 GPIO 23 (LEDC) ── IN(MCP1407)
                        VDD ── +12 V, always on, not switched
                        OUT ──[10 Ω]── G(IRFZ44N)
                                        │
                                        └──[10 kΩ to GND]
                                        D ── NiChrome ── +24 V (relay 4 switches the supply's 220 VAC input, not this node)
                                        S ── 24 V GND
```
- Drives gate to full 12 V → IRFZ44N at R_DS(on) ~17 mΩ. At the calculated 7.2 A that is about 0.9 W. The heatsink is a TO-220 part of about 15 °C/W or better, with an insulating pad and a shoulder washer because the tab is the drain. The final part waits on Vicente's measurement of the plate temperature near the screws. `MAX_DUTY` stays 1.0 until that measurement.
- One extra IC, one extra decoupling cap.

**NiChrome loop (decided 13 Dec 2026, calculated, not measured).** Per module, 200 cm: 6 diagonals of 30 cm plus 10 cm ends, of 20 swg 80/20 NiChrome (RS 714-1723), about 1.66 Ω/m, so about 3.3 Ω, about 7.2 A and 175 W at 24 V and full duty. Strung on M8 screws through a PMMA plate with ceramic caps. The NiChrome ends are about 90 cm apart. Outside the chamber the wiring is 1.5–2.0 mm² copper; inside, bare thick copper leads, joined to the NiChrome with crimp-type or ceramic terminals. The low-side IRFZ44 drain goes to the NiChrome and the source to 24 V ground.

### 4.3 Fans and the relay board

The confirmed wiring is the 4-channel relay board, not a fan MOSFET.

| Relay | GPIO | Load |
|---|---|---|
| 1 | 33 | Unused / spare |
| 2 | 25 | Inlet fans |
| 3 | 26 | Outlet fans |
| 4 | 27 | 220 VAC mains input of this module's 24 V supply. Not the 24 V output. |

Inlet and outlet are separate commands (`cmd/fan_in`, `cmd/fan_out`). The spare relay is `cmd/spare`. No fan PWM. The ESP32 does not turn fans on or off for purge or for a safety cut. Relays are active-low: ON is GND (`RELAY_LEVEL_ON` = LOW). The OFF level is written before `pinMode(OUTPUT)`.

The earlier IRLB8721 fan switch is not this wiring.

### 4.4 Temperature sensors

- **One DS18B20 bus (GPIO 4):** the Cn² array is these sensors. 5× bare DS18B20 in a vertical line on the side wall, spaced ~10 cm apart, plus the control sensor (DFR0198, waterproof, near the wire). All of them share GPIO 4. Pull-up is 4.7 kΩ to 3V3. 3-wire mode (VCC + GND + DATA). There is no second bus.
- **No separate control sensor.** Every DS18B20 on GPIO 4 is published with its ROM. The heater is open loop. The safety layer uses the maximum of the valid readings. There is no PID.

The bus uses 3.3 V from the ESP32 (DS18B20 spec is 3.0–5.5 V).

### 4.5 ESP32 pin map (ESP32 DevKit V1, 30-pin)

Confirmed wiring for the **ESP32 DevKit V1 (30-pin)** module. A different ESP32 module may need different wiring. Every GPIO number the chamber firmware uses is in [`firmware/esp32-module/include/board_config.h`](firmware/esp32-module/include/board_config.h). Change that file only; do not copy these numbers into other translation units.

| Function | GPIO | Notes |
|---|---|---|
| Heater PWM | GPIO 23 | LEDC channel 0, 100–500 Hz. MCP1407 input, then IRFZ44 low-side MOSFET on the 24 V NiChrome rail. |
| DS18B20 1-Wire | GPIO 4 | 4.7 kΩ pull-up to 3V3. Cn² array and control sensor share this bus. Control sensor is a ROM address, not a second pin (TODO: which ROM). |
| Relay 1 | GPIO 33 | Unused / spare. Digital output. |
| Relay 2 | GPIO 25 | Inlet fans (mix gases inside). Digital output. Not heater PWM. `cmd/fan_in`. |
| Relay 3 | GPIO 26 | Outlet fans (clear-up / discharge). Digital output. `cmd/fan_out`. |
| Relay 4 | GPIO 27 | 220 VAC mains input of the 24 V supply. Active-low. State machine: off → warmup → on → holdoff → off. See §5. |
| Status LED | GPIO 2 | Onboard LED on the DevKit V1. |
| 12 V gate-driver supply | — | MCP1407 VDD. Always on, not switched. No GPIO. |
| ESP32 supply | — | Independent (for example a USB hub). Not the 12 V rail and not 5 V from the control box. |

GPIO 5 is not a sensor bus. GPIO 34 (thermal-fuse input) and GPIO 35 (current sense) are not part of this design; they were removed.

Avoid: GPIO 0, 1, 3 (boot/UART), GPIO 6–11 (SPI flash), GPIO 12 (boot strap), GPIO 15 (boot strap).

---

## 5. Firmware architecture (ESP32)

The module executes commands. It does not run purge, settle, or any other session. Full contract: [`firmware/esp32-module/docs/ARCHITECTURE.md`](firmware/esp32-module/docs/ARCHITECTURE.md).

**Stack:** PlatformIO + Arduino framework.

**Libraries:** `OneWire`, `DallasTemperature`, `PubSubClient`, `ArduinoJson`, LEDC, WiFi.

**Heater:** open loop. Relay 4 is a `millis()` state machine with no `delay()`: `OFF` → `WARMUP` (contact closed, PWM 0) → `ON` (PWM = duty) → `HOLDOFF` (contact closed, PWM 0) → `OFF`. Placeholders, TODO: `SUPPLY_WARMUP_MS` = 1000, `RELAY_HOLDOFF_MS` = 60000, `RELAY_MIN_OFF_MS` = 5000. Duty above 0 closes the contact after the minimum off-time, waits out warm-up, then applies PWM. Duty 0 forces PWM 0 and holds the contact closed for the holdoff before opening. A repeated 0/>0 toggle inside that window does not cycle the contact. PWM is never above 0 unless the contact has been closed for at least the warm-up. Full contract: the firmware `ARCHITECTURE.md`.

**Safety layer** (the Pi cannot override it; fans are not moved):

- Boot, watchdog reset, and brownout leave every relay OFF and duty 0. That boot does not start the minimum off-time.
- Missed heartbeat (`HEARTBEAT_TIMEOUT_MS`, placeholder 10000, TODO) cuts the heater.
- No valid array reading for `SENSOR_LOSS_TIMEOUT_MS` (placeholder, TODO) cuts the heater.
- Max valid array reading above `HARD_TEMP_MAX_C` (placeholder, TODO) cuts the heater and latches. `cmd/reset_fault` clears it only after the temperature is back under the limit.
- Duty is clamped to `MAX_DUTY` (placeholder 1.0 until the plate temperature near the screws is measured). Continuous on-time is capped by `MAX_HEATER_ON_MS` (placeholder, TODO). The on-time cut is not latched. Only PWM above 0 counts as on; warm-up and holdoff do not.
- `cmd/limits` may tighten the ceilings and is clamped if it tries to loosen them. It must not shorten warm-up or min-off below the compiled values. Holdoff may move either way inside 10 s … 10 min.

Heater cut is PWM 0 first, then relay 4 opens immediately (no holdoff). The cut counts as an opening for the minimum off-time.

**Telemetry:** about 1 Hz. One `temps` message per module, a `sensors` array of `{rom, c}` for each DS18B20 that read, plus `state` on `chamber/m{N}/state` (applied duty, remembered duty, relay-4 phase, closure count, a `relays` object, faults, uptime, RSSI).

---

## 6. Orchestrator architecture (Raspberry Pi 5)

**Stack:** Python 3.11+, `asyncio`, `aiomqtt` (paho-mqtt async wrapper), `Mosquitto` broker (`apt install mosquitto`), Qt or web-based touch UI.

**Components:**

```
orchestrator/
├── src/
│   ├── orchestrator/
│   │   ├── __init__.py
│   │   ├── broker_config/        # mosquitto.conf, ACLs
│   │   ├── modules/              # per-module state, PID config, calibration
│   │   ├── control/              # purge sequencer, multi-module coordinator
│   │   ├── logging/              # HDF5 + CSV writers, rotation, metadata
│   │   ├── analysis/             # online Cn² from D_T(r), Rytov estimates
│   │   └── ui/                   # Qt or FastAPI + HTMX touch UI
│   └── tests/
```

**Key responsibilities:**
- Subscribe to all `chamber/module_+/+` topics, persist to HDF5/CSV.
- Publish setpoints, purge commands, and experiment recipes.
- Show live state of all 5 modules on the touchscreen.
- Compute Cn² in real time from the 5-sensor array per module.
- Tag log files with experiment metadata (operator, date, setup notes).

---

## 7. MQTT topic schema

All topics under `chamber/`. Module IDs are `m1` … `m5`.

### 7.1 ESP32 → Pi (telemetry)

| Topic | Payload (JSON) | Rate |
|---|---|---|
| `chamber/m{N}/temps` | `{"sensors":[{"rom":"28aabbccddeeff00","c":23.45}],"ts":1718000000}` | 1 Hz |
| `chamber/m{N}/state` | `{"state":"OFF","duty":0,"pwm":0,"pending_duty":0.42,"relay4":"warmup","relay4_closures":1,"relay4_wait_min_off":false,"relays":{"spare":false,"inlet":false,"outlet":false,"heater":true},"fan_in":false,"fan_out":false,"relay_spare":false,"relay_heater":true,"faults":[],"uptime_s":3600,"rssi":-55,"limits_clamped":false}` | 1 Hz |
| `chamber/m{N}/fault` | `{"code": "OVERTEMP_ARRAY", "value": 62.3, "ts": ...}` | on event |

### 7.2 Pi → ESP32 (commands)

| Topic | Payload | Effect |
|---|---|---|
| `chamber/m{N}/cmd/heater` | `{"duty": 0.35}` | Open-loop duty. Above 0 runs the relay-4 sequence. 0 sets PWM to 0 and enters holdoff; it does not open the contact immediately. |
| `chamber/m{N}/cmd/fan_in` | `{"on": true}` | Inlet fans. |
| `chamber/m{N}/cmd/fan_out` | `{"on": true}` | Outlet fans. |
| `chamber/m{N}/cmd/spare` | `{"on": false}` | Spare relay 1. |
| `chamber/m{N}/cmd/heartbeat` | `{}` | Pi heartbeat. Also accepted on `chamber/all/cmd/heartbeat`. |
| `chamber/m{N}/cmd/limits` | subset of `hard_temp_max_c`, `max_duty`, `max_heater_on_ms`, `heartbeat_timeout_ms`, `sensor_loss_timeout_ms`, `supply_warmup_ms`, `relay_min_off_ms`, `relay_holdoff_ms` | Tighten hard ceilings. Warm-up and min-off cannot go below the compiled values. Holdoff is clamped to 10 s … 10 min. |
| `chamber/m{N}/cmd/reset_fault` | `{}` | Clear a latched overtemperature fault once the array is back under the limit. |
| `chamber/m{N}/cmd/stop` | `{}` | Heater duty 0. Fans unchanged. |

### 7.3 Broadcast

| Topic | Payload | Effect |
|---|---|---|
| `chamber/all/cmd/stop` | `{}` | Heater duty 0 on every module. Fans unchanged. |
| `chamber/all/cmd/heartbeat` | `{}` | Heartbeat for every module. |

QoS: 1 for commands, 0 for telemetry. Retain flag set on `state`. `relays` booleans are `spare`, `inlet`, `outlet`, `heater`; true means the coil is on. `temps.sensors` is variable length. There is no `status` topic.

---

## 8. Safety constraints (non-negotiable)

1. **Hardware-level over-temperature protection:** 85 °C axial thermal fuse in series with each heater. Bonded to PMMA wall in the worst-case hotspot. Independent of any firmware.
2. **MOSFET gate pulldown:** 10 kΩ G→S on every MOSFET. Heater output is OFF at boot, during ESP32 reset, and during firmware update.
3. **Per-module fuse:** about 10 A on the 24 V output, at the supply.
4. **Firmware kill conditions:** see Section 5 (safety invariants). A trip sets PWM to 0 and then opens relay 4 immediately.
5. **Mains safety:** mains in its own covered section of the box. Protective earth connected to the supply. Relay module rated 250 VAC 10 A. Optional NTC inrush limiter if the contacts stick. Strain relief on every AC entry. Class I installation, follow the UHP-200-24 datasheet ground-bonding instructions.
6. **NiChrome wire:** minimum 8 cm clearance to any PMMA surface. Suspend on ceramic beads. No direct contact ever.
7. **Operation:** never leave the chamber heated unattended without all software safety checks passing for at least 10 minutes. Touchscreen UI must show a clear "ARMED" indicator.

These rules apply during prototype bench testing as well as final operation.

---

## 9. Repository structure (proposed)

```
atmospheric-chamber/
├── README.md                    ← THIS FILE (links to docs/)
├── PROJECT_SEED.md              ← snapshot for Claude Code (this file copy)
├── docs/
│   ├── 01-overview.md
│   ├── 02-hardware-bom.md
│   ├── 03-electrical-design.md
│   ├── 04-safety.md
│   ├── 05-firmware-architecture.md
│   ├── 06-orchestrator-architecture.md
│   ├── 07-mqtt-schema.md
│   ├── 08-experimental-protocols.md
│   └── wiring-diagrams/         ← KiCad schematics, fritzing, PDF exports
├── firmware/
│   └── esp32-module/            ← PlatformIO project
│       ├── platformio.ini
│       ├── include/
│       │   └── board_config.h
│       ├── src/
│       │   ├── main.cpp
│       │   ├── heater.{cpp,h}
│       │   ├── sensors.{cpp,h}
│       │   ├── fan.{cpp,h}
│       │   ├── mqtt_client.{cpp,h}
│       │   ├── state_machine.{cpp,h}
│       │   └── safety.{cpp,h}
│       └── test/
├── orchestrator/                ← Pi 5 Python package
│   ├── pyproject.toml
│   ├── src/orchestrator/
│   └── tests/
├── analysis/                    ← Notebooks: Cn², Rytov, calibration
│   └── notebooks/
├── hardware/
│   ├── kicad/                   ← per-module PCB if/when we make one
│   ├── cad/                     ← FreeCAD/STEP of chamber + standoffs
│   └── bom/                     ← exported BOM CSVs
└── tools/
    ├── flash-all-modules.sh
    ├── log-replay.py
    └── calibrate-ds18b20.py
```

---

## 10. Roadmap — what to build first

**Phase 0 — bench validation (single module on the workbench, no chamber yet):**
1. Set up PlatformIO project skeleton with WiFi + MQTT echo.
2. Wire one UHP-200-24, one TXN 35-112, one ESP32 DevKit V1, and the Path B stage (GPIO 23, MCP1407, IRFZ44) plus the relay board in §4.5. A short NiChrome test load (e.g. a 5 Ω power resistor) can stand in until NiChrome arrives. Path A is not the wired module.
3. Validate heater PWM under thermal load, monitor MOSFET temperature.
4. Wire one DFR0198 sensor and confirm 1-Wire reads.
5. Wire two fans, validate on/off switching.
6. Bring up Mosquitto on the Pi 5, confirm telemetry round-trip.

**Phase 1 — single-module integration:**
1. Build the safety state machine (overtemp cutoff, MQTT timeout SAFE_OFF).
2. Tune a basic PID against the DFR0198 sensor.
3. Implement the purge state machine.
4. Add HDF5 logging on the Pi.
5. Mechanical: design and 3D-print the NiChrome standoff frame, the sensor array mount, the electronics bay.

**Phase 2 — scale to 5 modules:**
1. Provisioning script (Wi-Fi creds, module ID, calibration constants per ESP32).
2. Touch UI with all 5 modules visible.
3. Coordinated multi-module purge.
4. Order and integrate the 25× bare DS18B20 for the Cn² array.

**Phase 3 — characterization:**
1. Calibrate each DS18B20 against a reference (NIST-traceable thermometer or ice/boiling bath).
2. Step-response per module → final PID gains.
3. First Cn² measurements at varying setpoints.
4. First FSO/VLC experiment through the full 5 m path.

---

## 11. Open decisions and notes

- **OCC camera / test software.** Not decided whether it syncs with Pi sessions.
- **Safety numbers.** Every limit in `board_config.h` is a placeholder.
- **Thermal fuse.** The series 85 °C fuse is still in the hardware notes. Whether it stays is not decided. The firmware does not read a fuse GPIO.
- **ESP32 variant mix.** The confirmed map is the 30-pin DevKit V1. 38-pin boards were not given a different map. A different module changes `board_config.h` only.
- **Cable reels:** 98 m, 36 m, 623 m shielded reels received from RS. Cross-section / core count needs to be checked on each label before assignment to heater distribution vs sensor buses.
- **Aluminum mounting plate for UHP-200-24:** must be in place before sustained full-power operation, otherwise PSU derates significantly.
- **Operator UI:** the Pi serves an HTML site. A PC is a browser on that site.
- **Data logging format:** HDF5 with per-experiment files, metadata in attributes. CSV mirror for ad-hoc inspection. InfluxDB optional if we want live Grafana dashboards.

---

## 12. References

- Meanwell UHP-200-24 datasheet (in `docs/datasheets/`).
- TRACOPOWER TXN 35-112 datasheet.
- DS18B20 datasheet (Maxim/Analog Devices).
- IRLB8721PBF, IRFZ44N, MCP1407 datasheets.
- ESP32 LEDC API documentation.
- Andrews, L. C. & Phillips, R. L., *Laser Beam Propagation through Random Media* (for Cn² and Rytov variance theory).
- Tatarski, V. I., *Wave Propagation in a Turbulent Medium* (foundational, for D_T(r) → Cn²).

---

*Last updated: December 2026. Maintainer: Vicente (IDeTIC / ULPGC). Drop questions in issues, not in this file.*
