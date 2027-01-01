#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_side_base" internal test map: flat ground, two team bases and one neutral
side base that is captured by flag.

- Terrain: one layer at z = 0, 101 x 121 samples at 2 m (200 m x 240 m). No mirror, no skybox, no
  play bounds.
- Modes: two_flag.
- Team 1's base is in the south, team 2's in the north: each a flag stand on x = 0, a circular
  spawn zone around a point 10 m behind it, and one box inside that spawn zone. The boxes are point
  mirrored about the map centre.
- The side base is in the east, on y = 0: the zone "side base" of kind flag, a team-0 flag stand
  and a team-0 spawn zone, both linked to it, and one box. Its stand is equally far from both team
  stands.
- Every box takes its base's team outline ("outline_color": "team"); its nearest spawn zone is its
  own base's.
- Everything but the two team bases' boxes maps onto itself under y -> -y (teams swapped).

Outputs (next to this script, byte-identical on every run): ubdev_side_base.json and
ubdev_side_base_layer0.png. Run from anywhere:
python3 maps/ubdev_side_base_source/gen_side_base.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import os
import struct
import sys
import zlib

GRID_X = 101
GRID_Y = 121
CELL_MM = 2000

SIDE_BASE_ZONE = 0

ZONES = [
    {
        "shape": "circle",
        "center_mm": [75000, 0],
        "radius_mm": 20000,
        "kind": "flag",
        "name": "side base",
    },
]

SPAWN_ZONES = [
    {"shape": "circle", "center_mm": [0, -90000], "radius_mm": 25000, "team": 1},
    {"shape": "circle", "center_mm": [0, 90000], "radius_mm": 25000, "team": 2},
    {
        "shape": "circle",
        "center_mm": [75000, 0],
        "radius_mm": 15000,
        "team": 0,
        "zone": SIDE_BASE_ZONE,
    },
]

OBJECTIVES = [
    {"kind": "flag_stand", "team": 1, "position_mm": [0, -80000, 0]},
    {"kind": "flag_stand", "team": 2, "position_mm": [0, 80000, 0]},
    {"kind": "flag_stand", "team": 0, "position_mm": [65000, 0, 0], "zone": SIDE_BASE_ZONE},
]

STRUCTURES = [
    {
        "kind": "box",
        "center_mm": [-15000, -95000, 3000],
        "half_mm": [4000, 4000, 3000],
        "outline_color": "team",
    },
    {
        "kind": "box",
        "center_mm": [15000, 95000, 3000],
        "half_mm": [4000, 4000, 3000],
        "outline_color": "team",
    },
    {
        "kind": "box",
        "center_mm": [85000, 0, 3000],
        "half_mm": [2000, 8000, 3000],
        "outline_color": "team",
    },
]


def png16(width, height, value):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    row = b"\x00" + struct.pack(">H", value) * width
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(row * height, 9))
            + chunk(b"IEND", b""))


def build():
    manifest = {
        "name": "ubdev_side_base",
        "cell_size_mm": CELL_MM,
        "layers": [{"heightmap": "ubdev_side_base_layer0.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "structure_outline_color": [0, 0, 0, 1],
        "structures": STRUCTURES,
        "zones": ZONES,
        "spawn_zones": SPAWN_ZONES,
        "objectives": OBJECTIVES,
        "modes": ["two_flag"],
    }
    return {
        "ubdev_side_base_layer0.png": png16(GRID_X, GRID_Y, 0),
        "ubdev_side_base.json": (json.dumps(manifest, indent=2) + "\n").encode(),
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
