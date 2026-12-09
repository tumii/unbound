#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_carve_slope" internal test map: a plane sloping up toward +x with three
structures that carve their own sites ("carve_terrain": true), so no terrain stands inside them,
and a half-sunk ramp that carves nothing.

- Terrain: one layer, 41 x 41 samples at 2 m (80 m x 80 m), height 0.25 * x (x east, the map
  centre at (0, 0)): from -10 m at the west edge to +10 m at the east edge. Every sample height is
  a multiple of 0.5 m, so it quantises exactly with a 1 mm step.
- house: a box, x and y in [-4 m, 4 m], z in [-1.5 m, 5 m], hollowed by an interior cut open to
  the sky (walls 0.5 m thick) and a door through the west wall (sill at -1 m, the terrain's height
  at x = -4 m). Its carve starts 1.5 m above its bottom, at z = 0, the terrain's height at x = 0:
  west of x = 0 the ground inside is the terrain, east of it the carve's flat floor; the east wall
  is buried up to 1 m.
- tower: a frustum at (0, 20 m), bottom radius 3 m, top radius 2 m, from z = -1 m to 7 m.
- ball: a sphere at (0, -20 m, 1 m), radius 2.5 m, its carve 0.5 m inside its outline.
- ramp: a wedge at (20 m, 0) on the terrain (ground_relative), yawed 30 degrees: its middle at
  the terrain, its low half buried, so it rises out of the slope. It does not carve: a wedge
  carves only where its top stands above every terrain sample under it, and on this slope that
  leaves it no footprint.
- Two spawn zones, team 1 west and team 2 east; no objectives.

Outputs (next to this script, byte-identical on every run): ubdev_carve_slope.json and
ubdev_carve_slope_layer0.png. Run from anywhere:
python3 maps/ubdev_carve_slope_source/gen_carve_slope.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import os
import struct
import sys
import zlib

GRID = 41
CELL_MM = 2000
SLOPE = 0.25
Z_ZERO_MM = -10000

SPAWNS = [((-25000, 0), 1), ((25000, 0), 2)]
SPAWN_RADIUS_MM = 8000

STRUCTURES = [
    {
        "kind": "box",
        "center_mm": [0, 0, 1750],
        "half_mm": [4000, 4000, 3250],
        "cuts": [
            {"center_mm": [0, 0, 250], "half_mm": [3500, 3500, 3000]},
            {"center_mm": [-3750, 0, -1250], "half_mm": [250, 1000, 1500]},
        ],
        "carve_terrain": True,
        "carve_bottom_mm": 1500,
    },
    {
        "kind": "frustum",
        "center_mm": [0, 20000, 3000],
        "bottom_radius_mm": 3000,
        "top_radius_mm": 2000,
        "half_height_mm": 4000,
        "carve_terrain": True,
    },
    {
        "kind": "sphere",
        "center_mm": [0, -20000, 1000],
        "radius_mm": 2500,
        "carve_terrain": True,
        "carve_inset_mm": 500,
    },
    {
        "kind": "wedge",
        "center_mm": [20000, 0, 0],
        "half_mm": [3000, 2000, 1000],
        "yaw_deg": 30,
        "ground_relative": True,
    },
]


def height_mm(ix):
    x_mm = (ix - (GRID - 1) // 2) * CELL_MM
    return round(SLOPE * x_mm)


def png16(samples):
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
    samples = [[height_mm(ix) - Z_ZERO_MM for ix in range(GRID)] for _ in range(GRID)]
    manifest = {
        "name": "ubdev_carve_slope",
        "cell_size_mm": CELL_MM,
        "refine": 2,
        "layers": [{"heightmap": "ubdev_carve_slope_layer0.png", "z_zero_mm": Z_ZERO_MM, "z_step_mm": 1}],
        "structures": STRUCTURES,
        "spawn_zones": [
            {"shape": "circle", "center_mm": list(center), "radius_mm": SPAWN_RADIUS_MM, "team": team}
            for center, team in SPAWNS
        ],
        "objectives": [],
    }
    return {
        "ubdev_carve_slope_layer0.png": png16(samples),
        "ubdev_carve_slope.json": (json.dumps(manifest, indent=2) + "\n").encode(),
    }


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
