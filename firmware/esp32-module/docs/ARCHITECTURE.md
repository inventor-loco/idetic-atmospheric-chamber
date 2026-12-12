# Chamber architecture

Decided 12 Dec 2026. The ESP32 module is a command-driven sensor and actuator
box. Session routines live on the Raspberry Pi. This file is the contract the
firmware in this directory implements. Pin numbers live only in
[`include/board_config.h`](../include/board_config.h).

## Who does what

```mermaid
flowchart LR
  subgraph modules [One ESP32 per module]
    esp["ESP32 DevKit V1<br/>commands and DS18B20 stream"]
  end
  subgraph pi [Raspberry Pi]
    broker["Mosquitto"]
    orch["Orchestrator<br/>sessions, Cn², logs, soft limits"]
    web["HTML site and digital twin"]
  end
  pc["PC browser"]

  esp <-->|"MQTT"| broker
  broker --- orch
  orch --- web
  pc -->|"browser only"| web
```

### ESP32 (one per module)

It executes commands and holds no session logic. It does not decide when to
purge, fill fog, mix, settle, measure, or discharge.

Commands it executes:

| Topic | Payload | Effect |
|---|---|---|
| `chamber/m{N}/cmd/heater` | `{"duty": 0.35}` | Open-loop duty, 0.0 to 1.0. See heater sequencing. |
| `chamber/m{N}/cmd/fan_in` | `{"on": true}` | Relay 2, inlet fans. |
| `chamber/m{N}/cmd/fan_out` | `{"on": true}` | Relay 3, outlet fans. |
| `chamber/m{N}/cmd/spare` | `{"on": false}` | Relay 1, spare. |
| `chamber/m{N}/cmd/stop` and `chamber/all/cmd/stop` | `{}` | Heater duty 0. Fans stay as last commanded. |

About once a second it publishes every DS18B20 reading, tagged by ROM, and a
state message: heater duty, each relay, active faults, uptime, RSSI.

### ESP32 safety layer

The Pi cannot override this layer. It is the single exception to the
command-driven box.

Order of authority: hardware fuses, then these compiled hard limits, then Pi
soft limits, then the operator.

- Boot, watchdog reset, and brownout run `setup()` again. That leaves every
  relay OFF and the heater duty at 0. OFF is written before `pinMode(OUTPUT)`.
- Heartbeat: the Pi publishes `cmd/heartbeat`. If none arrives within
  `HEARTBEAT_TIMEOUT_MS` (placeholder 10000, TODO), the heater is cut.
- Sensor loss: if no valid CRC reading arrives from the array for
  `SENSOR_LOSS_TIMEOUT_MS` (placeholder, TODO), the heater is cut.
- Overtemperature: if the maximum of all valid array readings exceeds
  `HARD_TEMP_MAX_C` (placeholder, TODO), the heater is cut and the fault
  latches.
- Duty cap: commanded duty is clamped to `MAX_DUTY` (placeholder).
- On-time cap: `MAX_HEATER_ON_MS` of continuous heater-on (placeholder, TODO)
  cuts the heater. The continuous interval starts again only after the heater
  is off. This cut is not latched.
- A latched fault clears only on `cmd/reset_fault`, and only once the cause
  is gone. While overtemperature is latched, a heater-on command is ignored.
- Hard limits are compiled in. `cmd/limits` may tighten them and must not
  loosen them. A looser value is clamped to the compiled ceiling.

Heater cut means PWM 0, then relay 4 opens. Fans stay as last commanded.

There is no PID and no control-sensor ROM. The heater is open loop. The Pi
sets the duty and reads the DS18B20 array. The safety layer uses the whole
array.

### Raspberry Pi

The Pi runs Mosquitto, the heartbeat, and every session sequence (purge, fog
fill, mix, settle, measure, discharge). It estimates Cn² from the array,
writes timestamped logs, applies soft limits that are tighter than the ESP32
hard limits, and does cross-module checks (for example how many heaters may
run at once on the shared 24 V supply). It serves the HTML site and the
digital twin.

### PC

A browser pointed at the Pi's site. It is not a second controller.

## Hardware

ESP32 DevKit V1 (30-pin). A different module changes `board_config.h` only.
The ESP32 has its own supply (for example a USB hub). The 12 V rail that
feeds the MCP1407 is always on.

```text
GPIO23 PWM  →  MCP1407 (12 V, always on)  →  IRFZ44 low-side  →  24 V NiChrome
```

Relays are active-low: ON drives the pin to GND. `RELAY_LEVEL_ON` is LOW and
`RELAY_LEVEL_OFF` is HIGH.

| Function | GPIO | Role |
|---|---|---|
| Heater PWM | 23 | LEDC duty into the MCP1407 |
| DS18B20 bus | 4 | Every sensor on one bus, 4.7 kΩ to 3V3 |
| Relay 1 | 33 | Spare, `cmd/spare` |
| Relay 2 | 25 | Inlet fans, `cmd/fan_in` |
| Relay 3 | 26 | Outlet fans, `cmd/fan_out` |
| Relay 4 | 27 | 24 V heater supply |
| Status LED | 2 | Onboard LED |

The series 85 °C thermal fuse is unchanged hardware. Whether it stays in the
design is still TODO. The firmware does not read a fuse GPIO.

## Heater sequencing

Duty above 0 closes relay 4 if it is open, leaves it closed if it is already
closed, then writes the PWM on GPIO23. Duty 0 writes PWM 0 first, then opens
relay 4. No dwell is inserted. Relay operate time and current-fall time are
TODO and are not delays in this firmware.

```mermaid
sequenceDiagram
  participant Pi
  participant ESP as ESP32
  participant R4 as Relay 4
  participant PWM as GPIO23
  Pi->>ESP: cmd/heater duty above 0
  ESP->>R4: ON, or stay ON
  ESP->>PWM: apply duty
  Pi->>ESP: cmd/heater duty 0
  ESP->>PWM: duty 0
  ESP->>R4: OFF
```

## MQTT

Module ids are `m1`…`m5`. Commands are QoS 1. Telemetry is QoS 0. `status`
is retained.

```mermaid
flowchart LR
  pi["Pi orchestrator"]
  esp["ESP32 module"]
  pi -->|"cmd/heater, fan_in, fan_out, spare,<br/>heartbeat, limits, reset_fault, stop"| esp
  esp -->|"temps, status, fault"| pi
```

| Topic | Direction | Payload |
|---|---|---|
| `chamber/m{N}/temps` | module → broker | `{"sensors":[{"rom":"28aabbccddeeff00","c":23.45}],"ts":12}` |
| `chamber/m{N}/status` | module → broker, retained | `{"state":"ON","duty":0.35,"pwm":0.35,"fan_in":false,"fan_out":true,"relay_spare":false,"relay_heater":true,"faults":[],"uptime_s":12,"rssi":-55,"fw":"0.1.0","limits_clamped":false}` |
| `chamber/m{N}/fault` | module → broker | `{"code":"OVERTEMP","value":61.2,"ts":12}` |
| `chamber/m{N}/cmd/heater` | broker → module | `{"duty":0.35}` |
| `chamber/m{N}/cmd/fan_in` | broker → module | `{"on":true}` |
| `chamber/m{N}/cmd/fan_out` | broker → module | `{"on":true}` |
| `chamber/m{N}/cmd/spare` | broker → module | `{"on":false}` |
| `chamber/m{N}/cmd/heartbeat` and `chamber/all/cmd/heartbeat` | broker → module | `{}` |
| `chamber/m{N}/cmd/limits` | broker → module | Any subset of `hard_temp_max_c`, `max_duty`, `max_heater_on_ms`, `heartbeat_timeout_ms`, `sensor_loss_timeout_ms`. Looser than the compiled ceiling is clamped. |
| `chamber/m{N}/cmd/reset_fault` | broker → module | `{}` |
| `chamber/m{N}/cmd/stop` and `chamber/all/cmd/stop` | broker → module | `{}` |
| `chamber/m{N}/ota` and `chamber/m{N}/cmd/ota` | both ways | Unchanged OTA progress and image command. |

`state` is `OFF`, `ON`, or `FAULT`. `duty` and `pwm` are the same fraction.
`rom` is sixteen lowercase hex digits. `faults` lists active conditions:
`OVERTEMP` (latched), `HEARTBEAT`, `SENSOR_LOSS`, `ON_TIME`.

`cmd/purge` is not an ESP32 command. Purge, settle, and the other session
steps are Pi sequences that send `fan_in`, `fan_out`, and `heater`.

## TODO

- Who switches the fog machine.
- Whether the OCC camera and test software sync with Pi sessions.
- Numeric values for every safety limit. The numbers in `board_config.h` are placeholders.
- Whether the series thermal fuse stays in the design.
- Relay operate time and current-fall dwell before relay 4 changes. Not implemented.
- Which continuous-on cut, if any, should latch instead of starting a new interval after the heater is off.
