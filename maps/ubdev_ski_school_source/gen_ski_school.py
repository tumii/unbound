#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_ski_school" internal map, the stage of advent video 07 (skiing).

- Terrain: one layer, 241 x 241 samples at 2 m (480 m square, centre at the origin), refine 2,
  z_step 1 mm. Height = round(axis_mm(x) + valley_mm(y)) in mm:
  - axis_mm falls toward +x: 45 % for x < -205 m (the head), blending linearly in slope to 5 %
    over -205..-185 m, 5 % from -185 m on; axis_mm(-185 m) = 0.
  - valley_mm: three cosine valleys centred on y = -40, 0, +40 m, half width 18 m, depth 8 m:
    8000 * (1 - cos(pi * d / 18000)) / 2 for the distance d to the nearest centre below 18 m,
    8000 beyond. The centres sit on samples, so the valleys are sample-for-sample identical.
- Structures: one floating wall, a structured box over x -70..130 m, y -125.5..-124.5 m,
  z 4.75..16.75 m, 2.5 m or more above the ground everywhere under it.
- Spawn zones: team 1 at (-200 m, -150 m), team 2 at (200 m, 150 m), radius 8 m. No objectives.
- Sky and colours: rolling_hills' sky (skybox/, copied) and terrain colours.

Outputs (next to this script, byte-identical on every run): ubdev_ski_school.json and
ubdev_ski_school_layer0.png. python3 maps/ubdev_ski_school_source/gen_ski_school.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import math
import os
import struct
import sys
import zlib

GRID = 241
CELL_MM = 2000
Z_ZERO_MM = -25000
W_MM = 18000
A_MM = 8000
CENTERS_MM = [-40000, 0, 40000]
X0 = -205000
X1 = -185000


def axis_mm(x_mm):
    """Height of the valley axis at x_mm: 45 % fall west of X0, a linear slope blend to 5 % up to
    X1, 5 % fall east of X1, 0 at X1."""
    if x_mm >= X1:
        return -0.05 * (x_mm - X1)
    if x_mm >= X0:
        d = X1 - x_mm
        return 0.05 * d + 0.40 * d * d / (2.0 * (X1 - X0))
    return 0.05 * (X1 - X0) + 0.40 * (X1 - X0) / 2.0 + 0.45 * (X0 - x_mm)


def height_mm(x_mm, y_mm):
    """Ground height in whole mm at (x_mm, y_mm): the axis height plus the cosine valley rise
    toward the ridge plane, A_MM above the axis at W_MM or more from every valley centre."""
    d = min(abs(y_mm - c) for c in CENTERS_MM)
    u = A_MM if d >= W_MM else A_MM * (1.0 - math.cos(math.pi * d / W_MM)) / 2.0
    return round(axis_mm(x_mm) + u)


def png16(samples):
    """16-bit grey PNG of samples (indexed [row][ix], row 0 south), written top row = north."""
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", GRID, GRID, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[GRID - 1 - row][ix]) for ix in range(GRID))
        for row in range(GRID)
    )
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def build():
    """Both outputs in memory, keyed by file name."""
    half = (GRID - 1) // 2
    samples = [[height_mm((ix - half) * CELL_MM, (row - half) * CELL_MM) - Z_ZERO_MM
                for ix in range(GRID)] for row in range(GRID)]
    manifest = {
        "name": "ubdev_ski_school",
        "cell_size_mm": CELL_MM,
        "refine": 2,
        "layers": [{
            "heightmap": "ubdev_ski_school_layer0.png",
            "z_zero_mm": Z_ZERO_MM,
            "z_step_mm": 1,
            "grid_color": [0.30, 0.80, 0.35, 0.45],
            "height_line_color": [0.50, 0.32, 0.15, 0.45],
        }],
        "structure_outline_color": [0.75, 0.0, 1.0, 1.0],
        "skybox": {
            "equirect": "skybox/kloppenheim_06_puresky.jpg",
            "face_size": 512,
            "yaw_deg": 0.0,
            "stars": False,
        },
        "structures": [
            {"kind": "box", "center_mm": [30000, -125000, 10750], "half_mm": [100000, 500, 6000]},
        ],
        "spawn_zones": [
            {"shape": "circle", "center_mm": [-200000, -150000], "radius_mm": 8000, "team": 1},
            {"shape": "circle", "center_mm": [200000, 150000], "radius_mm": 8000, "team": 2},
        ],
        "objectives": [],
    }
    return {
        "ubdev_ski_school_layer0.png": png16(samples),
        "ubdev_ski_school.json": (json.dumps(manifest, indent=2) + "\n").encode(),
    }


def main():
    """Writes the outputs next to this script, or with --check compares them to the files there."""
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
