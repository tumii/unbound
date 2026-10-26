#!/usr/bin/env python3
"""Generates the tutorial map: one terrain layer around a 2D course strip, a volcano in the NW
corner, a trench below the 2D gap, a bowl between pillars B and C, the East building and
pillars A-D.

Frame: x east, y north, origin at the map centre; metres unless a name ends in _MM.

Deterministic (no RNG). Outputs (next to this script): tutorial_next.json and
tutorial_next_layer0.png. Run from anywhere:
python3 maps/tutorial_next_source/gen_tutorial.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk.
"""
import json
import math
import os
import struct
import sys
import zlib

NX = 271
NY = 241
CELL_M = 2.0
Z_ZERO_MM = -60000
Z_STEP_MM = 2

CRATER_C = (-254.0, 224.0)
CRATER_R = 15.0
SUMMIT_R = 40.0
TERRACE_R = 50.0
TERRACE_Z = 50.0
RIM_Z = 130.0
BELT_Z = 20.0
STRIP_HALF = 6.0
STRIP_BLEND = 14.0
TRENCH_X = (24.0, 58.0)
TRENCH_HALF_Y = 3.0
TRENCH_FLOOR_Z = -49.0
TRENCH_TOP_Z = 40.0
LOWLAND_Z = 1.0
X_B = 40.0
LEG_B_GAP = 103.0
R_A = 5.0
R_CAP = 10.0
X_A = X_B + R_CAP + LEG_B_GAP + R_A
Y_N = 70.0
TOP_Z = 36.0
HILL_Z = 26.0
FLOOR_Z = 7.0

VOLCANO_FOOT = [(-1000.0, 8.0), (-26.0, 8.0), (12.0, 46.0), (12.0, 1000.0)]
VOLCANO_FOOT_FALL = 25.0
FLANK_UNDULATION_RAMP = 20.0
BELT_X_MAX = -26.0
BELT_HALF_Y = 14.0
BELT_FALL = 4.0
HILL_HALF_X = 12.0
HILL_BLEND_X = 20.0
HILL_Y = (60.0, 80.0)
HILL_FALL_Y = 100.0
BOWL_FLAT_Y = 6.0
BOWL_RIPPLE = 0.5
STRIP_X_MAX = 18.0
BAND_X = (60.0, 138.0)
BAND_HALF_Y = 10.0
BAND_RIPPLE = 0.5
SW_SITE_X_MAX = -4.0
SW_SITE_Y_MAX = -18.0
EAST_SITE_X = (60.0, 166.0)
EAST_SITE_HALF_Y = 24.0

SLAB_X = (58.0, 160.0)
SLAB_HALF_Y = 18.0
SUPPORT_XS = (64.0, 109.0, 154.0)
SUPPORT_YS = (-14.0, 0.0, 14.0)
SUPPORT_HALF = 1.0
WALL_T = 1.0
DOOR_HALF_Y = 2.0
DOOR_H = 4.0
ROOMS = [
    {"name": "room_1", "x": (71.0, 83.0), "half_y": 6.0, "top": 19.0},
    {"name": "room_2", "x": (84.0, 96.0), "half_y": 6.0, "top": 19.0},
    {"name": "room_3", "x": (97.0, 117.0), "half_y": 10.0, "top": 27.0},
    {"name": "room_4", "x": (118.0, 146.0), "half_y": 14.0, "top": 35.0},
]
LOW_WALL_X = (106.5, 107.5)
LOW_WALL_H = 3.0
NORTH_DOOR_X = (130.0, 134.0)
ROOF_X = (70.0, 147.0)
ROOF_HALF_Y = 15.0
COLUMN_R = 5.0
CAP_Z = 35.0
STOPPER_T = 0.5
STOPPER_SEGMENTS = 6
STOPPER_SWEEP_DEG = 90.0

# The 2D course profile along y = 0 (x = -270 + 2 * i for i in 0..144), metres.
STRIP_PROFILE_M = [
    17.878, 17.572, 17.326, 17.146, 17.036, 17.0, 17.036, 17.146, 17.326, 17.572, 17.878,
    18.236, 18.638, 19.072, 19.53, 20.0, 20.47, 20.928, 21.362, 21.764, 22.122, 22.428, 22.674,
    22.854, 22.964, 23.0, 22.964, 22.854, 22.674, 22.428, 22.122, 21.764, 21.362, 20.928,
    20.47, 20.0, 19.53, 19.072, 18.638, 18.236, 17.878, 17.572, 17.326, 17.146, 17.036, 17.0,
    17.036, 17.146, 17.326, 17.572, 17.878, 18.236, 18.638, 19.072, 19.53, 20.0, 20.47, 20.928,
    21.362, 21.764, 22.122, 22.032, 21.686, 21.254, 20.83, 20.334, 19.764, 19.12, 18.406,
    17.628, 16.788, 15.896, 14.962, 13.914, 12.864, 12.0, 11.392, 10.994, 10.638, 10.236,
    9.878, 9.572, 9.326, 9.146, 9.036, 9.0, 9.036, 9.146, 9.238, 9.418, 9.878, 10.682, 11.75,
    12.872, 13.93, 15.0, 16.07, 17.128, 18.25, 19.318, 20.122, 20.582, 20.762, 20.854, 20.964,
    21.0, 20.964, 20.854, 20.674, 20.428, 20.122, 19.764, 19.362, 18.928, 18.47, 18.0, 17.53,
    17.072, 16.754, 16.704, 16.93, 17.554, 17.75, 16.946, 15.75, 14.684, 13.5, 12.184, 10.75,
    9.25, 7.75, 6.316, 5.0, 3.816, 2.75, 1.75, 0.624, -0.802, -1.5, -1.052, 0.124, 1.0, 1.75,
    2.566, -10.5,
]


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def mm(v_m):
    return int(round(v_m * 1000.0))


def sample_x(ix):
    return (ix - (NX - 1) / 2) * CELL_M


def sample_y(iy):
    return (iy - (NY - 1) / 2) * CELL_M


def undulation(x, y):
    return (1.5 * math.sin(2 * math.pi * x / 80) * math.cos(2 * math.pi * y / 60)
            + 1.5 * math.cos(2 * math.pi * x / 60 + 0.7) * math.sin(2 * math.pi * y / 80 + 1.3))


def base_z(x, y):
    return LOWLAND_Z + undulation(x, y)


def foot_distance(x, y):
    """Distance from CRATER_C to VOLCANO_FOOT along the ray through (x, y); inf when none."""
    cx, cy = CRATER_C
    dx, dy = x - cx, y - cy
    length = math.hypot(dx, dy)
    if length == 0.0:
        return math.inf
    dx, dy = dx / length, dy / length
    best = math.inf
    for (ax, ay), (bx, by) in zip(VOLCANO_FOOT, VOLCANO_FOOT[1:]):
        ex, ey = bx - ax, by - ay
        denom = dx * ey - dy * ex
        if abs(denom) < 1e-12:
            continue
        t = ((ax - cx) * ey - (ay - cy) * ex) / denom
        s = ((ax - cx) * dy - (ay - cy) * dx) / denom
        if t >= 0.0 and 0.0 <= s <= 1.0:
            best = min(best, t)
    return best


def volcano_z(x, y):
    d = math.hypot(x - CRATER_C[0], y - CRATER_C[1])
    if d <= TERRACE_R:
        return TERRACE_Z
    f = foot_distance(x, y)
    if d <= f:
        flank = smoothstep((d - TERRACE_R) / (f - TERRACE_R))
        return (TERRACE_Z - (TERRACE_Z - BELT_Z) * flank
                + undulation(x, y) * smoothstep((d - TERRACE_R) / FLANK_UNDULATION_RAMP))
    return BELT_Z - (BELT_Z - LOWLAND_Z) * smoothstep((d - f) / VOLCANO_FOOT_FALL)


def belt_z(x, y):
    w = 1.0 - smoothstep((-BELT_HALF_Y - y) / BELT_FALL)
    w *= 1.0 - smoothstep((y - BELT_HALF_Y) / BELT_FALL)
    w *= 1.0 - smoothstep((x - BELT_X_MAX) / BELT_FALL)
    return lerp(base_z(x, y), BELT_Z + undulation(x, y), w)


def hill_z(x, y):
    ay = abs(y)
    wx = 1.0 - smoothstep((abs(x - X_B) - HILL_HALF_X) / (HILL_BLEND_X - HILL_HALF_X))
    if ay < HILL_Y[0]:
        wy = 0.0
    elif ay <= HILL_Y[1]:
        wy = 1.0
    else:
        wy = 1.0 - smoothstep((ay - HILL_Y[1]) / (HILL_FALL_Y - HILL_Y[1]))
    return lerp(base_z(x, y), HILL_Z, wx * wy)


def bowl_z(x, y):
    return (HILL_Z * smoothstep((abs(y) - BOWL_FLAT_Y) / (HILL_Y[0] - BOWL_FLAT_Y))
            + BOWL_RIPPLE * math.sin(2 * math.pi * x / 24) * math.cos(2 * math.pi * y / 24))


def strip_z(x):
    return STRIP_PROFILE_M[int(round((x + (NX - 1) / 2 * CELL_M) / CELL_M))]


def terrain_m(x, y):
    z = base_z(x, y)
    z = max(z, volcano_z(x, y))
    z = max(z, belt_z(x, y))
    z = max(z, hill_z(x, y))
    if abs(y) <= HILL_Y[0] and abs(x - X_B) <= HILL_BLEND_X:
        z = lerp(bowl_z(x, y), z,
                 smoothstep((abs(x - X_B) - HILL_HALF_X) / (HILL_BLEND_X - HILL_HALF_X)))
    if x <= STRIP_X_MAX and abs(y) <= STRIP_BLEND:
        z = lerp(strip_z(x), z, smoothstep((abs(y) - STRIP_HALF) / (STRIP_BLEND - STRIP_HALF)))
    if BAND_X[0] <= x <= BAND_X[1] and abs(y + Y_N) <= BAND_HALF_Y:
        z = LOWLAND_Z + BAND_RIPPLE * math.sin(2 * math.pi * x / 24)
    if x <= SW_SITE_X_MAX and y <= SW_SITE_Y_MAX:
        z = LOWLAND_Z
    if EAST_SITE_X[0] <= x <= EAST_SITE_X[1] and abs(y) <= EAST_SITE_HALF_Y:
        z = LOWLAND_Z
    return z


def quantise(z_m):
    return min(65535, max(0, int(round((z_m * 1000.0 - Z_ZERO_MM) / Z_STEP_MM))))


def terrain_grid():
    return [[quantise(terrain_m(sample_x(ix), sample_y(iy))) for ix in range(NX)]
            for iy in range(NY)]


def png16_bytes(samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", NX, NY, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[NY - 1 - row][ix]) for ix in range(NX))
        for row in range(NY)
    )
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def read_png16(path):
    """A 16-bit greyscale PNG as rows of samples, row 0 = the southmost (lowest y)."""
    with open(path, "rb") as f:
        data = f.read()
    pos = 8
    idat = b""
    width = height = 0
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        tag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        if tag == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            if depth != 16 or color != 0:
                raise ValueError(path + ": not a 16-bit greyscale PNG")
        elif tag == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 2
    rows = []
    prev = bytearray(stride)
    i = 0
    for _ in range(height):
        ftype = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for b in range(stride):
            a = line[b - 2] if b >= 2 else 0
            up = prev[b]
            c = prev[b - 2] if b >= 2 else 0
            if ftype == 1:
                line[b] = (line[b] + a) & 255
            elif ftype == 2:
                line[b] = (line[b] + up) & 255
            elif ftype == 3:
                line[b] = (line[b] + (a + up) // 2) & 255
            elif ftype == 4:
                p = a + up - c
                pa, pb, pc = abs(p - a), abs(p - up), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (up if pb <= pc else c)
                line[b] = (line[b] + pred) & 255
        rows.append([struct.unpack(">H", bytes(line[2 * x:2 * x + 2]))[0] for x in range(width)])
        prev = line
    return [rows[height - 1 - r] for r in range(height)]


def regions():
    cx, cy = mm(CRATER_C[0]), mm(CRATER_C[1])
    tx0, tx1 = mm(TRENCH_X[0]), mm(TRENCH_X[1])
    ty = mm(TRENCH_HALF_Y)
    return [
        {"shape": "circle", "sign": "solid", "extent": "z_span", "base_layer": 0,
         "center_mm": [cx, cy], "radius_mm": mm(SUMMIT_R),
         "z_min_mm": mm(TERRACE_Z - 2), "z_max_mm": mm(RIM_Z)},
        {"shape": "circle", "sign": "void", "extent": "z_span", "base_layer": 0,
         "center_mm": [cx, cy], "radius_mm": mm(CRATER_R),
         "z_min_mm": mm(TERRACE_Z - 2), "z_max_mm": mm(RIM_Z + 1)},
        {"shape": "polygon", "sign": "void", "extent": "z_span", "base_layer": 0,
         "points_mm": [[tx0, -ty], [tx1, -ty], [tx1, ty], [tx0, ty]],
         "z_min_mm": mm(TRENCH_FLOOR_Z), "z_max_mm": mm(TRENCH_TOP_Z)},
    ]


def build():
    """The outputs as {file name: bytes}."""
    png_name = "tutorial_next_layer0.png"
    manifest = {
        "name": "tutorial_next",
        "cell_size_mm": mm(CELL_M),
        "mirror": "none",
        "layers": [{"heightmap": png_name, "z_zero_mm": Z_ZERO_MM, "z_step_mm": Z_STEP_MM}],
        "regions": regions(),
        "structures": [],
        "zones": [],
        "spawn_zones": [],
        "objectives": [],
    }
    text = json.dumps(manifest, indent=2) + "\n"
    return {"tutorial_next.json": text.encode(), png_name: png16_bytes(terrain_grid())}


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    outputs = build()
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
