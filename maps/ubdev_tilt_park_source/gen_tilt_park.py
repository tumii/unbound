#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_tilt_park" internal test map: flat ground with boxes and wedges tilted by
pitch_deg and roll_deg.

- Terrain: one layer at z = 0, mirrored east ("mirror": "e"): 31 x 41 authored samples at 2 m, so
  the baked map is 61 x 41 samples (120 m x 80 m) with the seam on x = 0.
- ramp: a box at (-40 m, 20 m) pitched 10 degrees, its low (+x) end level with the ground: a
  walkable slope up to about 2 m. Team 1 spawns on its top.
- slab: a box at (-40 m, -20 m) pitched 70 degrees, its top face a 70-degree slope from the ground
  to about 7.4 m: too steep to stand on.
- overhang: a wedge at (-10 m, 20 m) rolled 180 degrees (sloped face down, flat roof up), its
  lowest edge 3 m above the ground.
- leaning pyramid: a tapered box (top_scale 0.5) at (20 m, 20 m), yawed 20 and rolled 30 degrees,
  its lowest corner just below the ground.
- tumbler: a tapered box with unequal insets at (-15 m, -20 m), yawed 30, pitched -25 and rolled
  40 degrees, floating with its lowest corner above a heavy suit's height. The only mirrored
  structure: its copy stands at (15 m, -20 m).
- Team 2 spawns on flat ground at (45 m, 0). No objectives.

Outputs (next to this script, byte-identical on every run): ubdev_tilt_park.json and
ubdev_tilt_park_layer0.png. Run from anywhere:
python3 maps/ubdev_tilt_park_source/gen_tilt_park.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import os
import struct
import sys
import zlib

GRID_X = 31
GRID_Y = 41
CELL_MM = 2000

SPAWNS = [((-40000, 20000), 2000, 1), ((45000, 0), 4000, 2)]

STRUCTURES = [
    {
        "kind": "box",
        "center_mm": [-40000, 20000, 0],
        "half_mm": [6000, 4000, 1000],
        "pitch_deg": 10,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [-40000, -20000, 3300],
        "half_mm": [4000, 3000, 1000],
        "pitch_deg": 70,
        "mirror": False,
    },
    {
        "kind": "wedge",
        "center_mm": [-10000, 20000, 4000],
        "half_mm": [5000, 4000, 1000],
        "roll_deg": 180,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [20000, 20000, 3200],
        "half_mm": [3000, 3000, 2000],
        "top_scale": 0.5,
        "yaw_deg": 20,
        "roll_deg": 30,
        "mirror": False,
    },
    {
        "kind": "box",
        "center_mm": [-15000, -20000, 6000],
        "half_mm": [2500, 2000, 1500],
        "top_inset_mm": [500, 1500, 0, 1000],
        "yaw_deg": 30,
        "pitch_deg": -25,
        "roll_deg": 40,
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
        "name": "ubdev_tilt_park",
        "cell_size_mm": CELL_MM,
        "mirror": "e",
        "layers": [{"heightmap": "ubdev_tilt_park_layer0.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "structures": STRUCTURES,
        "spawn_zones": [
            {"shape": "circle", "center_mm": list(center), "radius_mm": radius, "team": team}
            for center, radius, team in SPAWNS
        ],
        "objectives": [],
    }
    return {
        "ubdev_tilt_park_layer0.png": png16(GRID_X, GRID_Y, 0),
        "ubdev_tilt_park.json": (json.dumps(manifest, indent=2) + "\n").encode(),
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
