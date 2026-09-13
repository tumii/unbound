#!/usr/bin/env python3
"""Generates the slice-wars valley map: a single-layer terrain (a 16-bit
grayscale PNG heightmap) plus a JSON manifest declaring the five slice zones,
their linked spawn zones, the two flag stands and the two defending hills --
the map PLAN-slice-wars.md's `slice_wars` mode is built for.

North (+y) is team 1's end, south (-y) team 2's. The valley floor rises
quadratically from the centre line to both rims (x = +-60m); a hill sits at
each end (NW for team 1, SE for team 2), its flat plateau carrying the flag
stand, blending back into the valley floor by its own rim.

Run from anywhere: python3 maps/slice_valley_source/gen_slice_valley.py
"""
import json
import math
import os
import struct
import zlib

W = 61
H = 151
CELL_MM = 2000
CX = (W - 1) / 2.0
CY = (H - 1) / 2.0

VALLEY_RIM_HEIGHT_MM = 20000.0
HALF_WIDTH_MM = (W - 1) * CELL_MM / 2.0  # 60000

HILL_HEIGHT_MM = 12000.0
HILL_PLATEAU_RADIUS_MM = 8000.0
HILL_RADIUS_MM = 22000.0
NW_HILL_CENTER_MM = (-35000.0, 125000.0)
SE_HILL_CENTER_MM = (35000.0, -125000.0)

ZONE_COUNT = 5
ZONE_DEPTH_MM = 60000.0
SPAWN_RADIUS_MM = 8000.0
SPAWN_X_MM = 40000.0


def world_x_mm(ix):
    return (ix - CX) * CELL_MM


def world_y_mm(iy):
    return (iy - CY) * CELL_MM


def zone_center_y_mm(i):
    return 120000.0 - ZONE_DEPTH_MM * i


def floor_mm(x_mm):
    return VALLEY_RIM_HEIGHT_MM * (abs(x_mm) / HALF_WIDTH_MM) ** 2


def hill_add_mm(x_mm, y_mm, center_mm):
    r_mm = math.hypot(x_mm - center_mm[0], y_mm - center_mm[1])
    if r_mm <= HILL_PLATEAU_RADIUS_MM:
        return HILL_HEIGHT_MM
    if r_mm >= HILL_RADIUS_MM:
        return 0.0
    t = (r_mm - HILL_PLATEAU_RADIUS_MM) / (HILL_RADIUS_MM - HILL_PLATEAU_RADIUS_MM)
    smoothed = t * t * (3.0 - 2.0 * t)
    return HILL_HEIGHT_MM * (1.0 - smoothed)


def height_mm(x_mm, y_mm):
    hill = max(hill_add_mm(x_mm, y_mm, NW_HILL_CENTER_MM), hill_add_mm(x_mm, y_mm, SE_HILL_CENTER_MM))
    return int(round(floor_mm(x_mm) + hill))


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 16, 0, 0, 0, 0)
    # Rows written north-to-south (grid row H-1 first) so loadHeightmapPng's
    # flip-on-load reproduces this script's own grid row order exactly (see
    # map_compile_lib.cpp's writeHeightmapPng, the inverse of the same rule).
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[H - 1 - row][ix]) for ix in range(W))
        for row in range(H)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def zone(i):
    cy = zone_center_y_mm(i)
    y0 = cy - ZONE_DEPTH_MM / 2.0
    y1 = cy + ZONE_DEPTH_MM / 2.0
    return {
        "shape": "polygon",
        "points_mm": [
            [-HALF_WIDTH_MM, y0],
            [HALF_WIDTH_MM, y0],
            [HALF_WIDTH_MM, y1],
            [-HALF_WIDTH_MM, y1],
        ],
        "kind": "capture",
        "owner": 0,
        "name": f"slice_{i}",
    }


def spawn_zones_for(i):
    cy = zone_center_y_mm(i)
    return [
        {
            "shape": "circle",
            "center_mm": [-SPAWN_X_MM, cy],
            "radius_mm": SPAWN_RADIUS_MM,
            "team": 1,
            "zone": i,
        },
        {
            "shape": "circle",
            "center_mm": [SPAWN_X_MM, cy],
            "radius_mm": SPAWN_RADIUS_MM,
            "team": 2,
            "zone": i,
        },
    ]


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    heights = [[height_mm(world_x_mm(ix), world_y_mm(iy)) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "slice_valley_layer0.png"), heights)

    zones = [zone(i) for i in range(ZONE_COUNT)]
    spawn_zones = []
    for i in range(ZONE_COUNT):
        spawn_zones.extend(spawn_zones_for(i))

    manifest = {
        "name": "slice_valley",
        "cell_size_mm": CELL_MM,
        "layers": [
            {
                "heightmap": "slice_valley_layer0.png",
                "z_zero_mm": 0,
                "z_step_mm": 1,
                "fill_color": [0.40, 0.46, 0.36, 0.5],
                "grid_color": [0.6, 0.72, 0.55, 0.25],
                "height_line_color": [0.2, 0.24, 0.2, 0.4],
            }
        ],
        "zones": zones,
        "spawn_zones": spawn_zones,
        "objectives": [
            {
                "kind": "flag_stand",
                "team": 1,
                "position_mm": [NW_HILL_CENTER_MM[0], NW_HILL_CENTER_MM[1], 0],
                "ground_relative": True,
            },
            {
                "kind": "flag_stand",
                "team": 2,
                "position_mm": [SE_HILL_CENTER_MM[0], SE_HILL_CENTER_MM[1], 0],
                "ground_relative": True,
            },
        ],
    }

    with open(os.path.join(out_dir, "slice_valley.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(f"wrote {out_dir}/slice_valley.json + 1 PNG layer ({W}x{H}, {CELL_MM} mm cells)")


if __name__ == "__main__":
    main()
