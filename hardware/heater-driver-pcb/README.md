# Heater-driver PCB (Path B)

Single-sided 40 × 80 mm board that drives one chamber-module heater.
Built and assembled 10–12 Dec 2026. This folder is the record of that board:
the drawing, the copper-fill tools, the v3 CAD, the fabrication method, and
the bench-test sketch.

The chamber design kept two heater-drive options
([`PROJECT_SEED.md`](../../PROJECT_SEED.md) §4.2,
[`docs/03-electrical-design.md`](../../docs/03-electrical-design.md)).
**Path B** is the one on this board, because the IRLB8721 MOSFETs for Path A
did not arrive:

```text
ESP32 DevKit V1  →  MCP1407 (VDD 12 V)  →  IRFZ44(N) low-side  →  24 V NiChrome
```

The ESP32 is a 30-pin DevKit V1 with USB-C and a CP2102 USB-UART (the bench
sketch also names the module ESP32-WROOM). The MCP1407 is the 6 A gate driver
in DIP-8. The IRFZ44(N) switches the 24 V NiChrome rail (about 8 A). The MOSFET
is entirely off the PCB: the high-current wires solder directly to its leads.
The control box supplies 12 V and 24 V. The ESP32 has its own supply,
independent of that box (for example a USB hub, which also allows a cabled
data connection). It is not fed from the 12 V rail or from a 5 V output of
the control box. The supply grounds are joined off the board.

**This board uses the confirmed ESP32 DevKit V1 (30-pin) pin map.** Firmware
GPIO numbers live only in
[`firmware/esp32-module/include/board_config.h`](../../firmware/esp32-module/include/board_config.h)
([`PROJECT_SEED.md`](../../PROJECT_SEED.md) §4.5 is the same map). A different
ESP32 module may need different wiring; change that header only. Heater PWM
is GPIO23. GPIO25 is the inlet-fan relay, not the PWM pin. The 12 V rail that
feeds the MCP1407 is always on and is not switched.

Planned firmware for this pin map (tasks, heater sequencing, failsafes):
[`firmware/esp32-module/docs/ARCHITECTURE.md`](../../firmware/esp32-module/docs/ARCHITECTURE.md).

## Contents

- [Block diagram](#block-diagram)
- [Pin map (ESP32 DevKit V1)](#pin-map-esp32-devkit-v1)
- [Bill of materials](#bill-of-materials)
- [Design flow](#design-flow)
- [Regenerating the layout](#regenerating-the-layout)
- [CAD files and SolidWorks](#cad-files-and-solidworks)
- [Fabrication](#fabrication)
- [Labels](#labels)
- [Bench-test firmware](#bench-test-firmware)
- [Design-iteration log](#design-iteration-log)
- [Known issues and open items](#known-issues-and-open-items)
- [Folder map](#folder-map)

## Block diagram

```mermaid
flowchart LR
  ESP["ESP32 DevKit V1<br/>30-pin, USB-C, CP2102"]
  DRV["MCP1407<br/>VDD = 12 V, always on"]
  FET["IRFZ44(N)<br/>off-board, low-side"]
  HEAT["NiChrome rail<br/>24 V, about 8 A"]
  OW["DS18B20 bus<br/>GPIO4, 4.7 kΩ to 3V3"]
  REL["Relays<br/>33 spare · 25 inlet<br/>26 outlet · 27 heater 24 V"]
  ESP -->|"GPIO23 PWM"| DRV
  DRV -->|"R4, 10 ohm"| FET
  FET --> HEAT
  ESP --> OW
  ESP --> REL
```

Supplies, and the passives around the driver:

| Supply / net | Where it goes |
|---|---|
| ESP32 | Own supply, for example a USB hub. Not 12 V and not 5 V from the control box. |
| 12 V | MCP1407 VDD, always on (not switched), decoupled by C2 (electrolytic; value not recorded) |
| 24 V | NiChrome rail, low-side switched by the off-board IRFZ44(N). Relay 4 (GPIO27) switches this supply. |
| Common ground | Joined off the board, between the supplies |

R2 (10 kΩ) pulls the MCP1407 input down to GND. R3 (10 kΩ) pulls the MOSFET
gate down to GND, so the heater is off when GPIO23 is not driving. R4 (10 Ω)
sits between the driver output and the gate. R1 (4.7 kΩ) pulls the DS18B20
DATA line up to 3V3.

## Pin map (ESP32 DevKit V1)

Confirmed module wiring. Same numbers as `board_config.h`. An earlier draft
put heater PWM on GPIO25; that pin is the inlet-fan relay.

| Function | GPIO | Connection on this board |
|---|---|---|
| Heater PWM (LEDC) | 23 | MCP1407 pin 2 (IN), then the IRFZ44 low-side MOSFET on the 24 V NiChrome rail. R2 pulls this node down to MCP1407 pin 4 (GND). |
| DS18B20 1-Wire | 4 | DATA on the sensor terminal. R1 is 4.7 kΩ to 3V3. |
| Relay 1, spare | 33 | Header. Unused. Digital output. |
| Relay 2, inlet fans | 25 | Header. Digital output, not LEDC. |
| Relay 3, outlet fans | 26 | Header. Digital output. |
| Relay 4, 24 V heater supply | 27 | Header. Switches the 24 V supply for the heater circuit. |
| 12 V gate-driver supply | — | MCP1407 VDD. Always on, not switched. |

Relay coil polarity is not part of this map. The bench sketch in this folder
assumes active-low. The chamber firmware assumes active-high. Neither was
confirmed with the pin list.

ESP32 DevKit V1 footprint, as placed on the drawing (antenna end toward the
screw terminal, USB end at the opposite edge):

- Row spacing 25.4 mm, columns at x = 8.57 mm and x = 33.97 mm.
- Pin 1 at y = 40.155 mm, then 2.54 mm pitch downward.
- Body outline drawn in the template: 28.3 × 51.5 mm.
- The template and the v3 colour preview mark these pads as the ones in use:
  D23, D4, D33, D25, D26, D27, GND (both rows), 3V3, and VIN.
  The v3 report lists every pin and its net number.

The 5-way screw terminal is split by the copper, not by a second connector:

| Positions | Signal | Label on the figure |
|---|---|---|
| 3 on the left | DS18B20: GND, DATA (GPIO4), 3V3 | J1-1, J1-2, J1-3 |
| 2 on the right | 12 V input, GND | J2-1, J2-2 |
| 1 separate pin | Gate output to the IRFZ44 gate | J4 |

Relay header, top to bottom, as labelled: 3V3, GPIO27 (relay 4, 24 V heater
supply), GPIO26 (relay 3, outlet fans), GPIO25 (relay 2, inlet fans), GPIO33
(relay 1, spare), GND (J3). A blue wire on the labelled figure jumps ESP32 3V3 to J1-3 (3V3),
and the left-row ESP32 GND is labelled as wired to J3 pin 6.

**J1, J2, J3, and J4 were assigned for this documentation only.** They are not
silkscreen designators on the board.

### MCP1407 pins

Pinout from Microchip datasheet DS20002019C
([PDF](https://ww1.microchip.com/downloads/en/DeviceDoc/20002019C.pdf)).
Duplicate pins (the two VDD, the two GND, and the two OUT) have to be
connected. On the built board they are: that was checked on the assembled PCB.

| Pin | Datasheet | On this board |
|---|---|---|
| 1 | VDD | 12 V, joined to pin 8 |
| 2 | IN | GPIO23 PWM, and the R2 node |
| 3 | NC | No connection |
| 4 | GND | R2 return; joined to pin 5 |
| 5 | GND | Ground |
| 6 | OUT | Joined to pin 7; driver output into the top of R4 |
| 7 | OUT | Joined to pin 6 |
| 8 | VDD | 12 V driver supply, joined to pin 1 |

The labelled figure was traced from the drawing and marks pin 1 as having no
trace. The assembled board is the later check: the duplicate pins are joined.
Orientation used when the figure was labelled: pin 1 at the bottom-left, by
the notch.

## Bill of materials

Values below are the ones fitted or specified for this board. Nothing in this
table was inferred from resistor colour bands.

| Ref | Part | Value | Role |
|---|---|---|---|
| — | ESP32 DevKit V1 | 30-pin, USB-C, CP2102 | Controller. Own supply (for example USB). |
| IC1 | MCP1407 | DIP-8, 6 A gate driver | VDD = 12 V. Input is GPIO23. |
| — | IRFZ44(N) | Low-side MOSFET, off-board | Switches the 24 V NiChrome rail (about 8 A). Leads take the 8 A wires directly. |
| R1 | Resistor | 4.7 kΩ | DS18B20 pull-up, DATA to 3V3. Confirmed value. |
| R2 | Resistor | 10 kΩ | Pull-down from the GPIO23 / MCP1407 pin 2 node to pin 4 (GND). |
| R3 | Resistor | 10 kΩ | Gate-to-GND pull-down. |
| R4 | Resistor | 10 Ω | Series resistor between the driver output and the gate. |
| C2 | Electrolytic capacitor | Value not recorded | 12 V to GND decoupling. |
| — | 5-way screw terminal | — | Three sensor positions plus 12 V and GND. See the pin map. |
| — | Gate pin | 1 pin | Output to the IRFZ44 gate. |
| — | DS18B20 | 1-Wire temperature sensor | On GPIO4. The bench sketch accepts 0, 1, or several devices on that bus. |

The chamber purchasing list names the driver-paired MOSFET as IRFZ44NPBF and
the driver as MCP1407-E/P ([`PROJECT_SEED.md`](../../PROJECT_SEED.md) §3). This
board write-up uses IRFZ44(N) and MCP1407, which is what was built.

## Design flow

Work from 10–12 Dec 2026.

1. **Drawing.** The nets were drawn on a 2.54 mm grid. KiCad was set aside as
   too heavy for this layout, and Fritzing was not used because its official
   download is paid. Board outline 40 × 80 mm, one copper side.
2. **ESP32 footprint.** `tools/make_esp32_template.py` added the DevKit V1
   footprint, rows 25.4 mm apart as drawn, and wrote `esp32_template.svg`
   (committed here as [`figures/esp32_template.svg`](figures/esp32_template.svg)).
   Only the artwork layer, including the added pads, is copper.
   [`figures/esp32_template.png`](figures/esp32_template.png) is the preview.
   The script's own note on that drawing: layer 02b holds 21 added pads;
   layer 03 markers and labels are reference only; red marks the pins in use.
3. **Maximum-copper fill.** `tools/make_copper_fill.py` turns that drawing
   into a fill. Nets are the connected components of the artwork. Each net
   receives the Voronoi cell of its boundary samples, then the cell is shrunk
   by half the isolation gap. Defaults used for v3: gap 0.6 mm, board-edge
   margin 0.5 mm. Holes are subtracted. Python imports are numpy, shapely,
   ezdxf, cairosvg, svgelements, and trimesh (see
   [`tools/requirements.txt`](tools/requirements.txt)).
4. **Iterations** from rings, to no rings, to round holes, to the square-hole
   v3 that was built. Numbers are in the [iteration log](#design-iteration-log).
5. **DXF for SolidWorks.** Converting the SVG to DXF elsewhere produced about
   18.7k entities, which SolidWorks could not use. The script writes a
   simplified DXF directly (R2010, millimetres, Y flipped, origin at the
   bottom-left of the board).
6. **Fabrication** by printing the recessed-copper solid, taping, and sanding.
   Steps and photos are below. The board was built and assembled.
7. **Labels.** `tools/make_labels.py` annotated a separate visualization of
   the same nodes. The track mask in that visualization differs from the
   generated fill; the nodes match.
8. **Bench sketch.** `firmware/heater_board_test/heater_board_test.ino`.
   It has been compiled and has not been run on this hardware. See
   [Bench-test firmware](#bench-test-firmware).

### What the fill script writes

Flags used for this board, and the defaults the script ships with:

| Flag | v3 / default | Effect |
|---|---|---|
| `--input` | `esp32_template.svg` | SVG or PDF artwork. Default copper layer is the one whose label contains "artwork". |
| `--gap` | 0.6 mm | Isolation gap. Each Voronoi cell is shrunk by half of this. |
| `--margin` | 0.5 mm | Copper-free margin at the board edge. |
| `--no-rings` | on for v3 | Pad half-size becomes the hole half-size + 0.02 mm (`r = hole_r + 0.02`), so the drawn annular ring is removed. For a square hole, `hole_r` is half the side. |
| `--square-holes` | on for v3 | Axis-aligned square holes. `--hole-small` and `--hole-big` are the side length. |
| `--hole-small` | 0.9 mm | Header / small-pad holes. |
| `--hole-big` | 1.6 mm | Terminal-pad holes (pads whose drawn outer diameter is above `--big-od`, default 3.0 mm). |
| `--no-holes` | off | Solid pads, no drills. |
| `--substrate` | 1.6 mm | STL substrate thickness. |
| `--copper-h` | 0.3 mm | Height of the raised copper, or of the ribs on the channels solid. |
| `--dxf-tol` | 0.03 mm | Douglas-Peucker tolerance on the DXF outlines. |
| `--pin-labels` | on for v3 | ESP32 pin labels on the colour preview. |
| `--prefix` | `heater_pcb_esp32_v3_fill` | Output filename prefix. |

Other flags: `--src` (same role as `--input` when `--input` is omitted),
`--layer`, `--all-layers`, `--out`, `--board W H` (default 40 80),
`--sample` (boundary step, default 0.05 mm), `--dpi` (default 600), `--no-stl`.

With prefix `heater_pcb_esp32_v3_fill` the script writes:

| File it writes | What it is | Committed as |
|---|---|---|
| `heater_pcb_esp32_v3_fill.svg` / `.png` | Colour preview, one colour per net | [`figures/heater_pcb_esp32_v3_fill.svg`](figures/heater_pcb_esp32_v3_fill.svg), [`.png`](figures/heater_pcb_esp32_v3_fill.png) |
| `heater_pcb_esp32_v3_fill_copper.svg` | Black copper, white gaps and holes | [`cad/heater_pcb_esp32_v3_copper.svg`](cad/heater_pcb_esp32_v3_copper.svg) |
| `heater_pcb_esp32_v3_fill_copper.png` | Raster of that copper SVG | Not kept |
| `heater_pcb_esp32_v3_fill_copper.dxf` | Simplified copper outlines | [`cad/heater_pcb_esp32_v3_copper.dxf`](cad/heater_pcb_esp32_v3_copper.dxf) |
| `heater_pcb_esp32_v3_fill_holes.svg` / `.dxf` | Holes only, plus the board rectangle | [`cad/heater_pcb_esp32_v3_holes.svg`](cad/heater_pcb_esp32_v3_holes.svg), [`.dxf`](cad/heater_pcb_esp32_v3_holes.dxf) |
| `heater_pcb_esp32_v3_fill.stl` | Substrate plus raised copper, holes through | Not kept. The v3 report records it. |
| `heater_pcb_esp32_v3_channels.stl` | Substrate plus raised ribs in the gaps; copper areas recessed; holes through | [`cad/heater_pcb_esp32_v3_recessed_copper.stl`](cad/heater_pcb_esp32_v3_recessed_copper.stl) |
| `heater_pcb_esp32_v3_report.txt` | Nets, gaps, fill fraction, pin list | [`cad/heater_pcb_esp32_v3_report.txt`](cad/heater_pcb_esp32_v3_report.txt) |

The channels filename is the prefix with the substring `fill` replaced by
`channels`. **The prefix has to contain `fill`.** If it does not, the channels
STL is written over the fill STL.

DXF details: release R2010, units millimetres, Y flipped so the file reads the
same way as the SVG, origin at the bottom-left corner of the board. Copper
outlines are on layers `COPPER_N1` … `COPPER_N37`. Both DXF files also contain
a 40 × 80 mm rectangle on layer `BOARD`. Square holes are closed polylines on
layer `HOLES` (the script's log line still says "circles"; that word is fixed
text in the logger).

Square pads made the Voronoi input degenerate: cells overlapped near the GND
pin. The script now calls `voronoi_polygons(..., ordered=True)` and adds a
deterministic jitter of ±2×10⁻⁵ mm to each sample point (`numpy` Generator
seeded with 0).

## Regenerating the layout

From this folder, with the packages in
[`tools/requirements.txt`](tools/requirements.txt):

```bash
pip install -r tools/requirements.txt
```

`cairosvg` needs the Cairo shared library (`libcairo2` on Debian/Ubuntu).
PDF input also needs poppler's `pdftocairo`. The v3 command reads an SVG and
does not call `pdftocairo`.

Command that produces the v3 outputs (run wherever `esp32_template.svg` and
the script are the paths below; `--out` defaults to the directory that
contains the script):

```bash
python make_copper_fill.py \
  --input esp32_template.svg \
  --pin-labels \
  --no-rings \
  --square-holes \
  --hole-small 0.9 \
  --hole-big 1.6 \
  --prefix heater_pcb_esp32_v3_fill
```

Same command with the paths in this folder. Outputs land in the directory
given by `--out`, under the generator names in the table above, not under the
shorter names used in `cad/`:

```bash
python tools/make_copper_fill.py \
  --input figures/esp32_template.svg \
  --pin-labels \
  --no-rings \
  --square-holes \
  --hole-small 0.9 \
  --hole-big 1.6 \
  --prefix heater_pcb_esp32_v3_fill \
  --out /tmp/heater-pcb-v3
```

`make_esp32_template.py` rebuilds the template from the original sketch PDF.
Its default `--src` is `../drawings/sketch2.pdf` relative to the script. That
PDF is not in this repository; [`figures/esp32_template.svg`](figures/esp32_template.svg)
is the template that was generated from it. To run the script:

```bash
python tools/make_esp32_template.py --src path/to/sketch.pdf --out figures
```

It needs `pdftocairo` as well as the packages in `requirements.txt`.

`make_labels.py` has no arguments. As committed, it reads
`/workspace/chamber-cad/pcb/labels/base.png` and writes
`/workspace/chamber-cad/pcb/labels/heater_pcb_labelled.svg`. Those paths are
from the machine that produced the figure. The labelled SVG, PNG, and PDF in
`figures/` are the result of that run; the script itself only writes the SVG.

## CAD files and SolidWorks

v3 only. Earlier DXFs and STLs are not in the repo.

| File | Role |
|---|---|
| [`cad/heater_pcb_esp32_v3_copper.dxf`](cad/heater_pcb_esp32_v3_copper.dxf) | 37 copper polylines, 732 vertices, plus the `BOARD` rectangle (38 closed polylines in the file). |
| [`cad/heater_pcb_esp32_v3_holes.dxf`](cad/heater_pcb_esp32_v3_holes.dxf) | 64 square-hole polylines plus the `BOARD` rectangle (65 closed polylines, no `CIRCLE` entities). |
| [`cad/heater_pcb_esp32_v3_copper.svg`](cad/heater_pcb_esp32_v3_copper.svg) | Copper artwork at 40 × 80 mm. |
| [`cad/heater_pcb_esp32_v3_holes.svg`](cad/heater_pcb_esp32_v3_holes.svg) | Square holes: side 0.9 mm and 1.6 mm. |
| [`cad/heater_pcb_esp32_v3_recessed_copper.stl`](cad/heater_pcb_esp32_v3_recessed_copper.stl) | Recessed-copper solid from `heater_pcb_esp32_v3_recessed_copper_stl.zip` (497484 bytes uncompressed). This is the channels mesh: ribs raised, copper recessed, holes through. |
| [`cad/heater_pcb_esp32_v3_report.txt`](cad/heater_pcb_esp32_v3_report.txt) | Full v3 numeric report, including the per-net pad list and the ESP32 pin-to-net list. |

Figures that the report does not itself draw:

- [`figures/heater_pcb_esp32_v3_detail.png`](figures/heater_pcb_esp32_v3_detail.png) — crop of the v3 copper around the square holes and the isolation gaps.
- [`figures/recessed_preview.png`](figures/recessed_preview.png) — render of the recessed solid.

![v3 copper fill, one colour per net, with ESP32 pin labels](figures/heater_pcb_esp32_v3_fill.png)

![Detail of the v3 copper: square holes and isolation gaps](figures/heater_pcb_esp32_v3_detail.png)

![Recessed-copper solid: ribs stand above the copper areas, holes go through](figures/recessed_preview.png)

### SolidWorks import

Use the simplified DXF above. An SVG converted to DXF produced about 18.7k
entities and was not usable.

1. Import [`cad/heater_pcb_esp32_v3_copper.dxf`](cad/heater_pcb_esp32_v3_copper.dxf)
   and [`cad/heater_pcb_esp32_v3_holes.dxf`](cad/heater_pcb_esp32_v3_holes.dxf).
   Units are millimetres. The origin is the bottom-left of the board.
2. Extrude the `BOARD` rectangle **1.9 mm** (the STL stack is 1.6 mm substrate
   + 0.3 mm rib/copper height; the v3 report bbox is 40.0 × 80.0 × 1.9 mm).
3. Cut the copper outlines **0.3 mm** deep.
4. Cut the holes through the part.
5. Keep the `BOARD` layer out of the copper cut. It is the board outline, not
   a copper region.

The report's gap after polyline simplification is **0.572 mm** (tolerance
0.03 mm), against **0.5963 mm** on the unsimplified fill. The SolidWorks cut
follows the simplified outlines.

## Fabrication

Method used to build this board:

1. FDM-print [`cad/heater_pcb_esp32_v3_recessed_copper.stl`](cad/heater_pcb_esp32_v3_recessed_copper.stl).
   In that solid the copper areas sit lower in Z than the insulation ribs, and
   the holes go through.
2. Printing advice that went with the part: the ribs are the 0.6 mm isolation
   gaps, so they need thin-wall printing at about 0.1 mm layers. Copper tape
   is about 0.06–0.1 mm thick, so a rib height of 0.3 mm is enough. FDM holes
   print undersized; drill or clear them after the tape is on.
3. Lay copper tape over the printed face.
4. Sand until the tape is gone from the higher ribs. Copper remains only in
   the recessed channels, which isolates the nets.
5. Solder the components through the holes.

The board in the photos was printed, taped, sanded, soldered, and assembled.
Layer height and tape thickness in step 2 are the advice given with the
method; they were not re-measured from the photographs.

![Printed board after sanding, angled. Recessed copper and the raised ribs.](photos/01_printed_taped_angle.jpg)

![Same printed and sanded board, from above.](photos/02_printed_taped_top.jpg)

![Solder side after the components were soldered through the holes.](photos/03_soldered_bottom.jpg)

![Assembled board: ESP32 DevKit V1, 5-way terminal, MCP1407 in DIP-8, resistors, and the electrolytic.](photos/04_assembled_top.jpg)

## Labels

[`figures/input.pdf`](figures/input.pdf) is the visualization the labels were
drawn on. Its track mask differs from the generated fill; the nodes are the
same. `tools/make_labels.py` produced the annotated figure:

- [`figures/heater_pcb_labelled.png`](figures/heater_pcb_labelled.png)
- [`figures/heater_pcb_labelled.pdf`](figures/heater_pcb_labelled.pdf)
- [`figures/heater_pcb_labelled.svg`](figures/heater_pcb_labelled.svg)

![Component and connector labels. J1–J4 exist only on this figure.](figures/heater_pcb_labelled.png)

The figure's title line is "Labels added over the supplied visualization."
Connector names J1–J4, the resistor callouts (R1 4.7 kΩ, R2 10 kΩ, R3 10 kΩ,
R4 10 Ω), and "C2 (electrolytic), value not shown" all come from that figure.
IC1 pin roles on the figure are marked as inferred from the traces; the
built-board check that the duplicate MCP1407 pins are joined is in the
[pin map](#pin-map-esp32-devkit-v1).

![Hand-drawn nets plus the ESP32 DevKit V1 footprint. This SVG is the fill script's input.](figures/esp32_template.png)

## Bench-test firmware

[`firmware/heater_board_test/heater_board_test.ino`](firmware/heater_board_test/heater_board_test.ino)

Self-contained ESP32 Arduino sketch: no OneWire library and no
DallasTemperature library. The 1-Wire master is bit-banged in the file (timings
from the DS18B20 datasheet, ROM search from Maxim AN187, CRC-8 polynomial
x⁸ + x⁵ + x⁴ + 1).

What it does:

1. `setup` drives the relay pins inactive before `pinMode`, then runs a relay
   sweep, a DS18B20 search / scratchpad write / read-back / temperature read,
   and PWM Morse.
2. `loop` reads temperatures again and repeats the Morse message. The relay
   sweep does not repeat (`RELAY_TEST_EVERY_N_CYCLES` is 0).

| Item | Sketch value |
|---|---|
| Serial | 115200 baud |
| Relays | GPIO33 spare, GPIO25 inlet fans, GPIO26 outlet fans, GPIO27 24 V heater supply, in that order (relay 1 is GPIO33). The sketch assumes active-low; that polarity is not confirmed. 1000 ms on, 300 ms pause. |
| 1-Wire | GPIO4. Scratchpad test pattern TH = 0x55, TL = 0xAA, config 0x7F (12-bit). Copy to EEPROM is off. |
| PWM | GPIO23, 1 kHz, 8-bit (duty 0…255), LEDC channel 0 on core 2.x. Core 3 and later use `ledcAttach` / `ledcWrite` on the pin. |
| Morse | Text `HAPPY 2027`. Unit 150 ms. Each mark uses a fresh random duty from 25 % to 100 %. PWM is left at 0 afterwards. |
| Loop pause | 3000 ms |
| Test load | 24 V LED strip on its own supply. Grounds common with the board. MCP1407 VDD stays on 12 V. |

### Compile and run status

Compiled with 0 warnings on ESP32 Arduino core **4.0.0** and **2.0.17**.
Core 3.x was not part of that check. The sketch header says it is written for
cores 2.x, 3.x, and 4.x.

**Not yet run on this hardware** (as of this write-up). The serial transcript
below is the text the sketch prints. ROM codes, the temperature numbers, the
pass/fail words that depend on a real sensor, and the Morse duty percentages
are filled in only when a board is attached. They are not a captured log.

A separate bench check on **9 Dec 2026** exercised the Path B stage (driver
and MOSFET, before this PCB write-up) with a 24 V LED strip rated 4.8 W/m.
That check worked, and the MOSFET stayed cool at that low current. The heating
check at about 8 A on the NiChrome wire has not been done.

### Flashing (Arduino IDE)

1. Open `firmware/heater_board_test/heater_board_test.ino` (the folder name
   matches the sketch name).
2. Board: **DOIT ESP32 DEVKIT V1**.
3. If no serial port appears, install the Silicon Labs CP210x VCP driver.
4. If the upload stalls at `Connecting...`, hold the BOOT button.
5. Serial Monitor at 115200 baud.

### Expected serial output

Fixed strings, in order. `<…>` marks fields the sketch fills from the core
version, the bus, or `esp_random()`.

```text
==================================================
 Heater driver board bench test
 Relays GPIO33/25/26/27 | DS18B20 GPIO4 | PWM GPIO23
 ESP32 Arduino core <major>.<minor>.<patch>
==================================================

=== Relay test ===
Relay 1 (GPIO33): ON
Relay 1 (GPIO33): OFF
Relay 2 (GPIO25): ON
Relay 2 (GPIO25): OFF
Relay 3 (GPIO26): ON
Relay 3 (GPIO26): OFF
Relay 4 (GPIO27): ON
Relay 4 (GPIO27): OFF
Relay test done, all relays off.

=== DS18B20 search (GPIO4) ===
Bus idle level: HIGH (pull-up OK)
Presence pulse: detected
  Device 1 ROM <28:xx:xx:xx:xx:xx:xx:crc>  family 0x28 (DS18B20)  CRC OK
1-Wire devices found: <n>, DS18B20 sensors kept: <n>

=== DS18B20 scratchpad write test ===
Sensor 1 write test: TH=0x55 TL=0xAA config=0x7F (12-bit)
  Read back: TH=0x55 TL=0xAA config=0x7F  CRC OK  -> PASS
(Copy Scratchpad to EEPROM skipped: COPY_TO_EEPROM = false)

=== DS18B20 power supply ===
Sensor 1: external power (normal)

=== DS18B20 temperature read ===
Sensor 1 [<ROM>]: <degrees to 4 decimal places> C

=== PWM Morse: "HAPPY 2027" (GPIO23, 1000 Hz, 8-bit) ===
  H  ....   .(<25-100>%) .(<25-100>%) .(<25-100>%) .(<25-100>%)
  ... one line per letter; "(word gap)" between HAPPY and 2027 ...
Morse done, PWM at 0.

----- Cycle 1 -----
=== DS18B20 temperature read ===
...
=== PWM Morse: "HAPPY 2027" (GPIO23, 1000 Hz, 8-bit) ===
...
Morse done, PWM at 0.
```

With no sensor, or with the bus stuck low, the search section prints one of:

```text
Bus idle level: LOW (check pull-up / short / wiring)
Presence pulse: none
No DS18B20 on GPIO4. Sensor tests skipped.
```

A scratchpad CRC failure prints `Read Scratchpad CRC FAIL -> write test FAILED`.
A read-back that does not match 0x55 / 0xAA / 0x7F prints `MISMATCH`. A
temperature of 85.0 °C with raw scratchpad word 0x0550 is annotated
`(85.0 C = power-on default: conversion not done?)`. Parasite-powered devices
print `PARASITE power` instead of `external power (normal)`.

The relay sweep order (GPIO33 spare, then GPIO25 inlet, then GPIO26 outlet,
then GPIO27 heater 24 V) is the sketch order. It is not top-to-bottom on the
header. Top-to-bottom on the labelled header is 3V3, GPIO27, GPIO26, GPIO25,
GPIO33, GND.

## Design-iteration log

Only v3 files are committed. v1 and v2 numbers below are the ones recorded
while those layouts were generated; their files are not in this folder.

| Revision | Geometry | Result recorded at the time |
|---|---|---|
| v1 | Annular rings kept | Sliver gaps of 0.15 mm between copper regions. |
| no-rings | Pad half-size set to the hole half-size + 0.02 mm | Isolation gap at least 0.6 mm. |
| v2 | Round holes, 1.0 mm (small) and 1.3 mm (big) | Minimum gap 0.597 mm. Fill fraction 79.8 %. |
| v3 (built) | Square holes, 0.9 mm on header pads, 1.6 mm on terminal pads | See the v3 report summary below. |

Why the small square hole stayed at 0.9 mm: a 1.0 mm square in the left-hand
pin bundle would have brought the ribs down to about 0.56 mm. Header pins are
0.64 mm, so a 0.9 mm square leaves about 0.13 mm of play on each side.

### v3 report summary

Quoted from [`cad/heater_pcb_esp32_v3_report.txt`](cad/heater_pcb_esp32_v3_report.txt):

- Source `esp32_template.svg`. Board 40.0 × 80.0 mm. Gap 0.6 mm. Margin 0.5 mm.
  Layout 34.02 × 73.07 mm, kept where it was drawn relative to the outline.
- 64 pads (5 big, 59 small), 60 strokes at 1.0 mm width, 1 filled polygon.
- Drawn holes about 0.8 mm. Holes actually cut: small 0.9 mm, big 1.6 mm.
- 37 nets. Each net's copper is a single piece
  (`Connected pieces per net` is 1 for every net).
- 64/64 holes lie fully inside their own copper. Minimum copper between a hole
  and the outer edge of that copper: 0.043 mm.
- Original artwork outside its own filled copper: 0.
- Minimum gap between filled nets: **0.5963 mm** (nets 13 and 14). No pair in
  the original drawing is closer than 0.6 mm.
- Copper area 2542.5 mm² of the 3200 mm² board: **fill fraction 79.5 %**.
- Area of copper narrower than 0.3 mm: 1.988 mm².
- DXF: 37 closed copper polylines, 732 vertices, simplify tolerance 0.03 mm,
  minimum gap after simplification 0.572 mm. The log line says "holes 64
  circles"; the square-hole DXF is 65 closed polylines, as counted above.
- `heater_pcb_esp32_v3_fill.stl`: 10908 faces, bbox 40.0 × 80.0 × 1.9 mm,
  watertight. Not committed.
- `heater_pcb_esp32_v3_channels.stl`: 9948 faces, bbox 40.0 × 80.0 × 1.9 mm,
  watertight. Committed as the recessed-copper STL.

## Known issues and open items

- **About 8 A, not yet tested.** The NiChrome heating check at the operating
  current is still pending. The 9 Dec 2026 Path B check used a 24 V LED strip
  (4.8 W/m) at low current; the MOSFET stayed cool in that condition. There is
  no case-temperature measurement at about 8 A.
- **R1 versus cable length.** 4.7 kΩ to 3V3 is the confirmed pull-up and the
  value fitted. Margin on the cable length actually used was not re-measured
  in the pin-map update.
- **C2 value was not recorded.** The part is an electrolytic from 12 V to GND.
- **J1–J4 are documentation names** on the labelled figure only.
- **Relay polarity is not confirmed.** This folder's bench sketch assumes
  active-low. `board_config.h` drives the same relays active-high, which is
  the level the old fan output used. The confirmed pin map did not choose one.
- **GPIO23 versus GPIO25 is resolved.** Heater PWM is GPIO23. GPIO25 is the
  inlet-fan relay, in this folder and in `board_config.h`.
- **Bench sketch not run on the assembled board.** Compile check: 0 warnings
  on ESP32 Arduino core 4.0.0 and 2.0.17. Core 3.x was not compiled in that
  check.
- **Label figure versus the fill, and versus the assembled driver.** The
  labelled drawing uses a different track mask (same nodes). It also marks
  MCP1407 pin 1 as having no trace. On the assembled board the duplicate VDD,
  GND, and OUT pins are joined.
- **Simplified DXF gap.** 0.572 mm after the 0.03 mm simplify, against
  0.5963 mm on the fill. SolidWorks sees the simplified outlines.
- **FDM holes.** They print undersized. The advice is to drill or clear them
  after taping, then solder through them. The solder-side photo shows the
  joints after that assembly; hole diameters were not measured afterwards.

## Folder map

```text
hardware/heater-driver-pcb/
├── README.md
├── tools/
│   ├── make_copper_fill.py      # artwork → fill, DXF, STL, report
│   ├── make_esp32_template.py   # sketch PDF → esp32_template.svg
│   ├── make_labels.py           # labels over the visualization
│   └── requirements.txt
├── cad/                         # v3 copper and holes (DXF, SVG), recessed STL, report
├── figures/                     # template, colour fill, detail, recessed preview,
│                                # input.pdf, labelled png/pdf/svg
├── photos/                      # printed, soldered, assembled
└── firmware/heater_board_test/
    └── heater_board_test.ino    # compiled; not yet run on this board
```
