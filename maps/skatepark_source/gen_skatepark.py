#!/usr/bin/env python3
"""Generates the "skatepark" CTF map: a two-floor neon skatepark, 800 m (x, west-east) by
1000 m (y, south-north), team 1 south.

Layer doctrine (bottom-up): layer 0 = lower floor (flat at 20 m with four shallow dips);
layer 1 = cave ceiling (the slab underside, a ragged 44-56 m); layer 2 = upper floor (flowing
hills, a 400 m central mountain ridge along x and four 300 m corner hills). Layers 1 and 2 bound
one slab. Heights are total everywhere: openings into the lower floor are `void` regions through
the slab (`layer_gap`, base_layer 1) -- an S-shaped canyon splitting the mountain W-E and four
round entrances -- and the round stadium ends of the lower floor are four `solid` corner lobes
between layers 0 and 1 (`layer_gap`, base_layer 0), joined along the long sides (|y| <= 100 m) by
two 4 m solid side walls in the same style, so the lower floor sees sky only through the canyon
and the entrances. The heightmaps themselves are never holed.

Upper floor: two flag towers (tapered, a tunnel cut through each at flag height 200 m), four
sloped flag pipes falling from the corner hills to 50 m before each flag, four sloped midline
pipes falling toward y = 0, and a line of ten wall-run walls per side across the midline.
Lower floor: an E-W divider with a quarter-pipe spine on each face and a half-pipe course
(straights with bowl ends, U and L chains of straights and corners). Every course chain is
authored counter-clockwise (seen from +z) through its corner, each arc yawed along that travel
direction (yaw = heading - 90 degrees), so the bake's join pass joins every end and carries the
grid across every join.

Everything is mirror-symmetric in x and in y except the canyon, which is 180-degree rotation
symmetric. All structures are written explicitly ("mirror": "none").

Deterministic (no RNG). Outputs (next to this script): skatepark.json and
skatepark_layer{0,1,2}.png. Run from anywhere: python3 maps/skatepark_source/gen_skatepark.py
"""
import json
import math
import os
import struct
import zlib

NX = 201
NY = 251
CELL_M = 4.0
HALF_X = 400.0
HALF_Y = 500.0
Z_STEP_MM = 10

FLOOR_M = 20.0
DIP_CENTER = (120.0, 320.0)
DIP_DEPTH_M = 3.0
DIP_RADIUS_M = 25.0

HILL_CENTER = (350.0, 440.0)
HILL_HEIGHT_M = 300.0
HILL_OUTER_M = 140.0
HILL_SKIRT_M = 90.0

STADIUM_RADIUS_M = 400.0
STADIUM_STRAIGHT_M = 100.0
SIDE_WALL_M = 4.0

TOWER_Y_M = 450.0
TOWER_HALF_M = 15.0
TOWER_TOP_M = 216.0
TOWER_TOP_SCALE = 0.9
TUNNEL_FLOOR_M = 200.0
TUNNEL_HEIGHT_M = 8.0
TUNNEL_HALF_Y_M = 6.0
TUNNEL_HALF_X_M = 16.0

UPPER_RADIUS_M = 12.0
UPPER_WALL_M = 0.5
UPPER_LENGTH_M = 300.0
UPPER_HIGH_M = 300.0
UPPER_LOW_M = 200.0
UPPER_SLOPE = (UPPER_HIGH_M - UPPER_LOW_M) / UPPER_LENGTH_M
FLAG_PIPE_FAR_M = 350.0
FLAG_PIPE_NEAR_M = 50.0
MIDLINE_X_M = 350.0
MIDLINE_FAR_M = 400.0
MIDLINE_NEAR_M = 100.0

WALL_HALF_M = (0.25, 5.0, 2.0)
WALL_Y_M = [-90.0 + 20.0 * i for i in range(10)]

DIVIDER_HALF_M = (400.0, 0.5, 2.5)
SPINE_RADIUS_M = 5.0
SPINE_WALL_M = 0.3
SPINE_Y_M = 5.5

COURSE_RADIUS_M = 6.0
COURSE_WALL_M = 0.3
COURSE_AXIS_Z_M = FLOOR_M + COURSE_RADIUS_M

CANYON_AMPLITUDE_M = 60.0
CANYON_HALF_LENGTH_M = 250.0
CANYON_HALF_WIDTH_M = 50.0

ENTRANCE_RADIUS_M = 25.0

SPAWN_CENTER = (372.0, 420.0)
SPAWN_RADIUS_M = 14.0

STRUCTURE_STYLE = {
    "structure_fill_color": [0.22, 0.22, 0.24, 1.0],
    "structure_grid_color": [0.0, 0.0, 0.0, 0.85],
    "structure_outline_color": [0.62, 0.20, 0.95, 1.0],
}
BORDER_COLOR = [0.62, 0.20, 0.95, 1.0]
LAYER_STYLES = [
    ([0.45, 0.45, 0.47, 1.0], [0.25, 0.25, 0.27, 0.5], [0.30, 0.30, 0.32, 0.2]),
    ([0.36, 0.25, 0.16, 1.0], [0.22, 0.15, 0.09, 0.5], [0.25, 0.17, 0.10, 0.3]),
    ([0.06, 0.06, 0.07, 1.0], [0.25, 0.25, 0.27, 0.6], [0.15, 0.15, 0.17, 0.3]),
]
LOBE_STYLE = {"fill_color": [0.45, 0.45, 0.47, 1.0], "grid_color": [0.25, 0.25, 0.27, 0.5]}
HOLE_FILL = [0.08, 0.08, 0.09, 1.0]
CANYON_STYLE = {"fill_color": HOLE_FILL, "grid_color": [1.0, 0.75, 0.2, 0.5],
                "outline_color": [1.0, 0.45, 0.05, 1.0]}
ENTRANCES = [
    ((-180.0, 300.0), (0.10, 0.55, 1.0)),
    ((180.0, 300.0), (1.0, 0.90, 0.10)),
    ((180.0, -300.0), (1.0, 0.15, 0.15)),
    ((-180.0, -300.0), (0.20, 1.0, 0.35)),
]


def smooth(t):
    t = min(1.0, max(0.0, t))
    return 3.0 * t * t - 2.0 * t * t * t


def mm(v):
    return round(v * 1000.0)


def floor_m(x, y):
    d = math.hypot(abs(x) - DIP_CENTER[0], abs(y) - DIP_CENTER[1])
    if d >= DIP_RADIUS_M:
        return FLOOR_M
    return FLOOR_M - DIP_DEPTH_M * (1.0 + math.cos(math.pi * d / DIP_RADIUS_M)) / 2.0


def ceiling_m(x, y):
    x, y = abs(x), abs(y)
    tau = 2.0 * math.pi
    return (50.0 + 4.0 * math.cos(tau * x / 97.0) * math.cos(tau * y / 83.0)
            + 2.0 * math.cos(tau * x / 31.0) * math.cos(tau * y / 37.0))


def upper_m(x, y):
    x, y = abs(x), abs(y)
    tau = 2.0 * math.pi
    base = (120.0 + 14.0 * math.cos(tau * x / 220.0) * math.cos(tau * y / 260.0)
            + 9.0 * math.cos(tau * x / 150.0) + 7.0 * math.cos(tau * y / 180.0))
    if x <= 300.0:
        ridge = 80.0 + 320.0 * smooth(1.0 - x / 300.0)
    else:
        ridge = 80.0 + 20.0 * smooth((x - 300.0) / 100.0)
    w = smooth(1.0 - y / 220.0)
    u = base * (1.0 - w) + ridge * w
    d = math.hypot(x - HILL_CENTER[0], y - HILL_CENTER[1])
    h = smooth((HILL_OUTER_M - d) / HILL_SKIRT_M)
    return u + (HILL_HEIGHT_M - u) * h


def node_xy(ix, iy):
    return (ix - (NX - 1) / 2.0) * CELL_M, (iy - (NY - 1) / 2.0) * CELL_M


def quantise(field):
    return [[round(field(*node_xy(ix, iy)) * 1000.0 / Z_STEP_MM) for ix in range(NX)]
            for iy in range(NY)]


def bilinear_m(grid, x, y):
    fx = x / CELL_M + (NX - 1) / 2.0
    fy = y / CELL_M + (NY - 1) / 2.0
    ix = min(NX - 2, max(0, int(math.floor(fx))))
    iy = min(NY - 2, max(0, int(math.floor(fy))))
    tx, ty = fx - ix, fy - iy
    a = grid[iy][ix] * (1 - tx) + grid[iy][ix + 1] * tx
    b = grid[iy + 1][ix] * (1 - tx) + grid[iy + 1][ix + 1] * tx
    return (a * (1 - ty) + b * ty) * Z_STEP_MM / 1000.0


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", NX, NY, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[NY - 1 - row][ix]) for ix in range(NX))
        for row in range(NY)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def section(radius_m, wall_m, sweep_start_deg, sweep_deg):
    return {"radius_mm": mm(radius_m), "thickness_mm": mm(wall_m),
            "sweep_start_deg": sweep_start_deg, "sweep_deg": sweep_deg}


def heading_deg(dx, dy):
    return round(math.degrees(math.atan2(dy, dx)))


def straight(a, b, z_m, sec, slope=0.0, bowl_ends=None):
    """The arc from a to b (its local +y along a -> b), axis at z_m at its centre."""
    length = math.hypot(b[0] - a[0], b[1] - a[1])
    record = {
        "kind": "arc",
        "center_mm": [mm((a[0] + b[0]) / 2.0), mm((a[1] + b[1]) / 2.0), mm(z_m)],
        "yaw_deg": heading_deg(b[0] - a[0], b[1] - a[1]) - 90,
        "length_mm": mm(length),
    }
    record.update(sec)
    if slope:
        record["slope"] = slope
    if bowl_ends:
        record["bowl_ends"] = bowl_ends
    return record


def course_chain(bowl_a, join_a, center, join_b, bowl_b, bend_deg):
    """A straight from bowl_a to join_a, a corner about center to join_b, a straight to bowl_b;
    reversed if needed so the corner turns counter-clockwise in travel direction."""
    ux, uy = join_a[0] - center[0], join_a[1] - center[1]
    tx, ty = join_a[0] - bowl_a[0], join_a[1] - bowl_a[1]
    if ux * ty - uy * tx < 0.0:
        bowl_a, join_a, join_b, bowl_b = bowl_b, join_b, join_a, bowl_a
        ux, uy = join_a[0] - center[0], join_a[1] - center[1]
    sec = section(COURSE_RADIUS_M, COURSE_WALL_M, -90, 180)
    bend = {
        "kind": "bend",
        "center_mm": [mm(center[0]), mm(center[1]), mm(COURSE_AXIS_Z_M)],
        "yaw_deg": heading_deg(ux, uy),
        "bend_radius_mm": mm(math.hypot(ux, uy)),
        "bend_deg": bend_deg,
    }
    bend.update(sec)
    return [straight(bowl_a, join_a, COURSE_AXIS_Z_M, sec, bowl_ends="start"), bend,
            straight(join_b, bowl_b, COURSE_AXIS_Z_M, sec, bowl_ends="end")]


def upper_terrain_grid():
    return quantise(upper_m)


def tower(sy, upper):
    cy = sy * TOWER_Y_M
    lowest = min(
        bilinear_m(upper, -TOWER_HALF_M + i, cy - TOWER_HALF_M + j)
        for i in range(int(2 * TOWER_HALF_M) + 1) for j in range(int(2 * TOWER_HALF_M) + 1))
    bottom = lowest - 5.0
    center_z = (bottom + TOWER_TOP_M) / 2.0
    half_z = (TOWER_TOP_M - bottom) / 2.0
    tunnel_z = TUNNEL_FLOOR_M + TUNNEL_HEIGHT_M / 2.0 - center_z
    return {
        "kind": "box",
        "center_mm": [0, mm(cy), mm(center_z)],
        "half_mm": [mm(TOWER_HALF_M), mm(TOWER_HALF_M), mm(half_z)],
        "top_scale": TOWER_TOP_SCALE,
        "cuts": [{"center_mm": [0, 0, mm(tunnel_z)],
                  "half_mm": [mm(TUNNEL_HALF_X_M), mm(TUNNEL_HALF_Y_M),
                              mm(TUNNEL_HEIGHT_M / 2.0)]}],
    }


def upper_structures(upper):
    out = [tower(-1, upper), tower(1, upper)]
    sec = section(UPPER_RADIUS_M, UPPER_WALL_M, -90, 180)
    center_axis = (UPPER_HIGH_M + UPPER_LOW_M) / 2.0 + UPPER_RADIUS_M
    for sx in (-1, 1):
        for sy in (-1, 1):
            low = (sx * FLAG_PIPE_NEAR_M, sy * TOWER_Y_M)
            high = (sx * FLAG_PIPE_FAR_M, sy * TOWER_Y_M)
            out.append(straight(low, high, center_axis, sec, slope=UPPER_SLOPE))
    for sx in (-1, 1):
        for sy in (-1, 1):
            low = (sx * MIDLINE_X_M, sy * MIDLINE_NEAR_M)
            high = (sx * MIDLINE_X_M, sy * MIDLINE_FAR_M)
            out.append(straight(low, high, center_axis, sec, slope=UPPER_SLOPE))
    for sx in (-1, 1):
        for y in WALL_Y_M:
            bottom = UPPER_LOW_M - 2.0 * (90.0 - abs(y)) / 20.0
            out.append({
                "kind": "box",
                "center_mm": [mm(sx * MIDLINE_X_M), mm(y), mm(bottom + WALL_HALF_M[2])],
                "half_mm": [mm(h) for h in WALL_HALF_M],
            })
    return out


def lower_structures():
    out = [{
        "kind": "box",
        "center_mm": [0, 0, mm(FLOOR_M + DIVIDER_HALF_M[2])],
        "half_mm": [mm(h) for h in DIVIDER_HALF_M],
    }]
    spine = section(SPINE_RADIUS_M, SPINE_WALL_M, 0, 90)
    top = FLOOR_M + 2.0 * DIVIDER_HALF_M[2]
    out.append(straight((-HALF_X, SPINE_Y_M), (HALF_X, SPINE_Y_M), top, spine))
    out.append(straight((HALF_X, -SPINE_Y_M), (-HALF_X, -SPINE_Y_M), top, spine))
    sec = section(COURSE_RADIUS_M, COURSE_WALL_M, -90, 180)
    for sy in (-1, 1):
        out.append(straight((-80.0, sy * 200.0), (80.0, sy * 200.0), COURSE_AXIS_Z_M, sec,
                            bowl_ends="both"))
    for sy in (-1, 1):
        out += course_chain((40.0, sy * 300.0), (40.0, sy * 360.0), (0.0, sy * 360.0),
                            (-40.0, sy * 360.0), (-40.0, sy * 300.0), 180)
    for sx in (-1, 1):
        for sy in (-1, 1):
            out += course_chain((sx * 320.0, sy * 120.0), (sx * 320.0, sy * 220.0),
                                (sx * 300.0, sy * 220.0), (sx * 300.0, sy * 240.0),
                                (sx * 220.0, sy * 240.0), 90)
    return out


def ccw(points):
    area = sum(points[i - 1][0] * p[1] - p[0] * points[i - 1][1] for i, p in enumerate(points))
    return points if area > 0 else points[::-1]


def stadium_lobes():
    out = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            pts = []
            for k in range(46):
                a = math.radians(2 * k)
                pts.append((sx * STADIUM_RADIUS_M * math.cos(a),
                            sy * (STADIUM_STRAIGHT_M + STADIUM_RADIUS_M * math.sin(a))))
            pts.append((sx * HALF_X, sy * HALF_Y))
            region = {
                "shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 0,
                "points_mm": [[mm(x), mm(y)] for x, y in ccw(pts)],
            }
            region.update(LOBE_STYLE)
            out.append(region)
    for sx in (-1, 1):
        inner = sx * (HALF_X - SIDE_WALL_M)
        steps = int(round(2.0 * STADIUM_STRAIGHT_M / CELL_M))
        ys = [-STADIUM_STRAIGHT_M + 2.0 * STADIUM_STRAIGHT_M * i / steps for i in range(steps + 1)]
        pts = [(inner, y) for y in ys] + [(sx * HALF_X, y) for y in reversed(ys)]
        region = {
            "shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 0,
            "points_mm": [[mm(x), mm(y)] for x, y in ccw(pts)],
        }
        region.update(LOBE_STYLE)
        out.append(region)
    return out


def canyon():
    k = math.pi / (2.0 * CANYON_HALF_LENGTH_M)
    amp = CANYON_AMPLITUDE_M

    def centre(x):
        return x, amp * math.sin(2.0 * k * x)

    def normal(x):
        slope = amp * 2.0 * k * math.cos(2.0 * k * x)
        n = math.hypot(slope, 1.0)
        return -slope / n, 1.0 / n

    xs = [-CANYON_HALF_LENGTH_M + 10.0 * i for i in range(int(2 * CANYON_HALF_LENGTH_M / 10) + 1)]
    r = CANYON_HALF_WIDTH_M
    pts = []
    for x in xs:
        cx, cy = centre(x)
        nx, ny = normal(x)
        pts.append((cx - r * nx, cy - r * ny))

    def cap(x, from_dir, to_dir):
        cx, cy = centre(x)
        a0 = math.atan2(from_dir[1], from_dir[0])
        a1 = math.atan2(to_dir[1], to_dir[0])
        while a1 <= a0:
            a1 += 2.0 * math.pi
        steps = max(1, int(math.ceil(math.degrees(a1 - a0) / 10.0)))
        return [(cx + r * math.cos(a0 + (a1 - a0) * i / steps),
                 cy + r * math.sin(a0 + (a1 - a0) * i / steps)) for i in range(1, steps)]

    nx, ny = normal(xs[-1])
    pts += cap(xs[-1], (-nx, -ny), (nx, ny))
    for x in reversed(xs):
        cx, cy = centre(x)
        nx, ny = normal(x)
        pts.append((cx + r * nx, cy + r * ny))
    nx, ny = normal(xs[0])
    pts += cap(xs[0], (nx, ny), (-nx, -ny))
    region = {
        "shape": "polygon", "sign": "void", "extent": "layer_gap", "base_layer": 1,
        "points_mm": [[mm(x), mm(y)] for x, y in ccw(pts)],
    }
    region.update(CANYON_STYLE)
    return region


def entrances():
    out = []
    for (x, y), rgb in ENTRANCES:
        out.append({
            "shape": "circle", "sign": "void", "extent": "layer_gap", "base_layer": 1,
            "center_mm": [mm(x), mm(y)], "radius_mm": mm(ENTRANCE_RADIUS_M),
            "fill_color": HOLE_FILL,
            "grid_color": [rgb[0], rgb[1], rgb[2], 0.35],
            "outline_color": [rgb[0], rgb[1], rgb[2], 1.0],
        })
    return out


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    layers = [quantise(floor_m), quantise(ceiling_m), upper_terrain_grid()]
    manifest_layers = []
    for i, grid in enumerate(layers):
        name = "skatepark_layer%d.png" % i
        write_png16(os.path.join(here, name), grid)
        fill, grid_color, height_line = LAYER_STYLES[i]
        manifest_layers.append({
            "heightmap": name, "z_zero_mm": 0, "z_step_mm": Z_STEP_MM,
            "fill_color": fill, "grid_color": grid_color, "height_line_color": height_line,
        })

    manifest = {
        "name": "skatepark",
        "cell_size_mm": mm(CELL_M),
        "mirror": "none",
        "layers": manifest_layers,
        "play_bounds": {"x_mm": [mm(-HALF_X), mm(HALF_X)], "y_mm": [mm(-HALF_Y), mm(HALF_Y)],
                        "color": BORDER_COLOR},
    }
    manifest.update(STRUCTURE_STYLE)
    manifest["structures"] = upper_structures(layers[2]) + lower_structures()
    manifest["regions"] = stadium_lobes() + [canyon()] + entrances()
    manifest["spawn_zones"] = [
        {"shape": "circle", "center_mm": [mm(sx * SPAWN_CENTER[0]), mm(sy * SPAWN_CENTER[1])],
         "radius_mm": mm(SPAWN_RADIUS_M), "team": 1 if sy < 0 else 2}
        for sy in (-1, 1) for sx in (-1, 1)
    ]
    manifest["objectives"] = [
        {"kind": "flag_stand", "team": 1 if sy < 0 else 2,
         "position_mm": [0, mm(sy * TOWER_Y_M), mm(TUNNEL_FLOOR_M)], "ground_relative": False}
        for sy in (-1, 1)
    ]
    with open(os.path.join(here, "skatepark.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
