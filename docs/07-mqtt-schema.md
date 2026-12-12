# 07 — MQTT Topic Schema

Authoritative copy: [`PROJECT_SEED.md` §7](../PROJECT_SEED.md) and
[`firmware/esp32-module/docs/ARCHITECTURE.md`](../firmware/esp32-module/docs/ARCHITECTURE.md).
Code mirrors:
[`orchestrator/src/orchestrator/topics.py`](../orchestrator/src/orchestrator/topics.py)
and
[`firmware/esp32-module/src/mqtt_client.cpp`](../firmware/esp32-module/src/mqtt_client.cpp).

All topics under `chamber/`. Module IDs `m1`…`m5`. Commands QoS 1. Telemetry QoS 0.
`status` is retained.

## ESP32 → Pi

| Topic | Payload |
|---|---|
| `chamber/m{N}/temps` | `{"sensors":[{"rom":"28aabbccddeeff00","c":23.45}],"ts":12}` |
| `chamber/m{N}/status` | `{"state":"ON","duty":0.35,"pwm":0.35,"fan_in":false,"fan_out":true,"relay_spare":false,"relay_heater":true,"faults":[],"uptime_s":12,"rssi":-55,"fw":"0.1.0","limits_clamped":false}` |
| `chamber/m{N}/fault` | `{"code":"OVERTEMP","value":61.2,"ts":12}` |
| `chamber/m{N}/ota` | `{"phase":"DOWNLOADING","progress":40,"version":"0.2.0"}` |

`state` is `OFF`, `ON`, or `FAULT`. `duty` and `pwm` are the same fraction.
`rom` is sixteen lowercase hex digits. `faults` may contain `OVERTEMP`,
`HEARTBEAT`, `SENSOR_LOSS`, `ON_TIME`.

## Pi → ESP32

| Topic | Payload | Effect |
|---|---|---|
| `chamber/m{N}/cmd/heater` | `{"duty":0.35}` | Open-loop duty. Above 0 closes relay 4 if needed, then PWM. 0 writes PWM 0, then opens relay 4. |
| `chamber/m{N}/cmd/fan_in` | `{"on":true}` | Inlet fans, relay 2. |
| `chamber/m{N}/cmd/fan_out` | `{"on":true}` | Outlet fans, relay 3. |
| `chamber/m{N}/cmd/spare` | `{"on":false}` | Spare relay 1. |
| `chamber/m{N}/cmd/heartbeat` | `{}` | Resets the heartbeat timer. |
| `chamber/all/cmd/heartbeat` | `{}` | Same, every module. |
| `chamber/m{N}/cmd/limits` | subset of `hard_temp_max_c`, `max_duty`, `max_heater_on_ms`, `heartbeat_timeout_ms`, `sensor_loss_timeout_ms` | Tighten compiled ceilings. Looser values are clamped. |
| `chamber/m{N}/cmd/reset_fault` | `{}` | Clear a latched overtemperature fault once the array is back under the limit. |
| `chamber/m{N}/cmd/stop` | `{}` | Heater duty 0. Fans unchanged. |
| `chamber/all/cmd/stop` | `{}` | Same on every module. |
| `chamber/m{N}/cmd/ota` | `{"url","version","md5","size"}` | Pull a firmware image. Refused while the heater duty is above 0. |

Session sequences (purge, fog fill, mix, settle, measure, discharge) are not
ESP32 commands. The Pi sends `heater`, `fan_in`, and `fan_out`.
