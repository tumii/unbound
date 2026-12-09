#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the Rabbit Hole map: a 700 m square play field whose 600 m bowl of rolling hills lies around a long, flat
central hill, under which a W-E tunnel runs through a round cavern holding a MERC flag stand, with a
3 m shaft from the hilltop down into the cavern and two N-S cross tunnels at x = +-50 m. Every
tunnel opens onto the hillside through an oval mouth (a void region on layer 1) between banked
terrain. Four skate
squares sit sunk in pits at the hill's corners, a floating wall stands over each of two pads north
and south, and four grapple spheres float inside the bounds.

Frame: x east, y north, metres unless a name ends in _MM, origin at the map centre.

Map contract:
- 3 layers, 901 x 901 samples (900 x 900 m, 1 m cells), 4 mm quantisation steps; play bounds the
  rectangle x, y in [-350, 350] m.
- Every sample satisfies L0 <= L1 <= L2; every layer is symmetric under x -> -x and y -> -y
  (within one quantisation step, 4 mm).
- Rolling terrain: wavelengths 180/140, 94/106 and 62/74 m; median height 52.5 m at the bowl's
  rim (bowl radius normalised by 300 m), rising 90 m per unit of bowl radius beyond it;
  amplitude 4.5 + 33 m.
- Outer rule, with c = max(|x|, |y|): for 300 < c <= 350 m the rolling hills fade out
  (smoothstep over the 50 m) while a 20 m ramp comes in, so the terrain rises toward the bounds;
  beyond the bounds it rises 1 m per metre outward from the height at the nearest bounds point,
  100 m in all to the map edge. The bounds' perimeter samples are the 701 samples at 1 m steps
  along each of the four sides (2804; a corner is counted once per side, stepping along that
  side's normal). At least 90 % of them have a layer 2 that is non-decreasing outward over the
  last 20 m, and no sample beyond the bounds is higher than its outward neighbour along the axis
  of the larger coordinate (the x axis where |x| = |y|).
- Height fade: every layer carries fade_color white (alpha 1) and fade_heights_mm [start, full]
  with start 5 m above the highest lifted layer 2 sample inside the bounds and full 25 m above
  start, so no playable sample is faded.
- Hill + apron ellipse (x/112)^2 + (y/48.5)^2 = 1, with the outer terrain ramping in over
  0.4 of the ellipse parameter outside it; the hill a cos^2 dome of semi-axes 100 m (x) and
  37.5 m (y), 30 m high.
- Along y = 0 for 12 < |x| < 64 m and along x = +-50 m for 5 < |y| < 19.5 m the column holds a
  void under a slab at least 1 m thick; at the origin the column above the cavern floor is open.
- Main tunnel |x| 8..100 m, half-width 5 m, rise 5 m; axis floor -6 m for |x| <= 24 m (level
  with the cavern floor), rising linearly to 0 at 100 m; depth 3.5 m to |x| = 64 m, 0 at 92 m. Cross tunnels at x = +-50 m to |y| = 37.5 m,
  half-width 3 m, rise 3 m, depth 2 m to |y| = 19.5 m, 0 at 33 m. Cavern radius 12 m, shaft
  radius 3 m.
- Junctions: a section's sides pinch at its seam (axis floor + depth). Within JUNCTION_BLEND_M
  (6 m, smoothstep) of a junction, depth and rise trade by delta, so the axis floor and the axis
  ceiling are unchanged while the seam moves: a cross tunnel's seam at |y| <= 5 m meets the main
  seam at that x, and the main tunnel's seam at |x| <= sqrt(12^2 - 5^2) m lies at the cavern rim,
  -6 m (a flat floor). Through the blend the main tunnel's side floor at the cavern band edge,
  (+-11, +-5) and (+-12, +-5) m, lies within 500 mm of the rim floor. No junction opening has a
  vertical slot at its sides: at (+-47, +-5) and (+-53, +-5) m layer 1 - layer 0 is at most 4 mm.
  Every junction stays open: just inside each band, at (+-47.5, +-5), (+-52.5, +-5) and
  (+-12, +-2.5) m, layer 0 lies below layer 1.
- Mouths: with a the distance along a tunnel outward and d across it, a mouth spans the tunnel's
  band |d| <= w (main w = 5 m to a = 100 m, cross w = 3 m to a = 37.5 m). Its inner edge is the
  lip: at each d from -w to w in LIP_STEP_M steps, the outermost a (scanned inward in 0.05 m
  steps) where the surface stands at least T_LIP_M (1 m) above the arch; its outer edge lies
  MOUTH_END_MARGIN_M (1 m) past the band's end. Main mouths brown, cross mouths in their
  quadrant's hue; all mirrored.
- Groove: every non-tunnel sample within 40 m beside a mouth's band (w < |d| <= w + 40 m) and
  with a_lip_edge - 40 m <= a <= a_end + 40 m is lowered to at most
  edge_floor(a) + BANK_SLOPE (|d| - w) + BANK_SLOPE max(0, a_lip_edge - a), with edge_floor(a)
  the band's edge height c0 at a clamped to the band and a_lip_edge the larger lip a of the two
  band edges; BANK_SLOPE is 1, so the banks rise 1:1 from the tunnel's edge to the hill.
- Layers 1 and 2 are a bounded pair that exists only inside ROOF, the octagon (102, +-15),
  (60, +-39) and mirrors around the central hill. Every tunnel sample lies inside ROOF at least 1 m
  from its border; along the border all three layers are equal and flat at the apron's height, so
  the border has no wall.
- Exactly 12 regions: the six mouths (styled void layer_gap polygons on base_layer 1 bounded
  inward by the 1 m slab contour, in the order main +x, main -x, NE, NW, SE, SW), the
  shaft (a styled void layer_gap circle of radius 3000 mm at the origin), the four skate pits (void
  z_span on base_layer 0, z from LIFT_M - 3.3 m to LIFT_M + 10 m), then ROOF last (unstyled solid
  layer_gap polygon on base_layer 1). A pit's outline is the four corner arcs of radius 7.81 m
  about (c +- 3, c +- 3) m, circumscribed with 24 edges per corner (96 vertices), 10 to 14 mm
  outside the square's shell; no pit vertex lies in ROOF or nearer than 2 m to its border.
- Pads: two wall pads at y = +-88 m (segment |x| <= 25 m, flat within 16 m, blended out by 28 m),
  each under a floating wall box of half extents 25 x 0.25 x 2.5 m whose centre is 27.5 m over
  the pad; four skate pads at (+-95, +-41) m, flattened to the apron within 14 m, blended out by
  24 m.
- 62 structures (4 x 14 of the skate squares, 2 walls, 4 spheres); only the spheres carry colour
  keys. Each skate square is halfpipe_square(c, LIFT_M - 3), with c its skate pad centre
  (+-95, +-41) m (SKATE_CS), so its pit is centred on c: its lips and table top lie at the
  apron height LIFT_M. The spheres are at (+-229.5, +-229.5) m, 35 m over the surface, radius 8 m, in
  the quadrant hues; each lies inside the play bounds with its radius.
- 6 terrain paints, all on layers 0 and 1 (see paints()): the four cross tunnels in their
  mouth hues, the W-E tunnel with its mouths and the cavern in brown. Every 1 m terrain cell
  with a corner sample where layer 0 lies below layer 1 lies inside a paint.
- Two spawn zones, each covering the full play-bounds width at every y of its strip: team 1 in
  y <= -210000 mm, team 2 in y >= 210000 mm (the outer 20 % of the bounds).
- One objective: a team 0 flag_stand at x = y = 0 on layer 0 (the cavern floor, z -9000 mm),
  more than 30 m below layer 2 there.
- Outside the central ellipse, layers 0, 1 and 2 coincide; the flat apron around the hill lies at
  z = +1000 mm.

Layer rule per sample (grid), with s the surface and (f, c) the floor and ceiling that
tunnel_void gives:
| Sample | L0 | L1 | L2 |
|---|---|---|---|
| tunnel_void gives (f, c) | f | min(c, s) | s |
| no tunnel, inside ROOF | min(0, s') | min(0, s') | s' |
| no tunnel, outside ROOF | s' | s' | s' |
with s' the surface lowered by the groove (s' = s away from the mouths). Outward of a lip the
ceiling formula can rise above the surface, hence the min; the mouth's void region removes the
slab there in any case. Inside ROOF s >= 0, since ROOF lies inside the ellipse
where the outer terrain is 0; layers 0 and 1 meet there with zero gap and layer 2 is the visible
surface, its normals taken from its own heights.

Every layer is then lifted by LIFT_M (1 m), as is every absolute z (structures, flag stand).

The generator exits 1 without writing when a sample breaks the layer order, a height does not fit
the 16-bit quantisation, the thinnest slab over a tunnel sample outside every mouth polygon is
under 1 m, a lip is not found down to the band's inner end, a sample within 1.5 m of ROOF's
border does not have all three layers at the apron's height (roof_border_faults), a tunnel
sample is not inside ROOF at least 1 m from its border (roof_cover_faults), a skate pit vertex
lies in ROOF or nearer than 2 m to its border (pit guard), layer 1 - layer 0 exceeds 4 mm at a
cross tunnel's side sample on the main band edge (junction guard, junction_slot_m), fewer than
90 % of the bounds' perimeter samples rise outward over the last 20 m (edge guard,
edge_rise_fraction), a sample beyond the bounds is higher than its outward neighbour (outer
guard, outer_decreasing), or a sphere leaves the play bounds (sphere guard). It prints one MOUTH line per mouth (lip a at the axis and at the band edges,
polygon vertices, lip wall range, opening height at the lip axis, thickest slab along the band
edges outward of the lip, groove-lowered samples) and one PIT line per skate pit.

Outputs (next to this script): ubd_rabbit_hole.json and ubd_rabbit_hole_layer0..2.png. Run from anywhere:
python3 maps/ubd_rabbit_hole_source/gen_rabbit_hole.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk.
"""
import json
import math
import os
import struct
import sys
import zlib

NAME = "ubd_rabbit_hole"
N = 901
CELL_M = 1.0
HALF_M = 450.0
Z_ZERO_MM = -20000
Z_STEP_MM = 4
PLAY_HALF_M = 350.0
BOWL_HALF_M = 300.0
EDGE_START_M = 300.0
EDGE_RAMP_M = 20.0
OUTER_SLOPE = 1.0
TAU = 2.0 * math.pi
# ISSUE 26-11-09-05 Height lines flood a flat surface that lies exactly on a contour level
LIFT_M = 1.0


def ss(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def bowl_rho(x, y):
    return (x ** 4 + y ** 4) ** 0.25 / BOWL_HALF_M


def median_m(r):
    return 52.5 * ss((r - 0.4) / 0.6) if r <= 1.0 else 52.5 + 90.0 * (r - 1.0)


def amplitude_m(r):
    return 4.5 + 33.0 * ss((r - 0.3) / 0.7)


def rolling(x, y):
    c = math.cos
    return (0.5 * c(TAU * x / 180.0) * c(TAU * y / 140.0)
            + 0.3 * c(TAU * x / 94.0) * c(TAU * y / 106.0)
            + 0.2 * c(TAU * x / 62.0) * c(TAU * y / 74.0))


def bowl_base_m(x, y):
    """The bowl terrain in metres: zero inside the hill ellipse, ramping to the rolling hills."""
    r = bowl_rho(x, y)
    e = math.hypot(x / 112.0, y / 48.5)
    return ss((e - 1.0) / 0.4) * (median_m(r) + amplitude_m(r) * rolling(x, y))


def raw_base_m(x, y):
    """The outer terrain in metres, with c = max(|x|, |y|): the bowl for c <= EDGE_START_M; up to
    the bounds the rolling hills fade out while an EDGE_RAMP_M ramp comes in (smoothstep over the
    50 m); beyond the bounds the height at the clamped point plus OUTER_SLOPE per metre outward."""
    c = max(abs(x), abs(y))
    if c <= EDGE_START_M:
        return bowl_base_m(x, y)
    if c <= PLAY_HALF_M:
        r = bowl_rho(x, y)
        t = ss((c - EDGE_START_M) / (PLAY_HALF_M - EDGE_START_M))
        return median_m(r) + amplitude_m(r) * (1.0 - t) * rolling(x, y) + EDGE_RAMP_M * t
    cx = max(-PLAY_HALF_M, min(PLAY_HALF_M, x))
    cy = max(-PLAY_HALF_M, min(PLAY_HALF_M, y))
    return raw_base_m(cx, cy) + OUTER_SLOPE * (c - PLAY_HALF_M)


def seg_dist(x, y, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - (ax + t * dx), y - (ay + t * dy))


WALL_CS = [(0.0, -88.0), (0.0, 88.0)]
SKATE_CS = [(95.0, 41.0), (-95.0, 41.0), (-95.0, -41.0), (95.0, -41.0)]
PADS = [(lambda x, y, c=c: seg_dist(x, y, -25.0, c[1], 25.0, c[1]), 16.0, 28.0, c) for c in WALL_CS]
PAD_H = [raw_base_m(c[0], c[1]) for (_, _, _, c) in PADS]
PADS += [(lambda x, y, c=c: math.hypot(x - c[0], y - c[1]), 14.0, 24.0, c) for c in SKATE_CS]
PAD_H += [0.0] * len(SKATE_CS)


def base_m(x, y):
    b = raw_base_m(x, y)
    for (dist, r_in, r_out, _), h in zip(PADS, PAD_H):
        b = lerp(h, b, ss((dist(x, y) - r_in) / (r_out - r_in)))
    return b


def hill_m(x, y):
    r = math.hypot(x / 100.0, y / 37.5)
    return 30.0 * math.cos(0.5 * math.pi * r) ** 2 if r < 1.0 else 0.0


def surface_m(x, y):
    return base_m(x, y) + hill_m(x, y)


def rag_m(x, y):
    c = math.cos
    return 0.25 * c(TAU * x / 3.7) * c(TAU * y / 2.9) + 0.15 * c(TAU * x / 2.3) * c(TAU * y / 4.1)


def main_axis_floor_m(ax):
    return min(0.0, max(-6.0, -6.0 + 6.0 * (ax - 24.0) / 76.0))


def main_depth_m(ax):
    if ax <= 64.0:
        return 3.5
    if ax >= 92.0:
        return 0.0
    return 3.5 * (92.0 - ax) / 28.0


def section(axis_floor, depth, rise, u, x, y):
    s = math.sqrt(max(0.0, 1.0 - u * u))
    c = axis_floor + depth
    floor = c - depth * s
    ceil = c + rise * s + rag_m(x, y) * (1.0 - u * u)
    return floor, max(floor, ceil)


def main_seam_m(ax):
    """The height in metres of the main tunnel's undisplaced seam (where its sides pinch) at |x| = ax."""
    return main_axis_floor_m(ax) + main_depth_m(ax)


JUNCTION_BLEND_M = 6.0
CAVERN_RIM_M = -6.0
AX_RIM = math.sqrt(12.0 ** 2 - 5.0 ** 2)
F25 = main_axis_floor_m(50.0)
CROSS_C0_AT_JUNCTION = F25 * (1.0 - 5.0 / 37.5) + 2.0


def junction_w(t):
    """The junction blend weight: 1 for t <= 0, 0 for t >= 1, smoothstep between."""
    return 1.0 - ss(t)


def main_void(x, y):
    """The main tunnel's (floor, ceiling) at (x, y), or None outside its band. Near the cavern
    (|x| < AX_RIM + JUNCTION_BLEND_M) depth and rise trade by delta so the seam drops to the cavern
    rim at |x| <= AX_RIM while the axis floor and the axis ceiling stay unchanged."""
    ax, ay = abs(x), abs(y)
    if ay > 5.0 or ax < 8.0 or ax > 100.0:
        return None
    delta = (CAVERN_RIM_M - main_seam_m(AX_RIM)) * junction_w((ax - AX_RIM) / JUNCTION_BLEND_M)
    return section(main_axis_floor_m(ax), main_depth_m(ax) + delta, 5.0 - delta, ay / 5.0, x, y)


def cross_depth_m(ay):
    if ay <= 19.5:
        return 2.0
    if ay >= 33.0:
        return 0.0
    return 2.0 * (33.0 - ay) / 13.5


def cross_void(x, y):
    """A cross tunnel's (floor, ceiling) at (x, y), or None outside both bands. Near the main tunnel
    (|y| < 5 + JUNCTION_BLEND_M) depth and rise trade by delta so the side seam meets the main
    seam at |y| <= 5 while the axis floor and the axis ceiling stay unchanged."""
    dx, ay = abs(abs(x) - 50.0), abs(y)
    if dx > 3.0 or ay > 37.5:
        return None
    delta = (main_seam_m(abs(x)) - CROSS_C0_AT_JUNCTION) * junction_w((ay - 5.0) / JUNCTION_BLEND_M)
    return section(F25 * (1.0 - ay / 37.5), cross_depth_m(ay) + delta, 3.0 - delta, dx / 3.0, x, y)


def cavern_void(x, y):
    r = math.hypot(x, y) / 12.0
    if r > 1.0:
        return None
    floor = -10.0 + 4.0 * r * r
    k = max(0.0, 1.0 - r ** 4)
    ceil = -6.0 + 12.0 * k ** 0.25 + rag_m(x, y) * k
    return floor, max(floor, ceil)


def tunnel_void(x, y):
    vs = [v for v in (cavern_void(x, y), main_void(x, y), cross_void(x, y)) if v is not None]
    if not vs:
        return None
    return min(v[0] for v in vs), max(v[1] for v in vs)


BROWN = [0.45, 0.30, 0.16, 1.0]
HUES = {"NW": [0.86, 0.16, 0.16, 1.0], "NE": [0.18, 0.38, 0.96, 1.0],
        "SE": [0.86, 0.22, 0.84, 1.0], "SW": [0.10, 0.82, 0.92, 1.0]}
YELLOW = [0.95, 0.85, 0.10, 1.0]
# Mouth colours: main +x, main -x, NE, NW, SE, SW.
RECTS = [BROWN, BROWN, HUES["NE"], HUES["NW"], HUES["SE"], HUES["SW"]]


T_LIP_M = 1.0
BANK_SLOPE = 1.0
LIP_STEP_M = 0.25
MOUTH_END_MARGIN_M = 1.0
# (axis, sign, centre, half_width, a_end, a_min), in RECTS order: main +x, main -x, NE, NW, SE, SW.
MOUTHS = [("x", 1.0, 0.0, 5.0, 100.0, 8.0), ("x", -1.0, 0.0, 5.0, 100.0, 8.0),
          ("y", 1.0, 50.0, 3.0, 37.5, 5.5), ("y", 1.0, -50.0, 3.0, 37.5, 5.5),
          ("y", -1.0, 50.0, 3.0, 37.5, 5.5), ("y", -1.0, -50.0, 3.0, 37.5, 5.5)]


def world(m, a, d):
    """The world (x, y) of mouth m's local point a along the tunnel outward, d across it."""
    axis, sign, centre, w, a_end, a_min = m
    if axis == "x":
        return sign * a, centre + d
    return centre + d, sign * a


def local(m, x, y):
    """Mouth m's local (a, d) of the world point (x, y); the inverse of world."""
    axis, sign, centre, w, a_end, a_min = m
    if axis == "x":
        return sign * x, y - centre
    return sign * y, x - centre


def lip_ds(m):
    """The across offsets d of mouth m's lip points: -w to w in LIP_STEP_M steps."""
    w = m[3]
    n = int(round(2.0 * w / LIP_STEP_M))
    return [-w + i * LIP_STEP_M for i in range(n + 1)]


def lip_a(m, d):
    """Scanning inward from a_end in 0.05 m steps, the first a at offset d where the surface
    stands at least T_LIP_M above the tunnel's ceiling; exits the generator when none is found
    down to a_min."""
    axis, sign, centre, w, a_end, a_min = m
    a = a_end
    while a >= a_min:
        x, y = world(m, a, d)
        v = tunnel_void(x, y)
        if v is not None and surface_m(x, y) - v[1] >= T_LIP_M:
            return a
        a -= 0.05
    raise SystemExit("lip not found for mouth {} at d={}".format(m, d))


def edge_floor_m(m, a):
    """The height c0 of mouth m's band edge at a, with a clamped to [a_min, a_end]."""
    axis, sign, centre, w, a_end, a_min = m
    a = min(max(a, a_min), a_end)
    if axis == "x":
        return main_axis_floor_m(a) + main_depth_m(a)
    return F25 * (1.0 - a / 37.5) + cross_depth_m(a)


def mouth_polygon_m(m):
    """Mouth m's outline in metres, counter-clockwise: the lip points (lip_a(d), d) for every d
    of lip_ds, then the two outer corners MOUTH_END_MARGIN_M past the band's end."""
    axis, sign, centre, w, a_end, a_min = m
    pts = [world(m, lip_a(m, d), d) for d in lip_ds(m)]
    pts += [world(m, a_end + MOUTH_END_MARGIN_M, w), world(m, a_end + MOUTH_END_MARGIN_M, -w)]
    area = 0.0
    for i in range(len(pts)):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % len(pts)]
        area += x1 * y2 - x2 * y1
    if area < 0.0:
        pts.reverse()
    return pts


def point_in_poly(x, y, pts):
    """True when (x, y) lies inside the polygon pts (even-odd crossing rule)."""
    inside = False
    n = len(pts)
    for i in range(n):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % n]
        if (y1 > y) != (y2 > y):
            if x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
                inside = not inside
    return inside


MOUTH_POLYS = [mouth_polygon_m(m) for m in MOUTHS]
MOUTH_BOXES = [(min(p[0] for p in ps), max(p[0] for p in ps), min(p[1] for p in ps),
                max(p[1] for p in ps)) for ps in MOUTH_POLYS]
LIP_EDGE_A = [max(lip_a(m, m[3]), lip_a(m, -m[3])) for m in MOUTHS]


def in_any_mouth(x, y):
    """True when (x, y) lies inside any mouth polygon."""
    for pts, (x0, x1, y0, y1) in zip(MOUTH_POLYS, MOUTH_BOXES):
        if x0 <= x <= x1 and y0 <= y <= y1 and point_in_poly(x, y, pts):
            return True
    return False


def groove_m(m, a_lip_edge, x, y):
    """The groove ceiling of mouth m at (x, y): edge_floor(a) + BANK_SLOPE (|d| - w)
    + BANK_SLOPE max(0, a_lip_edge - a) for w < |d| <= w + 40 and
    a_lip_edge - 40 <= a <= a_end + 40, otherwise infinity (no lowering)."""
    axis, sign, centre, w, a_end, a_min = m
    a, d = local(m, x, y)
    if abs(d) <= w or abs(d) > w + 40.0 or a < a_lip_edge - 40.0 or a > a_end + 40.0:
        return float("inf")
    return edge_floor_m(m, a) + BANK_SLOPE * (abs(d) - w) + BANK_SLOPE * max(0.0, a_lip_edge - a)


def coord(i):
    return -HALF_M + i * CELL_M


ROOF = [(102.0, -15.0), (102.0, 15.0), (60.0, 39.0), (-60.0, 39.0),
        (-102.0, 15.0), (-102.0, -15.0), (-60.0, -39.0), (60.0, -39.0)]
"""The footprint of the bounded pair of layers 1 and 2, metres, counter-clockwise: an octagon
symmetric under x -> -x and y -> -y. Every tunnel sample lies inside it at least 1 m from its
border, and every sample within 1.5 m of its border has all three layers at the apron's height."""
ROOF_EDGES = list(zip(ROOF, ROOF[1:] + ROOF[:1]))


def roof_border_dist(x, y):
    """The distance in metres from (x, y) to the nearest point of ROOF's border."""
    return min(seg_dist(x, y, a[0], a[1], b[0], b[1]) for a, b in ROOF_EDGES)


def in_roof(x, y):
    """True when (x, y) lies inside ROOF or on its border."""
    return all((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) >= 0.0 for a, b in ROOF_EDGES)


def grid():
    """The three layers as [layer][iy][ix] heights in metres, lifted by LIFT_M, and the stats.
    With s = surface_m(x, y): a tunnel sample (tunnel_void gives (f, c)) is f, min(c, s), s;
    any other sample, with s' = min(s, groove_m over the mouths), is min(0, s'), min(0, s'), s'
    inside ROOF and s', s', s' outside.
    Stats: min_slab_m and slab_samples over the tunnel samples outside every mouth polygon with
    c > f (s - c each); lowered (per mouth, the samples its groove lowers); order_violations (a sample not
    l0 <= l1 <= l2); roof_border_faults (samples within 1.5 m of ROOF's border whose three
    unlifted heights are not all 0.0); roof_cover_faults (tunnel samples not inside ROOF at
    least 1 m from its border)."""
    layers = [[[0.0] * N for _ in range(N)] for _ in range(3)]
    stats = {"min_slab_m": float("inf"), "slab_samples": 0, "order_violations": 0,
             "roof_border_faults": 0, "roof_cover_faults": 0, "lowered": [0] * len(MOUTHS)}
    for iy in range(N):
        y = coord(iy)
        for ix in range(N):
            x = coord(ix)
            s = surface_m(x, y)
            v = tunnel_void(x, y)
            if v is None:
                g = s
                for k, m in enumerate(MOUTHS):
                    gk = groove_m(m, LIP_EDGE_A[k], x, y)
                    if gk < s - 1e-9:
                        stats["lowered"][k] += 1
                    g = min(g, gk)
                l2 = g
                l0 = l1 = min(0.0, g) if in_roof(x, y) else g
            else:
                f, c = v
                l0, l1, l2 = f, min(c, s), s
                if not in_any_mouth(x, y) and c > f + 1e-9:
                    stats["slab_samples"] += 1
                    stats["min_slab_m"] = min(stats["min_slab_m"], s - c)
            d = roof_border_dist(x, y)
            if d <= 1.5 and not (l0 == l1 == l2 == 0.0):
                stats["roof_border_faults"] += 1
            if v is not None and not (in_roof(x, y) and d >= 1.0):
                stats["roof_cover_faults"] += 1
            if not (l0 <= l1 + 1e-9 and l1 <= l2 + 1e-9):
                stats["order_violations"] += 1
            layers[0][iy][ix], layers[1][iy][ix], layers[2][iy][ix] = l0 + LIFT_M, l1 + LIFT_M, l2 + LIFT_M
    return layers, stats


def quantise(z_m, clamps):
    q = int(round((z_m * 1000.0 - Z_ZERO_MM) / Z_STEP_MM))
    if q < 0 or q > 65535:
        clamps[0] += 1
    return min(65535, max(0, q))


def png16_bytes(rows_q):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
    ihdr = struct.pack(">IIBBBBB", N, N, 16, 0, 0, 0, 0)
    raw = b"".join(b"\x00" + b"".join(struct.pack(">H", rows_q[N - 1 - row][ix]) for ix in range(N))
                   for row in range(N))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def mm(v):
    return int(round(v * 1000.0))


def darker(rgba):
    return [round(rgba[0] * 0.8, 3), round(rgba[1] * 0.8, 3), round(rgba[2] * 0.8, 3), 1.0]


def roof():
    """The footprint region of the bounded pair: a polygon with ROOF's corners in millimetres,
    sign solid, extent layer_gap, base_layer 1, without style keys. All three layers meet along
    its whole border, so it has no wall."""
    return {"shape": "polygon", "points_mm": [[mm(x), mm(y)] for x, y in ROOF],
            "sign": "solid", "extent": "layer_gap", "base_layer": 1}


PIT_CORNER_R_M = 7.81
PIT_EDGES_PER_CORNER = 24
PIT_ROOF_CLEAR_M = 2.0


def pit_points_mm(c):
    """The skate pit around c (metres): a rounded square whose corner arcs of radius PIT_CORNER_R_M
    about (c +- 3, c +- 3) are circumscribed with PIT_EDGES_PER_CORNER edges per corner,
    counter-clockwise. The square's shell reaches 7.8 m from those centres, so the outline lies
    between 10 mm and 14 mm outside it: the cut terrain meets the lip with no visible gap down
    into the pit."""
    out = []
    step = 90.0 / PIT_EDGES_PER_CORNER
    rv = PIT_CORNER_R_M / math.cos(math.radians(step / 2.0))
    for k, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
        for j in range(PIT_EDGES_PER_CORNER):
            a = math.radians(90.0 * k + step / 2.0 + step * j)
            out.append([mm(c[0] + 3.0 * sx + rv * math.cos(a)), mm(c[1] + 3.0 * sy + rv * math.sin(a))])
    return out


def pit_report():
    """One PIT line per skate pit: whether any vertex lies in ROOF, and the least distance in metres
    from its vertices to ROOF's border."""
    for c in SKATE_CS:
        pts = [(p[0] / 1000.0, p[1] / 1000.0) for p in pit_points_mm(c)]
        inside = sum(1 for p in pts if in_roof(p[0], p[1]))
        dist = min(roof_border_dist(p[0], p[1]) for p in pts)
        print("PIT c=({},{}) in_roof={} min_roof_dist_m={:.3f}".format(c[0], c[1], inside, dist))


def pit_faults():
    """The number of skate pit vertices that lie in ROOF or nearer than PIT_ROOF_CLEAR_M to its
    border, over all four pits."""
    n = 0
    for c in SKATE_CS:
        for p in pit_points_mm(c):
            x, y = p[0] / 1000.0, p[1] / 1000.0
            if in_roof(x, y) or roof_border_dist(x, y) < PIT_ROOF_CLEAR_M:
                n += 1
    return n


def sphere_faults():
    """The number of sphere structures whose centre plus or minus its radius leaves the play
    bounds in x or y."""
    n = 0
    for s in structures():
        if s["kind"] != "sphere":
            continue
        r = s["radius_mm"]
        if any(abs(v) + r > mm(PLAY_HALF_M) for v in s["center_mm"][:2]):
            n += 1
    return n


def paints():
    """The six terrain paints, in this order: the NE, NW, SE and SW cross tunnels, the W-E tunnel
    with both trenches, the cavern. Each covers the plan-view footprint of its tunnel and every
    1 m terrain cell that has a corner sample with a void between layers 0 and 1 there:
    - a cross tunnel's rectangle |x -+ 50| <= 4 m (its cut of half-width 3 m plus one cell, which
      covers the cells where the cross tunnel's edge meets the main tunnel's and the two voids
      join into one with a gap), from the main tunnel's edge |y| = 5 m to one cell past its
      trench's end, |y| = 38.5 m, in its trench's hue;
    - the rectangle |x| <= 100, |y| <= 5 m in BROWN (the main tunnel's edge samples at |y| = 5 m
      have no gap);
    - the circle of radius 13.5 m about the origin in BROWN: the cavern's 12 m plus a cell's
      diagonal, so every cell touching a cavern sample lies inside it, also where the cavern's
      ceiling meets the main tunnel.
    Every paint is on layers 0 and 1, fill the hue, grid darker(hue)."""
    rects = [((46.0, 5.0), (54.0, 5.0), (54.0, 38.5), (46.0, 38.5), HUES["NE"]),
             ((-54.0, 5.0), (-46.0, 5.0), (-46.0, 38.5), (-54.0, 38.5), HUES["NW"]),
             ((46.0, -38.5), (54.0, -38.5), (54.0, -5.0), (46.0, -5.0), HUES["SE"]),
             ((-54.0, -38.5), (-46.0, -38.5), (-46.0, -5.0), (-54.0, -5.0), HUES["SW"]),
             ((-100.0, -5.0), (100.0, -5.0), (100.0, 5.0), (-100.0, 5.0), BROWN)]
    out = [{"layers": [0, 1], "points_mm": [[mm(x), mm(y)] for x, y in r[:4]],
            "fill_color": r[4], "grid_color": darker(r[4])} for r in rects]
    out.append({"layers": [0, 1], "points_mm": [[13500, 0], [-13500, 0]], "arc_deg": [180, 180],
                "fill_color": BROWN, "grid_color": darker(BROWN)})
    return out


# ISSUE 26-12-08-20 Rabbit Hole: wall-coloured wedges at a tunnel portal's top corners
# ISSUE 26-11-18-04 Rabbit Hole mouths: lip face along the approach, wide end strip, eye in solid
def regions():
    """The six mouth polygons (void layer_gap on base_layer 1, each with its colours), the
    shaft circle, the four skate pits (void z_span polygons on base_layer 0 from LIFT_M - 3.3 m to
    LIFT_M + 10 m), then roof(): twelve regions."""
    out = []
    for k, r in enumerate(RECTS):
        out.append({"shape": "polygon", "points_mm": [[mm(x), mm(y)] for x, y in MOUTH_POLYS[k]],
                    "sign": "void", "extent": "layer_gap", "base_layer": 1,
                    "fill_color": r, "grid_color": darker(r)})
    out.append({"shape": "circle", "center_mm": [0, 0], "radius_mm": 3000, "sign": "void",
                "extent": "layer_gap", "base_layer": 1, "fill_color": YELLOW, "grid_color": darker(YELLOW)})
    for c in SKATE_CS:
        out.append({"shape": "polygon", "points_mm": pit_points_mm(c), "sign": "void", "extent": "z_span", "base_layer": 0,
                    "z_min_mm": mm(LIFT_M - 3.3), "z_max_mm": mm(LIFT_M + 10.0)})
    out.append(roof())
    return out


def halfpipe_square(cx, cy, z0):
    """The 14 primitives of one skate square centred on (cx, cy), metres, its table top and lips at
    z0 + 3 m: 2 boxes (the table, half extents 4.5 x 3 and 3 x 4.5 m, from z0 to z0 + 3 m),
    4 frustums (radius 1.5 m, z0 to z0 + 3 m, rounding the table's corners at (cx +- 3, cy +- 3)),
    4 arcs (180-degree concave half-pipes of radius 3 m, 6 m long, centred 7.5 m out on +-x and
    +-y at lip height) and 4 bends (the 90-degree corner pipes of bend radius 4.5 m about
    (cx +- 3, cy +- 3) joining the arcs). Every primitive lies within 11 m of (cx, cy) on each axis."""
    lip = z0 + 3.0
    sec = {"radius_mm": 3000, "sweep_deg": 180, "sweep_start_deg": -90, "concave": True,
           "thickness_mm": 300, "edge": "rounded"}
    out = [
        {"kind": "box", "center_mm": [mm(cx), mm(cy), mm(z0 + 1.5)], "half_mm": [4500, 3000, 1500]},
        {"kind": "box", "center_mm": [mm(cx), mm(cy), mm(z0 + 1.5)], "half_mm": [3000, 4500, 1500]},
    ]
    for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        out.append({"kind": "frustum", "center_mm": [mm(cx + 3 * sx), mm(cy + 3 * sy), mm(z0 + 1.5)],
                    "bottom_radius_mm": 1500, "top_radius_mm": 1500, "half_height_mm": 1500})
    for (ox, oy, yaw) in ((7.5, 0.0, 0.0), (-7.5, 0.0, 0.0), (0.0, 7.5, -90.0), (0.0, -7.5, -90.0)):
        out.append(dict(sec, kind="arc", center_mm=[mm(cx + ox), mm(cy + oy), mm(lip)], yaw_deg=yaw,
                        length_mm=6000))
    for (sx, sy, yaw) in ((1, 1, 0.0), (-1, 1, 90.0), (-1, -1, 180.0), (1, -1, 270.0)):
        out.append(dict(sec, kind="bend", center_mm=[mm(cx + 3 * sx), mm(cy + 3 * sy), mm(lip)],
                        yaw_deg=yaw, bend_radius_mm=4500, bend_deg=90))
    return out


SPHERE_XY_M = 229.5


# ISSUE 26-11-14-04 the floating walls are plain grey, weak as landmarks
def structures():
    out = []
    for c in SKATE_CS:
        out += halfpipe_square(c[0], c[1], LIFT_M - 3.0)
    for c, h in zip(WALL_CS, PAD_H):
        out.append({"kind": "box", "center_mm": [0, mm(c[1]), mm(h + LIFT_M + 27.5)],
                    "half_mm": [25000, 250, 2500]})
    for name, sx, sy in (("NE", 1, 1), ("NW", -1, 1), ("SW", -1, -1), ("SE", 1, -1)):
        x, y = sx * SPHERE_XY_M, sy * SPHERE_XY_M
        out.append({"kind": "sphere", "center_mm": [mm(x), mm(y), mm(surface_m(x, y) + LIFT_M + 35.0)],
                    "radius_mm": 8000, "fill_color": HUES[name], "grid_color": darker(HUES[name])})
    return out


LAYER_STYLE = {"fill_color": [0.28, 0.52, 0.20, 0.65], "grid_color": [0.45, 0.95, 0.40, 0.55],
               "height_line_color": [0.50, 0.32, 0.15, 0.50]}


FADE_COLOR = [1.0, 1.0, 1.0, 1.0]
FADE_MARGIN_M = 5.0
FADE_SPAN_M = 25.0


def max_play_m(layers):
    """The highest lifted layer 2 sample with max(|x|, |y|) <= PLAY_HALF_M, metres."""
    lo, hi = idx(-PLAY_HALF_M), idx(PLAY_HALF_M)
    return max(max(row[lo:hi + 1]) for row in layers[2][lo:hi + 1])


def fade_mm(max_play):
    """The [start, full] fade heights in mm: FADE_MARGIN_M and FADE_MARGIN_M + FADE_SPAN_M above
    max_play (metres)."""
    return [mm(max_play + FADE_MARGIN_M), mm(max_play + FADE_MARGIN_M + FADE_SPAN_M)]


def manifest(max_play):
    """The manifest for the highest playable lifted ground max_play (metres). Layer 1 carries
    "bounded": true; the three layers share LAYER_STYLE and the white fade from fade_mm(max_play)."""
    layers = [dict(LAYER_STYLE, heightmap="{}_layer{}.png".format(NAME, i), z_zero_mm=Z_ZERO_MM,
                   z_step_mm=Z_STEP_MM, fade_color=FADE_COLOR, fade_heights_mm=fade_mm(max_play))
              for i in range(3)]
    layers[1]["bounded"] = True
    p = mm(PLAY_HALF_M)
    spawn = mm(0.6 * PLAY_HALF_M)
    return {
        "name": NAME,
        "skybox": {"equirect": "skybox/ubd_rabbit_hole_sky.png", "face_size": 512, "stars": False,
                   "sun": {"azimuth_deg": 20, "elevation_deg": 50,
                           "intensity": 1.35, "ambient": 0.8}},
        "cell_size_mm": mm(CELL_M),
        "layers": layers,
        "spawn_layer": 0,
        "overview_layer": 2,
        "regions": regions(),
        "structures": structures(),
        "terrain_paints": paints(),
        "spawn_zones": [
            {"shape": "polygon", "points_mm": [[-p, -p], [p, -p], [p, -spawn], [-p, -spawn]], "team": 1},
            {"shape": "polygon", "points_mm": [[-p, spawn], [p, spawn], [p, p], [-p, p]], "team": 2},
        ],
        "objectives": [{"kind": "flag_stand", "team": 0, "position_mm": [0, 0, mm(-10.0 + LIFT_M)]}],
        "play_bounds": {"shape": "rectangle", "x_mm": [-p, p], "y_mm": [-p, p],
                        "color": [1.0, 0.88, 0.10, 1.0], "grid_spacing_mm": 5000},
        "modes": ["one_flag"],
    }


MIN_SLAB_M = 1.0
JUNCTION_SLOT_MAX_M = 0.004
EDGE_RISE_MIN = 0.90
EDGE_RISE_LEN = 20


def idx(v):
    """The grid index of coordinate v in metres."""
    return int(round((v + HALF_M) / CELL_M))


def edge_stats(layers):
    """(edge_rise_fraction, outer_decreasing) from the lifted layer 2. edge_rise_fraction: the
    share of the bounds' perimeter samples (each of the four sides at 1 m steps, corners counted
    once per side) whose layer 2 is non-decreasing outward over the last EDGE_RISE_LEN m along the
    side's normal. outer_decreasing: the samples with PLAY_HALF_M < max(|x|, |y|) < HALF_M whose
    outward neighbour along the axis of the larger coordinate (x on a tie) is lower."""
    l2 = layers[2]
    p = int(PLAY_HALF_M)
    rising = total = 0
    for k in range(-p, p + 1):
        for (sx, sy, horizontal) in ((1, 0, True), (-1, 0, True), (0, 1, False), (0, -1, False)):
            def h(c):
                return l2[idx(k)][idx(sx * c)] if horizontal else l2[idx(sy * c)][idx(k)]
            total += 1
            if all(h(c + 1) >= h(c) for c in range(p - EDGE_RISE_LEN, p)):
                rising += 1
    decreasing = 0
    for iy in range(N):
        y = coord(iy)
        for ix in range(N):
            x = coord(ix)
            c = max(abs(x), abs(y))
            if not (PLAY_HALF_M < c < HALF_M):
                continue
            if abs(x) >= abs(y):
                nx, ny = ix + (1 if x > 0 else -1), iy
            else:
                nx, ny = ix, iy + (1 if y > 0 else -1)
            if l2[ny][nx] < l2[iy][ix]:
                decreasing += 1
    return rising / total, decreasing


JUNCTION_SAMPLES = [(sx * ax, sy * 5.0) for ax in (47.0, 53.0) for sx in (1, -1) for sy in (1, -1)]


def junction_slot_m(layers):
    """The largest lifted layer 1 - layer 0 at the cross tunnels' side samples on the main band edge."""
    def at(layer, x, y):
        return layers[layer][idx(y)][idx(x)]
    return max(at(1, x, y) - at(0, x, y) for x, y in JUNCTION_SAMPLES)


def build():
    """The outputs as {file name: bytes} (the manifest and the three layer heightmaps) and the
    grid stats (min_slab_m, slab_samples, order_violations, quantise_clamps, roof_border_faults,
    roof_cover_faults, lowered, max_play_m, and _layers holding the lifted layers)."""
    layers, stats = grid()
    stats["_layers"] = layers
    stats["max_play_m"] = max_play_m(layers)
    clamps = [0]
    outputs = {NAME + ".json": (json.dumps(manifest(stats["max_play_m"]), indent=2) + "\n").encode()}
    for i in range(3):
        q = [[quantise(layers[i][iy][ix], clamps) for ix in range(N)] for iy in range(N)]
        outputs["{}_layer{}.png".format(NAME, i)] = png16_bytes(q)
    stats["quantise_clamps"] = clamps[0]
    return outputs, stats


def mouth_report(stats):
    """One MOUTH line per mouth, from the lifted layers in stats["_layers"]."""
    for k, m in enumerate(MOUTHS):
        walls = []
        for d in lip_ds(m):
            a = lip_a(m, d)
            x, y = world(m, a, d)
            walls.append(surface_m(x, y) - tunnel_void(x, y)[1])
        a0 = lip_a(m, 0.0)
        x, y = world(m, a0, 0.0)
        f, c = tunnel_void(x, y)
        edge_wall = 0.0
        layers = stats["_layers"]
        for iy in range(N):
            for ix in range(N):
                a, d = local(m, coord(ix), coord(iy))
                if abs(abs(d) - m[3]) < 1e-9 and LIP_EDGE_A[k] < a <= m[4]:
                    edge_wall = max(edge_wall, layers[2][iy][ix] - layers[1][iy][ix])
        print("MOUTH k={} a_lip_axis={:.2f} a_lip_edge={:.2f} points={} lip_wall_min={:.3f} "
              "lip_wall_max={:.3f} opening_h_axis={:.3f} band_edge_slab_outward_max={:.3f} lowered={}".format(
                  k, a0, LIP_EDGE_A[k], len(MOUTH_POLYS[k]), min(walls), max(walls), c - f,
                  edge_wall, stats["lowered"][k]))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    outputs, stats = build()
    mouth_report(stats)
    pit_report()
    print("rabbit_hole: min_slab_m={:.3f} slab_samples={} order_violations={} quantise_clamps={} roof_border_faults={} roof_cover_faults={}".format(
        stats["min_slab_m"], stats["slab_samples"], stats["order_violations"], stats["quantise_clamps"],
        stats["roof_border_faults"], stats["roof_cover_faults"]))
    if (stats["order_violations"] > 0 or stats["quantise_clamps"] > 0 or stats["roof_border_faults"] > 0
            or stats["roof_cover_faults"] > 0 or stats["min_slab_m"] < MIN_SLAB_M):
        print("rabbit_hole: refusing to write: layer order, quantisation, slab or footprint guard failed")
        return 1
    slot = junction_slot_m(stats["_layers"])
    rise, outer_dec = edge_stats(stats["_layers"])
    print("rabbit_hole: edge_rise_fraction={:.3f} outer_decreasing={} junction_slot_m={:.3f} max_play_m={:.3f} "
          "fade_mm=[{},{}]".format(rise, outer_dec, slot, stats["max_play_m"], *fade_mm(stats["max_play_m"])))
    if rise < EDGE_RISE_MIN:
        print("rabbit_hole: refusing to write: edge guard failed (the terrain does not rise toward the bounds)")
        return 1
    if outer_dec > 0:
        print("rabbit_hole: refusing to write: outer guard failed (the terrain beyond the bounds falls outward)")
        return 1
    if slot > JUNCTION_SLOT_MAX_M:
        print("rabbit_hole: refusing to write: junction guard failed (a slot at a cross tunnel's side on the main band edge)")
        return 1
    pits, spheres = pit_faults(), sphere_faults()
    print("rabbit_hole: pit_faults={} sphere_faults={}".format(pits, spheres))
    if pits > 0:
        print("rabbit_hole: refusing to write: pit guard failed (a skate pit vertex in ROOF or nearer than 2 m to its border)")
        return 1
    if spheres > 0:
        print("rabbit_hole: refusing to write: sphere guard failed (a sphere leaves the play bounds)")
        return 1
    if "--check" in sys.argv[1:]:
        for name, data in outputs.items():
            path = os.path.join(here, name)
            if not os.path.exists(path) or open(path, "rb").read() != data:
                print(name + " differs")
                return 1
        return 0
    for name, data in outputs.items():
        with open(os.path.join(here, name), "wb") as f:
            f.write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
