# 05 — Firmware Architecture (ESP32)

The module is a command-driven box. The system picture is
[`firmware/esp32-module/docs/ARCHITECTURE.md`](../firmware/esp32-module/docs/ARCHITECTURE.md).
Code: [`firmware/esp32-module/`](../firmware/esp32-module/).

```mermaid
flowchart LR
  esp["ESP32"]
  pi["Pi orchestrator + HTML"]
  pc["PC browser"]
  esp <-->|"MQTT"| pi
  pc --> pi
```

## Stack
PlatformIO + Arduino. Libraries: `OneWire`, `DallasTemperature`,
`PubSubClient`, `ArduinoJson`, LEDC, WiFi.

## What the module does
It applies `cmd/heater`, `cmd/fan_in`, `cmd/fan_out`, and `cmd/spare`.
It publishes one `temps` array per module about once a second (each DS18B20
on GPIO 4 that returned a reading, tagged by ROM), and a retained `state` message on `chamber/m{N}/state` with duty, a `relays`
object (`spare`, `inlet`, `outlet`, `heater`), the relay-4 phase, the
remembered duty, the closure count, faults, uptime, and RSSI. There is no
`/status` topic, no PID, and no session sequence.

## Relay 4
GPIO 27 switches the 220 VAC mains input of this module's own 24 V supply.
The machine is `off` → `warmup` → `on` → `holdoff` → `off`, advanced with
`millis()` and no `delay()`. Placeholders: warm-up 1000 ms, holdoff 60 s,
minimum off-time 5 s. PWM stays 0 until the contact has been closed for the
warm-up. A safety cut does not wait out the holdoff.

## Safety layer
The only exception. PWM 0, then relay 4 opens immediately. Fans stay as last commanded.

| Condition | Result | Limit |
|---|---|---|
| Missed heartbeat | heater cut | `HEARTBEAT_TIMEOUT_MS` = 10000, TODO |
| No valid array reading | heater cut | `SENSOR_LOSS_TIMEOUT_MS`, TODO |
| Max valid reading too high | heater cut, latched | `HARD_TEMP_MAX_C`, TODO |
| Duty above the cap | clamped | `MAX_DUTY`, TODO |
| Continuous heater-on too long | heater cut, not latched | `MAX_HEATER_ON_MS`, TODO |

`cmd/limits` may tighten these and is clamped if it asks for a looser value.
Warm-up and minimum off-time cannot be shortened below the compiled values.
Holdoff may move either way inside 10 s … 10 min.
`cmd/reset_fault` clears the overtemperature latch only after the array is
back under the ceiling. Boot, watchdog reset, and brownout leave every relay
OFF and duty 0. Relays are active-low. The OFF level is written before
`pinMode(OUTPUT)`.

## Files
| File | Responsibility |
|---|---|
| `main.cpp` | Commands, 1 Hz publish, safety cut |
| `heater.{h,cpp}` | Open-loop duty and the relay-4 supply sequence |
| `include/relay4_sm.h` | Pure relay-4 state machine, host-tested |
| `fan.{h,cpp}` | Relays 1, 2, and 3 |
| `sensors.{h,cpp}` | DS18B20 ROM and temperature |
| `safety_policy.h` | Limit clamp and cut decisions |
| `mqtt_client.{h,cpp}` | Topics in [`07-mqtt-schema.md`](07-mqtt-schema.md) |
| `board_config.h` | Pin map and placeholder limits |

## Tests
`firmware/esp32-module/test/test_safety_policy.cpp` is a host program for the
safety decisions. `test_relay4_sm.cpp` is the relay-4 sequence, including the
rule that PWM stays 0 until warm-up has elapsed. `pio run -e esp32dev_30p` and
`-e esp32dev_38p` build the firmware.
