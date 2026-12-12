# Wiring diagrams

KiCad schematics, Fritzing sketches, and PDF exports of the per-module wiring.
The confirmed ESP32 DevKit V1 map is heater PWM on GPIO 23 (MCP1407, then
IRFZ44), relays on GPIO 33 / 25 / 26 / 27, the DS18B20 bus on GPIO 4, and the
12 V gate-driver rail always on. Numbers live in `board_config.h`. See
[`../03-electrical-design.md`](../03-electrical-design.md).
