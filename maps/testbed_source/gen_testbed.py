#!/usr/bin/env python3
"""Generates the region-volume testbed map: authorable source (three 16-bit
grayscale PNG layers + a JSON manifest with a `regions` array), written next to
this script. Small and deliberately built to show every region/renderer
feature exactly once:

  - a circular VOID shaft (layer_gap) through the slab, over HILLY ground --
    the case straight wall panels could not meet (curved floor/ceiling both).
  - a straight solid WALL region (layer_gap) as one vertical side of the
    cavern -- a side that isn't terrain at all.
  - a half-height solid WALL region (layer_offset) as a divider standing free
    of either face.
  - a converging rim closing the cavern at the map edge from layer PARITY
    alone (no region) -- the pinch constraint's case.
  - one team spawn zone per duelist team, on opposite sides of the solid side
    wall, so a two-team match starts with each side in its own half.

Layer doctrine (bottom-up, matching gen_cave.py): layer 0 = hilly ground
(fully defined); layer 1 = cave ceiling / mountain underside; layer 2 =
mountain outer top. Layer 1's CEILING_Z_ZERO_MM offset is a harmless leftover
from before heights were total on every layer -- it decodes to the same
heights either way, kept only so the PNG pixel values stay comparable to the
next regen.

Run from anywhere: python3 maps/testbed_source/gen_testbed.py
"""
import json
import math
import os
import struct
import zlib

W = H = 41
CELL_MM = 2000
CX = CY = (W - 1) / 2.0
HALF_EXTENT_MM = (W - 1) * CELL_MM / 2.0

CEILING_Z_ZERO_MM = -1
SLAB_THICKNESS_MM = 1500  # top layer sits this far above the ceiling, always

# The annulus over which the ceiling curves down onto the floor and closes the
# cavern -- pure layer parity, no region (the pinch constraint's own case).
RIM_INNER = 17.0
RIM_OUTER = 19.5


def world_mm(ix, cx):
    return (ix - cx) * CELL_MM


def floor_mm(ix, iy):
    # Hilly ground: the case a straight wall panel cannot meet in x, y AND z.
    return max(0, int(round(1000 + 700 * math.sin(ix / 5.0) * math.cos(iy / 6.0))))


def radius_cells(ix, iy):
    return math.hypot(ix - CX, iy - CY)


def rim_blend(ix, iy):
    t = (radius_cells(ix, iy) - RIM_INNER) / (RIM_OUTER - RIM_INNER)
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def ceiling_mm(ix, iy):
    floor = floor_mm(ix, iy)
    cavern = floor + 4500  # a comfortably tall cavern in the interior
    blend = rim_blend(ix, iy)
    return max(floor, int(round(cavern + (floor - cavern) * blend)))


def top_mm(ix, iy):
    return ceiling_mm(ix, iy) + SLAB_THICKNESS_MM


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


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    floor = [[floor_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    ceiling = [[ceiling_mm(ix, iy) - CEILING_Z_ZERO_MM for ix in range(W)] for iy in range(H)]
    top = [[top_mm(ix, iy) for ix in range(W)] for iy in range(H)]

    write_png16(os.path.join(out_dir, "testbed_layer0.png"), floor)
    write_png16(os.path.join(out_dir, "testbed_layer1.png"), ceiling)
    write_png16(os.path.join(out_dir, "testbed_layer2.png"), top)

    # Region centers, in world millimetres (map center at world (0,0)); kept
    # well inside RIM_INNER (34 m radius) so no region ever touches the closing
    # rim.
    shaft_center = (-15000.0, 0.0)
    shaft_radius = 6000.0
    side_wall_x = 15000.0
    side_wall_y0, side_wall_y1 = -18000.0, 18000.0
    divider_y = -14000.0
    divider_x0, divider_x1 = -9000.0, 9000.0

    # One spawn zone per duelist team, kept clear of every region and well
    # inside the closing rim; the solid side wall stands between them.
    zone_radius = 4000.0
    zone_y = 10000.0
    team1_x, team2_x = -24000.0, 24000.0

    manifest = {
        "name": "testbed",
        "cell_size_mm": CELL_MM,
        "layers": [
            {"heightmap": "testbed_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "testbed_layer1.png", "z_zero_mm": CEILING_Z_ZERO_MM, "z_step_mm": 1},
            {"heightmap": "testbed_layer2.png", "z_zero_mm": 0, "z_step_mm": 1},
        ],
        "regions": [
            {
                "shape": "circle",
                "sign": "void",
                "extent": "layer_gap",
                "base_layer": 1,
                "center_mm": [shaft_center[0], shaft_center[1]],
                "radius_mm": shaft_radius,
            },
            {
                "shape": "wall",
                "sign": "solid",
                "extent": "layer_gap",
                "base_layer": 0,
                "from_mm": [side_wall_x, side_wall_y0],
                "to_mm": [side_wall_x, side_wall_y1],
                "half_width_mm": 800.0,
            },
            {
                "shape": "wall",
                "sign": "solid",
                "extent": "layer_offset",
                "base_layer": 0,
                "z_min_mm": 0.0,
                "z_max_mm": 2200.0,
                "from_mm": [divider_x0, divider_y],
                "to_mm": [divider_x1, divider_y],
                "half_width_mm": 600.0,
            },
        ],
        "spawn_zones": [
            {
                "shape": "circle",
                "center_mm": [team1_x, zone_y],
                "radius_mm": zone_radius,
                "team": 1,
            },
            {
                "shape": "circle",
                "center_mm": [team2_x, zone_y],
                "radius_mm": zone_radius,
                "team": 2,
            },
        ],
        "objectives": [],
    }

    with open(os.path.join(out_dir, "testbed.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(f"wrote {out_dir}/testbed.json + 3 PNG layers ({W}x{H}, {CELL_MM} mm cells)")


if __name__ == "__main__":
    main()
