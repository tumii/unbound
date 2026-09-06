#!/usr/bin/env python3
"""Generates the 2D tutorial course, third pass (PLAN-tutorial-playtest-findings finding 7): a
single 16-bit grayscale PNG heightmap layer (stdlib only, the gen_testbed.py pattern) plus a JSON
manifest naming the course's structures and one unbound spawn zone at the start.

The terrain is a piecewise-linear profile z(x) (metres) plus a sinusoidal undulation z(x, y),
applied EVERYWHERE (no masked-flat spans any more -- the course runs along +x at y = 0, the map's
default Slice, over flowing hills the whole way, including under the house and along the tuned
ski/kicker/cliff chain). World frame: 422 m x 82 m (211 x 41 cells of 2 m), centred on (0, 0).
Structure geometry (step/house/ledge/shore walls+plate/corridor/tunnel/arena) is written verbatim
from the plan's course table -- see physics/tutorial_course.hpp for the coordinates read back by
the sim/director side; world/tutorial_map_test.cc pins the two against each other.

The house just stands on the terrain (no structure ramp down from its roof): the player jets
straight onto the roof and free-falls/jumps back off it onto the terrain ramp below. Past the
kicker's lip the cliff drops into a valley floor more than 50 m deeper than the lip -- the shore
the player lands on is a thin plate resting on two tall wall pylons rising from that valley floor,
with the plate overhanging both (a straight-up jet from the open valley floor between the pylons
has far too much height to close).

The named constants below (RAMP_FOOT_X_M, RAMP_END_X_M, RAMP_END_Z_M, KICKER_LIP_X_M,
KICKER_LIP_Z_M, CLIFF_FOOT_X_M, VALLEY_FLOOR_Z_M) are the knobs the plan's own retune allowance
lets the coder adjust to make the ski/kicker/jet chain playable; any retune must be mirrored in
tutorial_course.hpp's k_valley_x_min_mm (= lip x + 2 m).

Run from anywhere: python3 maps/tutorial_source/gen_tutorial.py
"""
import json
import math
import os
import struct
import zlib

W = 211
H = 41
CELL_MM = 2000
CX = (W - 1) / 2.0
CY = (H - 1) / 2.0

Z_ZERO_MM = -50000
Z_STEP_MM = 2

PLATEAU_Z_M = 20.0  # the starting plateau (x <= -150)
BOWL_Z_M = 12.0  # the bowl floor (-120..-90)
BOWL_EXIT_Z_M = 18.0  # the bowl's east lip, also the house's ground, flat to RAMP_FOOT_X_M
RAMP_FOOT_X_M = -18.0  # where the terrain ramp starts, right past the house's footprint
RAMP_END_X_M = 6.0  # terrain ramp: 12 m over 24 m (26.6 deg)
RAMP_END_Z_M = 6.0
KICKER_LIP_X_M = 14.0  # natural kicker: 4 m over 8 m (26.6 deg), lip at 10 m
KICKER_LIP_Z_M = 10.0
CLIFF_FOOT_X_M = 22.0  # cliff: 56 m over 8 m (~82 deg)
VALLEY_FLOOR_Z_M = -41.0  # more than 50 m below the kicker's lip (10 - (-41) == 51)
SHORE_X_M = 50.0  # where the valley floor ends and the ledge's own face begins

UNDULATION_AMPLITUDE_M = 0.5
UNDULATION_WAVELENGTH_M = 24.0

# (x metres, z metres) knots for the walkable terrain; linear between
# consecutive pairs, clamped outside the first/last.
PROFILE_KNOTS = [
    (-150.0, PLATEAU_Z_M),
    (-120.0, BOWL_Z_M),
    (-90.0, BOWL_Z_M),
    (-70.0, BOWL_EXIT_Z_M),
    (RAMP_FOOT_X_M, BOWL_EXIT_Z_M),
    (RAMP_END_X_M, RAMP_END_Z_M),
    (KICKER_LIP_X_M, KICKER_LIP_Z_M),
    (CLIFF_FOOT_X_M, VALLEY_FLOOR_Z_M),
    (SHORE_X_M, VALLEY_FLOOR_Z_M),
]


def profile_z_m(x_m):
    if x_m <= PROFILE_KNOTS[0][0]:
        return PROFILE_KNOTS[0][1]
    if x_m >= PROFILE_KNOTS[-1][0]:
        return PROFILE_KNOTS[-1][1]
    for (x0, z0), (x1, z1) in zip(PROFILE_KNOTS, PROFILE_KNOTS[1:]):
        if x0 <= x_m <= x1:
            t = (x_m - x0) / (x1 - x0)
            return z0 + t * (z1 - z0)
    return PROFILE_KNOTS[-1][1]


def terrain_z_m(x_m, y_m):
    base = profile_z_m(x_m)
    undulation = (
        UNDULATION_AMPLITUDE_M
        * math.sin(2.0 * math.pi * x_m / UNDULATION_WAVELENGTH_M)
        * math.cos(2.0 * math.pi * y_m / UNDULATION_WAVELENGTH_M)
    )
    return base + undulation


def world_x_mm(ix):
    return (ix - CX) * CELL_MM


def world_y_mm(iy):
    return (iy - CY) * CELL_MM


def height_sample(ix, iy):
    z_mm = terrain_z_m(world_x_mm(ix) / 1000.0, world_y_mm(iy) / 1000.0) * 1000.0
    sample = round((z_mm - Z_ZERO_MM) / Z_STEP_MM)
    return max(0, min(65535, sample))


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


def box(center_mm, half_mm):
    return {"kind": "box", "center_mm": list(center_mm), "half_mm": list(half_mm)}


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    floor = [[height_sample(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "tutorial_layer0.png"), floor)

    structures = [
        box((-164000, 0, 20400), (1000, 40000, 400)),  # step
        box((-40000, 0, 20000), (10000, 40000, 4000)),  # house (stands on the terrain, no ramp)
        box((50000, 0, 12000), (4000, 40000, 2000)),  # ledge (the 4 m overhang, x 46..54)
        # The far shore: two tall wall pylons rising from the valley floor (-41 m) up to the
        # shore plate's own underside (10 m), plus the plate itself (10..14 m) spanning the whole
        # shore/corridor/arena run and overhanging both pylons by a wide margin. The near pylon
        # sits at x 96..104 (under the room, well past x ~66 where an unpowered ski-launch from
        # the kicker actually settles onto the open valley floor) so that fall never clips a
        # pylon's face mid-air -- only the thin plate spans the shore between the cliff and it.
        box((100000, 0, -15500), (4000, 40000, 25500)),  # shore_wall_near
        box((176000, 0, -15500), (4000, 40000, 25500)),  # shore_wall_far
        box((119000, 0, 12000), (65000, 40000, 2000)),  # shore_plate (x 54..184, top 14 m)
        box((84000, 0, 17200), (16000, 40000, 1000)),  # corridor_roof -- the room's low ceiling
        box((67000, 0, 42100), (1000, 40000, 23900)),  # tunnel_wall (the room's near cliff face)
        box((99000, 0, 39100), (1000, 40000, 20900)),  # corridor_barrier (the room's far face)
        box((140000, 0, 35000), (40000, 40000, 1000)),  # arena_roof
        box((182000, 0, 24000), (2000, 40000, 10000)),  # arena_wall
    ]

    manifest = {
        "name": "tutorial",
        "cell_size_mm": CELL_MM,
        "layers": [
            {"heightmap": "tutorial_layer0.png", "z_zero_mm": Z_ZERO_MM, "z_step_mm": Z_STEP_MM},
        ],
        "structures": structures,
        "spawn_zones": [
            {"shape": "circle", "center_mm": [-190000, 0], "radius_mm": 6000, "team": 0},
        ],
        "objectives": [],
    }

    with open(os.path.join(out_dir, "tutorial.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")

    print(f"wrote {out_dir}/tutorial.json + 1 PNG layer ({W}x{H}, {CELL_MM} mm cells)")


if __name__ == "__main__":
    main()
