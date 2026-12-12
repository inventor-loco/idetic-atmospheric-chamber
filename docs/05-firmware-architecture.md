# 05 — Firmware Architecture (ESP32)

Detail in [`PROJECT_SEED.md` §5](../PROJECT_SEED.md). Code:
[`firmware/esp32-module/`](../firmware/esp32-module/).

The sections below describe the single-loop firmware in that tree.
A planned FreeRTOS split for the as-built heater-driver board (GPIO23 PWM,
four relays, heater sequencing) is in
[`firmware/esp32-module/docs/ARCHITECTURE.md`](../firmware/esp32-module/docs/ARCHITECTURE.md).

## Stack
PlatformIO + Arduino framework. Libraries: `OneWire` + `DallasTemperature`,
`PubSubClient`, `ArduinoJson`, built-in `LEDC` + WiFi.

## Module layout
| File | Responsibility |
|---|---|
| `main.cpp` | 1 Hz control loop, state transitions, telemetry |
| `state_machine.{h,cpp}` | `State` enum + names (IDLE…FAULT) |
| `heater.{h,cpp}` | LEDC PWM on GPIO 23 + PID; `cutoff()` forces duty 0 and deasserts the GPIO 27 heater-supply relay |
| `sensors.{h,cpp}` | All DS18B20s on GPIO 4. `ctrl` is `CTRL_SENSOR_ROM` (TODO); the array is the other devices |
| `fan.{h,cpp}` | Inlet GPIO 25 (`cmd/fan_in`) and outlet GPIO 26 (`cmd/fan_out`), independent |
| `safety.{h,cpp}` | every-cycle kill conditions, MQTT-independent |
| `mqtt_client.{h,cpp}` | WiFi/MQTT, topic schema, command decode |
| `board_config.h` | DevKit V1 pin map (firmware source of the GPIO numbers), PWM/safety/timing constants |

## State machine
`IDLE → HEATING → STEADY_STATE`, with `PURGING → SETTLING → READY`, plus
`SAFE_OFF` (recoverable) and `FAULT` (latched, manual reset). See seed §5.

## Control & telemetry
- PID on the control sensor → PWM duty. 1 Hz sample (DS18B20 conversion ~750 ms).
- Telemetry 1 Hz: 6 temps, PWM, `fan_in`, `fan_out`, fault flags. 0.1 Hz: RSSI, uptime, heap.

## Tests
Pure-logic units (PID, `evaluateSafety`, command decode) → native host tests;
1-Wire/LEDC → on-target (`esp32dev_30p` is the confirmed DevKit V1 env). See [`../firmware/esp32-module/test/`](../firmware/esp32-module/test/).
