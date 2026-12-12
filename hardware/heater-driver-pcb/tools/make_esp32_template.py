#!/usr/bin/env python3
"""
make_esp32_template.py -- Inkscape template: Vicente's hand-drawn layout + the ESP32 DevKit V1
(DOIT, 30-pin) footprint placed where his trace endpoints imply, true mm scale.

Placement (from Vicente, 11 Dec 2026): right column x = 33.97 mm, left column x = 8.57 mm
(25.4 mm row spacing), pin 1 at y = 40.155 mm, pitch 2.54 mm downward, antenna end up.

Writes:
  esp32_template.svg   layers: 01 board outline | 02 original artwork (+ the missing ESP32 pads,
                       on sub-layer "02b added ESP32 pads") | 03 ESP32 pin markers + labels
                       (reference, not copper) | 04 ESP32 body outline (reference) | 05 notes
  esp32_template.png   preview
  esp32_placement.txt  pin table: position, existing net or added pad, fit checks

Only layer 02 (incl. 02b) is read by:  make_copper_fill.py --input esp32_template.svg
Run with /workspace/chamber-cad/.venv/bin/python make_esp32_template.py
"""
import argparse, os, re, subprocess, tempfile, pickle
import numpy as np

ap = argparse.ArgumentParser()
here = os.path.dirname(os.path.abspath(__file__))
ap.add_argument("--src", default=os.path.join(here, "..", "drawings", "sketch2.pdf"))
ap.add_argument("--out", default=here)
a = ap.parse_args()
PT = 25.4 / 72.0

# ------------------------------------------------------------- DevKit V1 geometry
PITCH = 2.54
ROW_SPACING = 25.40          # as implied by his endpoints (x 8.57 / 33.97); 1.0 in variants exist
BODY_W, BODY_L = 28.3, 51.5  # Mokxi docs: "51.5 by 28.3 mm"
PAD_OD, HOLE_D = 2.286, 0.8   # match his pads; 1.0 mm hole recommended
LEFT = ["EN", "VP (36)", "VN (39)", "D34", "D35", "D32", "D33", "D25", "D26", "D27", "D14", "D12", "D13", "GND", "VIN"]
RIGHT = ["D23", "D22", "TX0", "RX0", "D21", "D19", "D18", "D5", "TX2 (17)", "RX2 (16)", "D4", "D2", "D15", "GND", "3V3"]
USED = {"D33", "D25", "D26", "D27", "D23", "D4", "GND", "VIN", "3V3"}

# ------------------------------------------------------------- original artwork (vector)
with tempfile.TemporaryDirectory() as td:
    f = os.path.join(td, "s.svg")
    subprocess.run(["pdftocairo", "-svg", a.src, f], check=True)
    src = open(f).read()
strokes, pads, rects = [], [], []
black_c, white_c = [], []
for attrs in re.findall(r"<path ([^>]*?)/>", src):
    d = re.search(r' d="([^"]*)"', attrs).group(1)
    n = [float(x) for x in re.findall(r"-?\d+\.?\d*(?:e-?\d+)?", d)]
    if d.strip().startswith("M 0 0 L 822"):
        continue
    if "stroke-width" in attrs and 'fill="none"' in attrs:
        w = float(re.search(r'stroke-width="([\d.]+)"', attrs).group(1)) * PT
        strokes.append(((n[0] * PT, n[1] * PT), (n[2] * PT, n[3] * PT), w))
        continue
    xs, ys = n[0::2], n[1::2]
    white = "100%, 100%, 100%" in attrs
    if "C" in d:
        c = ((min(xs) + max(xs)) / 2 * PT, (min(ys) + max(ys)) / 2 * PT)
        r = (max(xs) - min(xs)) / 2 * PT
        (white_c if white else black_c).append((c, r))
    elif not white:
        rects.append([(n[i] * PT, n[i + 1] * PT) for i in range(0, len(n) - 2, 2)])
for c, r in black_c:
    h = [hr for hc, hr in white_c if np.hypot(hc[0] - c[0], hc[1] - c[1]) < 0.05]
    pads.append((c, r, h[0] if h else None))

# artwork bounds incl. stroke width (same as make_copper_fill: union of copper)
xs_, ys_ = [], []
for (x1, y1), (x2, y2), w in strokes:
    xs_ += [x1 - w / 2, x1 + w / 2, x2 - w / 2, x2 + w / 2]; ys_ += [y1 - w / 2, y1 + w / 2, y2 - w / 2, y2 + w / 2]
for c, r, h in pads:
    xs_ += [c[0] - r, c[0] + r]; ys_ += [c[1] - r, c[1] + r]
for rc in rects:
    xs_ += [p[0] for p in rc]; ys_ += [p[1] for p in rc]
ax0, ax1, ay0, ay1 = min(xs_), max(xs_), min(ys_), max(ys_)
AW, AH = ax1 - ax0, ay1 - ay0
BW, BH = 40.0, 80.0
DX = (BW - AW) / 2 - ax0
DY = (BH - AH) / 2 - ay0

# ------------------------------------------------------------- SVG helpers
INK = 'xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" xmlns:sodipodi="http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd"'
def esc(s): return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")

def artwork_svg(dx, dy):
    s = []
    for (x1, y1), (x2, y2), w in strokes:
        s.append(f'<line x1="{x1+dx:.4f}" y1="{y1+dy:.4f}" x2="{x2+dx:.4f}" y2="{y2+dy:.4f}" '
                 f'style="stroke:#000000;stroke-width:{w:.4f};stroke-linecap:round;fill:none"/>')
    for rc in rects:
        s.append('<polygon points="' + " ".join(f"{x+dx:.4f},{y+dy:.4f}" for x, y in rc) + '" style="fill:#000000"/>')
    for c, r, h in pads:
        s.append(f'<circle cx="{c[0]+dx:.4f}" cy="{c[1]+dy:.4f}" r="{r:.4f}" style="fill:#000000"/>')
        if h:
            s.append(f'<circle cx="{c[0]+dx:.4f}" cy="{c[1]+dy:.4f}" r="{h:.4f}" style="fill:#ffffff"/>')
    return "\n".join(s)

def footprint_svg(cx, cy, rot=0, labels=True, opacity=1.0):
    """DevKit V1 footprint centred at (cx, cy). rot=0: antenna (top) up, USB down, top view.
    rot=180: turned around in the plane (USB up)."""
    s = [f'<g opacity="{opacity}">']
    pins = []
    for side, names in (("L", LEFT), ("R", RIGHT)):
        for i, nm in enumerate(names):
            x = -ROW_SPACING / 2 if side == "L" else ROW_SPACING / 2
            y = (i - 7) * PITCH
            if rot == 180:
                x, y = -x, -y
            pins.append((side, i, nm, cx + x, cy + y))
    for side, i, nm, x, y in pins:
        used = nm in USED
        ring = "#d00000" if used else "#1f4fd1"
        s.append(f'<circle id="esp32-{side}{i+1}" cx="{x:.4f}" cy="{y:.4f}" r="{PAD_OD/2:.4f}" '
                 f'style="fill:{"#ffd2d2" if used else "#d6e0ff"};stroke:{ring};stroke-width:{0.35 if used else 0.2}"/>')
        s.append(f'<circle cx="{x:.4f}" cy="{y:.4f}" r="{HOLE_D/2:.4f}" style="fill:#ffffff;stroke:{ring};stroke-width:0.08"/>')
        if labels:
            left_of_centre = x < cx
            tx = x - PAD_OD / 2 - 0.4 if left_of_centre else x + PAD_OD / 2 + 0.4
            anchor = "end" if left_of_centre else "start"
            s.append(f'<text x="{tx:.3f}" y="{y+0.55:.3f}" text-anchor="{anchor}" '
                     f'style="font-family:sans-serif;font-size:1.6px;fill:{ring};font-weight:{"bold" if used else "normal"}">{esc(nm)}</text>')
    s.append("</g>")
    return "\n".join(s), pins

def body_svg(cx, cy, rot=0):
    x0, y0 = cx - BODY_W / 2, cy - BODY_L / 2
    s = [f'<rect x="{x0:.3f}" y="{y0:.3f}" width="{BODY_W}" height="{BODY_L}" rx="1" '
         f'style="fill:none;stroke:#777777;stroke-width:0.2;stroke-dasharray:1.2,0.6"/>']
    # antenna end marker (top when rot=0) and USB end marker
    top_lbl, bot_lbl = ("antenna end", "USB end") if rot == 0 else ("USB end", "antenna end")
    ay = y0 + 3.0 if rot == 0 else y0 + BODY_L - 3.0
    uy = y0 + BODY_L - 1.6 if rot == 0 else y0 + 1.6
    s.append(f'<path d="M {cx-6:.2f} {ay:.2f} l 2 -1.5 l 2 1.5 l 2 -1.5 l 2 1.5 l 2 -1.5 l 2 1.5" style="fill:none;stroke:#999999;stroke-width:0.2"/>')
    s.append(f'<text x="{cx:.2f}" y="{ay + (3.0 if rot==0 else -1.2):.2f}" text-anchor="middle" style="font-family:sans-serif;font-size:1.8px;fill:#777777">{top_lbl}</text>')
    uw = 7.5
    s.append(f'<rect x="{cx-uw/2:.2f}" y="{uy-1.2:.2f}" width="{uw}" height="2.4" style="fill:none;stroke:#999999;stroke-width:0.2"/>')
    s.append(f'<text x="{cx:.2f}" y="{uy + (3.2 if rot==0 else -2.0):.2f}" text-anchor="middle" style="font-family:sans-serif;font-size:1.8px;fill:#777777">{bot_lbl}</text>')
    return "\n".join(s)

def layer(lid, label, content, locked=False):
    return (f'<g inkscape:groupmode="layer" id="{lid}" inkscape:label="{esc(label)}"'
            f'{" inkscape:locked=\"true\"" if locked else ""}>\n{content}\n</g>')

def board_svg(w, h):
    return (f'<rect id="board-outline" x="0" y="0" width="{w}" height="{h}" style="fill:#ffffff;stroke:#000000;stroke-width:0.1"/>\n'
            f'<rect id="board-margin" x="0.5" y="0.5" width="{w-1}" height="{h-1}" style="fill:none;stroke:#bbbbbb;stroke-width:0.08;stroke-dasharray:0.6,0.4"/>')

def svg_doc(w, h, layers):
    return (f'<?xml version="1.0" encoding="UTF-8"?>\n<svg xmlns="http://www.w3.org/2000/svg" {INK} '
            f'width="{w}mm" height="{h}mm" viewBox="0 0 {w} {h}">\n'
            f'<sodipodi:namedview inkscape:document-units="mm" units="mm"/>\n' + "\n".join(layers) + "\n</svg>\n")

def text(x, y, t, size=1.8, fill="#444444", anchor="start", weight="normal"):
    return (f'<text x="{x:.2f}" y="{y:.2f}" text-anchor="{anchor}" style="font-family:sans-serif;font-size:{size}px;'
            f'fill:{fill};font-weight:{weight}">{esc(t)}</text>')

import cairosvg
def write(name, content):
    p = os.path.join(a.out, name)
    open(p, "w").write(content)
    return p


# ------------------------------------------------------------- implied placement
XL, XR = 8.57, 33.97
Y1 = 40.155
cx = (XL + XR) / 2
cy = Y1 + 7 * PITCH
assert abs((XR - XL) - ROW_SPACING) < 0.01

def pin_table():
    rows = []
    for side, x, names in (("L", XL, LEFT), ("R", XR, RIGHT)):
        for i, nm in enumerate(names):
            y = Y1 + i * PITCH
            hit = [(c, r) for c, r, h in pads if abs(c[0] + DX - x) < 0.05 and abs(c[1] + DY - y) < 0.05]
            rows.append(dict(side=side, pin=i + 1, name=nm, x=x, y=y, exists=bool(hit)))
    return rows
pins = pin_table()
missing = [p for p in pins if not p["exists"]]

added = []
for p in missing:
    added.append(f'<circle id="added-{p["side"]}{p["pin"]}" cx="{p["x"]:.4f}" cy="{p["y"]:.4f}" r="{PAD_OD/2:.4f}" style="fill:#000000"/>')
    added.append(f'<circle cx="{p["x"]:.4f}" cy="{p["y"]:.4f}" r="{HOLE_D/2:.4f}" style="fill:#ffffff"/>')

marks = []
for p in pins:
    used = p["name"] in USED
    col = "#d00000" if used else "#1f4fd1"
    marks.append(f'<circle cx="{p["x"]:.4f}" cy="{p["y"]:.4f}" r="{PAD_OD/2 + 0.35:.4f}" '
                 f'style="fill:none;stroke:{col};stroke-width:{0.3 if used else 0.15}"/>')
    lab = f'{p["side"]}{p["pin"]} {p["name"]}'
    if p["side"] == "L":
        marks.append(text(p["x"] - PAD_OD / 2 - 0.7, p["y"] + 0.5, lab, 1.45, col, "end", "bold" if used else "normal"))
    else:
        # right-column labels go inward (left of the pad) so they stay on the 40 mm board
        marks.append(text(p["x"] - PAD_OD / 2 - 0.7, p["y"] + 0.5, lab, 1.45, col, "end", "bold" if used else "normal"))

bx0, by0 = cx - BODY_W / 2, cy - BODY_L / 2
body = [f'<rect x="{bx0:.3f}" y="{by0:.3f}" width="{BODY_W}" height="{BODY_L}" rx="1" '
        f'style="fill:none;stroke:#777777;stroke-width:0.2;stroke-dasharray:1.2,0.6"/>',
        text(cx, by0 + 2.4, "antenna end", 1.6, "#777777", "middle"),
        f'<rect x="{cx-3.75:.2f}" y="{by0+BODY_L-2.6:.2f}" width="7.5" height="2.4" style="fill:none;stroke:#999999;stroke-width:0.2"/>',
        text(cx, by0 + BODY_L - 3.2, "USB end", 1.6, "#777777", "middle")]

notes = "\n".join([
    text(0.5, BH + 2.4, "ESP32 DevKit V1 30-pin, placed at his trace endpoints:", 1.35),
    text(0.5, BH + 4.1, "cols x 8.57 / 33.97 (25.4 mm apart), pin 1 at y 40.16.", 1.35),
    text(0.5, BH + 5.8, "Layer 02b: 21 added pads (black = copper). Layer 03 markers", 1.35),
    text(0.5, BH + 7.5, "and labels are reference only. Red = pins he uses.", 1.35),
    text(0.5, BH + 9.2, "Fill: make_copper_fill.py --input esp32_template.svg", 1.35),
])
art_layer = artwork_svg(DX, DY) + "\n" + \
    f'<g id="layer-added-pads" inkscape:label="02b added ESP32 pads">\n' + "\n".join(added) + "\n</g>"
tmpl = svg_doc(BW, BH + 10.2, [
    layer("layer-board", "01 board outline", board_svg(BW, BH), locked=True),
    layer("layer-artwork", "02 original artwork", art_layer),
    layer("layer-esp32", "03 ESP32 pin markers + labels (reference)", "\n".join(marks)),
    layer("layer-esp32-body", "04 ESP32 body outline (reference)", "\n".join(body)),
    layer("layer-notes", "05 notes (outside board)", notes),
])
write("esp32_template.svg", tmpl)
import cairosvg
cairosvg.svg2png(url=os.path.join(a.out, "esp32_template.svg"), write_to=os.path.join(a.out, "esp32_template.png"),
                 dpi=300, background_color="white")

from shapely.geometry import LineString, Point, Polygon
from shapely.ops import unary_union
from shapely import affinity
geoms = [LineString([p1, p2]).buffer(w / 2, 32) for p1, p2, w in strokes]
geoms += [Point(c).buffer(r, 64) for c, r, h in pads] + [Polygon(rc) for rc in rects]
art = affinity.translate(unary_union(geoms), DX, DY)
rep = []
def log(t=""):
    print(t); rep.append(t)
log(f"ESP32 footprint: left x {XL}, right x {XR} (spacing {XR-XL:.2f}), pin 1 y {Y1}, pitch {PITCH}; centre ({cx:.3f}, {cy:.3f})")
log(f"Existing pads on the footprint: {30-len(missing)}; added pads: {len(missing)}")
for p in pins:
    c = Point(p["x"], p["y"]).buffer(PAD_OD / 2, 64)
    inside = c.bounds[0] >= 0.5 and c.bounds[2] <= BW - 0.5 and c.bounds[1] >= 0.5 and c.bounds[3] <= BH - 0.5
    d = 0.0 if p["exists"] else c.distance(art)
    log(f'  {p["side"]}{p["pin"]:>2} {p["name"]:<9} ({p["x"]:.2f}, {p["y"]:.3f})  {"existing pad" if p["exists"] else "ADDED      "}'
        f'  pad-edge to existing artwork {d:.3f} mm  inside board margin: {inside}')
log(f"Body outline {BODY_W} x {BODY_L} centred: x {bx0:.2f}..{bx0+BODY_W:.2f}, y {by0:.2f}..{by0+BODY_L:.2f}"
    f"  -> {'overhangs board bottom by %.2f mm' % (by0+BODY_L-BH) if by0+BODY_L > BH else 'inside board'}")
open(os.path.join(a.out, "esp32_placement.txt"), "w").write("\n".join(rep) + "\n")
