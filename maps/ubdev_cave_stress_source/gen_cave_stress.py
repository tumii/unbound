#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the stress-test variant of the cave map: identical heightmaps and
regions, but spawn zones enlarged to cover roughly 1/3 of the playable disk
each (two 120-degree wedges for teams 1 and 2, the remaining third neutral).
Designed for 64-player stress testing where the original small corner-triangle
zones would stack players on top of each other.

Run from anywhere:  python3 maps/ubdev_cave_stress_source/gen_cave_stress.py
"""
import json
import math
import os
import struct
import zlib

W = H = 101
CELL_MM = 4000
CX = CY = (W - 1) / 2.0

CENTRAL_EXIT = (CX, CY, 12.0)
SIDE_EXITS = [(CX - 28, CY, 7.0), (CX + 28, CY, 7.0),
              (CX, CY - 28, 7.0), (CX, CY + 28, 7.0)]
EXITS = [CENTRAL_EXIT] + SIDE_EXITS


def radius(ix, iy):
    return math.hypot(ix - CX, iy - CY)


def floor_mm(ix, iy):
    return max(0, int(round(1200 + 1200 * math.sin(ix / 9.0) * math.cos(iy / 11.0))))


RIM_INNER = 38.0
RIM_OUTER = 46.0


def rim_blend(ix, iy):
    t = (radius(ix, iy) - RIM_INNER) / (RIM_OUTER - RIM_INNER)
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def ceiling_mm(ix, iy):
    dome = max(0.0, 1.0 - (radius(ix, iy) / 45.0) ** 2)
    cavern = 6000 + 18000 * dome
    floor = floor_mm(ix, iy)
    blend = rim_blend(ix, iy)
    return max(floor, int(round(cavern + (floor - cavern) * blend)))


def top_mm(ix, iy):
    dome = max(0.0, 1.0 - (radius(ix, iy) / 60.0) ** 2)
    return int(round(40000 + 20000 * dome))


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[H - 1 - row][ix]) for ix in range(W))
        for row in range(H)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def wedge_polygon_mm(start_deg, end_deg, radius_mm, steps=8):
    """Build a polygon approximating a circular-sector wedge from start_deg to
    end_deg at the given radius. Centre is at (0, 0). Returns a list of
    [x_mm, y_mm] points."""
    points = [[0.0, 0.0]]
    for i in range(steps + 1):
        angle = math.radians(start_deg + (end_deg - start_deg) * i / steps)
        points.append([radius_mm * math.cos(angle), radius_mm * math.sin(angle)])
    return points


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    layer0 = [[floor_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer1 = [[ceiling_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer2 = [[top_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(here, "ubdev_cave_stress_layer0.png"), layer0)
    write_png16(os.path.join(here, "ubdev_cave_stress_layer1.png"), layer1)
    write_png16(os.path.join(here, "ubdev_cave_stress_layer2.png"), layer2)

    regions = []
    for hx, hy, hr in EXITS:
        regions.append({
            "shape": "circle",
            "sign": "void",
            "extent": "layer_gap",
            "base_layer": 1,
            "center_mm": [(hx - CX) * CELL_MM, (hy - CY) * CELL_MM],
            "radius_mm": hr * CELL_MM,
        })

    regions.append({
        "shape": "wall",
        "sign": "solid",
        "extent": "layer_gap",
        "base_layer": 0,
        "from_mm": [-30000.0, -70000.0],
        "to_mm": [30000.0, -70000.0],
        "half_width_mm": 1500.0,
    })

    regions.append({
        "shape": "wall",
        "sign": "solid",
        "extent": "layer_offset",
        "base_layer": 0,
        "z_min_mm": 0.0,
        "z_max_mm": 2200.0,
        "from_mm": [70000.0, -30000.0],
        "to_mm": [70000.0, 30000.0],
        "half_width_mm": 600.0,
    })

    # Enlarged spawn zones: two 120-degree wedges of the playable disk.
    # Use a radius slightly inside RIM_INNER to keep all vertices walkable.
    spawn_radius_mm = (RIM_INNER - 2) * CELL_MM  # 36 cells = 144 m

    # Team 1 (red): the "west" third, 150 to 270 degrees.
    # Team 2 (blue): the "east" third, -30 to 90 degrees.
    spawn_zones = [
        {
            "shape": "polygon",
            "points_mm": wedge_polygon_mm(150, 270, spawn_radius_mm),
            "team": 1,
        },
        {
            "shape": "polygon",
            "points_mm": wedge_polygon_mm(-30, 90, spawn_radius_mm),
            "team": 2,
        },
    ]

    manifest = {
        "name": "ubdev_cave_stress",
        "cell_size_mm": CELL_MM,
        "refine": 4,
        "layers": [
            {"heightmap": "ubdev_cave_stress_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "ubdev_cave_stress_layer1.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "ubdev_cave_stress_layer2.png", "z_zero_mm": 0, "z_step_mm": 1},
        ],
        "spawn_layer": 0,
        "overview_layer": 2,
        "regions": regions,
        "spawn_zones": spawn_zones,
    }
    with open(os.path.join(here, "ubdev_cave_stress.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print(f"wrote ubdev_cave_stress.json + 3 PNG layers ({W}x{H}) to {here}")


if __name__ == "__main__":
    main()
