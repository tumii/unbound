#!/usr/bin/env python3
"""Generates the Rabbit Hole map: a 300 m square play bowl of rolling hills around a central hill,
under which a W-E tunnel runs through a round cavern holding a MERC flag stand, with a 3 m shaft
from the hilltop down into the cavern and two N-S cross tunnels at x = +-25 m. Every tunnel opens
onto the hillside through a sloped trench (a void region on layer 1).

Frame: x east, y north, metres unless a name ends in _MM, origin at the map centre.

Map contract:
- 3 layers, 401 x 401 samples (400 x 400 m, 1 m cells); play bounds the rectangle x, y in
  [-150, 150] m.
- Every sample satisfies L0 <= L1 <= L2; every layer is symmetric under x -> -x and y -> -y
  (within one quantisation step, 2 mm).
- Exactly 7 regions, all void, layer_gap, base_layer 1, each with a style: a circle of radius
  3000 mm at the origin (the shaft) and six axis-aligned rectangles (the trenches) with a vertex on
  every 1 m sample of their side and portal edges.
- Two spawn zones, each covering the full play-bounds width at every y of its strip: team 1 in
  y <= -90000 mm, team 2 in y >= 90000 mm.
- One objective: a team 0 flag_stand at x = y = 0 on layer 0 (the cavern floor, z -9000 mm),
  more than 30 m below layer 2 there.
- Along y = 0 for 12 < |x| < 32 m and along x = +-25 m for 5 < |y| < 13 m the column holds a void
  under a slab at least 1 m thick; at the origin the column above the cavern floor is open.
- Outside the central ellipse (x/62)^2 + (y/36)^2 > 1, layers 0, 1 and 2 coincide; the flat
  apron around the hill lies at z = +1000 mm, halfway between two 2 m height lines.
- 19 structures (2 podium boxes, 4 frustums, 4 arcs, 4 bends, 1 floating wall box, 4 spheres);
  only the 4 spheres carry colour keys.

Layer rule per sample (grid):
| Sample | L0 | L1 | L2 |
|---|---|---|---|
| no tunnel | surface | surface | surface |
| covered tunnel or trench portal line | floor | ceiling | surface |
| trench side line | floor | floor | surface |
| trench interior and mouth line | floor | surface | surface |
| trench mouth corner | floor | surface | surface + 2 mm |

Every layer is then lifted by LIFT_M (1 m), as is every absolute z (structures, flag stand). The
mouth corners' 2 mm keep each trench polygon's corners inside a valid layer gap.

The generator exits 1 without writing when a sample breaks the layer order, a height does not fit
the 16-bit quantisation, or the thinnest covered slab is under 1 m.

Outputs (next to this script): rabbit_hole.json and rabbit_hole_layer0..2.png. Run from anywhere:
python3 maps/rabbit_hole_source/gen_rabbit_hole.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk.
"""
import json
import math
import os
import struct
import sys
import zlib

NAME = "rabbit_hole"
N = 401
CELL_M = 1.0
HALF_M = 200.0
Z_ZERO_MM = -20000
Z_STEP_MM = 2
PLAY_HALF_M = 150.0
TAU = 2.0 * math.pi
# ISSUE 26-11-09-05 Height lines flood a flat surface that lies exactly on a contour level
LIFT_M = 1.0
# ISSUE 26-11-09-06 A layer-gap region with a zero-height span anywhere on its boundary draws nothing
MOUTH_RAISE_M = 0.002


def ss(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def bowl_rho(x, y):
    return (x ** 4 + y ** 4) ** 0.25 / PLAY_HALF_M


def median_m(r):
    return 35.0 * ss((r - 0.4) / 0.6) if r <= 1.0 else 35.0 + 60.0 * (r - 1.0)


def amplitude_m(r):
    return 3.0 + 22.0 * ss((r - 0.3) / 0.7)


def rolling(x, y):
    c = math.cos
    return (0.5 * c(TAU * x / 90.0) * c(TAU * y / 70.0)
            + 0.3 * c(TAU * x / 47.0) * c(TAU * y / 53.0)
            + 0.2 * c(TAU * x / 31.0) * c(TAU * y / 37.0))


def raw_base_m(x, y):
    r = bowl_rho(x, y)
    e = math.hypot(x / 62.0, y / 36.0)
    return ss((e - 1.0) / 0.4) * (median_m(r) + amplitude_m(r) * rolling(x, y))


def seg_dist(x, y, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - (ax + t * dx), y - (ay + t * dy))


HALFPIPE_C = (0.0, -65.0)
WALL_C = (0.0, 65.0)
PADS = [
    (lambda x, y: seg_dist(x, y, -25.0, -65.0, 25.0, -65.0), 16.0, 28.0, HALFPIPE_C),
    (lambda x, y: seg_dist(x, y, -25.0, 65.0, 25.0, 65.0), 16.0, 28.0, WALL_C),
]
PAD_H = [raw_base_m(c[0], c[1]) for (_, _, _, c) in PADS]


def base_m(x, y):
    b = raw_base_m(x, y)
    for (dist, r_in, r_out, _), h in zip(PADS, PAD_H):
        b = lerp(h, b, ss((dist(x, y) - r_in) / (r_out - r_in)))
    return b


def hill_m(x, y):
    r = math.hypot(x / 50.0, y / 25.0)
    return 30.0 * math.cos(0.5 * math.pi * r) ** 2 if r < 1.0 else 0.0


def surface_m(x, y):
    return base_m(x, y) + hill_m(x, y)


def rag_m(x, y):
    c = math.cos
    return 0.25 * c(TAU * x / 3.7) * c(TAU * y / 2.9) + 0.15 * c(TAU * x / 2.3) * c(TAU * y / 4.1)


def main_axis_floor_m(ax):
    return min(0.0, -6.0 + 6.0 * (ax - 12.0) / 38.0)


def main_depth_m(ax):
    if ax <= 32.0:
        return 3.5
    if ax >= 46.0:
        return 0.0
    return 3.5 * (46.0 - ax) / 14.0


def section(axis_floor, depth, rise, u, x, y):
    s = math.sqrt(max(0.0, 1.0 - u * u))
    c = axis_floor + depth
    floor = c - depth * s
    ceil = c + rise * s + rag_m(x, y) * (1.0 - u * u)
    return floor, max(floor, ceil)


def main_void(x, y):
    ax, ay = abs(x), abs(y)
    if ay > 5.0 or ax < 8.0 or ax > 50.0:
        return None
    return section(main_axis_floor_m(ax), main_depth_m(ax), 5.0, ay / 5.0, x, y)


F25 = main_axis_floor_m(25.0)


def cross_depth_m(ay):
    if ay <= 13.0:
        return 2.0
    if ay >= 22.0:
        return 0.0
    return 2.0 * (22.0 - ay) / 9.0


def cross_void(x, y):
    dx, ay = abs(abs(x) - 25.0), abs(y)
    if dx > 3.0 or ay > 25.0:
        return None
    return section(F25 * (1.0 - ay / 25.0), cross_depth_m(ay), 3.0, dx / 3.0, x, y)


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


# (x0, x1, y0, y1, portal axis 'x' or 'y', portal value, side axis, colour)
BROWN = [0.45, 0.30, 0.16, 1.0]
HUES = {"NW": [0.86, 0.16, 0.16, 1.0], "NE": [0.18, 0.38, 0.96, 1.0],
        "SE": [0.86, 0.22, 0.84, 1.0], "SW": [0.10, 0.82, 0.92, 1.0]}
YELLOW = [0.95, 0.85, 0.10, 1.0]
RECTS = [
    (32.0, 50.0, -5.0, 5.0, "x", 32.0, "y", BROWN),
    (-50.0, -32.0, -5.0, 5.0, "x", -32.0, "y", BROWN),
    (22.0, 28.0, 13.0, 25.0, "y", 13.0, "x", HUES["NE"]),
    (-28.0, -22.0, 13.0, 25.0, "y", 13.0, "x", HUES["NW"]),
    (22.0, 28.0, -25.0, -13.0, "y", -13.0, "x", HUES["SE"]),
    (-28.0, -22.0, -25.0, -13.0, "y", -13.0, "x", HUES["SW"]),
]


def rect_of(x, y):
    for r in RECTS:
        if r[0] <= x <= r[1] and r[2] <= y <= r[3]:
            return r
    return None


def on_side(r, x, y):
    return (y in (r[2], r[3])) if r[6] == "y" else (x in (r[0], r[1]))


def on_portal(r, x, y):
    return (x == r[5]) if r[4] == "x" else (y == r[5])


def mouth_value(r):
    """The coordinate (on r's portal axis) of trench r's mouth edge, the edge opposite its portal."""
    lo, hi = (r[0], r[1]) if r[4] == "x" else (r[2], r[3])
    return hi if r[5] == lo else lo


def on_mouth_corner(r, x, y):
    """Whether (x, y) is one of the two corners of trench r's mouth edge."""
    if r[4] == "x":
        return x == mouth_value(r) and y in (r[2], r[3])
    return y == mouth_value(r) and x in (r[0], r[1])


def coord(i):
    return -HALF_M + i * CELL_M


def grid():
    layers = [[[0.0] * N for _ in range(N)] for _ in range(3)]
    stats = {"min_slab_m": float("inf"), "slab_samples": 0, "order_violations": 0}
    for iy in range(N):
        y = coord(iy)
        for ix in range(N):
            x = coord(ix)
            s = surface_m(x, y)
            v = tunnel_void(x, y)
            r = rect_of(x, y)
            if v is None:
                l0 = l1 = l2 = s
            else:
                f, c = v
                if r is not None and on_side(r, x, y):
                    l0, l1, l2 = f, f, s
                elif r is None or on_portal(r, x, y):
                    l0, l1, l2 = f, c, s
                    if c > f + 1e-9:
                        stats["slab_samples"] += 1
                        stats["min_slab_m"] = min(stats["min_slab_m"], s - c)
                else:
                    l0, l1, l2 = f, s, s
            if not (l0 <= l1 + 1e-9 and l1 <= l2 + 1e-9):
                stats["order_violations"] += 1
            if r is not None and on_mouth_corner(r, x, y):
                l2 += MOUTH_RAISE_M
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


def trench_points_mm(r):
    """The trench rectangle r counter-clockwise from (x0, y0): a vertex on every grid sample of its
    two side edges and its portal edge, and only the two corners of its mouth edge."""
    x0, x1, y0, y1 = r[0], r[1], r[2], r[3]
    corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    m = mouth_value(r)
    pts = []
    for (ax, ay), (bx, by) in zip(corners, corners[1:] + corners[:1]):
        mouth = (ax == bx == m) if r[4] == "x" else (ay == by == m)
        # ISSUE 26-08-03-04 polygon edges are not resampled, so each grid sample is a vertex
        n = 1 if mouth else int(round(max(abs(bx - ax), abs(by - ay)) / CELL_M))
        pts += [[mm(ax + (bx - ax) * k / n), mm(ay + (by - ay) * k / n)] for k in range(n)]
    return pts


def regions():
    out = []
    for r in RECTS:
        out.append({"shape": "polygon", "points_mm": trench_points_mm(r),
                    "sign": "void", "extent": "layer_gap", "base_layer": 1,
                    "fill_color": r[7], "grid_color": darker(r[7])})
    out.append({"shape": "circle", "center_mm": [0, 0], "radius_mm": 3000, "sign": "void",
                "extent": "layer_gap", "base_layer": 1, "fill_color": YELLOW, "grid_color": darker(YELLOW)})
    return out


def halfpipe_square(cx, cy, z0):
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


def structures():
    out = halfpipe_square(HALFPIPE_C[0], HALFPIPE_C[1], PAD_H[0] + LIFT_M)
    out.append({"kind": "box", "center_mm": [0, mm(WALL_C[1]), mm(PAD_H[1] + LIFT_M + 27.5)],
                "half_mm": [25000, 250, 2500]})
    d = 220.0 / math.sqrt(2.0)
    for name, sx, sy in (("NE", 1, 1), ("NW", -1, 1), ("SW", -1, -1), ("SE", 1, -1)):
        x, y = sx * d, sy * d
        out.append({"kind": "sphere", "center_mm": [mm(x), mm(y), mm(surface_m(x, y) + LIFT_M + 35.0)],
                    "radius_mm": 8000, "fill_color": HUES[name], "grid_color": darker(HUES[name])})
    return out


LAYER_STYLE = {"fill_color": [0.28, 0.52, 0.20, 0.65], "grid_color": [0.45, 0.95, 0.40, 0.55],
               "height_line_color": [0.50, 0.32, 0.15, 0.50]}


def manifest():
    layers = [dict(LAYER_STYLE, heightmap="{}_layer{}.png".format(NAME, i), z_zero_mm=Z_ZERO_MM,
                   z_step_mm=Z_STEP_MM) for i in range(3)]
    p = mm(PLAY_HALF_M)
    return {
        "name": NAME,
        "skybox": {"equirect": "skybox/rabbit_hole_sky.png", "face_size": 512},
        "cell_size_mm": mm(CELL_M),
        "layers": layers,
        "regions": regions(),
        "structures": structures(),
        "spawn_zones": [
            {"shape": "polygon", "points_mm": [[-p, -p], [p, -p], [p, -90000], [-p, -90000]], "team": 1},
            {"shape": "polygon", "points_mm": [[-p, 90000], [p, 90000], [p, p], [-p, p]], "team": 2},
        ],
        "objectives": [{"kind": "flag_stand", "team": 0, "position_mm": [0, 0, mm(-10.0 + LIFT_M)]}],
        "play_bounds": {"shape": "rectangle", "x_mm": [-p, p], "y_mm": [-p, p],
                        "color": [1.0, 0.88, 0.10, 1.0], "grid_spacing_mm": 5000},
    }


MIN_SLAB_M = 1.0


def build():
    """The outputs as {file name: bytes} (the manifest and the three layer heightmaps) and the
    grid stats (min_slab_m, slab_samples, order_violations, quantise_clamps)."""
    layers, stats = grid()
    clamps = [0]
    outputs = {NAME + ".json": (json.dumps(manifest(), indent=2) + "\n").encode()}
    for i in range(3):
        q = [[quantise(layers[i][iy][ix], clamps) for ix in range(N)] for iy in range(N)]
        outputs["{}_layer{}.png".format(NAME, i)] = png16_bytes(q)
    stats["quantise_clamps"] = clamps[0]
    return outputs, stats


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    outputs, stats = build()
    print("rabbit_hole: min_slab_m={:.3f} slab_samples={} order_violations={} quantise_clamps={}".format(
        stats["min_slab_m"], stats["slab_samples"], stats["order_violations"], stats["quantise_clamps"]))
    if stats["order_violations"] > 0 or stats["quantise_clamps"] > 0 or stats["min_slab_m"] < MIN_SLAB_M:
        print("rabbit_hole: refusing to write: layer order, quantisation or slab guard failed")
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
