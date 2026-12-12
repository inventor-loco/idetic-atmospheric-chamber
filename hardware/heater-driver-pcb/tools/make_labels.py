import base64
S = 2.8346457
H = 223.2 / S
OX, OY = 80.0, 42.0
def C(x, yup):
    return (OX + x, OY + (H - yup))
img = base64.b64encode(open('/workspace/chamber-cad/pcb/labels/base.png','rb').read()).decode()
img_w = (410.4 + 2*S - (302.4 - 2*S)) / S
img_h = (344.5 - (100.8 - 3*S)) / S
W, Hc = 236.0, 190.0
out = []
out.append(f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="{W}mm" height="{Hc}mm" viewBox="0 0 {W} {Hc}">')
out.append('<rect width="100%" height="100%" fill="white"/>')
out.append(f'<image x="{OX-2}" y="{OY-3}" width="{img_w}" height="{img_h}" xlink:href="data:image/png;base64,{img}"/>')
out.append('<style>text{font-family:"DejaVu Sans",sans-serif;fill:#111}.b{font-weight:bold}</style>')
COL = {'sensor':'#0b6e2e','pwr':'#b00020','gate':'#8a4b00','relay':'#1f3fa8','esp':'#333333','comp':'#5a2d82','jump':'#0000b0'}
LH = 3.3

def text(x, y, lines, anchor='start', size=2.6, color='#111', bold=True):
    if isinstance(lines, str): lines = [lines]
    for i, ln in enumerate(lines):
        w = ' class="b"' if (bold and i == 0) else ''
        out.append(f'<text x="{x:.2f}" y="{y + i*LH:.2f}" font-size="{size}" text-anchor="{anchor}"{w} fill="{color}">{ln}</text>')

def poly(points, color):
    pts = ' '.join(f'{x:.2f},{y:.2f}' for x,y in points)
    out.append(f'<polyline points="{pts}" fill="none" stroke="{color}" stroke-width="0.25"/>')
    x,y = points[-1]
    out.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="0.45" fill="{color}"/>')

text(6, 9, 'Heater-driver PCB (40 × 80 mm): component and connector labels', size=4.2)
text(6, 14, 'Labels added over the supplied visualization.', size=2.5, bold=False)

# ---- top connector labels, vertical
top = [
    (5.08, 'J1-1 GND', 'sensor'),
    (10.16, 'J1-2 DATA (GPIO4)', 'sensor'),
    (15.24, 'J1-3 3V3', 'sensor'),
    (20.32, 'J2-1 12 V in', 'pwr'),
    (25.40, 'J2-2 GND (12 V)', 'pwr'),
]
for x, lab, c in top:
    cx, cy = C(x, 71.12)
    poly([(cx, 38.5), (cx, cy - 2.6)], COL[c])
    out.append(f'<text transform="translate({cx+0.9:.2f},37.5) rotate(-90)" font-size="2.6" class="b" fill="{COL[c]}">{lab}</text>')

# ---- right column, stacked top to bottom; leaders run to a vertical bus then to the target
LX = 160.0
BUS = 156.5
def right(target, ylab, lines, c, bus=BUS):
    tx, ty = C(*target)
    n = len(lines)
    ymid = ylab + (n-1)*LH/2 - 0.9
    if bus is None:
        poly([(LX - 1.0, ymid), (tx, ty)], COL[c])
    else:
        poly([(LX - 1.0, ymid), (bus, ymid), (bus, ty), (tx, ty)], COL[c])
    text(LX, ylab, lines, size=2.5, color=COL[c])

right((35.56, 71.12), 49.0, ['J4: gate output', 'to IRFZ44 gate'], 'gate', bus=None)
right((30.48, 65.5), 58.0, ['R3 10 kΩ', 'gate pull-down:', 'gate to GND'], 'comp')
right((24.13, 66.04), 69.5, ['C2 (electrolytic)', '12 V to GND decoupling;', 'value not shown'], 'comp')
right((31.4, 52.0), 81.0, ['R4 10 Ω', 'gate resistor: driver', 'output (top) to gate (bottom)'], 'comp')
right((26.5, 57.15), 92.5, ['IC1: gate driver (DIP-8)', 'pin roles inferred, see below'], 'comp')

bx, by = LX, 101.0
lines = ['IC1 pins (pin 1 = bottom-left, by the notch;', 'roles inferred from the traces):',
         '1 bottom-left: no trace',
         '2: GPIO23 PWM and R2 left pad',
         '3: no trace',
         '4 bottom-right: R2 right pad',
         '5 top-right: GND',
         '6, 7 top-middle: tied together,',
         '    driver output to top of R4',
         '8 top-left: 12 V always on (driver)']
for i, ln in enumerate(lines):
    out.append(f'<text x="{bx:.2f}" y="{by + i*2.9:.2f}" font-size="2.25"{" class="+chr(34)+"b"+chr(34) if i==0 else ""}>{ln}</text>')

# ESP32 right-side pins and R2, lower right; horizontal leaders, no bus
def hright(yu, lines, c, xpad=1.0, x=33.02):
    tx, ty = C(x, yu)
    poly([(LX - 1.0, ty), (tx + xpad, ty)], COL[c])
    text(LX, ty + 0.9 - (LH/2 if len(lines) > 1 else 0), lines, size=2.4, color=COL[c])

right((25.4, 48.26), 132.5, ['R2 10 kΩ', 'GPIO23 / IC1 pin 2 node (left pad)', 'to IC1 pin 4 (right pad)'], 'comp', bus=152.0)
right((33.02, 38.10), 144.5, ['ESP32 GPIO23 (PWM)', 'to R2 left pad and IC1 pin 2'], 'esp', bus=153.5)

right((33.02, 12.70), 153.0, ['ESP32 GPIO4 (D4): DS18B20 data'], 'esp', bus=155.0)
right((33.02, 5.08), 157.5, ['ESP32 GND (right row)'], 'esp', bus=155.0)
right((33.02, 2.54), 162.0, ['ESP32 3V3'], 'esp', bus=155.0)

# ---- left column
RX = 74.0
def left(target, ylab, lines, c):
    tx, ty = C(*target)
    n = len(lines)
    ymid = ylab + (n-1)*LH/2 - 0.9
    poly([(RX + 1.0, ymid), (tx, ty)], COL[c])
    text(RX, ylab, lines, anchor='end', size=2.5, color=COL[c])

left((10.16, 66.04), 43.5, ['R1 4.7 kΩ', 'DS18B20 pull-up to 3V3', '4.7 kΩ, confirmed,', 'DATA (GPIO4)'], 'sensor')
left((8.9, 60.96), 57.3, ['Blue wire: 3V3 jumper', 'ESP32 3V3 to J1-3 (3V3)'], 'jump')

relay = [(55.88, 'J3 pin 1 (top): 3V3'), (53.34, 'J3 pin 2: GPIO27 r4 24V'), (50.80, 'J3 pin 3: GPIO26 r3 outlet'),
         (48.26, 'J3 pin 4: GPIO25 r2 inlet'), (45.72, 'J3 pin 5: GPIO33 r1 spare'), (43.18, 'J3 pin 6 (bottom): GND')]
for yu, lab in relay:
    tx, ty = C(2.54, yu)
    poly([(RX + 1.0, ty), (tx - 1.4, ty)], COL['relay'])
    text(RX, ty + 0.85, lab, anchor='end', size=2.4, color=COL['relay'])

tx, ty = C(7.62, 5.08)
poly([(RX + 1.0, ty + 6.0), (tx - 1.2, ty + 0.6)], COL['esp'])
text(RX, ty + 7.5, ['ESP32 GND (left row),', 'wired to J3 pin 6'], anchor='end', size=2.4, color=COL['esp'])

text(OX + 8.0, C(0, -4.6)[1], 'ESP32 DevKit V1', anchor='middle', size=2.6, color=COL['esp'])

# ---- legend
ly0 = 170.0
out.append(f'<rect x="6" y="{ly0-4.5}" width="224" height="20" fill="#f6f6f6" stroke="#999" stroke-width="0.2"/>')
text(8, ly0, 'Connectors', size=2.8)
text(8, ly0 + 4.2, ['J1 DS18B20 1-Wire bus, 3 pins, left to right:', 'pin 1 GND · pin 2 DATA (GPIO4) · pin 3 3V3'], size=2.3, color=COL['sensor'])
text(86, ly0 + 4.2, ['J2 12 V gate driver, always on:', 'pin 1 (left) 12 V · pin 2 (right) GND'], size=2.3, color=COL['pwr'])
text(136, ly0 + 4.2, ['J4 Gate output, 1 pin:', 'to IRFZ44 gate (MOSFET off-board)'], size=2.3, color=COL['gate'])
text(8, ly0 + 11.0, ['J3 top to bottom: 3V3 · GPIO27 r4 24V heater · GPIO26 r3 outlet · GPIO25 r2 inlet · GPIO33 r1 spare · GND'], size=2.3, color=COL['relay'])
text(8, ly0 + 14.3, ['Resistors: R1 4.7 kΩ pull-up to 3V3 (confirmed) · R2 10 kΩ · R3 10 kΩ · R4 10 Ω'], size=2.3, color=COL['comp'])
out.append('</svg>')
open('/workspace/chamber-cad/pcb/labels/heater_pcb_labelled.svg','w').write('\n'.join(out))
