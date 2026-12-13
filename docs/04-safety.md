# 04 — Safety (non-negotiable)

These constraints apply during prototype bench testing **and** final operation.
Authoritative list: [`PROJECT_SEED.md` §8](../PROJECT_SEED.md).

1. **Hardware over-temperature:** 85 °C axial thermal fuse in series with each heater, bonded to the worst-case PMMA hotspot. Independent of firmware. **Do not power a heater without it.**
2. **MOSFET gate pulldown:** 10 kΩ G→S on every MOSFET. Heater is OFF at boot, during ESP32 reset, and during firmware update — never rely on firmware for boot-time safety.
3. **Per-module fuse:** about 10 A on the 24 V output, at the supply.
4. **Firmware hard limits** (see [`05-firmware-architecture.md`](05-firmware-architecture.md)). The numbers are placeholders. A trip sets PWM to 0 and then opens relay 4 immediately, with no holdoff. Fans are left as last commanded. Overtemperature latches until `cmd/reset_fault` and the array is back under the limit.
5. **Mains safety:** mains in its own covered section of the box. Protective earth connected to the supply. Relay module rated 250 VAC 10 A. Optional NTC inrush limiter if the contacts stick. Strain relief on every AC entry. Class I install per the UHP-200-24 datasheet.
6. **NiChrome clearance:** ≥ 8 cm to any PMMA surface, suspended on ceramic beads, never in contact.
7. **Operation:** no unattended heating until all software checks have passed for ≥ 10 min; UI must show a clear **ARMED** indicator.
