# Concurrent firmware architecture (ESP32 heater module)

Design note for the firmware planned for the as-built heater-driver board.
Documentation only: the PlatformIO sources in this directory still run the
single 1 Hz loop in
[`docs/05-firmware-architecture.md`](../../../docs/05-firmware-architecture.md).

Hardware record:
[`hardware/heater-driver-pcb/README.md`](../../../hardware/heater-driver-pcb/README.md).
Bench sketch:
[`heater_board_test.ino`](../../../hardware/heater-driver-pcb/firmware/heater_board_test/heater_board_test.ino).

Relay operate time, the pause between PWM 0 and opening the 24 V relay, and
every timeout and temperature limit below are **TODO**. Confirm them on
hardware before assigning numbers.

## Hardware this design drives

ESP32 DevKit V1. Heater path:

```text
GPIO23 PWM  →  MCP1407 (VDD = 12 V, always on)  →  IRFZ44 low-side  →  24 V NiChrome (~8 A)
```

The 12 V gate-driver rail is always on. Relay 4 is what connects the 24 V
rail. R3 (10 kΩ, gate to ground) holds the MOSFET off when GPIO23 is not
driving. DS18B20 devices share one 1-Wire bus on GPIO4, with a 4.7 kΩ pull-up
to 3V3.

| Function | GPIO | Load on this module |
|---|---|---|
| Heater PWM (LEDC) | 23 | MCP1407 input, then the IRFZ44 gate |
| DS18B20 1-Wire | 4 | One bus, one or more sensors |
| Relay 1 | 33 | Unused. Left inactive for the life of the process |
| Relay 2 | 25 | Inlet fans |
| Relay 3 | 26 | Outlet fans |
| Relay 4 | 27 | 24 V supply for the heater circuit |

Relay number to GPIO is the bench-sketch order: `RELAY_PINS[] = {33, 25, 26, 27}`,
so relay 1 is GPIO33. The sketch drives that board active-low
(`RELAY_ACTIVE_LOW`): closing a relay drives the pin low, opening it drives
the pin high. The inactive level is written before the pin becomes an output,
as `relaysBegin()` does, so a coil cannot click while the pin is configured.

[`PROJECT_SEED.md`](../../../PROJECT_SEED.md) §4.5 and
[`include/board_config.h`](../include/board_config.h) still assign heater PWM
to GPIO 25 and a single fan switch to GPIO 26. Those files are unchanged.
This note follows the built board, which uses GPIO23 for PWM and GPIO25 for
relay 2.

## Tasks and queues

Three FreeRTOS tasks. The control task is the only writer of the relay GPIOs
and of the LEDC duty. The LEDC peripheral generates the PWM waveform; after
the duty register is set, that waveform costs no CPU time.

Suggested core pinning: Wi-Fi and the MQTT task on core 0, which is where the
Arduino-ESP32 Wi-Fi task already runs, and the sensor and control tasks on
core 1.

```mermaid
flowchart TB
  sensor["Sensor task, core 1 suggested<br/>DS18B20 bus on GPIO4"]
  readings["readings queue"]
  telemetry["telemetry queue"]
  control["Control task, core 1 suggested<br/>sole owner of relays and PWM"]
  mqtt["MQTT task, core 0 suggested<br/>Wi-Fi and MQTT client"]
  commands["command queue"]
  broker["MQTT broker"]
  ledc["LEDC<br/>GPIO23"]
  relays["Relays<br/>GPIO33, 25, 26, 27"]

  sensor -->|"scan"| readings
  sensor -->|"scan"| telemetry
  readings --> control
  telemetry --> mqtt
  commands --> control
  mqtt -->|"publish temperatures"| broker
  broker -->|"heater, fan_in, fan_out, heartbeat"| mqtt
  mqtt -->|"decoded command"| commands
  control --> ledc
  control --> relays
```

A FreeRTOS queue has one consumer. The sensor task therefore posts each scan
to two queues.

| Queue | Producer | Consumer | What moves |
|---|---|---|---|
| `readings` | Sensor | Control | One bus scan: a CRC-valid temperature per ROM, or a presence / CRC failure. The send does not block the sensor. A full queue means control missed a sample; that age counts toward the dropout failsafe. |
| `telemetry` | Sensor | MQTT | The same scan, for publication. Zero-wait send. A full queue drops the sample. Telemetry is QoS 0. |
| `commands` | MQTT | Control | Heater duty, `fan_in`, `fan_out`, heartbeat, link-down, and the existing stop command. |

The control task waits on `commands` with a bounded timeout so it can still
expire the relay timer, the PWM-off dwell, and the failsafe ages when no
message arrives.

### Sensor task

1. Search the bus and keep family `0x28` (DS18B20), the same search the bench sketch runs.
2. Start a conversion on every device at once: reset, Skip ROM (`0xCC`), Convert T (`0x44`).
3. `vTaskDelay` for about 750 ms, the 12-bit conversion time. This wait yields. It is outside any critical section. The bench sketch waits the same 750 ms bound (or polls completion, up to 800 ms, on external power).
4. Read each scratchpad: reset, Match ROM (`0x55`), Read Scratchpad (`0xBE`), check CRC-8. A CRC failure or a missing presence pulse is reported as a failure, and that ROM is omitted from the published temperatures.
5. Post the scan to `readings` and `telemetry`.

1-Wire slots (reset, write bit, read bit) run in a short critical section
(`portENTER_CRITICAL`, as the bench sketch already does around each slot).
That holds off interrupts on the core that is bit-banging, so a Wi-Fi
interrupt cannot stretch a slot when the sensor task shares a core with
Wi-Fi. Pinning the sensor task to core 1 puts those Wi-Fi interrupts on the
other core as well. A slot that is still corrupted fails the scratchpad CRC,
which is the backstop: the sample is not published and not treated as a
temperature.

On the bench, a bit-bang that switches GPIO4 with `pinMode()` missed slot
timing on recent ESP32 Arduino cores, because `pinMode()` is too slow. The
driver that read the sensors writes the GPIO output latch and the
output-enable bit directly. This design uses that approach.
`heater_board_test.ino` still calls `pinMode()` inside its critical sections;
that sketch is the slow path.

### MQTT task

Brings up Wi-Fi and the MQTT client, publishes temperatures from
`telemetry`, and subscribes to the command topics and the heartbeat. Each
accepted payload is decoded and posted to `commands`. A broker disconnect is
posted as link-down. Malformed JSON is dropped and is not queued.

The task does not write GPIO or LEDC.

### Control task

Owns relay 1–4 and the LEDC duty on GPIO23. At boot, before any command is
applied: LEDC is configured at duty 0, and every relay pin is driven inactive
(high) before it becomes an output. State is OFF.

LEDC frequency and duty resolution for this module are TODO (confirm on
hardware). The bench sketch programs GPIO23 at 1 kHz, 8-bit.
[`PROJECT_SEED.md`](../../../PROJECT_SEED.md) §4.5 specifies a 100–500 Hz band
on the GPIO 25 map.

Fan commands switch relay 2 (`fan_in`) and relay 3 (`fan_out`) directly.
Relay 1 stays inactive in every state. Fan commands stay available in FAULT;
the failsafe sequence below switches the heater path only.

## Heater sequencing

Relay 4 changes state only while heater current is zero. The on path closes
relay 4 first and raises PWM only after the contact has settled. The off path
writes PWM 0 first and opens relay 4 only after the load current has fallen.
The relay therefore never switches the ~8 A NiChrome load.

Both waits are TODO. Confirm the relay operate time and the current-fall
dwell on hardware.

```mermaid
stateDiagram-v2
  direction TB
  [*] --> OFF
  state "OFF<br/>relays open, PWM 0" as OFF
  state "ARMING<br/>relay 4 closed, PWM 0" as ARMING
  state "ON<br/>relay 4 closed, PWM at duty" as ON
  state "FAULT<br/>PWM 0, relay 4 open, latched" as FAULT
  OFF --> ARMING: heater-on
  ARMING --> ON: relay time elapsed, ramp PWM
  ARMING --> OFF: heater-off before the ramp
  ON --> OFF: heater-off
  OFF --> FAULT: failsafe
  ARMING --> FAULT: failsafe
  ON --> FAULT: failsafe
```

| State | Relay 4 | PWM | How it is entered |
|---|---|---|---|
| OFF | open | 0 | Boot, or a completed heater-off command |
| ARMING | closed | 0 | Heater-on from OFF. PWM stays 0 until the relay time elapses |
| ON | closed | commanded duty, after the ramp | Relay time elapsed |
| FAULT | open | 0 | Failsafe. Heater-on is refused. Cleared only by a reboot, which starts at OFF |

A duty update that arrives while ON is written straight to LEDC. Relay 4
stays closed, so a duty change does not cycle the contact. A new duty that
arrives during ARMING replaces the ramp target and keeps the original relay
deadline.

### Heater-on command

Duty above 0, and the state is not FAULT. From OFF the control task closes
relay 4, enters ARMING, and leaves PWM at 0. When the relay deadline passes
it ramps PWM from 0 to the commanded duty and enters ON. Ramp shape and
duration are TODO.

```mermaid
sequenceDiagram
  participant Broker
  participant MQTT as MQTT task
  participant Q as Command queue
  participant Ctrl as Control task
  participant Relay as Relay 4
  participant LEDC as LEDC PWM
  Broker->>MQTT: cmd/heater, duty above 0
  MQTT->>Q: heater command
  Q->>Ctrl: dequeue
  Ctrl->>Relay: close
  Note over Ctrl,Relay: PWM stays 0 for the relay operate time, TODO
  Ctrl->>LEDC: ramp duty up from 0
  Note over Relay,LEDC: relay 4 is already closed
```

### Heater-off command

Duty 0, from ARMING or ON. LEDC duty goes to 0 first. After the current-fall
dwell (TODO) the control task opens relay 4 and enters OFF. From OFF a duty
of 0 leaves the outputs as they are. From ARMING the PWM is already 0, so
the same order only opens the relay.

```mermaid
sequenceDiagram
  participant Broker
  participant MQTT as MQTT task
  participant Q as Command queue
  participant Ctrl as Control task
  participant LEDC as LEDC PWM
  participant Relay as Relay 4
  Broker->>MQTT: cmd/heater, duty 0
  MQTT->>Q: heater off
  Q->>Ctrl: dequeue
  Ctrl->>LEDC: duty 0
  Note over Ctrl,LEDC: load current falls, dwell TODO
  Ctrl->>Relay: open
  Note over Relay: contact opens with heater current at zero
```

If a failsafe condition is already true when that sequence finishes, the
state is FAULT rather than OFF.

## Failsafes

On any condition below, the control task runs the heater-off order (PWM 0,
then relay 4 open) and latches FAULT. Inlet and outlet relays hold the last
fan command. Boot is safe without a failsafe: every relay open, PWM 0.

| Condition | What the control task measures | Limit |
|---|---|---|
| MQTT loss or missed heartbeat | Age since the last dequeued heartbeat, and age since link-down was queued | TODO. Confirm on hardware |
| Sensor dropout or CRC failure | Age of the last CRC-valid scan, or the consecutive-failure count. Which predicate is used is itself TODO | TODO. Confirm on hardware |
| Over-temperature | Any CRC-valid reading at or above the hard limit | TODO °C. Confirm on hardware |

The numeric cutoffs in `board_config.h` belong to the current single-loop
firmware. This design leaves its own limits as the placeholders above.

The MQTT task only forwards heartbeats and link-down. The control task is
what decides the age, so a stalled MQTT task still trips the timeout: no
further heartbeat arrives, and the bounded queue wait lets the age expire.

## MQTT topics (proposed)

The locked schema is unchanged:
[`PROJECT_SEED.md`](../../../PROJECT_SEED.md) §7,
[`docs/07-mqtt-schema.md`](../../../docs/07-mqtt-schema.md),
[`topics.py`](../../../orchestrator/src/orchestrator/topics.py),
and `src/mqtt_client.cpp`. Module ids are `m1`…`m5`. Commands are QoS 1,
telemetry is QoS 0. Node-RED subscribes to `chamber/+/temps` and
`chamber/+/status`
([`chamber-temps-sqlite-dashboard.json`](../../../deploy/raspberry-pi/nodered/flows/chamber-temps-sqlite-dashboard.json)).

The table is a **proposal** for this module. It is not in §7. Publishing it
means updating §7, `topics.py`, and `mqtt_client.cpp` together. Every name
keeps `chamber/m{N}/`, so each of the five modules has its own subtree and
the dashboard wildcards still match.

| Topic | Direction | QoS | Payload (proposed) | Role |
|---|---|---|---|---|
| `chamber/m{N}/temp/<rom>` | module → broker | 0 | `{"c":23.45}` | One DS18B20 after a CRC match. `<rom>` is sixteen lowercase hex digits, the eight ROM bytes with no separators. The bench sketch prints the same bytes with colons. |
| `chamber/m{N}/temps` | module → broker | 0 | `{"sensors":[{"rom":"28xxxxxxxxxxxx","c":23.45}],"ts":1718000000}` | Aggregate so `chamber/+/temps` still receives a message. The locked `ctrl` and `array` fields belong to the two-bus map in §4.5. This board has one bus on GPIO4. Which ROM is the control sensor is TODO, so this payload has no `ctrl` field. |
| `chamber/m{N}/status` | module → broker, retained | 0 | `{"state":"OFF","duty":0.0,"pwm":0.0,"fan_in":false,"fan_out":false,"fan":false}` | `state` is `OFF`, `ARMING`, `ON`, or `FAULT`. `duty` and `pwm` are the same fraction from 0.0 to 1.0, so the existing status consumer still sees `pwm`. `fan` is true when either fan relay is on. |
| `chamber/m{N}/cmd/heater` | broker → module | 1 | `{"duty":0.35}` | Open-loop duty, fraction 0.0 to 1.0. `0` is heater-off. Above 0 is heater-on, or a LEDC update when the state is already ON. |
| `chamber/m{N}/cmd/fan_in` | broker → module | 1 | `{"on":true}` | Relay 2. Same `on` field as the locked `cmd/fan`. |
| `chamber/m{N}/cmd/fan_out` | broker → module | 1 | `{"on":true}` | Relay 3. |
| `chamber/m{N}/cmd/heartbeat` | broker → module | 1, not retained | `{}` | Any payload is a beat. Left unretained so a reconnect cannot look like a fresh beat. |
| `chamber/m{N}/cmd/stop` | broker → module | 1 | `{}` | Already in §7. Forwarded as heater-off. |
| `chamber/all/cmd/stop` | broker → module | 1 | `{}` | Already in §7. Forwarded as heater-off. |

`chamber/m{N}/cmd/setpoint` (`target_c` or `pwm_pct`) stays the locked
command for the single-loop firmware. PID, purge, and `cmd/config` stay in
[`docs/05-firmware-architecture.md`](../../../docs/05-firmware-architecture.md).
PROJECT_SEED §5 also turns the fans on when it enters SAFE_OFF; that fan
transition is outside the heater state diagram here. Fan relays move on
`fan_in` and `fan_out`.

## Confirm on hardware

- Relay operate time: how long ARMING holds PWM at 0 after relay 4 closes.
- Current-fall dwell: how long PWM stays 0 before relay 4 may open.
- Heartbeat and MQTT-loss timeout.
- Sensor dropout / CRC-failure predicate, and its threshold.
- Over-temperature hard limit (°C).
- PWM ramp shape and duration.
- LEDC frequency and duty resolution for GPIO23 on this board.
- Which ROM, if any, is the heater control sensor on the single GPIO4 bus.
