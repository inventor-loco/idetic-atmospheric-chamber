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
It publishes every DS18B20 on GPIO 4, tagged by ROM, about once a second,
and a `status` message with duty, relay states, faults, uptime, and RSSI.
There is no PID and no session sequence.

## Safety layer
The only exception. PWM 0, then relay 4 opens. Fans stay as last commanded.

| Condition | Result | Limit |
|---|---|---|
| Missed heartbeat | heater cut | `HEARTBEAT_TIMEOUT_MS` = 10000, TODO |
| No valid array reading | heater cut | `SENSOR_LOSS_TIMEOUT_MS`, TODO |
| Max valid reading too high | heater cut, latched | `HARD_TEMP_MAX_C`, TODO |
| Duty above the cap | clamped | `MAX_DUTY`, TODO |
| Continuous heater-on too long | heater cut, not latched | `MAX_HEATER_ON_MS`, TODO |

`cmd/limits` may tighten these and is clamped if it asks for a looser value.
`cmd/reset_fault` clears the overtemperature latch only after the array is
back under the ceiling. Boot, watchdog reset, and brownout leave every relay
OFF and duty 0. Relays are active-low. The OFF level is written before
`pinMode(OUTPUT)`.

## Files
| File | Responsibility |
|---|---|
| `main.cpp` | Commands, 1 Hz publish, safety cut |
| `heater.{h,cpp}` | Open-loop duty and relay 4 order |
| `fan.{h,cpp}` | Relays 1, 2, and 3 |
| `sensors.{h,cpp}` | DS18B20 ROM and temperature |
| `safety_policy.h` | Limit clamp and cut decisions |
| `mqtt_client.{h,cpp}` | Topics in [`07-mqtt-schema.md`](07-mqtt-schema.md) |
| `board_config.h` | Pin map and placeholder limits |

## Tests
`firmware/esp32-module/test/test_safety_policy.cpp` is a host program for the
safety decisions. `pio run -e esp32dev_30p` and `-e esp32dev_38p` build the
firmware.
