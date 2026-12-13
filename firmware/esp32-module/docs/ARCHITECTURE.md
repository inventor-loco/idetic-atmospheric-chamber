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
purge, mix, settle, measure, or discharge. Fog fill is a manual step.

Commands it executes:

| Topic | Payload | Effect |
|---|---|---|
| `chamber/m{N}/cmd/heater` | `{"duty": 0.35}` | Open-loop duty, 0.0 to 1.0. See heater sequencing. |
| `chamber/m{N}/cmd/fan_in` | `{"on": true}` | Relay 2, inlet fans. |
| `chamber/m{N}/cmd/fan_out` | `{"on": true}` | Relay 3, outlet fans. |
| `chamber/m{N}/cmd/spare` | `{"on": false}` | Relay 1, spare. |
| `chamber/m{N}/cmd/stop` and `chamber/all/cmd/stop` | `{}` | Heater duty 0. Fans stay as last commanded. |

About once a second it publishes one `temps` message for the module (an array
of `{rom, c}` for every DS18B20 that returned a reading, not a topic per ROM)
and a state message: heater duty, each relay, the relay-4 phase, the
remembered duty, how many times relay 4 has closed since boot, active faults,
uptime, and RSSI.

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
- `supply_warmup_ms` and `relay_min_off_ms` must not be shortened below
  `SUPPLY_WARMUP_MS` and `RELAY_MIN_OFF_MS`. A longer value is accepted.
  `relay_holdoff_ms` may move either way and is clamped to 10 s … 10 min.
  Holdoff is contact wear, not a safety floor.

Heater cut means PWM 0 first, then relay 4 opens immediately. There is no
holdoff on a cut, and the cut counts as an opening for the minimum off-time.
Fans stay as last commanded. Warm-up and holdoff do not count toward
`MAX_HEATER_ON_MS`; only PWM above 0 does.

There is no PID and no control-sensor ROM. The heater is open loop. The Pi
sets the duty and reads the DS18B20 array. The safety layer uses the whole
array.

### Raspberry Pi

The Pi runs Mosquitto, the heartbeat, and the session sequences (purge, mix,
settle, measure, discharge). Fog fill is not one of them: the fog machine is
a manually operated DJ unit, outside ESP32 and Pi control, and the operator
logs the fill. The Pi estimates Cn² from the array, writes timestamped logs,
and applies soft limits that are tighter than the ESP32 hard limits. Each
module has its own 24 V supply, so there is no limit on how many heaters run
at once. It serves the HTML site and the digital twin.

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
| Relay 4 | 27 | 220 VAC mains input of this module's own 24 V supply. Not the 24 V output. |
| Status LED | 2 | Onboard LED |

Relay 4 is a cheap blue module rated 250 VAC 10 A, active-low. Each module
has its own 24 V 8.4 A switching supply, so closing the contact power-cycles
that supply (inrush and start-up). Frequent cycling has to be avoided.

Mains stays in its own covered section of the box. Protective earth is
connected to the supply. An NTC inrush limiter is optional if the contacts
stick. A fuse of about 10 A sits on the 24 V output, at the supply.

The heater, decided 13 Dec 2026, values calculated and not yet measured: per
module a 200 cm loop (6 diagonals of 30 cm plus 10 cm ends) of 20 swg 80/20
NiChrome (RS 714-1723), about 1.66 Ω/m, about 3.3 Ω, about 7.2 A / 175 W at
24 V and full duty. It is strung on M8 screws through a PMMA plate with
ceramic caps. Wiring is 1.5–2.0 mm² copper, changing to bare thick copper
leads inside the chamber, joined to the NiChrome with crimp-type or ceramic
terminals. The NiChrome ends are about 90 cm apart. The low-side IRFZ44 has
its drain to the NiChrome and its source to 24 V ground. The 12 V and ESP32
grounds join the 24 V ground at the MOSFET source. The 7.2 A return goes
straight to the supply. The MOSFET heatsink is a TO-220 part of about
15 °C/W or better; the tab is the drain, so it needs an insulating pad and a
shoulder washer. The final heatsink waits on Vicente's thermal measurement.
`MAX_DUTY` stays the 1.0 placeholder until the plate temperature near the
screws is measured.

The series 85 °C thermal fuse is unchanged hardware. Whether it stays in the
design is still TODO. The firmware does not read a fuse GPIO.

## Heater sequencing

Relay 4 is a small state machine advanced with `millis()`. Nothing in it
calls `delay()`.

`OFF` (contact open, PWM 0) → `WARMUP` (contact closed, PWM held at 0 while
the supply starts) → `ON` (contact closed, PWM = commanded duty) → `HOLDOFF`
(contact closed, PWM 0, waiting before the contact opens) → `OFF`.

Placeholders in `board_config.h`, TODO for Vicente to tune:
`SUPPLY_WARMUP_MS` = 1000, `RELAY_HOLDOFF_MS` = 60000, `RELAY_MIN_OFF_MS` = 5000.

- Commanded duty above 0, from `OFF`: close the contact and enter `WARMUP`,
  unless the minimum off-time since the last opening has not elapsed. In that
  case stay `OFF`, remember the duty, and set `relay4_wait_min_off`. Boot does
  not count as an opening, so the first close after boot is immediate. The
  remembered duty is applied when warm-up ends, if there is no fault and the
  duty is still above 0.
- From `WARMUP`: only the remembered duty changes. PWM stays 0.
- From `ON`: the duty is written immediately, after the duty cap.
- From `HOLDOFF`: cancel holdoff and apply the duty immediately, back to `ON`,
  when the contact has already been closed for `SUPPLY_WARMUP_MS`. If holdoff
  started during warm-up (duty went to 0 and back above 0 before the supply
  had started), PWM stays 0 and the machine returns to `WARMUP` until that
  time has passed. PWM is never above 0 unless the contact has been closed
  for at least the warm-up.
- Commanded duty 0: PWM goes to 0 immediately. `ON` and `WARMUP` enter
  `HOLDOFF` with the contact left closed. When holdoff expires and the duty
  is still 0, the contact opens and the phase is `OFF`. A repeated 0 does not
  restart the holdoff window. `cmd/stop` is this path, not a safety cut.
- Safety cut (heartbeat timeout, sensor loss, latched overtemperature,
  on-time cap): PWM 0 first, then the contact opens immediately, no holdoff,
  phase `OFF`. That opening starts the minimum off-time. A second cut while
  already idle does not move that timestamp. Fans are unchanged.

```mermaid
sequenceDiagram
  participant Pi
  participant ESP as ESP32
  participant R4 as Relay 4 mains
  participant PWM as GPIO23
  Pi->>ESP: cmd/heater duty above 0
  ESP->>R4: close, or wait out min-off then close
  Note over ESP,PWM: WARMUP, PWM stays 0
  ESP->>PWM: apply duty after warmup
  Pi->>ESP: cmd/heater duty 0
  ESP->>PWM: duty 0
  Note over ESP,R4: HOLDOFF, contact stays closed
  ESP->>R4: open when holdoff expires
```

## MQTT

Module ids are `m1`…`m5`. Commands are QoS 1. Telemetry is QoS 0. `state`
is retained.

```mermaid
flowchart LR
  pi["Pi orchestrator"]
  esp["ESP32 module"]
  pi -->|"cmd/heater, fan_in, fan_out, spare,<br/>heartbeat, limits, reset_fault, stop"| esp
  esp -->|"temps, state, fault"| pi
```

| Topic | Direction | Payload |
|---|---|---|
| `chamber/m{N}/temps` | module → broker | `{"sensors":[{"rom":"28aabbccddeeff00","c":23.45}],"ts":12}` |
| `chamber/m{N}/state` | module → broker, retained | `{"state":"OFF","duty":0,"pwm":0,"pending_duty":0.35,"relay4":"warmup","relay4_closures":3,"relay4_wait_min_off":false,"relays":{"spare":false,"inlet":false,"outlet":true,"heater":true},"fan_in":false,"fan_out":true,"relay_spare":false,"relay_heater":true,"faults":[],"uptime_s":12,"rssi":-55,"fw":"0.1.0","limits_clamped":false}` |
| `chamber/m{N}/fault` | module → broker | `{"code":"OVERTEMP","value":61.2,"ts":12}` |
| `chamber/m{N}/cmd/heater` | broker → module | `{"duty":0.35}` |
| `chamber/m{N}/cmd/fan_in` | broker → module | `{"on":true}` |
| `chamber/m{N}/cmd/fan_out` | broker → module | `{"on":true}` |
| `chamber/m{N}/cmd/spare` | broker → module | `{"on":false}` |
| `chamber/m{N}/cmd/heartbeat` and `chamber/all/cmd/heartbeat` | broker → module | `{}` |
| `chamber/m{N}/cmd/limits` | broker → module | Any subset of `hard_temp_max_c`, `max_duty`, `max_heater_on_ms`, `heartbeat_timeout_ms`, `sensor_loss_timeout_ms`, `supply_warmup_ms`, `relay_min_off_ms`, `relay_holdoff_ms`. Ceilings cannot be loosened. Warm-up and min-off cannot be shortened below the compiled values. Holdoff is clamped to 10 s … 10 min. |
| `chamber/m{N}/cmd/reset_fault` | broker → module | `{}` |
| `chamber/m{N}/cmd/stop` and `chamber/all/cmd/stop` | broker → module | `{}` |
| `chamber/m{N}/ota` and `chamber/m{N}/cmd/ota` | both ways | Unchanged OTA progress and image command. |

`state` (the field) is `OFF`, `ON`, or `FAULT`. `ON` means PWM is above 0.
Warm-up, holdoff, and a min-off wait are `OFF` at this level; `relay4` is
`off`, `warmup`, `on`, or `holdoff`. `duty` and `pwm` are the applied
fraction, a number from 0 to 1 (0 except in `on`). `pending_duty` is the
remembered command, also a number from 0 to 1. `relays` is an object of
booleans, and a true value means that coil is on (the active-low GPIO is at
GND). The keys are exactly `spare`, `inlet`, `outlet`, and `heater`.
`heater` is true while relay 4's contact is closed (`warmup`, `on`,
`holdoff`). The flat fields `fan_in`, `fan_out`, `relay_spare`, and
`relay_heater` repeat those four booleans. `relay4_closures` is an integer
count of closes since boot. `relay4_wait_min_off` is a boolean, true while a
request is held in `off` until the minimum off-time elapses. `faults` is an
array of strings: `OVERTEMP` (latched), `HEARTBEAT`, `SENSOR_LOSS`,
`ON_TIME`. `uptime_s` and `rssi` are numbers. `rom` is sixteen lowercase hex
digits.

`temps` is one message per module, about 1 Hz. `sensors` is an array of
`{rom, c}` for each sensor that returned a reading. The length is however
many answered. Failed reads are omitted, and the array is not padded. There
is no `/status` topic.

OTA is refused while the contact is closed or a duty is pending (warm-up, on,
holdoff, or a min-off wait). A flash that is accepted opens relay 4
immediately before the image runs.

`cmd/purge` is not an ESP32 command. Purge, settle, and the other session
steps are Pi sequences that send `fan_in`, `fan_out`, and `heater`.

## TODO

- Whether the OCC camera and test software sync with Pi sessions.
- Numeric values for every safety limit. The numbers in `board_config.h` are placeholders, including `SUPPLY_WARMUP_MS`, `RELAY_HOLDOFF_MS`, and `RELAY_MIN_OFF_MS`.
- Plate temperature near the heater screws, before `MAX_DUTY` moves off the 1.0 placeholder. The heatsink choice waits on the same measurement.
- Whether the series thermal fuse stays in the design.
- Which continuous-on cut, if any, should latch instead of starting a new interval after PWM returns to 0.
