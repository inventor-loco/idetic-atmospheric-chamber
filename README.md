# Atmospheric Turbulence Chamber

A **5-module atmospheric turbulence chamber** for **Free-Space Optical (FSO)**,
**Visible Light Communication (VLC)**, and **Optical Camera Communication (OCC)**
experiments at **IDeTIC / ULPGC**.

The chamber generates controlled, repeatable optical turbulence over a 5 m
free-space path so we can measure how it degrades an optical link — and relate
that degradation to a measured refractive-index structure constant **Cn²**.

> **New here?** Read [`PROJECT_SEED.md`](PROJECT_SEED.md) first — it is the
> authoritative snapshot of locked-in decisions, hardware state, and roadmap.
> This README is the map; the seed is the territory.

---

# Actividad de Laboratorio  Máster Green Tech IDeTIC (Asignatura de IoT)

Prácticas de la asignatura **51535 Internet de las Cosas** (Máster Green Tech,
IDeTIC-ULPGC, primer semestre 2026-27; Vicente Matus y José Alberto Rabadán):
[`teaching/51535-iot/`](teaching/51535-iot/README.md).

Son cinco sesiones de laboratorio, del ESP32 y un sensor de gas hasta un nodo
con el mismo esquema MQTT, 1-Wire y fallo seguro que la cámara. El enunciado
de una sola sesión (broker público) sigue en
[`docs/Practica_Laboratorio_IoT_MQTT.doc`](docs/Practica_Laboratorio_IoT_MQTT.doc);
`tools/generate_lab.py` solo regenera ese documento antiguo.

## Architecture

![System architecture](docs/architecture.svg)

Five **1 m modules** (50 × 50 cm PMMA cross-section) form a 5 m optical path.
Each module's **ESP32** talks **MQTT** to a **Raspberry Pi 5**. The Pi serves
an HTML site. A PC is only a browser. The picture is
[`docs/architecture.svg`](docs/architecture.svg).

- **Turbulence generation** — a 200 cm loop of 20 swg 80/20 **NiChrome** (RS
  714-1723) on the module floor, about 3.3 Ω and about 175 W at 24 V full duty
  (calculated). PWM is GPIO 23 through an MCP1407 and an IRFZ44. Relay 4
  switches the 220 VAC mains input of that module's own 24 V Meanwell supply,
  not the 24 V output. The 12 V gate-driver rail is always on.
- **Characterization** — a vertical array of **5 DS18B20** sensors on the side
  wall estimates **Cn²** from the temperature structure function `D_T(r)`.
- **Open-loop heater** — the Pi sets the duty. Relay 4 waits out a warm-up
  before PWM, and a holdoff before it opens, so the switching supply is not
  power-cycled on every change. A safety cut still forces PWM 0 and opens
  relay 4 immediately, and does not move the fans. Limits are placeholders.
- **Fans** — inlet fans (GPIO 25, `cmd/fan_in`) mix the gases inside the chamber. Outlet fans (GPIO 26, `cmd/fan_out`) discharge them. The ESP32 has its own supply (for example a USB hub).
- **Orchestration** — the Pi hosts **Mosquitto**, the session sequences, Cn²,
  logs, soft limits, and the **HTML site**. Each module has its own supply, so
  heaters may run together. The fog machine is manual; the operator logs the fill.

### Scientific targets
| Quantity | Target |
|---|---|
| Heater surface temperature | 300–400 °C (hot, not glowing) |
| Air temperature gradient | ΔT 30–60 K |
| PMMA inner wall | < 60 °C (HDT ≈ 95 °C) |
| Operation | multi-hour, unattended, all safety checks passing |

---

## Repository layout

```
atmospheric-chamber/
├── PROJECT_SEED.md          ← authoritative project snapshot (read first)
├── README.md                ← this file
├── teaching/
│   └── 51535-iot/           ← prácticas de 51535 (código aparte del de la cámara)
├── docs/                    ← per-topic docs + architecture.svg + datasheets
├── firmware/
│   └── esp32-module/        ← PlatformIO project (the MCU firmware)
├── orchestrator/            ← Raspberry Pi 5 Python package
├── deploy/
│   └── raspberry-pi/        ← Node-RED flow, SQLite schema, settings, Pi MQTT logger
├── analysis/                ← Cn² / Rytov / calibration notebooks
├── hardware/                ← KiCad, CAD, BOM, heater-driver PCB
│   └── heater-driver-pcb/   ← Path B board: tools, v3 CAD, photos, bench sketch
└── tools/                   ← flashing, log replay, sensor calibration
```

The built heater-driver board (Path B, 10–12 Dec 2026) is documented in
[`hardware/heater-driver-pcb/`](hardware/heater-driver-pcb/README.md).
The confirmed pin map is the ESP32 DevKit V1 (30-pin) wiring in
[`PROJECT_SEED.md`](PROJECT_SEED.md) §4.5 and
[`firmware/esp32-module/include/board_config.h`](firmware/esp32-module/include/board_config.h).
Heater PWM is GPIO 23. A different ESP32 module may need different wiring;
change `board_config.h` only.

### Firmware (ESP32 — the per-module MCU)
`firmware/esp32-module/` is a PlatformIO + Arduino project. The control loop,
Commands, the open-loop heater, and the hard safety layer are implemented.
Session sequences run on the Pi. Limit numbers are placeholders.

```bash
cd firmware/esp32-module
cp secrets.ini.example secrets.ini      # fill in WiFi / broker / MODULE_ID
pio run -e esp32dev_30p                 # ESP32 DevKit V1 (confirmed pin map)
pio run -e esp32dev_38p                 # same map; 38-pin boards were not given a second one
pio run -e esp32dev_30p --target upload
```

Pin map, PWM, and safety constants live in
[`include/board_config.h`](firmware/esp32-module/include/board_config.h).
Architecture: [`docs/05-firmware-architecture.md`](docs/05-firmware-architecture.md).
Planned concurrent tasks, heater sequencing, and failsafes for the built
heater-driver board:
[`firmware/esp32-module/docs/ARCHITECTURE.md`](firmware/esp32-module/docs/ARCHITECTURE.md).

### Orchestrator (Raspberry Pi 5)
`orchestrator/` is a Python 3.11+ package. It subscribes to all chamber
telemetry, mirrors per-module state, exposes typed command publishers, and
computes Cn² online.

```bash
cd orchestrator
pip install -e .[dev]
python -m orchestrator        # connect to broker, mirror telemetry
pytest                        # unit tests (Cn² estimator, state mirror)
```

Broker config: [`src/orchestrator/broker_config/mosquitto.conf`](orchestrator/src/orchestrator/broker_config/mosquitto.conf).
Guía de la Pi 5 (Mosquitto 2, Node-RED y SQLite): [`docs/Guia_Raspberry_Mosquitto2_NodeRED_SQLite.md`](docs/Guia_Raspberry_Mosquitto2_NodeRED_SQLite.md) ([PDF](docs/Guia_Raspberry_Mosquitto2_NodeRED_SQLite.pdf)).
Architecture: [`docs/06-orchestrator-architecture.md`](docs/06-orchestrator-architecture.md).

---

## MQTT interface

All topics under `chamber/`, module IDs `m1`…`m5`. The schema is defined once in
[`PROJECT_SEED.md` §7](PROJECT_SEED.md) and mirrored in code by
[`orchestrator/.../topics.py`](orchestrator/src/orchestrator/topics.py) and the
firmware's `mqtt_client.cpp`. Highlights:

- **Telemetry (ESP32 → Pi):** `chamber/m{N}/temps`, `/status`, `/fault`
- **Commands (Pi → ESP32):** `chamber/m{N}/cmd/{heater,fan_in,fan_out,spare,heartbeat,limits,reset_fault,stop}`
- **Broadcast:** `chamber/all/cmd/stop`, `chamber/all/cmd/heartbeat`

Full table: [`docs/07-mqtt-schema.md`](docs/07-mqtt-schema.md).

---

## ⚠️ Safety

This is a high-temperature, mains-powered system. The safety constraints in
[`docs/04-safety.md`](docs/04-safety.md) / [`PROJECT_SEED.md` §8](PROJECT_SEED.md)
are **non-negotiable** and apply on the bench as well as in final operation:

- **85 °C thermal fuse** in series with every heater — never power a heater without it.
- **10 kΩ MOSFET gate pulldown** — heater is OFF at boot, reset, and firmware update.
- **Fuse of about 10 A** on the 24 V output, at the supply, per module.
- Mains stays in its own covered section of the box. Protective earth goes to
  the supply. Relay 4 is rated 250 VAC 10 A. An NTC inrush limiter is optional
  if the contacts stick.
- Firmware hard limits are placeholders. A trip sets PWM to 0 and then opens
  relay 4 immediately. Fans stay as last commanded. See [`docs/04-safety.md`](docs/04-safety.md).
- NiChrome ≥ 8 cm from any PMMA surface, on ceramic standoffs.

---

## Roadmap

| Phase | Goal |
|---|---|
| **0** | Single-module bench validation: PWM under load, 1-Wire reads, fan switching, MQTT round-trip |
| **1** | Safety state machine, PID tuning, purge sequence, HDF5 logging, mechanical mounts |
| **2** | Scale to 5 modules: provisioning, full touch UI, coordinated purge, Cn² array |
| **3** | Characterization: sensor calibration, step-response gains, first Cn² + FSO/VLC runs |

Detail: [`PROJECT_SEED.md` §10](PROJECT_SEED.md).

---

*Maintainer: Vicente (IDeTIC / ULPGC). Questions go in issues, not in the docs.*
