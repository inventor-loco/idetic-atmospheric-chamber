# Hardware

Mechanical and PCB design assets.

- [`kicad/`](kicad/) — per-module PCB, if/when we move off point-to-point wiring.
- [`cad/`](cad/) — FreeCAD / STEP models of the chamber, NiChrome standoff frame,
  sensor array mount, electronics bay.
- [`bom/`](bom/) — exported BOM CSVs (source of truth is `PROJECT_SEED.md` §3).
- [`heater-driver-pcb/`](heater-driver-pcb/) — Path B heater-driver board
  (ESP32 DevKit V1, MCP1407, off-board IRFZ44), built 10–12 Dec 2026: drawing,
  copper-fill tools, v3 CAD, fabrication photos, and the bench-test sketch.
  Pin map matches `firmware/esp32-module/include/board_config.h`
  (ESP32 DevKit V1): heater PWM is GPIO23, relays are GPIO33/25/26/27,
  the DS18B20 bus is GPIO4, and the 12 V gate-driver rail is always on.
