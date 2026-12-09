#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the "ubd_skatepark" CTF map: a two-floor neon skatepark, 536 m (x, west-east) by
664 m (y, south-north) on 4 m cells, team 1 south. The play bounds are the extent.

Contract (what the map test may pin):
- Flag stands at (0, -+298 m, 150 m): on the midline, 34 m from their map end, on the tunnel
  floor.
- Layers bottom-up: 0 and 1 the pit floor at 14 m, 2 the lower floor at 20 m (four dips of
  radius 17 m centred (+-80 m, +-212 m), at most 2.25 m deep), 3 the cave ceiling (38 to 47 m),
  4 the upper floor (60 to 300 m). At every grid node layer 0 equals layer 1 and the layers are
  ordered; the slab between ceiling and upper floor is at least 13 m thick; inside the stadium
  the cave is at least 18 m high (both to the 10 mm height step).
- Stadium (the open cave): |x| <= 264 m and |y| <= 64 m, or within 264 m of (0, +-64 m); that
  is 4 m inside the long sides and the map ends. Outside it the gap between lower floor and
  ceiling is solid, also under the canyon.
- Canyon: one void through the upper slab from the west border to the east border, centred on
  y = 40 m * sin(pi * x / 268 m), 66 m wide normal to that line, so at least 65 m wide along y
  at every x and within 73 m of y = 0. No column of it has
  anything solid above the ceiling, so the upper floor's two halves do not touch.
- Four round entrances through the upper slab, radius 17 m, centred (+-120 m, +-200 m).
- Flag towers: 20 m square at the base, 10 % narrower at the top (roof at 166 m), a tunnel
  12 m wide and 8 m high through each along x at flag height, an 8 m square shaft from the roof
  to the flag.
- Start pipes: eight half pipes of radius 12 m, 200 m long in plan, falling from 225 m to
  150 m (ride surface). Flag pipes run along x at the flag's y and end 34 m from the flag;
  midline pipes run along y at x = +-234 m and end at y = +-66 m.
- Wall-run walls (boxes 0.5 m thick): along each side at x = 234 +- 5 m, five walls 20 m long
  and 8 m high at y = -50, -25, 0, 25, 50 m, alternating left and right of the line, each 2 m
  lower toward y = 0; from each tower toward the centre three lines (x = 0, +-10 m) of seven
  walls of varied length, height and gap, every wall's bottom at least 3 m above the ground.
- Lower course: pipes of radius 6 m sunk in pits so their rims are flush with the lower
  floor; two straights with bowl ends, two U chains (bend radius 40 m), four L chains (bend
  radius 20 m); the spine trench along y = 0 from side wall to side wall.
- Spawn zones: per team two corner rectangles, each covering SPAWN_SHARE (20 %) of the full
  extent along each axis from its map corner, every corner rounded with a quarter circle of
  radius 27 m.

Layer doctrine: five layers bounding three solids. Layer 1 is layer 0's coincident twin, so
(-inf, layer 2] is solid wherever no pit is cut; the upper floor has flowing hills, a 300 m
central mountain ridge along x and four 225 m corner hills, its terrain lowered along the start
pipes so no hill rises into a pipe. Heights are total everywhere and the heightmaps are never
holed; every opening is a region:
- pits: `void`, `layer_gap`, base_layer 1 polygons cut the lower floor down to the pit floor
  under every course pipe, bowl and corner and under the spine, so every lower-floor element
  sits below the floor with its rim flush with it;
- the round stadium ends and the long side walls: one `solid`, `layer_gap`, base_layer 2
  C-shaped polygon per map half (east, west), between the lower floor and the ceiling;
- an S-shaped canyon from border to border and four round entrances: `void`, `layer_gap`,
  base_layer 3 regions through the upper slab, the only places the lower floor sees sky.

Lower floor: a sunken spine (an E-W divider fin with a quarter pipe on each face, and a quarter
pipe up to the floor on each side of the trench) and the half-pipe course. Every course chain is
authored counter-clockwise (seen from +z) through its corner, each arc yawed along that travel
direction (yaw = heading - 90 degrees), so the bake's join pass joins every end and carries the
grid across every join. The sky is a smoky grey equirect skybox.

Everything is mirror-symmetric in x and in y except the canyon, which is 180-degree rotation
symmetric. All structures are written explicitly ("mirror": "none").

Deterministic (no RNG). Outputs (next to this script): ubd_skatepark.json,
ubd_skatepark_layer{0,1,2,3,4}.png and skybox/ubd_skatepark_sky.png. Run from anywhere:
python3 maps/ubd_skatepark_source/gen_skatepark.py
"""
import json
import math
import os
import struct
import zlib

NX = 135
NY = 167
CELL_M = 4.0
HALF_X = 268.0
HALF_Y = 332.0
Z_STEP_MM = 10

FLOOR_M = 20.0
PIT_FLOOR_M = 14.0
DIP_CENTER = (80.0, 212.0)
DIP_DEPTH_M = 2.25
DIP_RADIUS_M = 17.0

HILL_CENTER = (234.0, 294.0)
HILL_HEIGHT_M = 225.0
HILL_OUTER_M = 93.0
HILL_SKIRT_M = 60.0

SIDE_WALL_M = 4.0
STADIUM_RADIUS_M = HALF_X - SIDE_WALL_M
STADIUM_STRAIGHT_M = HALF_Y - HALF_X
STADIUM_ARC_STEP_DEG = 0.5
STADIUM_OVERLAP_DEG = 2.0
STADIUM_OVERLAP_BACK_M = 0.2
CORNER_SLIVER_M = 0.01
CORNER_TURN_DEG = 15.0

TOWER_Y_M = 298.0
TOWER_HALF_M = 10.0
TOWER_TOP_M = 166.0
TOWER_TOP_SCALE = 0.9
TUNNEL_FLOOR_M = 150.0
TUNNEL_HEIGHT_M = 8.0
TUNNEL_HALF_Y_M = 6.0
TUNNEL_HALF_X_M = 11.0
ROOF_SHAFT_HALF_M = 4.0
ROOF_SHAFT_OVERLAP_M = 1.0
TOWER_GRID_ALPHA = 0.85
TOWER_GRID_MUTE = 0.5
# A copy of the canonical effect colours of teams 1 and 2 (src/unbound/world/team_palette.hpp
# canonicalTeamColors: CORE #35B6A4, DEEP #F2C14E), as linear RGB in [0, 1]: change both.
# ISSUE 26-10-11-15 Skatepark tower grids carry baked team RGB
TEAM_HUES = {1: (0x35 / 255.0, 0xB6 / 255.0, 0xA4 / 255.0),
             2: (0xF2 / 255.0, 0xC1 / 255.0, 0x4E / 255.0)}

UPPER_RADIUS_M = 12.0
UPPER_WALL_M = 0.5
UPPER_LENGTH_M = 200.0
UPPER_HIGH_M = 225.0
UPPER_LOW_M = 150.0
UPPER_SLOPE = (UPPER_HIGH_M - UPPER_LOW_M) / UPPER_LENGTH_M
FLAG_PIPE_FAR_M = 234.0
FLAG_PIPE_NEAR_M = 34.0
MIDLINE_X_M = 234.0
MIDLINE_FAR_M = 266.0
MIDLINE_NEAR_M = 66.0
START_CUT_MARGIN_M = 4.0
START_CUT_BANK = 1.0
START_CUT_CLEARANCE_M = 0.05

WALL_HALF_M = (0.25, 10.0, 4.0)
WALL_Y_M = [-50.0 + 25.0 * i for i in range(5)]
WALL_SIDE_OFFSET_M = 5.0
WALL_STEP_M = 2.0

WAY_START_Y_M = 283.0
WAY_LINE_X_M = 10.0
WAY_TOP_BOTTOM_M = 162.0
WAY_END_BOTTOM_M = 147.0
WAY_END_Y_M = 113.0
WAY_CLEARANCE_M = 3.0
WAY_CENTRE = ([16, 10, 20, 12, 18, 8, 14, 22, 10, 16],
              [8, 12, 6, 14, 9, 11, 7, 13, 10],
              [3, 2, 4, 2.5, 3.5, 2, 3, 4, 2.5, 3])
WAY_SIDE = ([10, 18, 8, 22, 12, 16, 10, 14, 20, 9, 15],
            [14, 7, 12, 8, 13, 6, 10, 9, 11, 8],
            [2, 3.5, 2.5, 4, 3, 2, 3.5, 2.5, 4, 3, 2])

SPINE_RADIUS_M = 6.0
SPINE_WALL_M = 0.3
DIVIDER_HALF_M = (HALF_X - SIDE_WALL_M, 0.5, (FLOOR_M - PIT_FLOOR_M) / 2.0)
SPINE_Y_M = DIVIDER_HALF_M[1] + SPINE_RADIUS_M
TRENCH_RAMP_Y_M = SPINE_Y_M + 4.0
TRENCH_HALF_Y_M = TRENCH_RAMP_Y_M + SPINE_RADIUS_M + SPINE_WALL_M

COURSE_RADIUS_M = 6.0
COURSE_WALL_M = 0.3
COURSE_AXIS_Z_M = FLOOR_M
COURSE_PIT_HALF_M = COURSE_RADIUS_M + COURSE_WALL_M

CANYON_AMPLITUDE_M = 40.0
CANYON_OVERHANG_M = 8.0
CANYON_STEP_M = 8.0
CANYON_HALF_WIDTH_M = 33.0

ENTRANCE_RADIUS_M = 17.0

SPAWN_SHARE = 0.2
SPAWN_CORNER_RADIUS_M = 27.0
SPAWN_ARC_STEP_DEG = 10.0

SKY_SIZE = (256, 128)
SKY_ZENITH = (0.30, 0.31, 0.33)
SKY_HORIZON = (0.46, 0.46, 0.47)
SKY_FACE_SIZE = 128
# ISSUE 26-11-18-14 Skatepark under the moon: pipe walls and upper-floor grid barely read
SKY_MOON_AZIMUTH_DEG = 135
SKY_MOON_ELEVATION_DEG = 40
SKY_MOON_DIAMETER_DEG = 1.06
SKY_MOON_COLOR = [0.80, 0.86, 1.0]
SKY_MOON_INTENSITY = 0.6
SKY_MOON_AMBIENT = 0.65

STRUCTURE_STYLE = {
    "structure_fill_color": [0.22, 0.22, 0.24, 1.0],
    "structure_grid_color": [0.0, 0.0, 0.0, 0.85],
    "structure_outline_color": [0.62, 0.20, 0.95, 1.0],
}
BORDER_COLOR = [0.62, 0.20, 0.95, 1.0]
LAYER_STYLES = [
    ([0.45, 0.45, 0.47, 1.0], [0.25, 0.25, 0.27, 0.5], [0.30, 0.30, 0.32, 0.2]),
    ([0.45, 0.45, 0.47, 1.0], [0.25, 0.25, 0.27, 0.5], [0.30, 0.30, 0.32, 0.2]),
    ([0.45, 0.45, 0.47, 1.0], [0.25, 0.25, 0.27, 0.5], [0.30, 0.30, 0.32, 0.2]),
    ([0.36, 0.25, 0.16, 1.0], [0.22, 0.15, 0.09, 0.5], [0.25, 0.17, 0.10, 0.3]),
    ([0.06, 0.06, 0.07, 1.0], [0.25, 0.25, 0.27, 0.6], [0.15, 0.15, 0.17, 0.3]),
]
LOBE_STYLE = {"fill_color": [0.45, 0.45, 0.47, 1.0], "grid_color": [0.25, 0.25, 0.27, 0.5],
              "outline_color": [0.25, 0.25, 0.27, 1.0]}
PIT_STYLE = LOBE_STYLE
HOLE_FILL = [0.08, 0.08, 0.09, 1.0]
CANYON_STYLE = {"fill_color": HOLE_FILL, "grid_color": [1.0, 0.75, 0.2, 0.5],
                "outline_color": [1.0, 0.45, 0.05, 1.0]}
ENTRANCES = [
    ((-120.0, 200.0), (0.10, 0.55, 1.0)),
    ((120.0, 200.0), (1.0, 0.90, 0.10)),
    ((120.0, -200.0), (1.0, 0.15, 0.15)),
    ((-120.0, -200.0), (0.20, 1.0, 0.35)),
]


def smooth(t):
    t = min(1.0, max(0.0, t))
    return 3.0 * t * t - 2.0 * t * t * t


def mm(v):
    return round(v * 1000.0)


def floor_m(x, y):
    d = math.hypot(abs(x) - DIP_CENTER[0], abs(y) - DIP_CENTER[1])
    if d >= DIP_RADIUS_M:
        return FLOOR_M
    return FLOOR_M - DIP_DEPTH_M * (1.0 + math.cos(math.pi * d / DIP_RADIUS_M)) / 2.0


def ceiling_m(x, y):
    x, y = abs(x), abs(y)
    tau = 2.0 * math.pi
    return (42.5 + 3.0 * math.cos(tau * x / 65.0) * math.cos(tau * y / 55.0)
            + 1.5 * math.cos(tau * x / 21.0) * math.cos(tau * y / 25.0))


def upper_m(x, y):
    x, y = abs(x), abs(y)
    tau = 2.0 * math.pi
    base = (90.0 + 10.5 * math.cos(tau * x / 147.0) * math.cos(tau * y / 173.0)
            + 6.75 * math.cos(tau * x / 100.0) + 5.25 * math.cos(tau * y / 120.0))
    if x <= 200.0:
        ridge = 60.0 + 240.0 * smooth(1.0 - x / 200.0)
    else:
        ridge = 60.0 + 15.0 * smooth((x - 200.0) / 68.0)
    w = smooth(1.0 - y / 147.0)
    u = base * (1.0 - w) + ridge * w
    d = math.hypot(x - HILL_CENTER[0], y - HILL_CENTER[1])
    h = smooth((HILL_OUTER_M - d) / HILL_SKIRT_M)
    return min(u + (HILL_HEIGHT_M - u) * h, start_cut_m(x, y))


def shell_offset_m(lateral):
    """The start pipes' outer shell height relative to the pipe axis at `lateral` m from it
    (inside the shell's plan width), or None outside it."""
    r = UPPER_RADIUS_M + UPPER_WALL_M
    if lateral >= r:
        return None
    return -math.sqrt(r * r - lateral * lateral)


def bed_profile():
    """The bedding profile across a start pipe, relative to its axis, at the lateral distances
    the 4 m grid nodes take (the pipes lie on half-cell lines, so nodes sit at 2, 6, 10, ... m):
    inside the shell each node as high as it can be with every chord between neighbouring nodes
    at least START_CUT_CLEARANCE_M below the shell; outside it the rim height plus
    START_CUT_BANK m per m. The terrain is piecewise linear across a cell, so bedding the nodes on
    this profile keeps every point of it under the shell and as close to it as the grid allows."""
    r = UPPER_RADIUS_M + UPPER_WALL_M
    lats = [CELL_M / 2.0 + CELL_M * i for i in range(int(r // CELL_M) + 2)]
    prof = {}
    for lat in lats:
        off = shell_offset_m(lat)
        prof[lat] = (off - START_CUT_CLEARANCE_M) if off is not None else START_CUT_BANK * (lat - r)
    segments = [(-lats[0], lats[0])] + list(zip(lats, lats[1:]))
    for _ in range(1000):
        worst = 0.0
        for l0, l1 in segments:
            h0, h1 = prof[abs(l0)], prof[abs(l1)]
            for k in range(1, 100):
                t = k / 100.0
                lat = abs(l0 + (l1 - l0) * t)
                off = shell_offset_m(lat)
                if off is None:
                    continue
                excess = h0 + (h1 - h0) * t - (off - START_CUT_CLEARANCE_M)
                if excess > worst:
                    worst = excess
                    fix = (abs(l0) if t < 0.5 else abs(l1), excess)
        if worst <= 1e-9:
            return prof
        prof[fix[0]] -= fix[1] + 1e-6
    raise SystemExit("bed profile did not settle")


BED_PROFILE = bed_profile()


def start_cut_m(x, y):
    """The highest the upper terrain may rise at grid node (|x|, |y|) so no start pipe is buried:
    along a pipe, the pipe axis plus BED_PROFILE at the node's lateral distance (the terrain
    beds the pipe's outer shell from below); past either end, the shell bottom less
    START_CUT_CLEARANCE_M over the footprint widened by START_CUT_MARGIN_M, rising
    START_CUT_BANK m per m beyond that."""
    half = UPPER_RADIUS_M + UPPER_WALL_M + START_CUT_MARGIN_M
    limit = float("inf")
    for along, lateral in ((x - FLAG_PIPE_NEAR_M, abs(y - TOWER_Y_M)),
                           (y - MIDLINE_NEAR_M, abs(x - MIDLINE_X_M))):
        a = min(UPPER_LENGTH_M, max(0.0, along))
        axis = UPPER_LOW_M + UPPER_SLOPE * a + UPPER_RADIUS_M
        if a == along:
            key = round(lateral, 6)
            if key in BED_PROFILE:
                limit = min(limit, axis + BED_PROFILE[key])
                continue
            if lateral < max(BED_PROFILE):
                raise SystemExit("node at %.2f m from a start pipe is off the bed profile" % lateral)
            r = UPPER_RADIUS_M + UPPER_WALL_M
            limit = min(limit, axis + START_CUT_BANK * (lateral - r))
            continue
        beyond = max(0.0, abs(along - a) - START_CUT_MARGIN_M)
        dist = math.hypot(max(0.0, lateral - half), beyond)
        bottom = axis - UPPER_RADIUS_M - UPPER_WALL_M - START_CUT_CLEARANCE_M
        limit = min(limit, bottom + START_CUT_BANK * dist)
    return limit


def node_xy(ix, iy):
    return (ix - (NX - 1) / 2.0) * CELL_M, (iy - (NY - 1) / 2.0) * CELL_M


def quantise(field):
    return [[round(field(*node_xy(ix, iy)) * 1000.0 / Z_STEP_MM) for ix in range(NX)]
            for iy in range(NY)]


def bilinear_m(grid, x, y):
    fx = x / CELL_M + (NX - 1) / 2.0
    fy = y / CELL_M + (NY - 1) / 2.0
    ix = min(NX - 2, max(0, int(math.floor(fx))))
    iy = min(NY - 2, max(0, int(math.floor(fy))))
    tx, ty = fx - ix, fy - iy
    a = grid[iy][ix] * (1 - tx) + grid[iy][ix + 1] * tx
    b = grid[iy + 1][ix] * (1 - tx) + grid[iy + 1][ix + 1] * tx
    return (a * (1 - ty) + b * ty) * Z_STEP_MM / 1000.0


def png_chunk(tag, data):
    """One PNG chunk: big-endian length, tag, data and the CRC-32 over tag and data."""
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def write_png16(path, samples):
    ihdr = struct.pack(">IIBBBBB", NX, NY, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", samples[NY - 1 - row][ix]) for ix in range(NX))
        for row in range(NY)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(png_chunk(b"IHDR", ihdr))
        f.write(png_chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(png_chunk(b"IEND", b""))


def section(radius_m, wall_m, sweep_start_deg, sweep_deg):
    return {"radius_mm": mm(radius_m), "thickness_mm": mm(wall_m),
            "sweep_start_deg": sweep_start_deg, "sweep_deg": sweep_deg}


def heading_deg(dx, dy):
    return round(math.degrees(math.atan2(dy, dx)))


def straight(a, b, z_m, sec, slope=0.0, bowl_ends=None):
    """The arc from a to b (its local +y along a -> b), axis at z_m at its centre."""
    length = math.hypot(b[0] - a[0], b[1] - a[1])
    record = {
        "kind": "arc",
        "center_mm": [mm((a[0] + b[0]) / 2.0), mm((a[1] + b[1]) / 2.0), mm(z_m)],
        "yaw_deg": heading_deg(b[0] - a[0], b[1] - a[1]) - 90,
        "length_mm": mm(length),
    }
    record.update(sec)
    if slope:
        record["slope"] = slope
    if bowl_ends:
        record["bowl_ends"] = bowl_ends
    return record


def course_chain(bowl_a, join_a, center, join_b, bowl_b, bend_deg):
    """A straight from bowl_a to join_a, a corner about center to join_b, a straight to bowl_b;
    reversed if needed so the corner turns counter-clockwise in travel direction."""
    ux, uy = join_a[0] - center[0], join_a[1] - center[1]
    tx, ty = join_a[0] - bowl_a[0], join_a[1] - bowl_a[1]
    if ux * ty - uy * tx < 0.0:
        bowl_a, join_a, join_b, bowl_b = bowl_b, join_b, join_a, bowl_a
        ux, uy = join_a[0] - center[0], join_a[1] - center[1]
    sec = section(COURSE_RADIUS_M, COURSE_WALL_M, -90, 180)
    bend = {
        "kind": "bend",
        "center_mm": [mm(center[0]), mm(center[1]), mm(COURSE_AXIS_Z_M)],
        "yaw_deg": heading_deg(ux, uy),
        "bend_radius_mm": mm(math.hypot(ux, uy)),
        "bend_deg": bend_deg,
    }
    bend.update(sec)
    return [straight(bowl_a, join_a, COURSE_AXIS_Z_M, sec, bowl_ends="start"), bend,
            straight(join_b, bowl_b, COURSE_AXIS_Z_M, sec, bowl_ends="end")]


def upper_terrain_grid():
    return quantise(upper_m)


def muted_team_grid(team):
    hue = TEAM_HUES[team]
    grey = STRUCTURE_STYLE["structure_fill_color"]
    return [round(TOWER_GRID_MUTE * c + (1.0 - TOWER_GRID_MUTE) * g, 4)
            for c, g in zip(hue, grey)] + [TOWER_GRID_ALPHA]


def tower(sy, upper):
    cy = sy * TOWER_Y_M
    lowest = min(
        bilinear_m(upper, -TOWER_HALF_M + i, cy - TOWER_HALF_M + j)
        for i in range(int(2 * TOWER_HALF_M) + 1) for j in range(int(2 * TOWER_HALF_M) + 1))
    bottom = lowest - 5.0
    center_z = (bottom + TOWER_TOP_M) / 2.0
    half_z = (TOWER_TOP_M - bottom) / 2.0
    tunnel_z = TUNNEL_FLOOR_M + TUNNEL_HEIGHT_M / 2.0 - center_z
    shaft_bottom = TUNNEL_FLOOR_M + TUNNEL_HEIGHT_M - ROOF_SHAFT_OVERLAP_M
    shaft_top = TOWER_TOP_M + ROOF_SHAFT_OVERLAP_M
    shaft_z = (shaft_bottom + shaft_top) / 2.0 - center_z
    return {
        "kind": "box",
        "center_mm": [0, mm(cy), mm(center_z)],
        "half_mm": [mm(TOWER_HALF_M), mm(TOWER_HALF_M), mm(half_z)],
        "top_scale": TOWER_TOP_SCALE,
        "cuts": [{"center_mm": [0, 0, mm(tunnel_z)],
                  "half_mm": [mm(TUNNEL_HALF_X_M), mm(TUNNEL_HALF_Y_M),
                              mm(TUNNEL_HEIGHT_M / 2.0)]},
                 {"center_mm": [0, 0, mm(shaft_z)],
                  "half_mm": [mm(ROOF_SHAFT_HALF_M), mm(ROOF_SHAFT_HALF_M),
                              mm((shaft_top - shaft_bottom) / 2.0)]}],
        "grid_color": muted_team_grid(1 if sy < 0 else 2),
    }


def upper_structures(upper):
    out = [tower(-1, upper), tower(1, upper)]
    sec = section(UPPER_RADIUS_M, UPPER_WALL_M, -90, 180)
    center_axis = (UPPER_HIGH_M + UPPER_LOW_M) / 2.0 + UPPER_RADIUS_M
    for sx in (-1, 1):
        for sy in (-1, 1):
            low = (sx * FLAG_PIPE_NEAR_M, sy * TOWER_Y_M)
            high = (sx * FLAG_PIPE_FAR_M, sy * TOWER_Y_M)
            out.append(straight(low, high, center_axis, sec, slope=UPPER_SLOPE))
    for sx in (-1, 1):
        for sy in (-1, 1):
            low = (sx * MIDLINE_X_M, sy * MIDLINE_NEAR_M)
            high = (sx * MIDLINE_X_M, sy * MIDLINE_FAR_M)
            out.append(straight(low, high, center_axis, sec, slope=UPPER_SLOPE))
    end_y = abs(WALL_Y_M[0])
    pitch = WALL_Y_M[1] - WALL_Y_M[0]
    for sx in (-1, 1):
        for i, y in enumerate(WALL_Y_M):
            bottom = UPPER_LOW_M - WALL_STEP_M * (end_y - abs(y)) / pitch
            x = sx * (MIDLINE_X_M + WALL_SIDE_OFFSET_M * (1 if i % 2 == 0 else -1))
            out.append(wall_box(x, y, bottom, WALL_HALF_M))
    for sy in (-1, 1):
        for x, pattern in ((0.0, WAY_CENTRE), (-WAY_LINE_X_M, WAY_SIDE),
                           (WAY_LINE_X_M, WAY_SIDE)):
            out += way_line(x, sy, pattern, upper)
    return out


def wall_box(x, y, bottom, half):
    return {
        "kind": "box",
        "center_mm": [mm(x), mm(y), mm(bottom + half[2])],
        "half_mm": [mm(h) for h in half],
    }


def way_line(x, sy, pattern, upper):
    """One line of the tower-to-mountain wall-run way: walls of the pattern's lengths, gaps and
    half heights from WAY_START_Y_M toward y = 0, their bottoms falling linearly with the wall
    centre's |y| from WAY_TOP_BOTTOM_M to WAY_END_BOTTOM_M."""
    lengths, gaps, halves = pattern
    out = []
    y = WAY_START_Y_M
    for i, length in enumerate(lengths):
        if y - length < WAY_END_Y_M:
            break
        centre = y - length / 2.0
        t = (centre - WAY_END_Y_M) / (WAY_START_Y_M - WAY_END_Y_M)
        bottom = round(2.0 * (WAY_END_BOTTOM_M + (WAY_TOP_BOTTOM_M - WAY_END_BOTTOM_M) * t)) / 2.0
        ground = max(bilinear_m(upper, x + dx, sy * (centre + dy))
                     for dx in (-1.0, 0.0, 1.0)
                     for dy in [length / 2.0 * k / 4.0 for k in range(-4, 5)])
        if bottom < ground + WAY_CLEARANCE_M:
            raise SystemExit("way wall at x %.1f, |y| %.1f sits %.1f m above ground"
                             % (x, centre, bottom - ground))
        out.append(wall_box(x, sy * centre, bottom, (0.25, length / 2.0, halves[i])))
        if i < len(gaps):
            y -= length + gaps[i]
    return out


def lower_structures():
    out = [{
        "kind": "box",
        "center_mm": [0, 0, mm(PIT_FLOOR_M + DIVIDER_HALF_M[2])],
        "half_mm": [mm(h) for h in DIVIDER_HALF_M],
    }]
    spine = section(SPINE_RADIUS_M, SPINE_WALL_M, 0, 90)
    reach = DIVIDER_HALF_M[0]
    for sy in (-1, 1):
        y = sy * SPINE_Y_M
        out.append(straight((-sy * reach, y), (sy * reach, y), FLOOR_M, spine))
    for sy in (-1, 1):
        y = sy * TRENCH_RAMP_Y_M
        out.append(straight((sy * reach, y), (-sy * reach, y), FLOOR_M, spine))
    sec = section(COURSE_RADIUS_M, COURSE_WALL_M, -90, 180)
    for path in course_paths():
        if path[0] == "straight":
            _, a, b = path
            out.append(straight(a, b, COURSE_AXIS_Z_M, sec, bowl_ends="both"))
        else:
            out += course_chain(*path[1:])
    return out


def course_paths():
    """Every course piece as ("straight", a, b) or ("chain", bowl_a, join_a, centre, join_b,
    bowl_b, bend_deg) in plan metres."""
    out = [("straight", (-52.0, sy * 132.0), (52.0, sy * 132.0)) for sy in (-1, 1)]
    for sy in (-1, 1):
        out.append(("chain", (40.0, sy * 200.0), (40.0, sy * 240.0), (0.0, sy * 240.0),
                    (-40.0, sy * 240.0), (-40.0, sy * 200.0), 180))
    for sx in (-1, 1):
        for sy in (-1, 1):
            out.append(("chain", (sx * 212.0, sy * 80.0), (sx * 212.0, sy * 148.0),
                        (sx * 192.0, sy * 148.0), (sx * 192.0, sy * 168.0),
                        (sx * 148.0, sy * 168.0), 90))
    return out


def ccw(points):
    area = sum(points[i - 1][0] * p[1] - p[0] * points[i - 1][1] for i, p in enumerate(points))
    return points if area > 0 else points[::-1]


def spawn_zone(sx, sy):
    """Spawn zone polygon (mm) of the corner quadrant (sx, sy): the rectangle covering SPAWN_SHARE
    of the half extents on each side of the map corner, every corner rounded with a quarter
    circle of SPAWN_CORNER_RADIUS_M sampled every SPAWN_ARC_STEP_DEG, both arc ends included."""
    x1, y1 = HALF_X, HALF_Y
    x0, y0 = x1 - 2 * SPAWN_SHARE * HALF_X, y1 - 2 * SPAWN_SHARE * HALF_Y
    r = SPAWN_CORNER_RADIUS_M
    steps = int(round(90.0 / SPAWN_ARC_STEP_DEG))
    points = []
    for (cx, cy), start in (((x1 - r, y1 - r), 0.0), ((x0 + r, y1 - r), 90.0),
                            ((x0 + r, y0 + r), 180.0), ((x1 - r, y0 + r), 270.0)):
        for i in range(steps + 1):
            a = math.radians(start + i * SPAWN_ARC_STEP_DEG)
            points.append((sx * (cx + r * math.cos(a)), sy * (cy + r * math.sin(a))))
    return {"shape": "polygon", "points_mm": [[mm(x), mm(y)] for x, y in ccw(points)],
            "team": 1 if sy < 0 else 2}


def densify(a, b, step):
    n = max(1, int(math.ceil(math.hypot(b[0] - a[0], b[1] - a[1]) / step)))
    return [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]


# ISSUE 26-10-11-13 Polygon region walls shaded with the next edge's normal
def sharpen_corners(pts):
    """`pts` with a vertex CORNER_SLIVER_M before every corner turning more than CORNER_TURN_DEG.
    The region wall mesh shades each wall segment with the mean of its own and the next segment's
    normal, so the segment before a sharp corner would show as a darker band; the extra vertex
    shrinks that segment to a sliver."""
    out = []
    n = len(pts)
    for i, p in enumerate(pts):
        a = pts[i - 1]
        b = pts[(i + 1) % n]
        ix, iy = p[0] - a[0], p[1] - a[1]
        ox, oy = b[0] - p[0], b[1] - p[1]
        li, lo = math.hypot(ix, iy), math.hypot(ox, oy)
        if li > 4.0 * CORNER_SLIVER_M and lo > 0.0:
            cos_turn = (ix * ox + iy * oy) / (li * lo)
            if cos_turn < math.cos(math.radians(CORNER_TURN_DEG)):
                out.append((p[0] - ix / li * CORNER_SLIVER_M, p[1] - iy / li * CORNER_SLIVER_M))
        out.append(p)
    return out


def region_polygon(pts, sign, base_layer, style):
    region = {
        "shape": "polygon", "sign": sign, "extent": "layer_gap", "base_layer": base_layer,
        "points_mm": [[mm(x), mm(y)] for x, y in sharpen_corners(ccw(pts))],
    }
    region.update(style)
    return region


def stadium_walls():
    """One solid C-shaped polygon per map half: the round stadium ends (centre (0, +-STADIUM_STRAIGHT_M),
    radius STADIUM_RADIUS_M) joined by the straight side wall x = +-STADIUM_RADIUS_M, flush with
    the arcs, out to the map edge. Each half reaches STADIUM_OVERLAP_DEG past x = 0 into the
    other half, its arc there STADIUM_OVERLAP_BACK_M behind the other half's wall, so the round
    ends show one continuous wall across x = 0 and neither half's end face is exposed."""
    out = []
    step = STADIUM_ARC_STEP_DEG
    steps = int(round(90.0 / step))
    over = int(round(STADIUM_OVERLAP_DEG / step))
    r = STADIUM_RADIUS_M
    back = r + STADIUM_OVERLAP_BACK_M
    edge_x = -back * math.sin(math.radians(STADIUM_OVERLAP_DEG))

    def arc(radius, centre_y, degrees):
        return [(radius * math.cos(math.radians(d)), centre_y + radius * math.sin(math.radians(d)))
                for d in degrees]

    for sx in (-1, 1):
        outer = [(edge_x, -HALF_Y), (HALF_X, -HALF_Y), (HALF_X, HALF_Y), (edge_x, HALF_Y)]
        pts = []
        for i in range(len(outer) - 1):
            pts += densify(outer[i], outer[i + 1], CELL_M)
        pts.append(outer[-1])
        pts += arc(back, STADIUM_STRAIGHT_M, [90.0 + step * k for k in range(over, -1, -1)])
        pts += arc(r, STADIUM_STRAIGHT_M, [90.0 - step * k for k in range(steps)])
        pts += densify((r, STADIUM_STRAIGHT_M), (r, -STADIUM_STRAIGHT_M), CELL_M)
        pts += arc(r, -STADIUM_STRAIGHT_M, [-step * k for k in range(steps + 1)])
        pts += arc(back, -STADIUM_STRAIGHT_M, [-90.0 - step * k for k in range(over + 1)])
        out.append(region_polygon([(sx * x, y) for x, y in pts], "solid", 2, LOBE_STYLE))
    return out


def offset_outline(centreline, half):
    """The closed outline of a ribbon of half-width `half` along `centreline` (a list of (x, y)
    points, at least two), with a round cap of radius `half` at both ends."""
    def normal(i):
        a = centreline[max(0, i - 1)]
        b = centreline[min(len(centreline) - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        n = math.hypot(dx, dy)
        return -dy / n, dx / n

    def cap(p, n, sign):
        a0 = math.atan2(sign * -n[1], sign * -n[0])
        return [(p[0] + half * math.cos(a0 + math.radians(5.0 * k)),
                 p[1] + half * math.sin(a0 + math.radians(5.0 * k))) for k in range(1, 36)]

    right = [(p[0] - half * normal(i)[0], p[1] - half * normal(i)[1])
             for i, p in enumerate(centreline)]
    left = [(p[0] + half * normal(i)[0], p[1] + half * normal(i)[1])
            for i, p in enumerate(centreline)]
    last = len(centreline) - 1
    return (right + cap(centreline[last], normal(last), 1.0) + left[::-1]
            + cap(centreline[0], normal(0), -1.0))


def chain_centreline(bowl_a, join_a, centre, join_b, bowl_b, bend_deg):
    pts = densify(bowl_a, join_a, CELL_M)
    r = math.hypot(join_a[0] - centre[0], join_a[1] - centre[1])
    a0 = math.atan2(join_a[1] - centre[1], join_a[0] - centre[0])
    a1 = math.atan2(join_b[1] - centre[1], join_b[0] - centre[0])
    tx, ty = join_a[0] - bowl_a[0], join_a[1] - bowl_a[1]
    turn = math.radians(bend_deg) if (join_a[0] - centre[0]) * ty - (join_a[1] - centre[1]) * tx > 0 \
        else -math.radians(bend_deg)
    assert abs(math.remainder(a0 + turn - a1, 2.0 * math.pi)) < 1e-9
    steps = int(math.ceil(bend_deg / 2.0))
    pts += [(centre[0] + r * math.cos(a0 + turn * k / steps),
             centre[1] + r * math.sin(a0 + turn * k / steps)) for k in range(steps)]
    pts += densify(join_b, bowl_b, CELL_M) + [bowl_b]
    return pts


def pits():
    """Void pits from the lower floor down to the pit floor: one per course piece (its outer
    shell's footprint with round bowl caps) and the spine trench."""
    out = []
    for path in course_paths():
        if path[0] == "straight":
            line = densify(path[1], path[2], CELL_M) + [path[2]]
        else:
            line = chain_centreline(*path[1:])
        out.append(region_polygon(offset_outline(line, COURSE_PIT_HALF_M), "void", 1, PIT_STYLE))
    reach = DIVIDER_HALF_M[0]
    corners = [(-reach, -TRENCH_HALF_Y_M), (reach, -TRENCH_HALF_Y_M), (reach, TRENCH_HALF_Y_M),
               (-reach, TRENCH_HALF_Y_M)]
    trench = []
    for i in range(4):
        trench += densify(corners[i], corners[(i + 1) % 4], CELL_M)
    out.append(region_polygon(trench, "void", 1, PIT_STYLE))
    return out


def canyon_centre_m(x):
    """Canyon centre line y (m) at x: one sine period over the map width."""
    return CANYON_AMPLITUDE_M * math.sin(math.pi * x / HALF_X)


def canyon_half_span_m(x):
    """Half the canyon span along y (m) at x, for a constant width normal to the centre line."""
    slope = CANYON_AMPLITUDE_M * math.pi / HALF_X * math.cos(math.pi * x / HALF_X)
    return CANYON_HALF_WIDTH_M * math.hypot(1.0, slope)


# ISSUE 26-11-09-14 Skatepark canyon end stub beyond the border reads as a floating open box
def canyon():
    """Canyon void region through the upper slab, CANYON_OVERHANG_M past both borders."""
    reach = HALF_X + CANYON_OVERHANG_M
    n = int(round(2.0 * reach / CANYON_STEP_M))
    xs = [-reach + 2.0 * reach * i / n for i in range(n + 1)]
    south = [(x, canyon_centre_m(x) - canyon_half_span_m(x)) for x in xs]
    north = [(x, canyon_centre_m(x) + canyon_half_span_m(x)) for x in reversed(xs)]
    return region_polygon(south + north, "void", 3, CANYON_STYLE)


def entrances():
    out = []
    for (x, y), rgb in ENTRANCES:
        out.append({
            "shape": "circle", "sign": "void", "extent": "layer_gap", "base_layer": 3,
            "center_mm": [mm(x), mm(y)], "radius_mm": mm(ENTRANCE_RADIUS_M),
            "fill_color": HOLE_FILL,
            "grid_color": [rgb[0], rgb[1], rgb[2], 0.35],
            "outline_color": [rgb[0], rgb[1], rgb[2], 1.0],
        })
    return out


# ISSUE 26-10-11-16 Skatepark generator and test leftovers
def write_sky(path):
    """A smoky grey equirect sky, 8-bit RGB: SKY_ZENITH at the top row, SKY_HORIZON at the middle
    row and below."""
    width, height = SKY_SIZE
    rows = []
    for row in range(height):
        t = min(1.0, row / (height / 2.0))
        rgb = bytes(round(255.0 * (z + (h - z) * t)) for z, h in zip(SKY_ZENITH, SKY_HORIZON))
        rows.append(b"\x00" + rgb * width)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(png_chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        f.write(png_chunk(b"IDAT", zlib.compress(b"".join(rows), 9)))
        f.write(png_chunk(b"IEND", b""))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    pit = quantise(lambda x, y: PIT_FLOOR_M)
    layers = [pit, pit, quantise(floor_m), quantise(ceiling_m), upper_terrain_grid()]
    manifest_layers = []
    for i, grid in enumerate(layers):
        name = "ubd_skatepark_layer%d.png" % i
        write_png16(os.path.join(here, name), grid)
        fill, grid_color, height_line = LAYER_STYLES[i]
        manifest_layers.append({
            "heightmap": name, "z_zero_mm": 0, "z_step_mm": Z_STEP_MM,
            "fill_color": fill, "grid_color": grid_color, "height_line_color": height_line,
        })

    manifest = {
        "name": "ubd_skatepark",
        "cell_size_mm": mm(CELL_M),
        "refine": 4,
        "mirror": "none",
        "layers": manifest_layers,
        "spawn_layer": 0,
        "overview_layer": 4,
        "play_bounds": {"x_mm": [mm(-HALF_X), mm(HALF_X)], "y_mm": [mm(-HALF_Y), mm(HALF_Y)],
                        "color": BORDER_COLOR},
    }
    manifest.update(STRUCTURE_STYLE)
    manifest["structures"] = upper_structures(layers[4]) + lower_structures()
    manifest["regions"] = pits() + stadium_walls() + [canyon()] + entrances()
    os.makedirs(os.path.join(here, "skybox"), exist_ok=True)
    write_sky(os.path.join(here, "skybox", "ubd_skatepark_sky.png"))
    manifest["skybox"] = {"equirect": "skybox/ubd_skatepark_sky.png", "face_size": SKY_FACE_SIZE,
                          "yaw_deg": 0.0,
                          "sun": {"azimuth_deg": SKY_MOON_AZIMUTH_DEG,
                                  "elevation_deg": SKY_MOON_ELEVATION_DEG,
                                  "diameter_deg": SKY_MOON_DIAMETER_DEG,
                                  "color": SKY_MOON_COLOR, "intensity": SKY_MOON_INTENSITY,
                                  "ambient": SKY_MOON_AMBIENT}}
    manifest["spawn_zones"] = [spawn_zone(sx, sy) for sy in (-1, 1) for sx in (-1, 1)]
    manifest["objectives"] = [
        {"kind": "flag_stand", "team": 1 if sy < 0 else 2,
         "position_mm": [0, mm(sy * TOWER_Y_M), mm(TUNNEL_FLOOR_M)], "ground_relative": False}
        for sy in (-1, 1)
    ]
    manifest["modes"] = ["two_flag"]
    with open(os.path.join(here, "ubd_skatepark.json"), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
