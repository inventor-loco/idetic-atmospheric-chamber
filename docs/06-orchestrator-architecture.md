# 06 — Orchestrator Architecture (Raspberry Pi 5)

Detail in [`PROJECT_SEED.md` §6](../PROJECT_SEED.md). Code:
[`orchestrator/`](../orchestrator/).

## Stack
Python 3.11+, `asyncio`, `aiomqtt`, Mosquitto. The Pi serves an HTML site.
A PC is a browser on that site.

```mermaid
flowchart LR
  esp["ESP32 modules"]
  pi["Pi: broker, sessions, HTML"]
  pc["PC browser"]
  esp <-->|"MQTT"| pi
  pc --> pi
```

## Module layout
| Module | Responsibility |
|---|---|
| `topics.py` | MQTT topic schema (mirror of seed §7) |
| `models.py` | pydantic telemetry/command models + `ModuleSnapshot` |
| `config.py` | broker / logging / runtime config |
| `mqtt_bridge.py` | async subscribe → decode → `ModuleManager`; typed command publishers |
| `modules/manager.py` | in-memory mirror of all 5 modules (pure, testable) |
| `control/` | session sequences and cross-module checks, on the Pi |
| `logging/writer.py` | timestamped HDF5 (+ CSV mirror) |
| `analysis/cn2.py` | Cn² from the DS18B20 array |
| `ui/` | HTML site and digital twin |
| `broker_config/mosquitto.conf` | broker deployment config |

## Run
```bash
cd orchestrator
pip install -e .[dev]
python -m orchestrator        # connects to broker, mirrors telemetry
pytest                        # unit tests
```

## Responsibilities
The Pi publishes the heartbeat and the heater, fan, spare, and limit commands.
It owns purge, mix, settle, measure, and discharge. Fog fill is manual: a DJ
fog machine outside ESP32 and Pi control, logged by the operator. Each module
has its own 24 V supply, so the Pi does not limit how many heaters run. It
does not override the ESP32 hard safety layer. Soft limits must be tighter
than the compiled ceilings. Warm-up and minimum off-time sent in `cmd/limits`
cannot be shorter than the compiled values.
