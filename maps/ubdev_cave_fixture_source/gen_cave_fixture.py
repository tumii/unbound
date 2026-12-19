#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the frozen cave test fixture (a central cavern with multiple exits to
the surface) as authorable map source: three 16-bit grayscale PNG layers plus
a JSON manifest with a `regions` array, written next to this script.

Layer doctrine (bottom-up): layer 0 = cave floor (fully defined); layer 1 =
cave ceiling (mountain underside); layer 2 = mountain outer top. Layers 1 and
2 bound one slab (the mountain rock). Heights are total everywhere -- a
region masks a surface out, but the height data underneath stays a real,
interpolatable value, so every exit shaft is a circular VOID region through
the slab (`layer_gap`, base_layer 1) rather than a hole punched in the
heightmaps themselves. The cavern also carries two showcase solid regions: a
straight vertical side (floor-to-ceiling) and a half-height divider that
sections part of the interior without reaching the ceiling.

The cavern is bounded by rock, not by the map edge: past RIM_INNER the
ceiling curves down onto the floor, so the void between layers 0 and 1
pinches shut on layer PARITY alone -- no region, the pinch constraint's own
case.

Run from anywhere:  python3 maps/ubdev_cave_fixture_source/gen_cave_fixture.py
"""
import json
import math
import os
import struct
import zlib

MOON_AZIMUTH_DEG = 51
MOON_ELEVATION_DEG = 50
MOON_DIAMETER_DEG = 0
MOON_COLOR = [0.80, 0.86, 1.0]
MOON_INTENSITY = 0.6
MOON_AMBIENT = 0.65

W = H = 101
CELL_MM = 4000
CX = CY = (W - 1) / 2.0

# Exit shafts: (col, row, radius) in cells, converted to mm regions below.
CENTRAL_EXIT = (CX, CY, 12.0)
SIDE_EXITS = [(CX - 28, CY, 7.0), (CX + 28, CY, 7.0),
              (CX, CY - 28, 7.0), (CX, CY + 28, 7.0)]
EXITS = [CENTRAL_EXIT] + SIDE_EXITS


def radius(ix, iy):
    return math.hypot(ix - CX, iy - CY)


def floor_mm(ix, iy):
    # Gently varying cave floor, dipping to 0 in places (a legitimate height,
    # not a hole -- height 0 carries no special meaning anywhere anymore).
    return max(0, int(round(1200 + 1200 * math.sin(ix / 9.0) * math.cos(iy / 11.0))))


# The annulus over which the ceiling curves down onto the floor and shuts the
# cavern. Inside RIM_INNER is open cave; outside RIM_OUTER the two layers touch.
# RIM_INNER clears the outermost side shaft (centre 28 + radius 7 in cells),
# so no exit is ever swallowed by the closing rim.
RIM_INNER = 38.0
RIM_OUTER = 46.0


def rim_blend(ix, iy):
    # 0 in the open cavern, 1 where the ceiling has landed on the floor, with a
    # zero-derivative ease at both ends so the rock meets each surface
    # tangentially rather than creasing into it.
    t = (radius(ix, iy) - RIM_INNER) / (RIM_OUTER - RIM_INNER)
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def ceiling_mm(ix, iy):
    # Domed cavern ceiling: high (~24 m) at the centre, pinching to ~6 m, then
    # curving down onto the floor across the rim so the cavern is enclosed.
    # Computed everywhere, including under the exit shafts -- the regions
    # carve solidity out of this surface, the surface itself stays whole.
    dome = max(0.0, 1.0 - (radius(ix, iy) / 45.0) ** 2)
    cavern = 6000 + 18000 * dome
    floor = floor_mm(ix, iy)
    blend = rim_blend(ix, iy)
    # Never below the floor: the two faces are allowed to touch, never cross.
    return max(floor, int(round(cavern + (floor - cavern) * blend)))


def top_mm(ix, iy):
    # Mountain outer surface: a taller dome, above the ceiling everywhere.
    dome = max(0.0, 1.0 - (radius(ix, iy) / 60.0) ** 2)
    return int(round(40000 + 20000 * dome))


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", W, H, 16, 0, 0, 0, 0)  # 16-bit grayscale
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
    here = os.path.dirname(os.path.abspath(__file__))
    layer0 = [[floor_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer1 = [[ceiling_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    layer2 = [[top_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(here, "ubdev_cave_fixture_layer0.png"), layer0)
    write_png16(os.path.join(here, "ubdev_cave_fixture_layer1.png"), layer1)
    write_png16(os.path.join(here, "ubdev_cave_fixture_layer2.png"), layer2)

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

    # Vertical cavern side: a straight solid wall spanning the full floor-to-
    # ceiling gap, well clear of every shaft and inside RIM_INNER.
    regions.append({
        "shape": "wall",
        "sign": "solid",
        "extent": "layer_gap",
        "base_layer": 0,
        "from_mm": [-30000.0, -70000.0],
        "to_mm": [30000.0, -70000.0],
        "half_width_mm": 1500.0,
    })

    # Half-height divider: a solid wall standing 2.2 m above the floor,
    # sectioning part of the cavern's interior without reaching the ceiling
    # (cavern gap here is several metres tall).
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

    # One corner-triangle spawn zone per duelist team, fitted to the actual
    # walkable cave floor rather than the map's bounding box: the cavern is
    # circular, bounded by the closing rim (RIM_INNER..RIM_OUTER cells from
    # centre -- see rim_blend), not by the square map edge, so a zone placed
    # against the literal map corner would bake fine (the bake only checks the
    # zone's anchor) and then spawn players inside solid rock. Every vertex
    # here sits at radius <= 126491 mm from the origin, comfortably inside
    # RIM_INNER (38 * CELL_MM = 152000 mm) with a 25+ m margin; the whole
    # triangle then follows (a disk is convex, and distance-from-centre is
    # convex, so its max over a triangle is attained at a vertex). South
    # (team 1) and north (team 2), with the apex pointing at the centre: the south triangle's
    # apex sits at y = -75000 mm, clearing the solid wall at y = -70000 +- 1500 mm (the
    # wall's y-range never reaches past -68500 mm) by 6.5 m; the north
    # triangle mirrors it across y = 0. Neither triangle's x range (+-50000
    # mm) reaches the divider at x = 70000 mm.
    spawn_zones = [
        {
            "shape": "polygon",
            "points_mm": [[50000.0, -116000.0], [-50000.0, -116000.0], [0.0, -75000.0]],
            "team": 1,
        },
        {
            "shape": "polygon",
            "points_mm": [[-50000.0, 116000.0], [50000.0, 116000.0], [0.0, 75000.0]],
            "team": 2,
        },
    ]

    manifest = {
        "name": "ubdev_cave_fixture",
        "skybox": {"sun": {"azimuth_deg": MOON_AZIMUTH_DEG, "elevation_deg": MOON_ELEVATION_DEG,
                           "diameter_deg": MOON_DIAMETER_DEG, "color": MOON_COLOR,
                           "intensity": MOON_INTENSITY, "ambient": MOON_AMBIENT}},
        "cell_size_mm": CELL_MM,
        "refine": 4,
        "layers": [
            {"heightmap": "ubdev_cave_fixture_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "ubdev_cave_fixture_layer1.png", "z_zero_mm": 0, "z_step_mm": 1},
            {"heightmap": "ubdev_cave_fixture_layer2.png", "z_zero_mm": 0, "z_step_mm": 1},
        ],
        "spawn_layer": 0,
        "overview_layer": 2,
        "regions": regions,
        "spawn_zones": spawn_zones,
    }
    with open(os.path.join(here, "ubdev_cave_fixture.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print(f"wrote ubdev_cave_fixture.json + 3 PNG layers ({W}x{H}) to {here}")


if __name__ == "__main__":
    main()
