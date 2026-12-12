#!/usr/bin/env python3
"""
make_copper_fill.py -- "maximum copper" fill of a hand-drawn single-layer PCB layout.

Reads the vector artwork of the layout (PDF exported from Inkscape), finds the nets
(connected components of the copper drawing), centres the layout on a W x H board at
true scale, assigns every point of the board to the nearest net (Voronoi on the net
geometry), shrinks each region by half the isolation gap and writes:

  heater_pcb_fill.svg          preview, one colour per net, true mm scale
  heater_pcb_fill_copper.svg   fabrication: black copper, white gaps/holes
  heater_pcb_fill.png / heater_pcb_fill_copper.png
  heater_pcb_fill.stl          substrate + raised copper (holes through)
  heater_pcb_channels.stl      substrate + raised walls in the gaps (copper = recess)
  heater_pcb_report.txt        nets, gaps, fill fraction

Topology is never changed: nets are exactly the connected components of the drawing.

Usage:  python make_copper_fill.py [--gap 0.6] [--margin 0.5] [--board 40 80] ...
Needs:  shapely>=2, numpy, trimesh, mapbox_earcut, cairosvg, poppler's pdftocairo.
"""
import argparse, itertools, os, re, subprocess, sys, tempfile
import numpy as np
from shapely import affinity
from shapely.geometry import LineString, Point, Polygon, MultiPoint, box
from shapely.ops import unary_union
import shapely

PT = 25.4 / 72.0  # PDF point -> mm

# ----------------------------------------------------------------- arguments
ap = argparse.ArgumentParser()
here = os.path.dirname(os.path.abspath(__file__))
ap.add_argument("--src", default=os.path.join(here, "..", "drawings", "sketch2.pdf"))
ap.add_argument("--input", default=None, help="layout file: PDF (Inkscape export) or SVG (e.g. esp32_template.svg edited in Inkscape)")
ap.add_argument("--layer", default=None, help="SVG: label (substring) or id of the copper layer (default: layer whose label contains 'artwork')")
ap.add_argument("--all-layers", action="store_true", help="SVG: read every layer as copper")
ap.add_argument("--prefix", default="heater_pcb_fill", help="output file name prefix")
ap.add_argument("--pin-labels", action="store_true", help="draw ESP32 DevKit V1 pin labels on the colour preview (footprint implied by the layout)")
ap.add_argument("--out", default=here)
ap.add_argument("--board", nargs=2, type=float, default=[40.0, 80.0], metavar=("W", "H"))
ap.add_argument("--gap", type=float, default=0.6, help="isolation gap between nets (mm)")
ap.add_argument("--margin", type=float, default=0.5, help="copper-free board-edge margin (mm)")
ap.add_argument("--hole-small", type=float, default=None, help="drill dia of small pads (mm); default = as drawn")
ap.add_argument("--dxf-tol", type=float, default=0.03, help="simplify tolerance for DXF outlines (mm)")
ap.add_argument("--square-holes", action="store_true", help="axis-aligned square holes; --hole-small/--hole-big = side length (mm)")
ap.add_argument("--no-rings", action="store_true", help="drop the drawn pad ring: pad shrinks to its hole (+0.02 mm) so only traces/fill carry copper")
ap.add_argument("--no-holes", action="store_true", help="solid pads, no drill holes")
ap.add_argument("--hole-big", type=float, default=None, help="drill dia of big pads (mm); default = as drawn")
ap.add_argument("--big-od", type=float, default=3.0, help="pads with outer dia above this are 'big' (mm)")
ap.add_argument("--sample", type=float, default=0.05, help="boundary sampling step for Voronoi (mm)")
ap.add_argument("--substrate", type=float, default=1.6, help="STL substrate thickness (mm)")
ap.add_argument("--copper-h", type=float, default=0.3, help="STL copper / wall height (mm)")
ap.add_argument("--no-stl", action="store_true")
ap.add_argument("--dpi", type=int, default=600)
a = ap.parse_args()
if a.input:
    a.src = a.input
BW, BH = a.board
os.makedirs(a.out, exist_ok=True)



# ------------------------------------------------ SVG input (Inkscape template / re-export)
SVG_NOTES = []
BOARD_RECT = None   # (x, y, w, h) in mm if a board outline is found in an SVG input

def _is_dark(col):
    if col is None or col.value is None:
        return False
    return (col.red + col.green + col.blue) / 3 < 110

def _is_white(col):
    if col is None or col.value is None:
        return False
    return min(col.red, col.green, col.blue) > 235

def _label(g):
    at = g.values.get("attributes", {})
    lab = at.get("{http://www.inkscape.org/namespaces/inkscape}label") or g.values.get("id") or ""
    return str(lab)

def read_svg_input(path, layer_sel, all_layers):
    """Return (strokes, black_circles, white_circles, black_polys, board_rect) in mm."""
    import svgelements as se
    from svgelements import Shape, Group, Path as SePath
    PX = 96.0 / 25.4
    svg = se.SVG.parse(path)
    root = None
    for e in svg.elements():
        pass
    top = svg  # SVG is a Group

    def subpaths_points(shape, step=0.05):
        p = SePath(shape)
        p.reify()
        subs, cur = [], []
        for seg in p:
            if isinstance(seg, se.Move):
                if cur:
                    subs.append((cur, False))
                cur = [(seg.end.x / PX, seg.end.y / PX)]
            elif isinstance(seg, se.Close):
                if cur:
                    subs.append((cur, True)); cur = []
            elif isinstance(seg, se.Line):
                cur.append((seg.end.x / PX, seg.end.y / PX))
            else:
                L = seg.length(error=1e-3) / PX
                n = max(2, int(L / step) + 1)
                for k in range(1, n + 1):
                    q = seg.point(k / n)
                    cur.append((q.x / PX, q.y / PX))
        if cur:
            subs.append((cur, False))
        return subs

    def classify(shape, out):
        strokes_, bc, wc, bp, rects = out
        tag = shape.values.get("tag", "")
        fill = shape.fill
        stroke = shape.stroke
        has_stroke = stroke is not None and stroke.value is not None and (shape.stroke_width or 0) > 0
        if tag == "text" or isinstance(shape, se.Text):
            return
        # rectangle that is the board outline
        if isinstance(shape, se.Rect) and shape.values.get("id") == "board-outline":
            b = shape.bbox()
            rects.append(tuple(v / PX for v in b))
            return
        if has_stroke and _is_dark(stroke) and not _is_dark(fill):
            w = shape.stroke_width / PX
            for pts, closed in subpaths_points(shape):
                if closed and pts[0] != pts[-1]:
                    pts = pts + [pts[0]]
                if len(pts) >= 2:
                    strokes_.append((LineString(pts), w))
            if _is_dark(fill):
                pass
            if not _is_dark(fill):
                return
        if _is_dark(fill):
            for pts, closed in subpaths_points(shape, 0.02):
                if len(pts) < 3:
                    continue
                xs = [q[0] for q in pts]; ys = [q[1] for q in pts]
                w_, h_ = max(xs) - min(xs), max(ys) - min(ys)
                poly = Polygon(pts)
                # circle? bbox nearly square and area close to pi/4 of bbox
                if abs(w_ - h_) < 0.03 * max(w_, h_) and poly.area > 0.72 * w_ * h_ and poly.area < 0.82 * w_ * h_:
                    bc.append((((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2), (w_ + h_) / 4))
                else:
                    bp.append(poly if poly.is_valid else poly.buffer(0))
        elif _is_white(fill):
            for pts, closed in subpaths_points(shape, 0.02):
                if len(pts) < 3:
                    continue
                xs = [q[0] for q in pts]; ys = [q[1] for q in pts]
                w_, h_ = max(xs) - min(xs), max(ys) - min(ys)
                if abs(w_ - h_) < 0.03 * max(w_, h_):
                    wc.append((((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2), (w_ + h_) / 4))

    def walk(node, out, skip_text=True):
        for ch in node:
            if isinstance(ch, Group):
                walk(ch, out)
            elif isinstance(ch, se.Text):
                continue
            elif isinstance(ch, Shape):
                classify(ch, out)

    out = [[], [], [], [], []]
    def is_layer(g):
        return isinstance(g, Group) and g.values.get("attributes", {}).get(
            "{http://www.inkscape.org/namespaces/inkscape}groupmode") == "layer"
    def find_layers(node, inside_layer=False):
        found = []
        for ch in node:
            if isinstance(ch, Group):
                if is_layer(ch) and not inside_layer:
                    found.append(ch)          # top-most layers (sub-layers stay inside)
                else:
                    found += find_layers(ch, inside_layer)
        return found
    ink_layers = find_layers(top)
    chosen = None
    if ink_layers and not all_layers:
        if layer_sel:
            chosen = [g for g in ink_layers if layer_sel.lower() in _label(g).lower()
                      or layer_sel == g.values.get("id")]
        else:
            chosen = [g for g in ink_layers if "artwork" in _label(g).lower()]
        if not chosen:
            sys.exit("SVG has layers but none matches the artwork layer; use --layer NAME or --all-layers. Layers: "
                     + ", ".join(_label(g) for g in ink_layers))
        SVG_NOTES.append("SVG layers found: " + "; ".join(_label(g) for g in ink_layers))
        SVG_NOTES.append("Copper read from: " + "; ".join(_label(g) for g in chosen))
    # board outline from the board layer (any layer)
    for g in ink_layers:
        tmp = ([], [], [], [], [])
        walk(g, tmp)
        if tmp[4]:
            out[4] += tmp[4]
    if chosen is not None:
        for g in chosen:
            walk(g, out)
        # top-level shapes outside layers
        for ch in top:
            if not isinstance(ch, Group) and isinstance(ch, Shape):
                classify(ch, out)
    else:
        walk(top, out)
        SVG_NOTES.append("SVG without matching Inkscape layers: all shapes read as copper")
    strokes_, bc, wc, bp, rects = out
    board = None
    if rects:
        x0, y0, x1, y1 = rects[0]
        board = (x0, y0, x1 - x0, y1 - y0)
    return strokes_, bc, wc, bp, board

# ------------------------------------------------------- 1. read vector data
IS_SVG = a.src.lower().endswith(".svg")
if IS_SVG:
    strokes, black_circles, white_circles, black_polys, BOARD_RECT = read_svg_input(a.src, a.layer, a.all_layers)
    PT = 1.0  # SVG reader already returns mm
else:
  with tempfile.TemporaryDirectory() as td:
    svgf = os.path.join(td, "src.svg")
    subprocess.run(["pdftocairo", "-svg", a.src, svgf], check=True)
    with open(svgf) as fh:
        svg = fh.read()

  if not IS_SVG:
    strokes, black_circles, white_circles, black_polys = [], [], [], []
  for attrs in re.findall(r"<path ([^>]*?)/>", svg):
      d = re.search(r' d="([^"]*)"', attrs).group(1)
      nums = [float(x) for x in re.findall(r"-?\d+\.?\d*(?:e-?\d+)?", d)]
      if "stroke-width" in attrs and 'fill="none"' in attrs:
          w = float(re.search(r'stroke-width="([\d.]+)"', attrs).group(1)) * PT
          pts = [(nums[i] * PT, nums[i + 1] * PT) for i in range(0, len(nums), 2)]
          strokes.append((LineString(pts), w))
          continue
      if d.strip().startswith("M 0 0 L 822"):  # page background
          continue
      white = "100%, 100%, 100%" in attrs
      xs, ys = nums[0::2], nums[1::2]
      if "C" in d:  # circle drawn with 4 beziers
          c = ((min(xs) + max(xs)) / 2 * PT, (min(ys) + max(ys)) / 2 * PT)
          r = (max(xs) - min(xs)) / 2 * PT
          (white_circles if white else black_circles).append((c, r))
      elif not white:  # filled polygon (the small rectangle)
          black_polys.append(Polygon([(nums[i] * PT, nums[i + 1] * PT) for i in range(0, len(nums) - 2, 2)]))

# pads: black circle + the white hole drawn on top of it
pads = []
for c, r in black_circles:
    hole = [hr for hc, hr in white_circles if np.hypot(hc[0] - c[0], hc[1] - c[1]) < 0.05]
    pads.append(dict(c=c, r=r, hole_r=hole[0] if hole else None, big=2 * r > a.big_od))
for p in pads:
    drawn = p["hole_r"]
    ov = a.hole_big if p["big"] else a.hole_small
    p["hole_r"] = ov / 2 if ov else drawn
    if a.no_holes:
        p["hole_r"] = None
    if a.no_rings and p["hole_r"]:
        p["r"] = p["hole_r"] + 0.02
    p["hole_drawn_d"] = None if drawn is None else 2 * drawn

# ------------------------------------------------------ 2. nets (components)
pad_geoms = [(box(p["c"][0]-p["r"], p["c"][1]-p["r"], p["c"][0]+p["r"], p["c"][1]+p["r"]) if (a.square_holes and a.no_rings and p["hole_r"]) else Point(p["c"]).buffer(p["r"], 64)) for p in pads]
stroke_geoms = [ls.buffer(w / 2, 32) for ls, w in strokes]
other_geoms = list(black_polys)
items = [("pad", i, g) for i, g in enumerate(pad_geoms)] + \
        [("stroke", i, g) for i, g in enumerate(stroke_geoms)] + \
        [("poly", i, g) for i, g in enumerate(other_geoms)]
# union-find on touching (intersecting) items
parent = list(range(len(items)))
def find(x):
    while parent[x] != x:
        parent[x] = parent[parent[x]]; x = parent[x]
    return x
tree = shapely.STRtree([g for _, _, g in items])
for i, (_, _, g) in enumerate(items):
    for j in tree.query(g):
        if j > i and g.intersects(items[j][2]):
            parent[find(i)] = find(j)
comps = {}
for i in range(len(items)):
    comps.setdefault(find(i), []).append(i)
raw_nets = [unary_union([items[i][2] for i in idx]) for idx in comps.values()]
raw_members = list(comps.values())

# ---------------------------------------- 3. centre on the board (true scale)
allg = unary_union(raw_nets)
minx, miny, maxx, maxy = allg.bounds
lw, lh = maxx - minx, maxy - miny
if IS_SVG and BOARD_RECT is not None:
    # keep the drawing where it is relative to the board outline (so hand placement survives)
    bx, by, bw_, bh_ = BOARD_RECT
    dx, dy = -bx, -by
    placement = f"kept as placed relative to board outline at ({bx:.3f}, {by:.3f}), outline {bw_:.2f} x {bh_:.2f} mm"
    if abs(bw_ - BW) > 0.05 or abs(bh_ - BH) > 0.05:
        print(f"note: board outline in SVG is {bw_:.2f} x {bh_:.2f} mm, --board is {BW} x {BH}")
else:
    dx = (BW - lw) / 2 - minx
    dy = (BH - lh) / 2 - miny
    placement = f"centred (offset dx={dx:.3f}, dy={dy:.3f} mm)"
inner = box(a.margin, a.margin, BW - a.margin, BH - a.margin)
fits = inner.contains(allg.__class__(allg).envelope) if False else inner.covers(affinity.translate(allg, dx, dy))
print(f"layout {lw:.2f} x {lh:.2f} mm, board {BW} x {BH} mm, margin {a.margin}: fits={fits}")
if not fits:
    sys.exit("layout does not fit inside board minus margin")
T = lambda g: affinity.translate(g, dx, dy)

# order nets top-to-bottom, then left-to-right by their top-left-most point for stable ids
def key(g):
    b = T(g).bounds
    return (round(b[1], 1), b[0])
order = sorted(range(len(raw_nets)), key=lambda i: key(raw_nets[i]))
nets = [T(raw_nets[i]) for i in order]
members = [raw_members[i] for i in order]
N = len(nets)
for p in pads:
    p["c"] = (p["c"][0] + dx, p["c"][1] + dy)
net_of_pad = {}
for n, idx in enumerate(members):
    for i in idx:
        if items[i][0] == "pad":
            net_of_pad[items[i][1]] = n

# ------------------------------------------------ 4. Voronoi on net geometry
pts, owner = [], []
for n, g in enumerate(nets):
    for poly in shapely.get_parts(g) if hasattr(g, "geoms") else [g]:
        bnd = shapely.segmentize(poly.boundary, a.sample)
        for ls in shapely.get_parts(bnd):
            for x, y in ls.coords:
                pts.append((round(x, 4), round(y, 4))); owner.append(n)
seen, P, O = {}, [], []
for p, o in zip(pts, owner):
    if p not in seen:
        seen[p] = o; P.append(p); O.append(o)
_rng = np.random.default_rng(0)  # tiny jitter: avoids degenerate (cocircular) Voronoi input from axis-aligned squares
mp = shapely.MultiPoint((np.array(P) + _rng.uniform(-2e-5, 2e-5, (len(P), 2))).tolist())
ext = box(-6, -6, BW + 6, BH + 6)
cells = shapely.get_parts(shapely.voronoi_polygons(mp, extend_to=ext, ordered=True))  # cell i <-> point i
cell_by_net = [[] for _ in range(N)]
for i, cell in enumerate(cells):
    cell_by_net[O[i]].append(cell)
EPS = 2e-4  # cells share edges exactly; a tiny buffer makes the union robust, then undo it
regions = [shapely.union_all([cc.buffer(EPS, join_style="mitre") for cc in c]).buffer(-EPS, join_style="mitre").intersection(ext)
           for c in cell_by_net]

# ------------------------------------- 5. shrink by gap/2, clip to board inner
g2 = a.gap / 2
copper = []
for n in range(N):
    shr = regions[n].simplify(0.002).buffer(-g2, quad_segs=16)
    shr = shr.intersection(inner)
    shr = unary_union([shr.simplify(0.003), nets[n]])   # simplify first, then re-add the artwork: it can never shrink
    copper.append(shr)

# holes
holes = []  # (centre, r, net)
for i, p in enumerate(pads):
    if p["hole_r"]:
        holes.append((p["c"], p["hole_r"], net_of_pad[i]))
hole_geoms = [(box(c[0]-r, c[1]-r, c[0]+r, c[1]+r) if a.square_holes else Point(c).buffer(r, 64)) for c, r, _ in holes]
def _hole_svg(c, r, fill=""):
    return (f'<rect x="{c[0]-r:.4f}" y="{c[1]-r:.4f}" width="{2*r:.4f}" height="{2*r:.4f}"{fill}/>' if a.square_holes
            else f'<circle cx="{c[0]:.4f}" cy="{c[1]:.4f}" r="{r:.4f}"{fill}/>')
_contain = [copper[nn].buffer(1e-4).contains(hg) for hg, (_, _, nn) in zip(hole_geoms, holes)]
_clear = min(copper[nn].exterior.distance(hg) if copper[nn].geom_type=="Polygon" else 0 for hg, (_, _, nn) in zip(hole_geoms, holes))

copper_h = []
for n in range(N):
    hs = [hg for hg, (_, _, nn) in zip(hole_geoms, holes) if nn == n]
    copper_h.append(copper[n].difference(unary_union(hs)) if hs else copper[n])

# ------------------------------------------------------------- 6. checks
rep = []
def log(s=""):
    print(s); rep.append(s)

for _n in SVG_NOTES:
    log(_n)
log(f"Source: {os.path.relpath(a.src)}   Board {BW} x {BH} mm   gap {a.gap} mm   margin {a.margin} mm")
log(f"Layout {lw:.2f} x {lh:.2f} mm {placement}, true scale, fits={fits}")
log(f"Pads: {len(pads)} ({sum(p['big'] for p in pads)} big, {sum(not p['big'] for p in pads)} small); "
    f"traces: {len(strokes)} strokes, widths {sorted({round(w,3) for _,w in strokes})} mm; filled polygons: {len(black_polys)}")
d_s = sorted({round(p['hole_drawn_d'],3) for p in pads if not p['big'] and p['hole_drawn_d']})
d_b = sorted({round(p['hole_drawn_d'],3) for p in pads if p['big'] and p['hole_drawn_d']})
log(f"Drawn hole dia: small {d_s} mm, big {d_b} mm; used: small {a.hole_small or 'as drawn'}, big {a.hole_big or 'as drawn'}")
log(f"Nets (connected components of the drawing): {N}")
log(f"Holes {'square' if a.square_holes else 'round'}: {sum(_contain)}/{len(_contain)} fully inside own copper; min copper left between hole and copper outer edge {_clear:.3f} mm")

# containment of originals
worst_out = 0.0
for n in range(N):
    orig = nets[n].difference(unary_union([hg for hg, (_, _, nn) in zip(hole_geoms, holes) if nn == n] or [Point(0, 0).buffer(0)]))
    out = orig.difference(copper_h[n].buffer(1e-4)).area
    worst_out = max(worst_out, out)
log(f"Original artwork outside its own filled copper: worst {worst_out:.6f} mm^2 (should be 0)")
comp_counts = [len(shapely.get_parts(copper[n])) for n in range(N)]
log(f"Connected pieces per net copper region: {comp_counts} (each must be 1)")

# gaps: min distance between copper of different nets, and between original nets
def pair_table(geoms):
    out = []
    for i, j in itertools.combinations(range(len(geoms)), 2):
        out.append((geoms[i].distance(geoms[j]), i, j))
    return sorted(out)
gaps_fill = pair_table(copper_h)
gaps_orig = pair_table(nets)
gaps_orig_d = {(i, j): d for d, i, j in gaps_orig}
min_gap = gaps_fill[0][0] if gaps_fill else float("nan")
log(f"Minimum gap achieved between nets (fill): {min_gap:.4f} mm  (nets {gaps_fill[0][1]+1}/{gaps_fill[0][2]+1})")
far = [d for d, i, j in gaps_fill if gaps_orig_d[(i, j)] >= a.gap]
log(f"Minimum gap over net pairs whose ORIGINAL spacing is >= gap: {min(far):.4f} mm" if far else "")
log(f"Closest original-drawing net pairs (mm): " + ", ".join(f"N{i+1}-N{j+1}: {d:.3f}" for d, i, j in gaps_orig[:6]))
close = [(d, i, j) for d, i, j in gaps_orig if d < a.gap - 1e-6]
if close:
    log(f"!! Original nets closer than the {a.gap} mm gap: " + ", ".join(f"N{i+1}-N{j+1} {d:.3f} mm" for d, i, j in close))
else:
    log(f"No pair of original nets is closer than {a.gap} mm.")
for d, i, j in close:
    from shapely.ops import nearest_points
    p1, p2 = nearest_points(nets[i], nets[j])
    log(f"   N{i+1}/N{j+1} closest at ({p1.x:.2f},{p1.y:.2f}) mm")
# pad-hole vs board edge / hole to hole sanity
tot = unary_union(copper_h)
fill_frac = tot.area / (BW * BH)
log(f"Copper area {tot.area:.1f} mm^2 of board {BW*BH:.0f} mm^2: fill fraction {fill_frac*100:.1f} %")
# min feature width of copper (thin slivers) -- opening test
sliver = tot.difference(tot.buffer(-0.15).buffer(0.15))
log(f"Copper narrower than 0.3 mm (area of slivers): {sliver.area:.3f} mm^2")
log("")
log("Net inventory (coordinates in mm from board top-left, x right, y down):")
for n in range(N):
    ps = [i for i, nn in net_of_pad.items() if nn == n]
    big = [i for i in ps if pads[i]["big"]]
    small = [i for i in ps if not pads[i]["big"]]
    cx = [pads[i]["c"] for i in ps]
    log(f" N{n+1}: {len(ps)} pads ({len(big)} big, {len(small)} small), original area {nets[n].area:.1f} mm^2, "
        f"fill area {copper_h[n].area:.1f} mm^2")
    for i in sorted(ps, key=lambda i: (pads[i]['c'][1], pads[i]['c'][0])):
        log(f"      {'BIG ' if pads[i]['big'] else 'pad '} ({pads[i]['c'][0]:.2f}, {pads[i]['c'][1]:.2f})")
# rectangle
for pg in black_polys:
    c = T(pg).centroid
    nn = [n for n in range(N) if nets[n].intersects(T(pg))]
    log(f" Filled rectangle {pg.bounds[2]-pg.bounds[0]:.2f} x {pg.bounds[3]-pg.bounds[1]:.2f} mm at ({c.x:.2f},{c.y:.2f}) is part of net(s) {[k+1 for k in nn]}")

# ------------------------------------------------------------ 7. SVG output
PAL = ["#e6194b", "#3cb44b", "#4363d8", "#f58231", "#911eb4", "#00a5a5", "#bcbd22", "#a65628",
       "#f032e6", "#7f7f7f", "#000075", "#808000", "#008080", "#9a6324", "#800000", "#469990"]
def poly_d(g):
    d = []
    for poly in shapely.get_parts(g):
        if poly.is_empty or poly.geom_type != "Polygon":
            continue
        for ring in [poly.exterior] + list(poly.interiors):
            c = list(ring.coords)
            d.append("M " + " L ".join(f"{x:.4f} {y:.4f}" for x, y in c[:-1]) + " Z")
    return " ".join(d)

# ESP32 DevKit V1 (DOIT, 30-pin) footprint as implied by Vicente's trace endpoints
ESP_XL, ESP_XR, ESP_Y1, ESP_PITCH = 8.57, 33.97, 40.155, 2.54
ESP_LEFT = ["EN", "VP(36)", "VN(39)", "D34", "D35", "D32", "D33", "D25", "D26", "D27", "D14", "D12", "D13", "GND", "VIN"]
ESP_RIGHT = ["D23", "D22", "TX0", "RX0", "D21", "D19", "D18", "D5", "TX2(17)", "RX2(16)", "D4", "D2", "D15", "GND", "3V3"]
ESP_USED = {"D33", "D25", "D26", "D27", "D23", "D4", "GND", "VIN", "3V3"}

def esp_pins():
    out = []
    for side, x, names in (("L", ESP_XL, ESP_LEFT), ("R", ESP_XR, ESP_RIGHT)):
        for i, nm in enumerate(names):
            out.append((side, i + 1, nm, x, ESP_Y1 + i * ESP_PITCH))
    return out

PADR = 2.286 / 2

def pin_net(x, y):
    p = Point(x, y)
    for n in range(N):
        if copper[n].buffer(1e-6).contains(p) or nets[n].distance(p) < 1.2:
            return n
    return None

GUT_L, GUT_R = 17.0, 19.0   # preview-only label gutters (mm) left and right of the board

def pin_label_svg():
    """Pin labels in gutters beside the board, with leader lines to the pins."""
    s = ['<g id="pin-labels" font-family="sans-serif" font-size="1.7">']
    for side, i, nm, x, y in esp_pins():
        used = nm in ESP_USED
        col = "#ff6b6b" if used else "#d0d8ff"
        n = pin_net(x, y)
        lab = f"{side}{i} {nm}" + (f" = N{n+1}" if n is not None else "") + (" *" if used else "")
        w = "bold" if used else "normal"
        if side == "L":
            s.append(f'<line x1="{-0.6:.2f}" y1="{y:.3f}" x2="{x-1.55:.3f}" y2="{y:.3f}" stroke="{col}" stroke-width="0.12"/>')
            s.append(f'<text x="{-1.0:.2f}" y="{y+0.55:.3f}" text-anchor="end" fill="{col}" font-weight="{w}">{lab}</text>')
        else:
            s.append(f'<line x1="{x+1.55:.3f}" y1="{y:.3f}" x2="{BW+0.6:.2f}" y2="{y:.3f}" stroke="{col}" stroke-width="0.12"/>')
            s.append(f'<text x="{BW+1.0:.2f}" y="{y+0.55:.3f}" text-anchor="start" fill="{col}" font-weight="{w}">{lab}</text>')
        s.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="1.5" fill="none" stroke="{col}" stroke-width="{0.28 if used else 0.12}"/>')
    s.append(f'<text x="{-GUT_L+0.5:.2f}" y="{BH+3.0:.2f}" fill="#ffffff" font-size="1.6">ESP32 DevKit V1 pins; * = used by Vicente (L = left column, R = right column, top view, antenna up)</text>')
    s.append("</g>")
    return "\n".join(s)

def write_svg(path, preview):
    if preview and a.pin_labels:
        s = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{BW+GUT_L+GUT_R}mm" height="{BH+4.5}mm" viewBox="{-GUT_L} 0 {BW+GUT_L+GUT_R} {BH+4.5}">',
             f'<rect x="{-GUT_L}" y="0" width="{BW+GUT_L+GUT_R}" height="{BH+4.5}" fill="#1e3a2a"/>']
    else:
        s = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{BW}mm" height="{BH}mm" viewBox="0 0 {BW} {BH}">']
    if preview:
        s.append(f'<rect x="0" y="0" width="{BW}" height="{BH}" fill="#1e3a2a"/>')
        s.append('<g id="copper">')
        for n in range(N):
            s.append(f'<path id="net{n+1}" d="{poly_d(copper_h[n])}" fill="{PAL[n % len(PAL)]}" fill-rule="evenodd" fill-opacity="0.9"/>')
        s.append("</g>")
        s.append('<g id="holes" fill="#ffffff">' + "".join(_hole_svg(c, r) for c, r, _ in holes) + "</g>")
        s.append(f'<rect x="0" y="0" width="{BW}" height="{BH}" fill="none" stroke="#ffffff" stroke-width="0.15"/>')
        s.append('<g id="labels" font-family="sans-serif" font-size="2.2" fill="#000" text-anchor="middle" stroke="#fff" stroke-width="0.25" paint-order="stroke">')
        for n in range(N):
            rp = copper_h[n].representative_point()
            # put label on the largest polygon, away from holes
            big = max(shapely.get_parts(copper_h[n]), key=lambda q: q.area)
            lp = big.buffer(-0.8).representative_point() if not big.buffer(-0.8).is_empty else rp
            s.append(f'<text x="{lp.x:.2f}" y="{lp.y+0.75:.2f}">N{n+1}</text>')
        s.append("</g>")
        if a.pin_labels:
            s.append(pin_label_svg())
    else:
        s.append(f'<rect x="0" y="0" width="{BW}" height="{BH}" fill="#ffffff"/>')
        s.append(f'<path id="copper" d="{poly_d(unary_union(copper_h))}" fill="#000000" fill-rule="evenodd"/>')
        s.append(f'<rect id="board-outline" x="0" y="0" width="{BW}" height="{BH}" fill="none" stroke="#888888" stroke-width="0.1"/>')
    s.append("</svg>")
    with open(path, "w") as fh:
        fh.write("\n".join(s))

o = lambda f: os.path.join(a.out, f)
write_svg(o(a.prefix + ".svg"), True)
write_svg(o(a.prefix + "_copper.svg"), False)

# ---------------- DXF export (mm, y flipped so it reads the same as the SVG, origin bottom-left of board)
import ezdxf
from shapely.affinity import scale as _scale
def _flip(g):
    return _scale(g, 1, -1, origin=(0, BH / 2))
def _dxf_doc():
    d = ezdxf.new("R2010"); d.units = ezdxf.units.MM
    d.header["$INSUNITS"] = 4
    return d
cdoc = _dxf_doc(); cm = cdoc.modelspace()
nverts = nloops = 0
simp = []
for n in range(N):
    g = _flip(copper[n].simplify(a.dxf_tol, preserve_topology=True))
    simp.append(g)
    for poly in shapely.get_parts(g):
        for ring in [poly.exterior] + list(poly.interiors):
            pts = list(ring.coords)[:-1]
            cm.add_lwpolyline(pts, close=True, dxfattribs={"layer": f"COPPER_N{n+1}"})
            nverts += len(pts); nloops += 1
cm.add_lwpolyline([(0, 0), (BW, 0), (BW, BH), (0, BH)], close=True, dxfattribs={"layer": "BOARD"})
cdoc.saveas(o(a.prefix + "_copper.dxf"))
hdoc = _dxf_doc(); hm = hdoc.modelspace()
for c, r, _ in holes:
    if a.square_holes:
        x, y = c[0], BH - c[1]
        hm.add_lwpolyline([(x-r, y-r), (x+r, y-r), (x+r, y+r), (x-r, y+r)], close=True, dxfattribs={"layer": "HOLES"})
    else:
        hm.add_circle((c[0], BH - c[1]), r, dxfattribs={"layer": "HOLES"})
hm.add_lwpolyline([(0, 0), (BW, 0), (BW, BH), (0, BH)], close=True, dxfattribs={"layer": "BOARD"})
hdoc.saveas(o(a.prefix + "_holes.dxf"))
mg = min(simp[i].distance(simp[j]) for i in range(N) for j in range(i + 1, N) if simp[i].distance(simp[j]) < 1)
log(f"DXF: copper {nloops} closed polylines, {nverts} vertices total (tol {a.dxf_tol} mm), min gap after simplify {mg:.3f} mm; holes {len(holes)} circles")
# holes only, same page/origin as the copper SVG, for a separate CAD operation
with open(o(a.prefix + "_holes.svg"), "w") as fh:
    fh.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{BW}mm" height="{BH}mm" viewBox="0 0 {BW} {BH}">\n')
    fh.write(f'<rect id="board-outline" x="0" y="0" width="{BW}" height="{BH}" fill="none" stroke="#ff0000" stroke-width="0.05"/>\n')
    fh.write('<g id="holes" fill="#000000">' + "".join(_hole_svg(c, r) for c, r, _ in holes) + "</g>\n</svg>\n")
import cairosvg
for f in (a.prefix, a.prefix + "_copper"):
    cairosvg.svg2png(url=o(f + ".svg"), write_to=o(f + ".png"), dpi=a.dpi, background_color="white")

# ------------------------------------------------------------- 8. STL output
if not a.no_stl:
    import trimesh
    def extrude(g, h, z0):
        meshes = []
        for poly in shapely.get_parts(g):
            if poly.geom_type != "Polygon" or poly.is_empty or poly.area < 1e-6:
                continue
            poly = shapely.transform(poly, lambda xy: xy * np.array([1, -1]) + np.array([0, BH]))  # y up
            m = trimesh.creation.extrude_polygon(poly, h)
            m.apply_translation([0, 0, z0])
            meshes.append(m)
        return meshes
    allholes = unary_union(hole_geoms)
    board = box(0, 0, BW, BH)
    sub = board.difference(allholes)
    parts = extrude(sub, a.substrate, 0.0)
    cu = unary_union(copper_h)
    mesh_fill = trimesh.util.concatenate(parts + extrude(cu, a.copper_h, a.substrate))
    mesh_fill.export(o(a.prefix + ".stl"))
    walls = board.difference(unary_union(copper)).difference(allholes)
    mesh_ch = trimesh.util.concatenate(parts + extrude(walls, a.copper_h, a.substrate))
    mesh_ch.export(o(a.prefix.replace("fill", "channels") + ".stl"))
    log("")
    for nm, m in ((a.prefix + ".stl", mesh_fill), (a.prefix.replace("fill", "channels") + ".stl", mesh_ch)):
        log(f"{nm}: {len(m.faces)} faces, bbox {np.round(m.bounds[1]-m.bounds[0],2).tolist()} mm, "
            f"watertight={m.is_watertight}")
if a.pin_labels:
    log("")
    log("ESP32 DevKit V1 pins (footprint implied by the layout: cols x 8.57 / 33.97, pin 1 y 40.155):")
    for side, i, nm, x, y in esp_pins():
        n = pin_net(x, y)
        near = sorted((nets[k].distance(Point(x, y).buffer(PADR, 32)), k) for k in range(N) if k != n)
        log(f"  {side}{i:<2} {nm:<9} ({x:.2f}, {y:.3f})  net N{n+1 if n is not None else '?'}   "
            f"nearest other net N{near[0][1]+1} at {near[0][0]:.3f} mm (pad edge)")
with open(o(a.prefix.replace("_fill", "") + "_report.txt"), "w") as fh:
    fh.write("\n".join(rep) + "\n")
