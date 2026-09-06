#!/usr/bin/env python3
"""Generates the 2D tutorial course, second pass
(PLAN-improve-first-half-of-tutorial): a single 16-bit grayscale PNG
heightmap layer (stdlib only, the gen_testbed.py pattern) plus a JSON
manifest naming the course's TEN structures and one unbound spawn zone at
the start.

The terrain is a piecewise-linear profile z(x) (metres) plus a small
sinusoidal undulation z(x, y), masked flat over the structures and the
tuned ski/kicker/cliff chain -- the course runs along +x at y = 0, the
map's default Slice. World frame: 422 m x 82 m (211 x 41 cells of 2 m),
centred on (0, 0). Structure geometry (step/building/ramp/ledge/shore/
corridor/tunnel/arena) is written verbatim from the plan's course table --
see physics/tutorial_course.hpp for the coordinates read back by the
sim/director side; world/tutorial_map_test.cc pins the two against each
other.

The named constants below (RAMP_FOOT_X_M, RAMP_END_X_M, RAMP_END_Z_M,
KICKER_LIP_X_M, KICKER_LIP_Z_M, CLIFF_FOOT_X_M) are the knobs the plan's own
retune allowance lets the coder adjust to make the ski/kicker/jet chain
playable; any retune must be mirrored in tutorial_course.hpp's
k_valley_x_min_mm (= lip x + 2 m).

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

Z_ZERO_MM = -40000
Z_STEP_MM = 2

PLATEAU_Z_M = 20.0  # the starting plateau (x <= -150)
BOWL_Z_M = 12.0  # the bowl floor (-120..-90)
BOWL_EXIT_Z_M = 18.0  # the bowl's east lip, also the building's ground, flat to RAMP_FOOT_X_M
RAMP_FOOT_X_M = -18.0  # where the structure ramp's foot meets the terrain ramp
RAMP_END_X_M = 6.0  # terrain ramp: 12 m over 24 m (26.6 deg)
RAMP_END_Z_M = 6.0
KICKER_LIP_X_M = 14.0  # natural kicker: 4 m over 8 m (26.6 deg), lip at 10 m
KICKER_LIP_Z_M = 10.0
CLIFF_FOOT_X_M = 22.0  # cliff: 46 m over 8 m (~80 deg)
VALLEY_FLOOR_Z_M = -36.0  # flat to the platform face; x >= 50 stays -36 (under structures)
SHORE_X_M = 50.0  # where the valley floor ends and the shore_platform's face begins

UNDULATION_AMPLITUDE_M = 0.5
UNDULATION_WAVELENGTH_M = 24.0
UNDULATION_BLEND_M = 6.0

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

# Spans the undulation is masked flat over (mask(x) == 0 inside, smoothstepped
# to 1 over UNDULATION_BLEND_M at each edge): the step's own apron, the
# building ground + both ramps + kicker + cliff (the tuned ski chain runs on
# the pure profile), and everywhere under the ledge/shore/corridor/arena.
MASK_SPANS = [
    (-170.0, -158.0),
    (-72.0, CLIFF_FOOT_X_M),
    (SHORE_X_M - 4.0, None),  # open-ended: 0 forever past x = 46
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


def smoothstep(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def mask_one_span(x_m, a_m, b_m, width_m=UNDULATION_BLEND_M):
    """1 outside [a_m, b_m] (with a smoothstep ramp of width_m at each edge),
    0 inside. `b_m is None` means the span is open-ended: 0 for every x >= a_m,
    with only the left edge blended."""
    if b_m is None:
        if x_m >= a_m:
            return 0.0
        if x_m >= a_m - width_m:
            t = (x_m - (a_m - width_m)) / width_m
            return 1.0 - smoothstep(t)
        return 1.0
    if a_m <= x_m <= b_m:
        return 0.0
    if b_m < x_m <= b_m + width_m:
        t = (x_m - b_m) / width_m
        return smoothstep(t)
    if a_m - width_m <= x_m < a_m:
        t = (x_m - (a_m - width_m)) / width_m
        return 1.0 - smoothstep(t)
    return 1.0


def mask(x_m):
    m = 1.0
    for a_m, b_m in MASK_SPANS:
        m = min(m, mask_one_span(x_m, a_m, b_m))
    return m


def terrain_z_m(x_m, y_m):
    base = profile_z_m(x_m)
    undulation = (
        mask(x_m)
        * UNDULATION_AMPLITUDE_M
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


def wedge(center_mm, half_mm, yaw_deg=0.0):
    out = {"kind": "wedge", "center_mm": list(center_mm), "half_mm": list(half_mm)}
    if yaw_deg:
        out["yaw_deg"] = yaw_deg
    return out


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    floor = [[height_sample(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "tutorial_layer0.png"), floor)

    structures = [
        box((-164000, 0, 20400), (1000, 40000, 400)),  # step
        box((-40000, 0, 20000), (10000, 40000, 4000)),  # building (base lowered 2 m)
        # The structure ramp off the building's roof: rises along local +x, yawed 180 deg so
        # local +x = world -x -- 24 m at world x -30 (local +half_x) down to 18 m at world x -18
        # (local -half_x), landing exactly on the terrain ramp's own RAMP_FOOT_X_M knot.
        wedge((-24000, 0, 21000), (6000, 40000, 3000), yaw_deg=180.0),  # building_ramp
        box((50000, 0, 12000), (4000, 40000, 2000)),  # ledge (the 4 m overhang, x 46..54)
        # The wall face, the shore, the corridor and the arena floor: x 50..184, z -40..14.
        box((117000, 0, -13000), (67000, 40000, 27000)),  # shore_platform
        box((84000, 0, 17200), (16000, 40000, 1000)),  # corridor_roof
        box((67000, 0, 42100), (1000, 40000, 23900)),  # tunnel_wall (52 m above the ledge)
        box((99000, 0, 39100), (1000, 40000, 20900)),  # corridor_barrier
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
