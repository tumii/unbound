#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubdev_pipe_park" dev test map: a flat 200 m x 200 m floor with one of each pipe shape
the map format offers for skiing, all with a 6 m ride radius, a 0.3 m wall and a 180 degree
sweep centred below the axis:

- a 120 m half-pipe sloped 1/3 (rising toward +y), its low end resting on the floor, with a box
  deck at its top end to start from;
- an L chain: 30 m straight, a 90 degree left corner of centreline radius 20 m, 30 m straight;
- a U chain: 30 m straight, a 180 degree left corner of centreline radius 30 m, 30 m straight;
- a 60 m straight with "bowl_ends": "both".

Every level pipe sits with the outside of its wall on the floor (axis 6.3 m up). Chain pieces
are placed end to end along their travel direction, each corner turning left
(counter-clockwise seen from +z), so the bake's join pass joins them.

Frame: +x east, +y north, the map centre at (0, 0); a heading h is the travel direction's angle
from +x, counter-clockwise. An arc travelling along h has yaw h - 90 degrees (its local +y is the
travel direction); a left corner entered along h has yaw h - 90 degrees and its centre R to the
left of the entry point.

Outputs (next to this script, byte-identical on every run): ubdev_pipe_park.json and
ubdev_pipe_park_layer0.png. Run from anywhere: python3 maps/ubdev_pipe_park_source/gen_pipe_park.py
"""
import json
import math
import os
import struct
import zlib

GRID = 201
CELL_MM = 1000

RIDE_RADIUS_MM = 6000
WALL_MM = 300
AXIS_Z_MM = RIDE_RADIUS_MM + WALL_MM
SWEEP_DEG = 180
SWEEP_START_DEG = -90

SLOPE = 1.0 / 3.0
SLOPED_LENGTH_MM = 120000
SLOPED_X_MM = -70000
DECK_LENGTH_MM = 10000

CHAIN_STRAIGHT_MM = 30000
L_START_MM = (0, -90000)
L_CORNER_RADIUS_MM = 20000
U_START_MM = (10000, -20000)
U_CORNER_RADIUS_MM = 30000

BOWL_STRAIGHT_MM = 60000
BOWL_X_MM = 75000

SPAWNS = [((40000, -60000), 1), ((20000, 60000), 2)]
SPAWN_RADIUS_MM = 3000


def heading_dir(heading_deg):
    a = math.radians(heading_deg)
    return math.cos(a), math.sin(a)


def cross_section():
    return {
        "radius_mm": RIDE_RADIUS_MM,
        "thickness_mm": WALL_MM,
        "sweep_deg": SWEEP_DEG,
        "sweep_start_deg": SWEEP_START_DEG,
    }


def straight(start, heading_deg, length_mm, z_mm=AXIS_Z_MM):
    """The arc record travelling `length_mm` from `start` along `heading_deg`, and its end point."""
    dx, dy = heading_dir(heading_deg)
    end = (start[0] + dx * length_mm, start[1] + dy * length_mm)
    record = {
        "kind": "arc",
        "center_mm": [round((start[0] + end[0]) / 2), round((start[1] + end[1]) / 2), z_mm],
        "yaw_deg": heading_deg - 90,
        "length_mm": length_mm,
    }
    record.update(cross_section())
    return record, end


def left_corner(start, heading_deg, radius_mm, bend_deg):
    """The bend record turning left by `bend_deg` from `start` along `heading_deg`, its end point
    and the heading leaving it."""
    yaw_deg = heading_deg - 90
    ux, uy = heading_dir(yaw_deg)
    center = (start[0] - radius_mm * ux, start[1] - radius_mm * uy)
    ex, ey = heading_dir(yaw_deg + bend_deg)
    end = (center[0] + radius_mm * ex, center[1] + radius_mm * ey)
    record = {
        "kind": "bend",
        "center_mm": [round(center[0]), round(center[1]), AXIS_Z_MM],
        "yaw_deg": yaw_deg,
        "bend_radius_mm": radius_mm,
        "bend_deg": bend_deg,
    }
    record.update(cross_section())
    return record, (round(end[0]), round(end[1])), heading_deg + bend_deg


def chain(start, radius_mm, bend_deg):
    first, corner_start = straight(start, 90, CHAIN_STRAIGHT_MM)
    corner, corner_end, heading = left_corner(corner_start, 90, radius_mm, bend_deg)
    second, _ = straight(corner_end, heading, CHAIN_STRAIGHT_MM)
    return [first, corner, second]


def sloped_pipe():
    low_axis_mm = AXIS_Z_MM
    center_z_mm = low_axis_mm + SLOPE * SLOPED_LENGTH_MM / 2
    record, _ = straight((SLOPED_X_MM, -SLOPED_LENGTH_MM / 2), 90, SLOPED_LENGTH_MM,
                         round(center_z_mm))
    record["slope"] = SLOPE
    top_floor_mm = round(low_axis_mm + SLOPE * SLOPED_LENGTH_MM - RIDE_RADIUS_MM)
    deck = {
        "kind": "box",
        "center_mm": [SLOPED_X_MM, SLOPED_LENGTH_MM / 2 + DECK_LENGTH_MM / 2, top_floor_mm / 2],
        "half_mm": [RIDE_RADIUS_MM, DECK_LENGTH_MM / 2, top_floor_mm / 2],
    }
    return [record, deck]


def bowl_straight():
    record, _ = straight((BOWL_X_MM, -BOWL_STRAIGHT_MM / 2), 90, BOWL_STRAIGHT_MM)
    record["bowl_ends"] = "both"
    return [record]


def write_png16(path, samples):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", GRID, GRID, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[GRID - 1 - row][ix]) for ix in range(GRID))
        for row in range(GRID)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))
    write_png16(os.path.join(out_dir, "ubdev_pipe_park_layer0.png"), [[0] * GRID for _ in range(GRID)])

    structures = sloped_pipe()
    structures += chain(L_START_MM, L_CORNER_RADIUS_MM, 90)
    structures += chain(U_START_MM, U_CORNER_RADIUS_MM, 180)
    structures += bowl_straight()

    manifest = {
        "name": "ubdev_pipe_park",
        "cell_size_mm": CELL_MM,
        "layers": [{"heightmap": "ubdev_pipe_park_layer0.png", "z_zero_mm": 0, "z_step_mm": 1}],
        "structures": structures,
        "spawn_zones": [
            {"shape": "circle", "center_mm": list(center), "radius_mm": SPAWN_RADIUS_MM, "team": team}
            for center, team in SPAWNS
        ],
        "objectives": [],
    }
    with open(os.path.join(out_dir, "ubdev_pipe_park.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
