#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
mountain outer top. Layer 1's CEILING_Z_ZERO_MM offset is a harmless offset
-- heights are total on every layer, so it decodes to the same heights either
way; it is kept only so the PNG pixel values stay comparable across regens.

Run from anywhere: python3 maps/ubdev_testbed_source/gen_testbed.py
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

    write_png16(os.path.join(out_dir, "ubdev_testbed_layer0.png"), floor)
    write_png16(os.path.join(out_dir, "ubdev_testbed_layer1.png"), ceiling)
    write_png16(os.path.join(out_dir, "ubdev_testbed_layer2.png"), top)

    # Region centers, in world millimetres (map center at world (0,0)); kept
    # well inside RIM_INNER (34 m radius) so no region ever touches the closing
    # rim.
    shaft_center = (-15000.0, 0.0)
    shaft_radius = 6000.0
    side_wall_x = 15000.0
    side_wall_y0, side_wall_y1 = -18000.0, 18000.0
    divider_y = -14000.0
    divider_x0, divider_x1 = -9000.0, 9000.0

    # Spawn zones, sized against server/spawn_select.hpp's minEnemyClearanceMm()
    # (currently 6000mm, the mortar's blast radius -- the largest of the three
    # explosive kinds in physics/projectile.hpp): a zone whose radius is at or
    # below that clearance leaves selectSpawn's search zero room to relocate a
    # duelist away from a camping enemy, so a zone should clear it with real margin wherever the
    # map's own geometry allows.
    #
    # That geometry is NOT symmetric, so neither is the sizing. The walkable
    # disk is RIM_INNER (17 cells = 34000mm) radius; side_wall_x = 15000mm
    # splits it into team 1's west half and team 2's east half. West is roomy:
    # its only obstacle is the shaft (centre -15000mm, radius 6000mm), so its
    # three zones take radius 10500mm, over 1.75x minEnemyClearanceMm(). East
    # is genuinely tight -- squeezed between the wall and the rim, which
    # curves inward away from the equator -- so it gets only two zones, at
    # 7300mm (a search bisection: 3 zones cap out around 6400mm there, worse
    # than 2 at 7300mm). Every centre below clears the rim, the wall, the
    # shaft (west only), and every other zone on its own side by a positive
    # margin -- verified by script, not by hand.
    team1_centers_mm = [(-13000.0, -17500.0), (2500.0, 21500.0), (2500.0, -1000.0)]
    team1_radius_mm = 10500.0
    team2_centers_mm = [(24200.0, -8000.0), (24200.0, 8000.0)]
    team2_radius_mm = 7300.0

    def spawn_zones(centers_mm, team, radius_mm):
        return [
            {"shape": "circle", "center_mm": [cx, cy], "radius_mm": radius_mm, "team": team}
            for cx, cy in centers_mm
        ]

    manifest = {
        "name": "ubdev_testbed",
        "cell_size_mm": CELL_MM,
        "refine": 2,
        "layers": [
            {"heightmap": "ubdev_testbed_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "ubdev_testbed_layer1.png", "z_zero_mm": CEILING_Z_ZERO_MM, "z_step_mm": 1},
            {"heightmap": "ubdev_testbed_layer2.png", "z_zero_mm": 0, "z_step_mm": 1},
        ],
        "spawn_layer": 0,
        "overview_layer": 2,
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
        "spawn_zones": spawn_zones(team1_centers_mm, 1, team1_radius_mm)
        + spawn_zones(team2_centers_mm, 2, team2_radius_mm),
        "objectives": [],
        # A demo sign above the map centre, between the floor (about 1.5 m there) and the
        # ceiling layer (about 6 m): 2 m letters turning to face the camera.
        "signs": [{"text": "TESTBED", "position_mm": [0.0, 0.0, 4000.0], "height_mm": 2000.0}],
        # One demo paint per layer: a red circle (r 6 m) on the slab top, a brown polygon with an
        # outward semicircle (r 6 m, apex at y = +2 m) on the cavern floor north of the solid wall,
        # and a blue circle (r 3 m) on the cavern ceiling. Outlines run counter-clockwise, so a
        # positive arc_deg bulges outward.
        "terrain_paints": [
            {
                "layers": [2],
                "points_mm": [[2000.0, 8000.0], [14000.0, 8000.0]],
                "arc_deg": [180.0, 180.0],
                "fill_color": [0.80, 0.20, 0.15, 1.0],
                "grid_color": [0.45, 0.08, 0.05, 1.0],
            },
            {
                "layers": [0],
                "points_mm": [
                    [-6000.0, -10000.0],
                    [6000.0, -10000.0],
                    [6000.0, -4000.0],
                    [-6000.0, -4000.0],
                ],
                "arc_deg": [0.0, 0.0, 180.0, 0.0],
                "fill_color": [0.45, 0.30, 0.16, 1.0],
                "grid_color": [0.30, 0.18, 0.08, 1.0],
            },
            {
                "layers": [1],
                "points_mm": [[3000.0, 10000.0], [9000.0, 10000.0]],
                "arc_deg": [180.0, 180.0],
                "fill_color": [0.15, 0.35, 0.85, 1.0],
                "grid_color": [0.08, 0.20, 0.55, 1.0],
            },
        ],
    }

    with open(os.path.join(out_dir, "ubdev_testbed.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(f"wrote {out_dir}/ubdev_testbed.json + 3 PNG layers ({W}x{H}, {CELL_MM} mm cells)")


if __name__ == "__main__":
    main()
