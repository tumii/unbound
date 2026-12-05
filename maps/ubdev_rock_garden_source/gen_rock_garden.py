#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_rock_garden" internal test map: flat ground with unstructured terrain features
(rocks, a cliff and a crystal) written in the manifest's "features" array.

- Terrain: one flat layer at z = 0, 61 x 41 samples at 2 m, unmirrored, so the map spans
  x in [-60 m, 60 m] and y in [-40 m, 40 m].
- Rocks as single capsules: an upright one at (-45 m, 15 m); a lying one at (-35 m, 15 m), its
  axis 30 degrees off east; one leaning 35 degrees toward 200 degrees at (-45 m, 0); a low dome
  (a sphere-like capsule sunk 2.5 m into the ground) at (-30 m, -20 m). Team 1 spawns on the dome.
- A mini stonehenge: five trilithons (two uprights and a lintel, each a rock of three boxes) on a
  7 m ring round the origin, wide and tall enough for a heavy suit to pass, and a flat altar box at
  the centre.
- A cliff: a stadium polyline of four points east of the centre, 5 m thick, from 1 m below the
  ground to 12 m up.
- A crystal: a capsule tilted 60 degrees, its lower end 1 m inside the cliff's west face at the
  middle of the cliff's second segment, jutting out of the face toward the west.
- Team 2 spawns on flat ground at (0, -30 m). No objectives.

Outputs (next to this script, byte-identical on every run): ubdev_rock_garden.json and
ubdev_rock_garden_layer0.png. Run from anywhere:
python3 maps/ubdev_rock_garden_source/gen_rock_garden.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk; 0 when both match.
"""
import json
import math
import os
import struct
import sys
import zlib

GRID_X = 61
GRID_Y = 41
CELL_MM = 2000

GREY = [0.50, 0.48, 0.45, 1.0]
BROWN = [0.45, 0.36, 0.28, 1.0]
CYAN = [0.35, 0.85, 1.0, 1.0]

SPAWNS = [((-30000, -20000), 1000, 1), ((0, -30000), 3000, 2)]

CLIFF_POINTS = [(30000, -25000), (38000, -5000), (36000, 15000), (44000, 30000)]
CLIFF_HALF_WIDTH = 2500
CLIFF_Z = [-1000, 12000]

RING_RADIUS = 7000
UPRIGHT_OFFSET = 1300
CRYSTAL_RADIUS = 400
CRYSTAL_HALF_LENGTH = 1500
CRYSTAL_TILT_DEG = 60
CRYSTAL_INSET = 1500
CRYSTAL_END_Z = 6000


def png16(width, height, value):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    row = b"\x00" + struct.pack(">H", value) * width
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(row * height, 9))
            + chunk(b"IEND", b""))


def rock(**capsule):
    return dict({"look": "rock", "fill_color": GREY}, **capsule)


def trilithon(k):
    theta = math.radians(90 + 72 * k)
    rx, ry = RING_RADIUS * math.cos(theta), RING_RADIUS * math.sin(theta)
    tx, ty = -math.sin(theta), math.cos(theta)
    yaw = 90 + 72 * k + 90
    uprights = [
        {
            "kind": "box",
            "center_mm": [rx + side * UPRIGHT_OFFSET * tx, ry + side * UPRIGHT_OFFSET * ty, 1600],
            "half_mm": [500, 350, 1600],
            "yaw_deg": yaw,
        }
        for side in (-1, 1)
    ]
    lintel = {"kind": "box", "center_mm": [rx, ry, 3500], "half_mm": [1800, 400, 300], "yaw_deg": yaw}
    return {"look": "rock", "fill_color": GREY, "blocks": uprights + [lintel]}


def crystal():
    (px, py), (qx, qy) = CLIFF_POINTS[1], CLIFF_POINTS[2]
    length = math.hypot(qx - px, qy - py)
    dx, dy = (qx - px) / length, (qy - py) / length
    nx, ny = -dy, dx
    ex, ey = 0.5 * (px + qx) + CRYSTAL_INSET * nx, 0.5 * (py + qy) + CRYSTAL_INSET * ny
    tilt = math.radians(CRYSTAL_TILT_DEG)
    ax, ay, az = math.sin(tilt) * nx, math.sin(tilt) * ny, math.cos(tilt)
    return {
        "look": "crystal",
        "fill_color": CYAN,
        "center_mm": [ex + CRYSTAL_HALF_LENGTH * ax, ey + CRYSTAL_HALF_LENGTH * ay,
                      CRYSTAL_END_Z + CRYSTAL_HALF_LENGTH * az],
        "radius_mm": CRYSTAL_RADIUS,
        "half_length_mm": CRYSTAL_HALF_LENGTH,
        "tilt_deg": CRYSTAL_TILT_DEG,
        "tilt_toward_deg": math.degrees(math.atan2(ny, nx)),
    }


def features():
    return (
        [
            rock(center_mm=[-45000, 15000, 2000], radius_mm=1500, half_length_mm=1000),
            rock(center_mm=[-35000, 15000, 800], radius_mm=1000, half_length_mm=2500, tilt_deg=90,
                 tilt_toward_deg=30),
            rock(center_mm=[-45000, 0, 1500], radius_mm=1200, half_length_mm=1800, tilt_deg=35,
                 tilt_toward_deg=200),
            rock(center_mm=[-30000, -20000, -2500], radius_mm=4000, half_length_mm=0),
        ]
        + [trilithon(k) for k in range(5)]
        + [
            {
                "look": "rock",
                "fill_color": GREY,
                "blocks": [{"kind": "box", "center_mm": [0, 0, 300], "half_mm": [1500, 600, 300]}],
            },
            {
                "look": "cliff",
                "fill_color": BROWN,
                "points_mm": [list(p) for p in CLIFF_POINTS],
                "half_width_mm": CLIFF_HALF_WIDTH,
                "z_mm": CLIFF_Z,
            },
            crystal(),
        ]
    )


def build():
    manifest = {
        "name": "ubdev_rock_garden",
        "cell_size_mm": CELL_MM,
        "layers": [{"heightmap": "ubdev_rock_garden_layer0.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "features": features(),
        "spawn_zones": [
            {"shape": "circle", "center_mm": list(center), "radius_mm": radius, "team": team}
            for center, radius, team in SPAWNS
        ],
        "objectives": [],
    }
    return {
        "ubdev_rock_garden_layer0.png": png16(GRID_X, GRID_Y, 0),
        "ubdev_rock_garden.json": (json.dumps(manifest, indent=2) + "\n").encode(),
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
