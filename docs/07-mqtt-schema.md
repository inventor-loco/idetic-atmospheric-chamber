# 07 — MQTT Topic Schema

Authoritative copy: [`PROJECT_SEED.md` §7](../PROJECT_SEED.md) and
[`firmware/esp32-module/docs/ARCHITECTURE.md`](../firmware/esp32-module/docs/ARCHITECTURE.md).
Code mirrors:
[`orchestrator/src/orchestrator/topics.py`](../orchestrator/src/orchestrator/topics.py)
and
[`firmware/esp32-module/src/mqtt_client.cpp`](../firmware/esp32-module/src/mqtt_client.cpp).

All topics under `chamber/`. Module IDs `m1`…`m5`. Commands QoS 1. Telemetry QoS 0.
`state` is retained. There is no `status` topic.

## ESP32 → Pi

| Topic | Payload |
|---|---|
| `chamber/m{N}/temps` | `{"sensors":[{"rom":"28aabbccddeeff00","c":23.45}],"ts":12}` |
| `chamber/m{N}/state` | `{"state":"OFF","duty":0,"pwm":0,"pending_duty":0.35,"relay4":"warmup","relay4_closures":3,"relay4_wait_min_off":false,"relays":{"spare":false,"inlet":false,"outlet":true,"heater":true},"fan_in":false,"fan_out":true,"relay_spare":false,"relay_heater":true,"faults":[],"uptime_s":12,"rssi":-55,"fw":"0.1.0","limits_clamped":false}` |
| `chamber/m{N}/fault` | `{"code":"OVERTEMP","value":61.2,"ts":12}` |
| `chamber/m{N}/ota` | `{"phase":"DOWNLOADING","progress":40,"version":"0.2.0"}` |

`state` (the field) is `OFF`, `ON`, or `FAULT`. `ON` means the applied PWM is
above 0. `duty` and `pwm` are that fraction, a number from 0 to 1.
`pending_duty` is the remembered command, the same range. `relays` is
booleans `spare`, `inlet`, `outlet`, and `heater`. True means the coil is on
and the active-low GPIO is at GND. `fan_in`, `fan_out`, `relay_spare`, and
`relay_heater` repeat those four values. `relay4` is `off`, `warmup`, `on`,
or `holdoff`. `relay4_closures` is an integer. `relay4_wait_min_off` is a
boolean. `faults` is an array of strings and may contain `OVERTEMP`,
`HEARTBEAT`, `SENSOR_LOSS`, `ON_TIME`. `temps.sensors` is one array per
module, variable length, only the sensors that read. `rom` is sixteen
lowercase hex digits. `c` is a number.

## Pi → ESP32

| Topic | Payload | Effect |
|---|---|---|
| `chamber/m{N}/cmd/heater` | `{"duty":0.35}` | Open-loop duty. Above 0 runs relay 4 through min-off, warm-up, then PWM. 0 writes PWM 0 and enters holdoff; the contact opens when holdoff expires. |
| `chamber/m{N}/cmd/fan_in` | `{"on":true}` | Inlet fans, relay 2. |
| `chamber/m{N}/cmd/fan_out` | `{"on":true}` | Outlet fans, relay 3. |
| `chamber/m{N}/cmd/spare` | `{"on":false}` | Spare relay 1. |
| `chamber/m{N}/cmd/heartbeat` | `{}` | Resets the heartbeat timer. |
| `chamber/all/cmd/heartbeat` | `{}` | Same, every module. |
| `chamber/m{N}/cmd/limits` | subset of `hard_temp_max_c`, `max_duty`, `max_heater_on_ms`, `heartbeat_timeout_ms`, `sensor_loss_timeout_ms`, `supply_warmup_ms`, `relay_min_off_ms`, `relay_holdoff_ms` | Tighten compiled ceilings. Warm-up and min-off cannot be shortened below the compiled values. Holdoff is clamped to 10 s … 10 min. |
| `chamber/m{N}/cmd/reset_fault` | `{}` | Clear a latched overtemperature fault once the array is back under the limit. |
| `chamber/m{N}/cmd/stop` | `{}` | Heater duty 0 (holdoff, not an immediate open). Fans unchanged. |
| `chamber/all/cmd/stop` | `{}` | Same on every module. |
| `chamber/m{N}/cmd/ota` | `{"url","version","md5","size"}` | Pull a firmware image. Refused while relay 4 is closed or a duty is pending. An accepted flash opens relay 4 first. |

Session sequences (purge, mix, settle, measure, discharge) are not ESP32
commands. The Pi sends `heater`, `fan_in`, and `fan_out`. Fog fill is manual.
