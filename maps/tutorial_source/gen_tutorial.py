#!/usr/bin/env python3
"""Generates the 2D tutorial course (PLAN-tutorial-map): a single 16-bit
grayscale PNG heightmap layer (stdlib only, the gen_testbed.py pattern) plus a
JSON manifest naming the course's NINE structures and one unbound spawn
zone at the start. Nine, not the plan's original seven: (1) a terrain
heightfield ramp is walkable at ANY slope in this engine (physics_world.cpp
never caps terrain by angle, unlike a structure's side face), so the valley's
far exit needed a genuine wall structure (shore_wall) instead of a graded
terrain rise, or a light suit could simply ski straight across the gap; (2)
fix round 2 (developer decision) added valley_roof, a low ceiling directly
over the valley's jet-height acceptance test point (x 30 m) -- see both
structures' own comments below for why NEITHER alone can do this job: a
single wall tall enough to cap the ground-effect-boosted straight-up jet
peak (~32.4 m, PLAN-tutorial-map fix round 2) also blocks the legitimate
kicker+ski+jet crossing, which is itself only ~22 m up by the time it
reaches the wall's position -- there is no single height that is both above
the straight-up peak and below the crossing's own clearance there.

The terrain is a 1D profile z(x) (metres, piecewise-linear between named
knots below), extruded flat along y -- the course runs along +x at y = 0, the
map's default Slice. World frame: 420 m x 80 m (211 x 41 cells of 2 m),
centred on (0, 0). Structure geometry (steps/building/kicker/corridor/arena)
is written verbatim from the plan's course table -- see
physics/tutorial_course.hpp for the coordinates read back by the sim/director
side; world/tutorial_map_test.cc pins the two against each other.

The named constants below (RAMP_TOP_Z_M, RAMP_END_X_M, KICKER_RISE_M,
VALLEY_FLOOR_Z_M, SHORE_X_M, SHORE_Z_M, SHORE_WALL_TOP_Z_M,
VALLEY_ROOF_Z_M) are the knobs a physics tuning pass may need to retune to
make the ski/kicker/jet chain playable; any retune must be mirrored in
tutorial_course.hpp's constants.

Run from anywhere: python3 maps/tutorial_source/gen_tutorial.py
"""
import json
import os
import struct
import zlib

W = 211
H = 41
CELL_MM = 2000
CX = (W - 1) / 2.0
CY = (H - 1) / 2.0

STEP_TOP_Z_M = 20.8  # the 0.8m step's top, on the flat starting plateau
PLATEAU_Z_M = 20.0  # the starting plateau (x <= -150)
BOWL_Z_M = 12.0  # the bowl floor (-120..-90)
BOWL_EXIT_Z_M = 18.0  # the bowl's east lip, also the building's ground (-70..-32)
RAMP_TOP_Z_M = 24.0  # the plateau behind/above the building (-30..-24)
RAMP_END_X_M = 6.0  # where the descent ramp ends (also the kicker's base)
RAMP_END_Z_M = 6.0  # the kicker's base height
KICKER_END_X_M = 16.0  # where the kicker's flat base strip ends
VALLEY_FLOOR_Z_M = 0.0  # the valley floor (18..50)
SHORE_WALL_X_MIN_M = 50.0  # the shore wall's near (valley-side) face
SHORE_X_M = 54.0  # the shore wall's far face -- where the far shore begins
SHORE_Z_M = 14.0  # the far shore / corridor / arena floor height (unchanged by the wall's height)
KICKER_RISE_M = 4.0  # the kicker wedge's own rise (6m -> 10m), matches its half_z * 2

# The wall's own TOP -- unchanged at the far shore's own floor height. Fix round 2 tried raising
# THIS to clear the ground-effect-boosted straight-up jet peak (~32.4 m) and found it cannot work:
# a legitimate kicker+ski+jet crossing is itself only ~22 m up by the time it reaches x 50..54 (a
# scratch measurement, not committed), so any wall tall enough to block the straight-up peak also
# blocks the crossing. See VALLEY_ROOF_Z_M below for the fix that actually landed.
SHORE_WALL_TOP_Z_M = 14.0
SHORE_WALL_HALF_Z_MM = SHORE_WALL_TOP_Z_M * 500.0  # half of SHORE_WALL_TOP_Z_M in mm (bottom is 0)

# PLAN-tutorial-map fix round 2 (developer decision, "raise the shore"): a LOW CEILING directly
# over the valley's own jet-height acceptance test point (x 30 m), not a taller wall -- see
# SHORE_WALL_TOP_Z_M above for why the wall itself cannot do this job. Centred on x 30 m with a
# narrow span (x 24..36 m) so it sits well clear of the crossing's own flight path everywhere
# else in the valley (which only reaches this height near the wall, not over the valley's middle):
# a scratch measurement (not committed) put the crossing at roughly 16-18 m over x 25..35 m,
# leaving several metres of clearance under this ceiling. Caps the straight-up peak at a real,
# hard ceiling well under the uncapped ~32.4 m, rather than the wall's own height.
VALLEY_ROOF_X_MIN_M = 24.0
VALLEY_ROOF_X_MAX_M = 36.0
VALLEY_ROOF_Z_M = 22.0

# A graded heightfield ramp is always walkable in this engine regardless of
# slope (terrain never trips physics_world.cpp's steep-face gate, unlike a
# structure's side face) -- so the valley's far exit is a genuine STRUCTURE
# wall (below), not a terrain ramp, or a light suit could simply walk/ski
# across the whole gap. The terrain steps directly from the valley floor to
# the shore height right at the wall's near face; the step itself is hidden
# inside the wall's solid body.
#
# (x metres, z metres) knots for the walkable terrain; linear between
# consecutive pairs, clamped outside the first/last.
PROFILE_KNOTS = [
    (-150.0, PLATEAU_Z_M),
    (-120.0, BOWL_Z_M),
    (-90.0, BOWL_Z_M),
    (-70.0, BOWL_EXIT_Z_M),
    (-32.0, BOWL_EXIT_Z_M),
    (-30.0, RAMP_TOP_Z_M),
    (-24.0, RAMP_TOP_Z_M),
    (RAMP_END_X_M, RAMP_END_Z_M),
    (KICKER_END_X_M, RAMP_END_Z_M),
    (18.0, VALLEY_FLOOR_Z_M),
    (SHORE_WALL_X_MIN_M, VALLEY_FLOOR_Z_M),
]


def terrain_z_m(x_m):
    if x_m <= PROFILE_KNOTS[0][0]:
        return PROFILE_KNOTS[0][1]
    if x_m >= SHORE_WALL_X_MIN_M:
        return SHORE_Z_M
    for (x0, z0), (x1, z1) in zip(PROFILE_KNOTS, PROFILE_KNOTS[1:]):
        if x0 <= x_m <= x1:
            t = (x_m - x0) / (x1 - x0)
            return z0 + t * (z1 - z0)
    return PROFILE_KNOTS[-1][1]


def world_x_mm(ix):
    return (ix - CX) * CELL_MM


def floor_mm(ix, iy):
    del iy  # the profile is flat along y
    return max(0, int(round(terrain_z_m(world_x_mm(ix) / 1000.0) * 1000.0)))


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


def box(name, center_mm, half_mm):
    del name
    return {"kind": "box", "center_mm": list(center_mm), "half_mm": list(half_mm)}


def wedge(center_mm, half_mm):
    return {"kind": "wedge", "center_mm": list(center_mm), "half_mm": list(half_mm)}


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    floor = [[floor_mm(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "tutorial_layer0.png"), floor)

    structures = [
        box("step", (-164000, 0, 20400), (1000, 40000, 400)),
        box("building", (-40000, 0, 21000), (10000, 40000, 3000)),
        wedge((10000, 0, 8000), (4000, 40000, 2000)),
        # The valley's far wall: bottom at the valley floor (0m), top at SHORE_WALL_TOP_Z_M --
        # a goalpost the kicker's launch arc must clear, well above the far shore's own 14 m
        # floor (unchanged beyond the wall's far face at SHORE_X_M -- a crossing lands on the
        # ordinary shore terrain after arcing over this, not on the wall itself). Forces jump+jet
        # exactly like "building" does for the 18->24m rise. Not in the plan's original structure
        # table (see the module docstring above).
        box("shore_wall", (52000, 0, SHORE_WALL_HALF_Z_MM), (2000, 40000, SHORE_WALL_HALF_Z_MM)),
        # A low ceiling directly over the valley's own jet-height acceptance test point -- see
        # VALLEY_ROOF_Z_M's own comment above for why this, not a taller shore_wall, is what
        # fix round 2 uses to cap the ground-effect-boosted straight-up jet peak. Also not in the
        # plan's original structure table.
        box(
            "valley_roof",
            (
                (VALLEY_ROOF_X_MIN_M + VALLEY_ROOF_X_MAX_M) * 500.0,
                0,
                VALLEY_ROOF_Z_M * 1000.0 + 1000.0,
            ),
            ((VALLEY_ROOF_X_MAX_M - VALLEY_ROOF_X_MIN_M) * 500.0, 40000, 1000),
        ),
        box("corridor_roof", (84000, 0, 17200), (16000, 40000, 1000)),
        box("corridor_barrier", (99000, 0, 39100), (1000, 40000, 20900)),
        box("arena_roof", (140000, 0, 35000), (40000, 40000, 1000)),
        box("arena_wall", (182000, 0, 24000), (2000, 40000, 10000)),
    ]

    manifest = {
        "name": "tutorial",
        "cell_size_mm": CELL_MM,
        "layers": [
            {"heightmap": "tutorial_layer0.png", "z_zero_mm": 0, "z_step_mm": 1},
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
