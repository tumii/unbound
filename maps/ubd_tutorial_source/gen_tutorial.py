#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Generates the tutorial map: terrain around a 2D course strip, a volcano in the NW corner whose
crater is a shaft down to the lowland, the 2D gap's valley widened into the bowl between pillars
B and C, the East building, pillars A-D, the closed SW building with its booth floors, entered
only through a leaky pipe from the East roof, and the tunnel from the SW building's ground floor
north into the crater's bottom. The SW building carves its site: the ground keeps its height up
to the north and east walls. Leg A's wall runs from the East roof's north edge along pillar A's
east rim, standing on the pillar top and joined to the ring's east end; A's ring is open from
there round the south. Pillar B's stopper is as tall as a light disc jump's apex (rounded up) and
carries a catch tube from 6 to 12 o'clock above it, twice as tall over the pillar top as that
apex plus a light suit and a margin, the rubber pads are plain
grey and leg E has one grapple orb between pillar D and the roof.

Layers (layer_m): layer 0 is the ground everywhere and the tunnel's floor, layer 1 the tunnel's
ceiling and layer 2 the hill over the tunnel. Layers 1 and 2 are a bounded pair that exists only
inside tunnel_roof's rectangle; outside the tunnel's cavity all three layers are the terrain.

Frame: x east, y north, origin at the map centre; metres unless a name ends in _MM.

Deterministic (the pipe's gaps come from a fixed-seed LCG, not Python's random). Outputs (next
to this script): ubd_tutorial.json and ubd_tutorial_layer0..2.png. Run from anywhere:
python3 maps/ubd_tutorial_source/gen_tutorial.py [--check]
--check regenerates into memory and exits 1 naming the first output that differs from the file
on disk. Either way the script exits 1 without writing, naming the fault, when layout_error finds
one.
"""
import json
import math
import os
import struct
import sys
import zlib
from functools import lru_cache

NX = 271
NY = 241
CELL_M = 2.0
# Chosen so 1.0 m and 130.0 m (the lowland and crater floor, the rim) quantise exactly.
Z_ZERO_MM = -59999
Z_STEP_MM = 3

CRATER_C = (-254.0, 224.0)
CRATER_R = 15.0
RIM_Z = 130.0
RIM_W = 6.0
R_TOP = CRATER_R + RIM_W
# The rim stays flat past the crater wall's outer radius by one triangle's reach.
R_FLANK = R_TOP + 1.5 * CELL_M
VOLCANO_POWER = 5.0
VOLCANO_RUNOUT = 120.0
BELT_Z = 20.0
STRIP_HALF = 6.0
STRIP_BLEND = 14.0
VALLEY_X = (18.0, 56.0)
VALLEY_FLAT_Y = 3.0
VALLEY_FLOOR_Z = -49.0
CANYON_FLAT_HALF = 6.0
CANYON_WALL = 6.0
CANYON_EASE = 12.0
RIVER_START_DEG = -30.0
RIVER_DEPTH = 6.0
RIVER_FLAT_HALF = 3.0
RIVER_WALL = 6.0
RIVER_STEP = 1.0
RIVER_KNOTS = [(-190.0, 181.0), (-146.0, 151.0), (-100.0, 118.0), (-60.0, 90.0), (0.0, 47.0),
               (14.0, 40.0), (26.0, 22.0), (30.0, 3.0)]
LOWLAND_Z = 1.0
TUNNEL_FLOOR_Z = LOWLAND_Z
CRATER_FLOOR_Z = TUNNEL_FLOOR_Z
TUNNEL_X = CRATER_C[0]
TUNNEL_HALF_W = 5.0
TUNNEL_H = 5.0
PIPE_DEPTH = 2.5
TUNNEL_Y0 = -18.0
TUNNEL_Y1 = CRATER_C[1] - CRATER_R
TUNNEL_CEILING_MIN = 0.5
TUNNEL_WALL_T = CELL_M + 1.0
Y_MID = (TUNNEL_Y0 + TUNNEL_Y1) / 2
HALF_PIPE_R = 2.0
HALF_PIPE_T = 0.3
R_OUT = HALF_PIPE_R + HALF_PIPE_T
HALF_PIPE_LANE_DX = 3.0
HALF_PIPE_SEGMENT_MAX = 20.0
BEND_R = 3.0
HALF_PIPE_DROP = 0.01
HALF_PIPE_RAMP_DEG = 15.0
HALF_PIPE_RAMP_TOP = 0.05
CRATER_PIT_R = CRATER_R + 1.5 * CELL_M
CRATER_WALL_SECTORS = 24
CRATER_WALL_POINT_DEG = 5.0
CRATER_WALL_TOP_DROP = 0.05
MOUTH_JAMB_GAP = 0.01
PLATFORMS = 12
PLATFORM_W = 2.0
PLATFORM_T = 1.0
PLATFORM_SPAN_DEG = 30.0
PLATFORM_STEP_DEG = 40.0
PLATFORM_RISE = 10.0
PLATFORM_POINT_DEG = 5.0
SPIRAL_START_DEG = 280.0
SPIRAL_COLOR = [0.95, 0.45, 0.12, 1.0]
TUNNEL_STYLE = {"fill_color": [0.08, 0.08, 0.09, 1.0], "grid_color": [1.0, 0.45, 0.1, 0.6],
                "outline_color": [1.0, 0.45, 0.05, 1.0]}
VOLCANO_BOTTOM_R = 8.0
CRATER_GLOW_INSET = 3.0
CRATER_GLOW_H = 0.2
TUNNEL_ENTRANCE_Y = (-26.0, -19.0)
X_B = 40.0
LEG_B_GAP = 103.0
R_A = 5.0
R_CAP = 10.0
X_A = X_B + R_CAP + LEG_B_GAP + R_A
Y_N = 70.0
TOP_Z = 36.0
HILL_Z = 26.0
FLOOR_Z = 7.0

VOLCANO_FOOT = [(-1000.0, 8.0), (-26.0, 8.0), (12.0, 46.0), (12.0, 1000.0)]
VOLCANO_FOOT_FALL = 25.0
FLANK_UNDULATION_RAMP = 20.0
FOOT_SMOOTH_DEG = 20.0
FOOT_SMOOTH_SAMPLES = 21
VALLEY_SEAM_Y = 10.0
BELT_X_MAX = -26.0
BELT_HALF_Y = 14.0
BELT_FALL = 4.0
HILL_HALF_X = 12.0
HILL_BLEND_X = 20.0
HILL_Y = (60.0, 80.0)
HILL_FALL_Y = 100.0
BOWL_RIPPLE = 0.5
STRIP_X_MAX = 16.0
BAND_X = (60.0, 138.0)
BAND_HALF_Y = 10.0
BAND_RIPPLE = 0.5
PAD_XS = (79.0, 119.0)
PAD_HALF_X = 3.0
PAD_HALF_Y = 2.0
PAD_H = 1.0
PAD_DEPTH = 1.0
PAD_LIFT = 0.15
SW_SITE_X_MAX = -4.0
SW_SITE_Y_MAX = -18.0
EAST_SITE_X = (60.0, 166.0)
WALL_T = 1.0
SW_X1 = -4.0
SW_Y1 = -18.0
SW_WALL_Z0 = -5.0
SW_ROOF_Z = 45.0
PIPE_OPENING = {"y": (-26.0, -19.0), "z": (28.0, 36.0)}
FLOOR_TOPS = (8.0, 15.0, 22.0, 29.0)
FLOOR_DEPTH = 5.0
STRIP_Y = (SW_Y1 - WALL_T - FLOOR_DEPTH, SW_Y1 - WALL_T)
STRIP_FLOOR_STYLE = {"fill_color": [0.2, 0.62, 0.58, 1.0], "grid_color": [0.9, 1.0, 0.95, 0.6],
                     "outline_color": [1.0, 1.0, 0.85, 1.0]}
PIPE_A = (70.0, -12.0, 39.0)
PIPE_B = (-5.0, -22.5, 32.0)
PIPE_R = 3.0
PIPE_WALL = 0.3
PIPE_SEGMENTS = 15
PIPE_SWEEP_DEG = 270.0
PIPE_GAP_SEED = 2610
PIPE_HOLE_SEGMENTS = (7, 8)
PIPE_GAP_HOURS_EARLY = (9, 10, 11, 12, 1, 2, 3)
PIPE_HOLE_ZONE_SEGMENTS = (6, 9)
PIPE_CATCH_SEGMENT = 9
PIPE_CATCH_RAMP_LEN = 2.0
PIPE_CATCH_RAMP_DEPTH = 1.5
PIPE_CATCH_RAMP_HALF_W = 1.0
PIPE_CATCH_RAMP_TOP_LEN = 0.05
PIPE_HOLE_ZONE_MARGIN = 1.0
LCG_MUL = 1103515245
LCG_ADD = 12345
LCG_MOD = 1 << 31
BOOTH_PAD = 2.5
BOOTH_ZONE_H = 3.0
BOOTH_COLOR = [0.85, 0.65, 0.2, 1.0]
BOOTH_FLOOR_INSET = 13.0
BOOTH_DX = 6.0
CLUSTER_PAYLOADS = ("explosive", "impulse", "shock", "rubber")
CLUSTER_ROWS = ("ground_mine_%s", "mine_%s", "grenade_sticky_%s", "grenade_impact_%s",
                "grenade_bouncy_%s")
CLUSTER_Y0 = -30.0
CLUSTER_DY = 8.0
MELEE_ROW = {"speed_lance": "explosive", "sword": "impulse", "shock_baton": "shock",
             "buckler": "rubber"}
WEST_LINE_INSET = 4.0
WEST_LINE_Y0 = -30.0
WEST_LINE_DY = 6.0
WEST_LINE_BOOTHS = ["protector", "marker", "railgun", "grapple"]
ARM_BOOTH_PREFIX = "arm_"
ARM_TAG_PREFIX = "UTILITY ARM:"
PIPE_EXTENSION = 2.0
NICHE_X = (-8.0, -5.0)
NICHE_DEPTH = 2.5
NICHE_FLOOR_Z = 35.5
NICHE_H = 2.5
NICHE_WALL = 0.5
STAND_W = 1.4
STAND_DEPTH = 0.6
STAND_H = 1.1
STAND_GAP = 0.1
TAG_H = 0.32
TAG_BACK = 1.2
TAG_Z = 3.0
TAG_RANGE = 60.0
STATS_H = 0.06
STATS_Z = 0.75
STATS_FACE_GAP = 0.03
STATS_RANGE = 6.0
STATS_COLOR = [1.0, 1.0, 1.0, 1.0]
SIGN_YAW_SOUTH = -90.0
LETTER_H = 6.0
LETTER_COLOR = [0.9, 0.9, 0.95, 1.0]
LETTER_E_INSET = (8.0, 4.0)
LETTER_A_BOTTOM = TOP_Z + 40.0
SIZED_WEAPONS = ("chaingun", "disc_launcher", "shuriken_launcher", "impaler", "imploder",
                 "grenade_launcher")
BOOTH_FLOORS = [
    (0, ["pistol", "revolver", "shotgun", "thumper", "impaler_xs", "imploder_xs"]),
    (1, ["suit_light"] + [w + "_s" for w in SIZED_WEAPONS]),
    (2, ["suit_medium"] + [w + "_m" for w in SIZED_WEAPONS]),
    (3, ["suit_heavy"] + [w + "_l" for w in SIZED_WEAPONS] + ["mortar", "boom_blaster"]),
]
NICHE_BOOTH = "ball_launcher"
PIPE_MOUTH_ZONE = (66.0, 72.0, -15.0, -9.0)
PIPE_MOUTH_ZONE_H = 6.0
TOP_FLOOR_ZONE = (-12.0, -5.0, -24.0, -19.0)
TOP_FLOOR_ZONE_H = 4.0
TOP_FLOOR_SPAWN = (-8.5, -21.5)
EAST_SITE_HALF_Y = 24.0
BOT_RANGE_Y = STRIP_Y[0] - 87.0
BOT_ZONES = [("bot_heavy", (-236.0, BOT_RANGE_Y), 3.0),
             ("bot_medium_a", (-141.0, BOT_RANGE_Y), 2.0),
             ("bot_medium_b", (-133.0, BOT_RANGE_Y), 2.0),
             ("bot_ring", (-38.0, BOT_RANGE_Y), 5.0)]
BOT_ZONE_Z = (0.0, 5.0)

SLAB_X = (58.0, 160.0)
SLAB_HALF_Y = 18.0
SUPPORT_XS = (64.0, 109.0, 154.0)
SUPPORT_YS = (-14.0, 0.0, 14.0)
SUPPORT_HALF = 1.0
DOOR_HALF_Y = 2.0
DOOR_H = 4.0
ROOMS = [
    {"name": "room_1", "x": (71.0, 83.0), "half_y": 6.0, "top": 19.0},
    {"name": "room_2", "x": (84.0, 96.0), "half_y": 6.0, "top": 19.0},
    {"name": "room_3", "x": (97.0, 117.0), "half_y": 10.0, "top": 27.0},
    {"name": "room_4", "x": (118.0, 146.0), "half_y": 14.0, "top": 35.0},
]
LOW_WALL_X = (106.5, 107.5)
LOW_WALL_H = 3.0
NORTH_DOOR_X = (130.0, 134.0)
ROOF_X = (70.0, 156.5)
ROOF_HALF_Y = 15.0
COLUMN_R = 5.0
KNOLL_TOP_R = COLUMN_R + 4.0
KNOLL_FALL = 60.0
CAP_Z = 35.0
STOPPER_T = 0.5
STOPPER_SEGMENTS = 12
STOPPER_SWEEP_DEG = 180.0
STOPPER_OVERLAP = 0.15
# course_dims' light disc_jump_apex_mm / 1000 (tools/course_dims, probeMap); the map test
# checks TUBE_TOP against the live measure.
LIGHT_DISC_APEX = 13.036
# unbound/common/suit/suits.hpp light height.
LIGHT_H = 1.8
PILLARS = [
    {"name": "pillar_a", "center": (X_A, Y_N), "cap": False, "from_clock": 10, "to_clock": 4,
     "stopper_h": 10.0, "open_deg": (-7.5, 22.5)},
    {"name": "pillar_b", "center": (X_B, Y_N), "cap": True, "from_clock": 7, "to_clock": 1,
     "stopper_h": float(math.ceil(LIGHT_DISC_APEX)), "tube_from_clock": 6},
    {"name": "pillar_c", "center": (X_B, -Y_N), "cap": True, "from_clock": 4, "to_clock": 10,
     "stopper_h": 10.0},
    {"name": "pillar_d", "center": (X_A, -Y_N), "cap": False, "from_clock": 1, "to_clock": 7,
     "stopper_h": 5.0},
]
PILLAR_SEAT_DEPTH = 1.0
OLD_STEP = {"center": (-164.0, 0.0, 18.65), "half": (1.0, 8.0, 1.0)}
OLD_HOUSE = {"center": (-40.0, 0.0, 19.25), "half": (10.0, 8.0, 4.75)}
OLD_ZONE_HALF_Y = 8.0
OLD_ZONES = [
    ("start", None, (15.0, 50.0)),
    ("move_left", (-205.0, -195.0), (15.0, 50.0)),
    ("move_right", (-185.0, -175.0), (12.0, 47.0)),
    ("step", (-150.0, -140.0), (16.47, 51.47)),
    ("bowl_exit", (-70.0, -60.0), (15.808, 50.808)),
    ("building", (-40.0, -30.0), (19.0, 54.0)),
]
START_CENTER = (-190.0, 0.0)
START_RADIUS = 6.0
ZONE_H = 4.0
ROOM_ZONE_H = 3.0
GAP_ZONE_X = (58.0, 70.0)
GAP_ZONE_HALF_Y = 6.0
VALLEY_ZONE_Z = (-50.0, -40.0)
GRENADE_TARGETS_X = (109.0, 116.0)
GRENADE_TARGETS_HALF_Y = 4.0
GRENADE_TARGETS_H = 1.5
BOSS_X = (136.0, 144.0)
BOSS_HALF_Y = 6.0
BOSS_H = 3.0
BALCONY_NORTH_X = (128.0, 136.0)
BALCONY_NORTH_Y = (15.0, 18.0)
ROOF_EDGE_X = (128.0, 136.0)
ROOF_EDGE_Y = (12.0, 19.0)
SPAWN_RADIUS = 2.0
WALLS = [{"x": (X_A + R_A - STOPPER_T / 2, X_A + R_A + STOPPER_T / 2),
          "y": (ROOF_HALF_Y, Y_N + R_A * math.sin(math.radians(15.0)) + STOPPER_OVERLAP)}]
WALL_Z = (TOP_Z, TOP_Z + PILLARS[0]["stopper_h"])
TUBE_MARGIN = 1.0
# Twice a light's best disc jump (rounded up) plus its height and a margin: the catch tube's
# height over the pillar top.
TUBE_H = 2 * (math.ceil(LIGHT_DISC_APEX) + math.ceil(LIGHT_H) + TUBE_MARGIN)
TUBE_TOP = TOP_Z + TUBE_H
# ISSUE 26-12-06-32 The tutorial's B letter is cut off by the tube rim seen from the closed side
ORB_R = 2.5
# The orb's surface distance from a point ORB_HAND_H above D's top centre. The hook's own
# radius and the muzzle ahead of the hand reach about 1 m past the 40 m rope range, so at this
# distance every suit hooks from D's centre and none from 2 m south of it.
ORB_REACH = 40.25
ORB_HAND_H = 1.5
ORB_XY = (X_A - 4.0, (-Y_N - ROOF_HALF_Y) / 2)
ORB_Z = TOP_Z + ORB_HAND_H + math.sqrt((ORB_REACH + ORB_R) ** 2
                                       - (ORB_XY[0] - X_A) ** 2 - (ORB_XY[1] + Y_N) ** 2)
BOWL_ZONE = {"x": (24.0, 56.0), "y": (-56.0, 56.0), "z": (-52.0, 30.0)}
ROOF_EDGE_SPAWN = (143.0, 11.0)
SPAWN_HALF_SPAN = 1.0

# The 2D course profile along y = 0 (x = -270 + 2 * i for i in 0..143, ending at the kicker lip
# above the valley), metres.
STRIP_PROFILE_M = [
    17.878, 17.572, 17.326, 17.146, 17.036, 17.0, 17.036, 17.146, 17.326, 17.572, 17.878,
    18.236, 18.638, 19.072, 19.53, 20.0, 20.47, 20.928, 21.362, 21.764, 22.122, 22.428, 22.674,
    22.854, 22.964, 23.0, 22.964, 22.854, 22.674, 22.428, 22.122, 21.764, 21.362, 20.928,
    20.47, 20.0, 19.53, 19.072, 18.638, 18.236, 17.878, 17.572, 17.326, 17.146, 17.036, 17.0,
    17.036, 17.146, 17.326, 17.572, 17.878, 18.236, 18.638, 19.072, 19.53, 20.0, 20.47, 20.928,
    21.362, 21.764, 22.122, 22.032, 21.686, 21.254, 20.83, 20.334, 19.764, 19.12, 18.406,
    17.628, 16.788, 15.896, 14.962, 13.914, 12.864, 12.0, 11.392, 10.994, 10.638, 10.236,
    9.878, 9.572, 9.326, 9.146, 9.036, 9.0, 9.036, 9.146, 9.238, 9.418, 9.878, 10.682, 11.75,
    12.872, 13.93, 15.0, 16.07, 17.128, 18.25, 19.318, 20.122, 20.582, 20.762, 20.854, 20.964,
    21.0, 20.964, 20.854, 20.674, 20.428, 20.122, 19.764, 19.362, 18.928, 18.47, 18.0, 17.53,
    17.072, 16.754, 16.704, 16.93, 17.554, 17.75, 16.946, 15.75, 14.684, 13.5, 12.184, 10.75,
    9.25, 7.75, 6.316, 5.0, 3.816, 2.75, 1.75, 0.624, -0.802, -1.5, -1.052, 0.124, 1.0, 1.75,
    2.566,
]


def smoothstep(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def mm(v_m):
    return int(round(v_m * 1000.0))


def sample_x(ix):
    return (ix - (NX - 1) / 2) * CELL_M


def sample_y(iy):
    return (iy - (NY - 1) / 2) * CELL_M


Y_END = sample_y(int((TUNNEL_Y1 - sample_y(0)) // CELL_M))
HALL_X = (sample_x(0) + WALL_T, SW_X1 - WALL_T)
FLOOR_LEN = (HALL_X[1] - HALL_X[0]) / 4


def undulation(x, y):
    """A gentle deterministic swell of at most 3 m either way, metres."""
    return (1.5 * math.sin(2 * math.pi * x / 80) * math.cos(2 * math.pi * y / 60)
            + 1.5 * math.cos(2 * math.pi * x / 60 + 0.7) * math.sin(2 * math.pi * y / 80 + 1.3))


def base_z(x, y):
    """The lowland: LOWLAND_Z plus the undulation, metres."""
    return LOWLAND_Z + undulation(x, y)


def foot_distance(x, y):
    """Distance from CRATER_C to VOLCANO_FOOT along the ray through (x, y); inf when none."""
    cx, cy = CRATER_C
    dx, dy = x - cx, y - cy
    length = math.hypot(dx, dy)
    if length == 0.0:
        return math.inf
    dx, dy = dx / length, dy / length
    best = math.inf
    for (ax, ay), (bx, by) in zip(VOLCANO_FOOT, VOLCANO_FOOT[1:]):
        ex, ey = bx - ax, by - ay
        denom = dx * ey - dy * ex
        if abs(denom) < 1e-12:
            continue
        t = ((ax - cx) * ey - (ay - cy) * ex) / denom
        s = ((ax - cx) * dy - (ay - cy) * dx) / denom
        if t >= 0.0 and 0.0 <= s <= 1.0:
            best = min(best, t)
    return best


def smooth_foot_distance(x, y):
    """foot_distance averaged over FOOT_SMOOTH_SAMPLES ray angles spread over FOOT_SMOOTH_DEG
    around the ray through (x, y), so the foot polyline's corners give no crease in the flank;
    rays that miss the foot are left out, and inf when every ray misses."""
    cx, cy = CRATER_C
    d = math.hypot(x - cx, y - cy)
    if d == 0.0:
        return math.inf
    a0 = math.atan2(y - cy, x - cx)
    hits = []
    for i in range(FOOT_SMOOTH_SAMPLES):
        a = a0 + math.radians(FOOT_SMOOTH_DEG) * (i / (FOOT_SMOOTH_SAMPLES - 1) - 0.5)
        f = foot_distance(cx + math.cos(a), cy + math.sin(a))
        if f != math.inf:
            hits.append(f)
    return sum(hits) / len(hits) if hits else math.inf


def runout(y):
    """The width (metres) over which the volcano's foot falls to the lowland: VOLCANO_FOOT_FALL
    beside the strip, easing to VOLCANO_RUNOUT north of the belt."""
    return lerp(VOLCANO_FOOT_FALL, VOLCANO_RUNOUT, smoothstep((y - BELT_HALF_Y) / 16.0))


def volcano_z(x, y):
    """The volcano, metres, with d the distance to CRATER_C and f the smoothed foot distance:
    CRATER_FLOOR_Z for d < CRATER_PIT_R (beyond the crater wall at CRATER_R, so no heightmap
    triangle stands inside the shaft; crater_wall() is the drawn and solid wall), RIM_Z out to
    R_FLANK (every heightmap triangle with a pit sample ends inside R_TOP, the wall's outer
    radius, and every triangle reaching R_TOP has its samples at RIM_Z), a power-law flank
    from RIM_Z down to BELT_Z at f plus an undulation that ramps in off the rim (so the foot lies
    at BELT_Z +- 3 m), then a runout into the lowland over runout(y). Where the ray misses the
    foot (f = inf, toward the NW corner) the surface stays at RIM_Z plus the undulation out to the
    map edge."""
    d = math.hypot(x - CRATER_C[0], y - CRATER_C[1])
    if d < CRATER_PIT_R:
        return CRATER_FLOOR_Z
    if d <= R_FLANK:
        return RIM_Z
    f = smooth_foot_distance(x, y)
    if d <= f:
        u = (d - R_FLANK) / (f - R_FLANK)
        return (BELT_Z + (RIM_Z - BELT_Z) * (1.0 - u) ** VOLCANO_POWER
                + undulation(x, y) * smoothstep((d - R_FLANK) / FLANK_UNDULATION_RAMP))
    return lerp(BELT_Z, base_z(x, y), smoothstep((d - f) / runout(y)))


def belt_z(x, y):
    """The belt plateau over the lowland: BELT_Z plus the undulation for x <= BELT_X_MAX and
    y <= BELT_HALF_Y, falling to base_z over BELT_FALL to the north and to the east. It has no
    fall to the south: it keeps its height up to the SW site's line y = SW_SITE_Y_MAX, where the
    SW building's north wall stands and its roof carves the site."""
    w = 1.0 - smoothstep((y - BELT_HALF_Y) / BELT_FALL)
    w *= 1.0 - smoothstep((x - BELT_X_MAX) / BELT_FALL)
    return lerp(base_z(x, y), BELT_Z + undulation(x, y), w)


def hill_z(x, y):
    """B's knoll for y > 0: HILL_Z within KNOLL_TOP_R of B's centre, falling to the lowland over
    KNOLL_FALL. C's mesa for y <= 0."""
    if y > 0.0:
        r = math.hypot(x - X_B, y - Y_N)
        return lerp(base_z(x, y), HILL_Z, 1.0 - smoothstep((r - KNOLL_TOP_R) / KNOLL_FALL))
    ay = abs(y)
    wx = 1.0 - smoothstep((abs(x - X_B) - HILL_HALF_X) / (HILL_BLEND_X - HILL_HALF_X))
    if ay < HILL_Y[0]:
        wy = 0.0
    elif ay <= HILL_Y[1]:
        wy = 1.0
    else:
        wy = 1.0 - smoothstep((ay - HILL_Y[1]) / (HILL_FALL_Y - HILL_Y[1]))
    return lerp(base_z(x, y), HILL_Z, wx * wy)


def valley_z(x, y):
    """The valley's cross-section: flat at VALLEY_FLOOR_Z for |y| <= VALLEY_FLAT_Y, rising to
    HILL_Z at |y| = HILL_Y[0], with a ripple that fades in off the flat floor."""
    ay = abs(y)
    rise = smoothstep((ay - VALLEY_FLAT_Y) / (HILL_Y[0] - VALLEY_FLAT_Y))
    ripple = math.sin(2 * math.pi * x / 24) * math.cos(2 * math.pi * y / 24)
    return (VALLEY_FLOOR_Z + (HILL_Z - VALLEY_FLOOR_Z) * rise
            + BOWL_RIPPLE * ripple * smoothstep((ay - VALLEY_FLAT_Y) / 10.0))


def valley_end_blend(y):
    """How far (metres) the valley's x ends ease into the surroundings at y: 0 (sheer) for
    |y| <= 4, 12 beyond |y| = 12."""
    return 12.0 * smoothstep((abs(y) - 4.0) / 8.0)


def strip_z(x):
    return STRIP_PROFILE_M[int(round((x + (NX - 1) / 2 * CELL_M) / CELL_M))]


def valley_blend(x, y, z):
    """The valley over the surroundings `z` (metres) for |y| <= HILL_Y[0]: valley_z inside
    VALLEY_X; its west end eases outward and its east end inward over valley_end_blend(y), so
    nothing east of VALLEY_X changes; on the north side, within VALLEY_SEAM_Y of y = HILL_Y[0],
    it eases into `z` so B's knoll meets it without a step. On the south side the valley meets
    C's mesa at HILL_Z only where the valley is full depth (x <= VALLEY_X[1] -
    valley_end_blend(y)) and the mesa is full height; elsewhere along y = -HILL_Y[0] a step
    remains."""
    ay = abs(y)
    if ay > HILL_Y[0]:
        return z
    w = valley_end_blend(y)
    if x < VALLEY_X[0]:
        if w == 0.0 or VALLEY_X[0] - x >= w:
            return z
        t = 1.0 - smoothstep((VALLEY_X[0] - x) / w)
    elif x <= VALLEY_X[1]:
        t = 1.0 if w == 0.0 else smoothstep((VALLEY_X[1] - x) / w)
    else:
        return z
    if y > 0.0:
        t *= 1.0 - smoothstep((y - (HILL_Y[0] - VALLEY_SEAM_Y)) / VALLEY_SEAM_Y)
    return lerp(z, valley_z(x, y), t)


@lru_cache(maxsize=None)
def pre_river_m(x, y):
    """The ground surface before the river, canyon and crater pit are cut in, metres: the
    lowland, volcano, belt and hills by maximum, the strip, the valley, the C-D band (flat at
    LOWLAND_Z + PAD_H within PAD_HALF_X of each of PAD_XS and PAD_HALF_Y of y = -Y_N) and the
    building sites, the later overriding the earlier. The SW site (x <= SW_SITE_X_MAX and
    y <= SW_SITE_Y_MAX): LOWLAND_Z at every sample with x < SW_SITE_X_MAX and y < SW_SITE_Y_MAX;
    on the lines x == SW_SITE_X_MAX and y == SW_SITE_Y_MAX the surface so far, raised to
    LOWLAND_Z where it lies below (the SW building's roof carves what stands above the floor
    inside the footprint). The East site: LOWLAND_Z."""
    z = base_z(x, y)
    z = max(z, volcano_z(x, y))
    z = max(z, belt_z(x, y))
    z = max(z, hill_z(x, y))
    if x <= STRIP_X_MAX and abs(y) <= STRIP_BLEND:
        z = lerp(strip_z(x), z, smoothstep((abs(y) - STRIP_HALF) / (STRIP_BLEND - STRIP_HALF)))
    z = valley_blend(x, y, z)
    if BAND_X[0] <= x <= BAND_X[1] and abs(y + Y_N) <= BAND_HALF_Y:
        z = LOWLAND_Z + BAND_RIPPLE * math.sin(2 * math.pi * x / 24)
        if abs(y + Y_N) <= PAD_HALF_Y and any(abs(x - px) <= PAD_HALF_X for px in PAD_XS):
            z = LOWLAND_Z + PAD_H
    if x <= SW_SITE_X_MAX and y <= SW_SITE_Y_MAX:
        on_edge = x == SW_SITE_X_MAX or y == SW_SITE_Y_MAX
        z = max(z, LOWLAND_Z) if on_edge else LOWLAND_Z
    if abs(y) <= EAST_SITE_HALF_Y:
        if EAST_SITE_X[0] <= x <= EAST_SITE_X[1]:
            z = LOWLAND_Z
        elif VALLEY_X[1] < x < EAST_SITE_X[0]:
            z = lerp(z, LOWLAND_Z, smoothstep((x - VALLEY_X[1]) / (EAST_SITE_X[0] - VALLEY_X[1])))
    return z


def river_path():
    """The river's centreline knots (x, y), metres, from R0 (R_FLANK + CELL_M from CRATER_C on
    bearing RIVER_START_DEG) to the valley floor's north-west part."""
    a = math.radians(RIVER_START_DEG)
    r = R_FLANK + CELL_M
    return [(CRATER_C[0] + r * math.cos(a), CRATER_C[1] + r * math.sin(a))] + RIVER_KNOTS


@lru_cache(maxsize=None)
def river_floor_samples():
    """The river floor every RIVER_STEP along river_path() from R0, the path's end last: the
    running minimum of pre_river_m - RIVER_DEPTH at the centreline, never below
    VALLEY_FLOOR_Z, as (arc length, floor) pairs."""
    knots = river_path()
    out = []
    low = math.inf
    walked = 0.0
    for (ax, ay), (bx, by) in zip(knots, knots[1:]):
        seg = math.hypot(bx - ax, by - ay)
        n = max(1, math.ceil(seg / RIVER_STEP))
        start = 0 if not out else 1
        for i in range(start, n + 1):
            t = i / n
            low = min(low, pre_river_m(lerp(ax, bx, t), lerp(ay, by, t)) - RIVER_DEPTH)
            out.append((walked + t * seg, max(VALLEY_FLOOR_Z, low)))
        walked += seg
    return tuple(out)


def river_floor_m(s):
    """The river floor at arc length s (metres from R0, clamped to the path): max(VALLEY_FLOOR_Z,
    running minimum of pre_river_m - RIVER_DEPTH sampled every RIVER_STEP along the path up to
    s), linear between samples. Never increases with s; equals VALLEY_FLOOR_Z at the last knot."""
    samples = river_floor_samples()
    if s <= samples[0][0]:
        return samples[0][1]
    for (s0, f0), (s1, f1) in zip(samples, samples[1:]):
        if s <= s1:
            return lerp(f0, f1, (s - s0) / (s1 - s0))
    return samples[-1][1]


def river_nearest(x, y):
    """(d, s): the distance from (x, y) to the river_path() polyline and the arc length from R0
    of the nearest point on it (the first such point along the path on a tie)."""
    knots = river_path()
    best = (math.inf, 0.0)
    walked = 0.0
    for (ax, ay), (bx, by) in zip(knots, knots[1:]):
        dx, dy = bx - ax, by - ay
        seg = math.hypot(dx, dy)
        t = min(1.0, max(0.0, ((x - ax) * dx + (y - ay) * dy) / (seg * seg)))
        d = math.hypot(x - ax - t * dx, y - ay - t * dy)
        if d < best[0]:
            best = (d, walked + t * seg)
        walked += seg
    return best


def river_z(x, y, z):
    """z with the river cut in: min(z, lerp(floor, z, smoothstep((d - RIVER_FLAT_HALF) /
    RIVER_WALL))) for d < RIVER_FLAT_HALF + RIVER_WALL from the path and more than R_FLANK +
    CELL_M from CRATER_C, floor = river_floor_m at the nearest point; z elsewhere. Never raises
    z."""
    if math.hypot(x - CRATER_C[0], y - CRATER_C[1]) <= R_FLANK + CELL_M:
        return z
    d, along = river_nearest(x, y)
    if d >= RIVER_FLAT_HALF + RIVER_WALL:
        return z
    return min(z, lerp(river_floor_m(along), z, smoothstep((d - RIVER_FLAT_HALF) / RIVER_WALL)))


def canyon_z(x, y, z):
    """z with the canyon cut in, for x >= VALLEY_X[0]: c = lerp(VALLEY_FLOOR_Z, z,
    smoothstep((|y| - CANYON_FLAT_HALF) / CANYON_WALL)), eased in over CANYON_EASE from
    VALLEY_X[0]: min(z, lerp(z, c, smoothstep((x - VALLEY_X[0]) / CANYON_EASE))). z for x <
    VALLEY_X[0]. Never raises z."""
    if x < VALLEY_X[0]:
        return z
    c = lerp(VALLEY_FLOOR_Z, z, smoothstep((abs(y) - CANYON_FLAT_HALF) / CANYON_WALL))
    return min(z, lerp(z, c, smoothstep((x - VALLEY_X[0]) / CANYON_EASE)))


@lru_cache(maxsize=None)
def terrain_m(x, y):
    """The ground surface, metres: pre_river_m, then the river (river_z), then the canyon
    (canyon_z), then the crater pit (CRATER_FLOOR_Z inside CRATER_PIT_R of CRATER_C), the later
    overriding the earlier."""
    z = canyon_z(x, y, river_z(x, y, pre_river_m(x, y)))
    if math.hypot(x - CRATER_C[0], y - CRATER_C[1]) < CRATER_PIT_R:
        z = CRATER_FLOOR_Z
    return z


def quantise(z_m):
    """The 16-bit sample nearest z_m metres, clamped to 0..65535; its height is Z_ZERO_MM +
    q * Z_STEP_MM millimetres."""
    return min(65535, max(0, int(round((z_m * 1000.0 - Z_ZERO_MM) / Z_STEP_MM))))


def in_cavity(x, y):
    """Whether (x, y) lies in the tunnel cavity's footprint: |x - TUNNEL_X| <= TUNNEL_HALF_W +
    CELL_M and TUNNEL_Y0 <= y <= TUNNEL_Y1."""
    return abs(x - TUNNEL_X) <= TUNNEL_HALF_W + CELL_M and TUNNEL_Y0 <= y <= TUNNEL_Y1


def is_tunnel(x, y):
    """Whether (x, y) is a tunnel sample: in_cavity north of the row y == TUNNEL_Y0 (the roof's
    south lip) with terrain_m at least TUNNEL_CEILING_MIN above the ceiling TUNNEL_FLOOR_Z +
    TUNNEL_H."""
    return (in_cavity(x, y) and y > TUNNEL_Y0
            and terrain_m(x, y) >= TUNNEL_FLOOR_Z + TUNNEL_H + TUNNEL_CEILING_MIN)


def layer_m(layer, x, y):
    """Layer 0, 1 or 2's height at (x, y), metres, with s = terrain_m(x, y),
    F = TUNNEL_FLOOR_Z - PIPE_DEPTH and C = TUNNEL_FLOOR_Z + TUNNEL_H.
    Layer 0 is the ground everywhere and the tunnel's floor, layer 1 the tunnel's ceiling,
    layer 2 the hill over the tunnel; layers 1 and 2 are a bounded pair that exists only inside
    tunnel_roof's rectangle.
    - A tunnel sample (is_tunnel): F, C, s.
    - The roof's south lip (in_cavity and y == TUNNEL_Y0): F, C, terrain_m(x, y + CELL_M), so the
      roof's edge stands on the SW building's north wall at the height of the hill one row north.
    - Any other cavity sample (the row y == Y_END past the north end): F, s, s; the floor's drop
      runs on under tunnel_floor's cap.
    - Every other sample: s, s, s.
    At every sample layer 0 <= layer 1 <= layer 2."""
    s = terrain_m(x, y)
    floor, ceiling = TUNNEL_FLOOR_Z - PIPE_DEPTH, TUNNEL_FLOOR_Z + TUNNEL_H
    if is_tunnel(x, y):
        return (floor, ceiling, s)[layer]
    if in_cavity(x, y) and y == TUNNEL_Y0:
        return (floor, ceiling, terrain_m(x, y + CELL_M))[layer]
    if in_cavity(x, y) and layer == 0:
        return floor
    return s


def layout_error():
    """The first fault in what tunnel_roof's rectangle relies on, as a message, or None: a cavity
    column (in_cavity) whose tunnel samples (is_tunnel) are not exactly the rows TUNNEL_Y0 +
    CELL_M to Y_END - CELL_M, a cavity sample on any other row than TUNNEL_Y0 and Y_END that is
    no tunnel sample, or a grid sample where layer_m breaks layer 0 <= layer 1 <= layer 2."""
    rows = [sample_y(iy) for iy in range(NY)]
    want = [y for y in rows if TUNNEL_Y0 + CELL_M <= y <= Y_END - CELL_M]
    for ix in range(NX):
        x = sample_x(ix)
        cavity = [y for y in rows if in_cavity(x, y)]
        if not cavity:
            continue
        tunnel = [y for y in cavity if is_tunnel(x, y)]
        if tunnel != want:
            return "column x = %g: tunnel rows are not %g to %g" % (x, want[0], want[-1])
        rest = [y for y in cavity if y not in tunnel]
        if rest != [TUNNEL_Y0, Y_END]:
            return "column x = %g: non-tunnel cavity rows %s" % (x, rest)
    for iy in range(NY):
        for ix in range(NX):
            x, y = sample_x(ix), sample_y(iy)
            z = [layer_m(i, x, y) for i in range(3)]
            if not z[0] <= z[1] <= z[2]:
                return "sample (%g, %g): layers out of order %s" % (x, y, z)
    return None


def png_chunk(tag, data):
    body = tag + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)


def png_bytes(depth, rows):
    """A greyscale PNG NX x NY of `depth` bits from raw scanlines `rows` (top row first)."""
    ihdr = struct.pack(">IIBBBBB", NX, NY, depth, 0, 0, 0, 0)
    raw = b"".join(b"\x00" + row for row in rows)
    return (b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", ihdr)
            + png_chunk(b"IDAT", zlib.compress(raw, 9)) + png_chunk(b"IEND", b""))


def terrain_grid(layer=2):
    """Layer `layer`'s quantised samples (layer_m), row 0 southmost."""
    return [[quantise(layer_m(layer, sample_x(ix), sample_y(iy))) for ix in range(NX)]
            for iy in range(NY)]


def png16_bytes(samples):
    """A 16-bit greyscale PNG of `samples` (row 0 southmost, written last)."""
    return png_bytes(16, [b"".join(struct.pack(">H", v) for v in samples[NY - 1 - row])
                          for row in range(NY)])


def read_png16(path):
    """A 16-bit greyscale PNG as rows of samples, row 0 = the southmost (lowest y)."""
    with open(path, "rb") as f:
        data = f.read()
    pos = 8
    idat = b""
    width = height = 0
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        tag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        if tag == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            if depth != 16 or color != 0:
                raise ValueError(path + ": not a 16-bit greyscale PNG")
        elif tag == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 2
    rows = []
    prev = bytearray(stride)
    i = 0
    for _ in range(height):
        ftype = raw[i]
        line = bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for b in range(stride):
            a = line[b - 2] if b >= 2 else 0
            up = prev[b]
            c = prev[b - 2] if b >= 2 else 0
            if ftype == 1:
                line[b] = (line[b] + a) & 255
            elif ftype == 2:
                line[b] = (line[b] + up) & 255
            elif ftype == 3:
                line[b] = (line[b] + (a + up) // 2) & 255
            elif ftype == 4:
                p = a + up - c
                pa, pb, pc = abs(p - a), abs(p - up), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (up if pb <= pc else c)
                line[b] = (line[b] + pred) & 255
        rows.append([struct.unpack(">H", bytes(line[2 * x:2 * x + 2]))[0] for x in range(width)])
        prev = line
    return [rows[height - 1 - r] for r in range(height)]


def tunnel_styled(records):
    """`records`, each updated with TUNNEL_STYLE (the tunnel's and crater's dark fill, orange grid
    and outline)."""
    for record in records:
        record.update(TUNNEL_STYLE)
    return records


def tunnel_walls():
    """The tunnel's side walls: one box per side from TUNNEL_X +- TUNNEL_HALF_W outward by
    TUNNEL_WALL_T, y TUNNEL_Y0 to TUNNEL_Y1, z TUNNEL_FLOOR_Z - PIPE_DEPTH to the ceiling
    TUNNEL_FLOOR_Z + TUNNEL_H (inside tunnel_roof's rectangle, under the hill that layer 2
    draws, so the volcano's outside is unchanged), styled TUNNEL_STYLE."""
    lo, hi = TUNNEL_FLOOR_Z - PIPE_DEPTH, TUNNEL_FLOOR_Z + TUNNEL_H
    hw, w = TUNNEL_HALF_W, TUNNEL_HALF_W + TUNNEL_WALL_T
    return tunnel_styled([box(TUNNEL_X - w, TUNNEL_X - hw, TUNNEL_Y0, TUNNEL_Y1, lo, hi),
                          box(TUNNEL_X + hw, TUNNEL_X + w, TUNNEL_Y0, TUNNEL_Y1, lo, hi)])


def ring_point(r, deg):
    a = math.radians(deg)
    return [mm(CRATER_C[0] + r * math.cos(a)), mm(CRATER_C[1] + r * math.sin(a))]


def ring_piece(a_in0, a_in1, a_out0, a_out1):
    """An annulus piece r CRATER_R..R_TOP about CRATER_C: the inner arc from a_in0 to a_in1 and
    the outer arc back from a_out1 to a_out0 (degrees, counter-clockwise), a point at least every
    CRATER_WALL_POINT_DEG on each arc."""
    n_in = max(1, math.ceil((a_in1 - a_in0) / CRATER_WALL_POINT_DEG))
    n_out = max(1, math.ceil((a_out1 - a_out0) / CRATER_WALL_POINT_DEG))
    pts = [ring_point(CRATER_R, a_in0 + (a_in1 - a_in0) * i / n_in) for i in range(n_in + 1)]
    pts += [ring_point(R_TOP, a_out1 - (a_out1 - a_out0) * i / n_out) for i in range(n_out + 1)]
    return pts


def crater_wall():
    """The shaft's wall as solid z_span regions over the annulus r CRATER_R..R_TOP about CRATER_C,
    up to RIM_Z - CRATER_WALL_TOP_DROP (just under the heightmap rim, so the rim draws once):
    the mouth piece between the lines x = TUNNEL_X +- (TUNNEL_HALF_W + MOUTH_JAMB_GAP) south of
    the centre from the tunnel's ceiling TUNNEL_FLOOR_Z + TUNNEL_H up, and the rest of the ring
    in CRATER_WALL_SECTORS pieces from CRATER_FLOOR_Z up, each joining its neighbours along a
    straight edge. Every piece is styled TUNNEL_STYLE."""
    w = TUNNEL_HALF_W + MOUTH_JAMB_GAP
    di = math.degrees(math.asin(w / CRATER_R))
    do = math.degrees(math.asin(w / R_TOP))
    top = mm(RIM_Z - CRATER_WALL_TOP_DROP)

    def region(pts, z0):
        return dict({"shape": "polygon", "sign": "solid", "extent": "z_span", "base_layer": 0,
                     "points_mm": pts, "z_min_mm": mm(z0), "z_max_mm": top}, **TUNNEL_STYLE)

    out = [region(ring_piece(270.0 - di, 270.0 + di, 270.0 - do, 270.0 + do),
                  TUNNEL_FLOOR_Z + TUNNEL_H)]
    n = CRATER_WALL_SECTORS
    for k in range(n):
        a_in = [lerp(270.0 + di, 630.0 - di, (k + j) / n) for j in (0, 1)]
        a_out = [lerp(270.0 + do, 630.0 - do, (k + j) / n) for j in (0, 1)]
        out.append(region(ring_piece(a_in[0], a_in[1], a_out[0], a_out[1]), CRATER_FLOOR_Z))
    return out


def spiral_platforms():
    """PLATFORMS solid z_span annular sectors against the crater wall, r CRATER_R - PLATFORM_W to
    CRATER_R about CRATER_C: platform k covers PLATFORM_SPAN_DEG counter-clockwise from
    SPIRAL_START_DEG + PLATFORM_STEP_DEG * k (degrees from +x), its top at TUNNEL_FLOOR_Z +
    PLATFORM_RISE * (k + 1) and PLATFORM_T thick, its polygon a point every PLATFORM_POINT_DEG
    on both arcs, filled SPIRAL_COLOR with TUNNEL_STYLE's grid and outline colours."""
    cx, cy = CRATER_C
    n = int(round(PLATFORM_SPAN_DEG / PLATFORM_POINT_DEG))
    out = []
    for k in range(PLATFORMS):
        start = (SPIRAL_START_DEG + PLATFORM_STEP_DEG * k) % 360.0
        angles = [math.radians(start + PLATFORM_POINT_DEG * i) for i in range(n + 1)]
        pts = [[mm(cx + CRATER_R * math.cos(a)), mm(cy + CRATER_R * math.sin(a))]
               for a in angles]
        r_in = CRATER_R - PLATFORM_W
        pts += [[mm(cx + r_in * math.cos(a)), mm(cy + r_in * math.sin(a))]
                for a in reversed(angles)]
        top = TUNNEL_FLOOR_Z + PLATFORM_RISE * (k + 1)
        out.append({"shape": "polygon", "sign": "solid", "extent": "z_span", "base_layer": 0,
                    "points_mm": pts, "z_min_mm": mm(top - PLATFORM_T), "z_max_mm": mm(top),
                    "fill_color": SPIRAL_COLOR, "grid_color": TUNNEL_STYLE["grid_color"],
                    "outline_color": TUNNEL_STYLE["outline_color"]})
    return out


def tunnel_roof():
    """The footprint of the bounded pair of layers 1 and 2 (the tunnel's roof slab): a solid
    layer_gap polygon region on base_layer 1 with corners at x = TUNNEL_X -+ (TUNNEL_HALF_W +
    2 * CELL_M - 1.0) and y = TUNNEL_Y0 and Y_END - CELL_M, counter-clockwise from the south-west
    corner, styled TUNNEL_STYLE. Its south border, from the ceiling to the roof's lip, is the
    face over the tunnel's south mouth; on its west and east borders the three layers meet."""
    w = TUNNEL_HALF_W + 2 * CELL_M - 1.0
    y1 = Y_END - CELL_M
    pts = [[mm(TUNNEL_X - w), mm(TUNNEL_Y0)], [mm(TUNNEL_X + w), mm(TUNNEL_Y0)],
           [mm(TUNNEL_X + w), mm(y1)], [mm(TUNNEL_X - w), mm(y1)]]
    return dict({"shape": "polygon", "sign": "solid", "extent": "layer_gap", "base_layer": 1,
                 "points_mm": pts}, **TUNNEL_STYLE)


def regions():
    """The crater wall, then the spiral platforms against it, then tunnel_roof."""
    return crater_wall() + spiral_platforms() + [tunnel_roof()]


def box(x0, x1, y0, y1, z0, z1, yaw_deg=None):
    record = {"kind": "box",
              "center_mm": [mm((x0 + x1) / 2), mm((y0 + y1) / 2), mm((z0 + z1) / 2)],
              "half_mm": [mm((x1 - x0) / 2), mm((y1 - y0) / 2), mm((z1 - z0) / 2)]}
    if yaw_deg is not None:
        record["yaw_deg"] = yaw_deg
    return record


def frustum(cx, cy, r_bottom, r_top, z0, z1):
    return {"kind": "frustum", "center_mm": [mm(cx), mm(cy), mm((z0 + z1) / 2)],
            "bottom_radius_mm": mm(r_bottom), "top_radius_mm": mm(r_top),
            "half_height_mm": mm((z1 - z0) / 2)}


def sphere(cx, cy, cz, r):
    return {"kind": "sphere", "center_mm": [mm(cx), mm(cy), mm(cz)], "radius_mm": mm(r)}


def leg_a_walls():
    """One box per WALLS entry over its x and y span, from WALL_Z[0] to WALL_Z[1]. The wall stands
    on A's rim band from the pillar top (TOP_Z) to the ring's top (A's stopper_h above it), its
    west (ride) face at the stopper's mid radius east of A's centre. It runs north from the roof's
    north edge (ROOF_HALF_Y), stands east of the roof, and ends past the south end of the ring's
    east segment, overlapping it with no slit; A's ring is open from there round the south."""
    return [box(w["x"][0], w["x"][1], w["y"][0], w["y"][1], WALL_Z[0], WALL_Z[1]) for w in WALLS]


def rubber_pads():
    """One box per PAD_XS entry: PAD_HALF_X by PAD_HALF_Y about (x, -Y_N), from LOWLAND_Z -
    BAND_RIPPLE - PAD_DEPTH up to PAD_LIFT above the terrain pad's top (LOWLAND_Z + PAD_H +
    PAD_LIFT), unstyled so it draws in the default structure grey; its top lies above the
    terrain mesh everywhere under its footprint."""
    out = []
    for px in PAD_XS:
        record = box(px - PAD_HALF_X, px + PAD_HALF_X, -Y_N - PAD_HALF_Y, -Y_N + PAD_HALF_Y,
                     LOWLAND_Z - BAND_RIPPLE - PAD_DEPTH, LOWLAND_Z + PAD_H + PAD_LIFT)
        out.append(record)
    return out


def leg_e_orbs():
    """The single grapple orb: radius ORB_R at ORB_XY (4 m west of pillar D's centre, midway
    between D's centre and the roof's south edge), at ORB_Z, where its surface lies ORB_REACH from
    a point ORB_HAND_H above D's top centre."""
    return [sphere(ORB_XY[0], ORB_XY[1], ORB_Z, ORB_R)]


def old_box(spec):
    (cx, cy, cz), (hx, hy, hz) = spec["center"], spec["half"]
    return box(cx - hx, cx + hx, cy - hy, cy + hy, cz - hz, cz + hz)


def cross_wall(x0, half_y, top):
    """A cross wall at x0..x0 + WALL_T spanning |y| <= half_y, z FLOOR_Z..top, with a doorway."""
    return [
        box(x0, x0 + WALL_T, DOOR_HALF_Y, half_y, FLOOR_Z, top),
        box(x0, x0 + WALL_T, -half_y, -DOOR_HALF_Y, FLOOR_Z, top),
        box(x0, x0 + WALL_T, -DOOR_HALF_Y, DOOR_HALF_Y, FLOOR_Z + DOOR_H, top),
    ]


def east_shell():
    """The East building's outer walls, WALL_T thick from FLOOR_Z to TOP_Z - 1 around the roof's
    footprint (ROOF_X, |y| <= ROOF_HALF_Y): north and south at |y| = ROOF_HALF_Y - WALL_T ..
    ROOF_HALF_Y from ROOF_X[0] to room 4's west end and from room 4's east wall to ROOF_X[1]; west
    at ROOF_X[0] .. + WALL_T beside and above room 1's cross wall (its doorway kept); east at
    ROOF_X[1] - WALL_T .. ROOF_X[1]. With room 4's own walls they close the block."""
    x0, x1 = ROOF_X
    hy, z1 = ROOF_HALF_Y, TOP_Z - 1
    room_1, room_4 = ROOMS[0], ROOMS[-1]
    east_of_4 = room_4["x"][1] + WALL_T
    cross = room_1["half_y"] + WALL_T
    out = []
    for y0, y1 in ((hy - WALL_T, hy), (-hy, -hy + WALL_T)):
        out.append(box(x0, room_4["x"][0], y0, y1, FLOOR_Z, z1))
        out.append(box(east_of_4, x1, y0, y1, FLOOR_Z, z1))
    out.append(box(x0, x0 + WALL_T, -hy, -cross, FLOOR_Z, z1))
    out.append(box(x0, x0 + WALL_T, cross, hy, FLOOR_Z, z1))
    out.append(box(x0, x0 + WALL_T, -cross, cross, room_1["top"], z1))
    out.append(box(x1 - WALL_T, x1, -hy, hy, FLOOR_Z, z1))
    return out


def east_building():
    out = [box(SLAB_X[0], SLAB_X[1], -SLAB_HALF_Y, SLAB_HALF_Y, FLOOR_Z - 1, FLOOR_Z)]
    for sx in SUPPORT_XS:
        for sy in SUPPORT_YS:
            bottom = min(terrain_m(sx + i * SUPPORT_HALF, sy + j * SUPPORT_HALF)
                         for i in (-1, 0, 1) for j in (-1, 0, 1)) - PILLAR_SEAT_DEPTH
            out.append(box(sx - SUPPORT_HALF, sx + SUPPORT_HALF, sy - SUPPORT_HALF,
                           sy + SUPPORT_HALF, bottom, FLOOR_Z - 1))
    previous = None
    for room in ROOMS:
        x0, x1 = room["x"]
        h, top = room["half_y"], room["top"]
        larger = room if previous is None or room["half_y"] >= previous["half_y"] else previous
        out += cross_wall(x0 - WALL_T, larger["half_y"] + WALL_T, larger["top"])
        out.append(box(x0, x1, -h - WALL_T, -h, FLOOR_Z, top))
        if room is ROOMS[-1]:
            out.append(box(x0, NORTH_DOOR_X[0], h, h + WALL_T, FLOOR_Z, top))
            out.append(box(NORTH_DOOR_X[1], x1, h, h + WALL_T, FLOOR_Z, top))
            out.append(box(NORTH_DOOR_X[0], NORTH_DOOR_X[1], h, h + WALL_T, FLOOR_Z + DOOR_H,
                           top))
            out.append(box(x1, x1 + WALL_T, -h - WALL_T, h + WALL_T, FLOOR_Z, top))
        else:
            out.append(box(x0, x1, h, h + WALL_T, FLOOR_Z, top))
            out.append(box(x0, x1, -h - WALL_T, h + WALL_T, top, top + 1))
        previous = room
    out.append(box(LOW_WALL_X[0], LOW_WALL_X[1], -ROOMS[2]["half_y"], ROOMS[2]["half_y"],
                   FLOOR_Z, FLOOR_Z + LOW_WALL_H))
    out += east_shell()
    out.append(box(ROOF_X[0], ROOF_X[1], -ROOF_HALF_Y, ROOF_HALF_Y, TOP_Z - 1, TOP_Z))
    return out


def sw_building():
    """The SW building: north, east, south and west walls WALL_T thick from SW_WALL_Z0 to
    SW_ROOF_Z (south and west along the map border), the north wall open only at the tunnel mouth
    (x TUNNEL_X +- TUNNEL_HALF_W, z below TUNNEL_FLOOR_Z + TUNNEL_H, its floor the terrain),
    and at the niche opening (x NICHE_X, z NICHE_FLOOR_Z to + NICHE_H; the wall stands below and
    above it), the east wall open only at PIPE_OPENING, a roof over the whole site that carries
    "carve_terrain": true and "carve_bottom_mm" = mm(LOWLAND_Z - (SW_ROOF_Z - 1)), so the bake
    carves the site from LOWLAND_Z up (the hall's floor is the flat terrain, and the carve's floor
    within one cell of the north and east walls), and one 1 m slab per
    floor_quarters() entry spanning its x range and STRIP_Y up to its top, styled
    STRIP_FLOOR_STYLE (a teal fill and light outline that set the floors' edges off the grey
    walls)."""
    x_map0, y_map0 = sample_x(0), sample_y(0)
    wx0 = SW_X1 - WALL_T
    oy, oz = PIPE_OPENING["y"], PIPE_OPENING["z"]
    tx0, tx1 = TUNNEL_X - TUNNEL_HALF_W, TUNNEL_X + TUNNEL_HALF_W
    tz1 = TUNNEL_FLOOR_Z + TUNNEL_H
    out = [
        box(x_map0, tx0, SW_Y1 - WALL_T, SW_Y1, SW_WALL_Z0, SW_ROOF_Z),
        box(tx1, NICHE_X[0], SW_Y1 - WALL_T, SW_Y1, SW_WALL_Z0, SW_ROOF_Z),
        box(NICHE_X[1], SW_X1, SW_Y1 - WALL_T, SW_Y1, SW_WALL_Z0, SW_ROOF_Z),
        box(NICHE_X[0], NICHE_X[1], SW_Y1 - WALL_T, SW_Y1, SW_WALL_Z0, NICHE_FLOOR_Z),
        box(NICHE_X[0], NICHE_X[1], SW_Y1 - WALL_T, SW_Y1, NICHE_FLOOR_Z + NICHE_H, SW_ROOF_Z),
        box(tx0, tx1, SW_Y1 - WALL_T, SW_Y1, tz1, SW_ROOF_Z),
        box(wx0, SW_X1, y_map0, oy[0], SW_WALL_Z0, SW_ROOF_Z),
        box(wx0, SW_X1, oy[1], SW_Y1, SW_WALL_Z0, SW_ROOF_Z),
        box(wx0, SW_X1, oy[0], oy[1], SW_WALL_Z0, oz[0]),
        box(wx0, SW_X1, oy[0], oy[1], oz[1], SW_ROOF_Z),
        box(x_map0, SW_X1, y_map0, y_map0 + WALL_T, SW_WALL_Z0, SW_ROOF_Z),
        box(x_map0, x_map0 + WALL_T, y_map0, SW_Y1, SW_WALL_Z0, SW_ROOF_Z),
        dict(box(x_map0, SW_X1, y_map0, SW_Y1, SW_ROOF_Z - 1, SW_ROOF_Z), carve_terrain=True,
             carve_bottom_mm=mm(LOWLAND_Z - (SW_ROOF_Z - 1))),
    ]
    for x0, x1, top in floor_quarters():
        out.append(dict(box(x0, x1, STRIP_Y[0], STRIP_Y[1], top - 1, top), **STRIP_FLOOR_STYLE))
    return out


def niche():
    """The alcove outside the SW building's north wall behind the niche opening: a floor box (x
    NICHE_X[0] - NICHE_WALL to SW_X1, y SW_Y1 to SW_Y1 + NICHE_DEPTH + NICHE_WALL, NICHE_WALL
    thick under NICHE_FLOOR_Z), a roof box over the same plan NICHE_WALL thick from NICHE_FLOOR_Z +
    NICHE_H, and its west (x NICHE_X[0] - NICHE_WALL to NICHE_X[0]), east (x NICHE_X[1] to SW_X1)
    and back (y SW_Y1 + NICHE_DEPTH to + NICHE_WALL) walls over the floor-to-roof span."""
    x0, x1 = NICHE_X[0] - NICHE_WALL, SW_X1
    y0, y1 = SW_Y1, SW_Y1 + NICHE_DEPTH + NICHE_WALL
    z0, z1 = NICHE_FLOOR_Z, NICHE_FLOOR_Z + NICHE_H
    return [
        box(x0, x1, y0, y1, z0 - NICHE_WALL, z0),
        box(x0, x1, y0, y1, z1, z1 + NICHE_WALL),
        box(x0, NICHE_X[0], y0, y1, z0, z1),
        box(NICHE_X[1], x1, y0, y1, z0, z1),
        box(NICHE_X[0], NICHE_X[1], SW_Y1 + NICHE_DEPTH, y1, z0, z1),
    ]


def floor_quarters():
    """(x0, x1, top) per strip floor, east to west: quarter q spans HALL_X[1] - FLOOR_LEN * (q + 1)
    to HALL_X[1] - FLOOR_LEN * q with top FLOOR_TOPS[3 - q]; every floor spans STRIP_Y in y."""
    return [(HALL_X[1] - FLOOR_LEN * (q + 1), HALL_X[1] - FLOOR_LEN * q, FLOOR_TOPS[3 - q])
            for q in range(4)]


def groove_section():
    """The half pipe's cross-section: concave, radius HALF_PIPE_R, HALF_PIPE_T thick, the lower
    half (lips level with the axis)."""
    return {"radius_mm": mm(HALF_PIPE_R), "thickness_mm": mm(HALF_PIPE_T),
            "sweep_start_deg": 270.0, "sweep_deg": 180.0}


def groove_straight(x, y0, y1):
    """The half pipe along x from y0 to y1 (heading north), axis at TUNNEL_FLOOR_Z -
    HALF_PIPE_DROP (lips just under the walkways' tops, so no top is drawn twice), as equal arc
    segments of at most HALF_PIPE_SEGMENT_MAX each."""
    n = math.ceil((y1 - y0) / HALF_PIPE_SEGMENT_MAX)
    step = (y1 - y0) / n
    out = []
    for i in range(n):
        record = {"kind": "arc", "center_mm": [mm(x), mm(y0 + (i + 0.5) * step),
                                               mm(TUNNEL_FLOOR_Z - HALF_PIPE_DROP)],
                  "yaw_deg": 0.0, "length_mm": mm(step)}
        record.update(groove_section())
        out.append(record)
    return out


def groove_bend(cx, cy, yaw_deg):
    """A 90-degree bend of the half pipe about (cx, cy), centre line BEND_R out, sweeping
    counter-clockwise from the direction yaw_deg, axis at TUNNEL_FLOOR_Z - HALF_PIPE_DROP."""
    record = {"kind": "bend", "center_mm": [mm(cx), mm(cy), mm(TUNNEL_FLOOR_Z - HALF_PIPE_DROP)],
              "yaw_deg": yaw_deg, "bend_radius_mm": mm(BEND_R), "bend_deg": 90.0}
    record.update(groove_section())
    return record


def half_pipe():
    """The tunnel's half pipe, its centre line: x = TUNNEL_X + HALF_PIPE_LANE_DX from
    TUNNEL_Y0 to Y_MID - BEND_R; a bend about (TUNNEL_X, Y_MID - BEND_R) turning west to
    (TUNNEL_X, Y_MID); a bend about (TUNNEL_X, Y_MID + BEND_R) turning back north (authored as
    its reverse, south then east, since bends sweep counter-clockwise); x = TUNNEL_X -
    HALF_PIPE_LANE_DX from Y_MID + BEND_R to Y_END (Y_END the cavity's last sample row).
    Each lane runs to its tunnel end (TUNNEL_Y0, Y_END), where lane_end_ramps() fills its last
    metres.
    Every record is styled TUNNEL_STYLE.
    Requires HALF_PIPE_LANE_DX == BEND_R, so the S joins both lanes."""
    south = groove_straight(TUNNEL_X + HALF_PIPE_LANE_DX, TUNNEL_Y0, Y_MID - BEND_R)
    north = groove_straight(TUNNEL_X - HALF_PIPE_LANE_DX, Y_MID + BEND_R, Y_END)
    return tunnel_styled(south + [groove_bend(TUNNEL_X, Y_MID - BEND_R, 0.0),
                                  groove_bend(TUNNEL_X, Y_MID + BEND_R, 180.0)] + north)


# ISSUE 26-11-18-10 Tutorial half-pipe ramps: no outline where the ramp meets the pipe
def lane_end_ramps():
    """Per lane end a box ramp filling the groove: x the lane's centre line +- R_OUT clipped to
    the tunnel's inner faces, PIPE_DEPTH / tan(HALF_PIPE_RAMP_DEG) + HALF_PIPE_RAMP_TOP long and
    ending at the tunnel's end (TUNNEL_Y0 for the south lane, Y_END for the north lane), z
    TUNNEL_FLOOR_Z - PIPE_DEPTH to TUNNEL_FLOOR_Z, its top inset from the side away from the end
    so its face rises at HALF_PIPE_RAMP_DEG toward the end and meets the floor there."""
    run = PIPE_DEPTH / math.tan(math.radians(HALF_PIPE_RAMP_DEG))
    length = run + HALF_PIPE_RAMP_TOP
    lo, hi = TUNNEL_FLOOR_Z - PIPE_DEPTH, TUNNEL_FLOOR_Z
    x_min, x_max = TUNNEL_X - TUNNEL_HALF_W, TUNNEL_X + TUNNEL_HALF_W
    out = []
    for lane_x, end_y, toward in ((TUNNEL_X + HALF_PIPE_LANE_DX, TUNNEL_Y0, -1.0),
                                  (TUNNEL_X - HALF_PIPE_LANE_DX, Y_END, 1.0)):
        x0, x1 = max(lane_x - R_OUT, x_min), min(lane_x + R_OUT, x_max)
        y0, y1 = (end_y - length, end_y) if toward > 0 else (end_y, end_y + length)
        record = box(x0, x1, y0, y1, lo, hi)
        record["top_inset_mm"] = [0, 0, mm(run), 0] if toward > 0 else [0, 0, 0, mm(run)]
        out.append(record)
    return tunnel_styled(out)


def strip_edges(bend_r, cap):
    """u edges of the floor strips beside a groove curve of centre radius bend_r: 0, then each
    next edge b after a with b^2 - a^2 = (bend_r + R_OUT)^2 - (bend_r + HALF_PIPE_R)^2, the last
    capped at cap. A strip [a, b] whose top meets the shell's outer face at u = b stays outside
    the groove's inner face at u = a."""
    slack = (bend_r + R_OUT) ** 2 - (bend_r + HALF_PIPE_R) ** 2
    edges = [0.0]
    while edges[-1] < cap:
        edges.append(min(cap, math.sqrt(edges[-1] ** 2 + slack)))
    return edges


def tunnel_floor():
    """The tunnel's floor, every box from TUNNEL_FLOOR_Z - PIPE_DEPTH up to TUNNEL_FLOOR_Z: a sill
    and a cap TUNNEL_HALF_W + TUNNEL_WALL_T to either side of TUNNEL_X beyond the tunnel's ends
    (y TUNNEL_Y0 - CELL_M to TUNNEL_Y0, and Y_END to one cell past it), the walkway over the
    cells where layer 0 ramps from the floor at TUNNEL_FLOOR_Z - PIPE_DEPTH (the cavity rows
    TUNNEL_Y0 and Y_END, see layer_m) to the ground beyond; then the walkways,
    covering the tunnel's width outside the half pipe (more than R_OUT from its centre line)
    and never reaching inside HALF_PIPE_R of it: west of the south lane from TUNNEL_Y0 up to
    the S and east of the north lane from the S to Y_END, both reaching HALF_PIPE_T / 2 into
    the shell, where the heightmap floor takes over at TUNNEL_FLOOR_Z; the two squares inside
    the bends and the strips (strip_edges(BEND_R, TUNNEL_HALF_W)) outside them. Every box but
    the south sill (it reaches past the mouth's jambs onto the SW building's floor) is styled
    TUNNEL_STYLE."""
    lo, hi = TUNNEL_FLOOR_Z - PIPE_DEPTH, TUNNEL_FLOOR_Z
    x, hw, lane = TUNNEL_X, TUNNEL_HALF_W, HALF_PIPE_LANE_DX
    y_end = Y_END
    r_out = R_OUT
    inner = BEND_R - r_out
    outer = BEND_R + r_out
    ys, yn = Y_MID - BEND_R, Y_MID + BEND_R
    w = hw + TUNNEL_WALL_T
    out = [box(x - w, x + w, TUNNEL_Y0 - CELL_M, TUNNEL_Y0, lo, hi),
           box(x - w, x + w, y_end, y_end + CELL_M, lo, hi),
           box(x - hw, x + lane - r_out + HALF_PIPE_T / 2, TUNNEL_Y0, ys, lo, hi),
           box(x - lane + r_out - HALF_PIPE_T / 2, x + hw, yn, y_end, lo, hi),
           box(x, x + inner, ys, ys + inner, lo, hi),
           box(x - inner, x, yn - inner, yn, lo, hi)]
    edges = strip_edges(BEND_R, TUNNEL_HALF_W)
    for a, b in zip(edges, edges[1:]):
        rise = math.sqrt(outer ** 2 - b ** 2)
        out.append(box(x - b, x - a, ys, yn - rise, lo, hi))
        out.append(box(x + a, x + b, ys + rise, yn, lo, hi))
    return out[:1] + tunnel_styled(out[1:])


def pipe_gap_clocks():
    """The clock hour of each pipe segment's open quarter: 12 for segment 0; for segment i >= 1
    with s_1 = PIPE_GAP_SEED and s_{i+1} = (LCG_MUL * s_i + LCG_ADD) mod LCG_MOD: 6 for the
    segments in PIPE_HOLE_SEGMENTS (open at the bottom), PIPE_GAP_HOURS_EARLY[(s_i >> 16) % 7]
    for the segments before the one ahead of the hole (their open quarter never reaches the
    floor, so the hole is the first floor opening), 1 + ((s_i >> 16) % 12) for the rest."""
    out = [12]
    seed = PIPE_GAP_SEED
    for i in range(1, PIPE_SEGMENTS):
        if i in PIPE_HOLE_SEGMENTS:
            out.append(6)
        elif i < PIPE_HOLE_SEGMENTS[0] - 1:
            out.append(PIPE_GAP_HOURS_EARLY[(seed >> 16) % len(PIPE_GAP_HOURS_EARLY)])
        else:
            out.append(1 + ((seed >> 16) % 12))
        seed = (LCG_MUL * seed + LCG_ADD) % LCG_MOD
    return out


def leaky_pipe():
    """PIPE_SEGMENTS concave arcs of radius PIPE_R along the axis PIPE_A -> PIPE_B in equal plan
    steps, each sweeping PIPE_SWEEP_DEG with its open quarter centred at the clock hour from
    pipe_gap_clocks (looking along travel: 12 top, 3 right, 6 bottom), rounded at the gap's lips."""
    ax, ay, az = PIPE_A
    bx, by, bz = PIPE_B
    plan = math.hypot(bx - ax, by - ay)
    yaw = round(math.degrees(math.atan2(by - ay, bx - ax)) - 90.0, 6)
    out = []
    for i, hour in enumerate(pipe_gap_clocks()):
        t = (i + 0.5) / PIPE_SEGMENTS
        open_deg = (180.0 - 30.0 * hour) % 360.0
        out.append({"kind": "arc",
                    "center_mm": [mm(lerp(ax, bx, t)), mm(lerp(ay, by, t)), mm(lerp(az, bz, t))],
                    "yaw_deg": yaw, "length_mm": mm(plan / PIPE_SEGMENTS),
                    "slope": round((bz - az) / plan, 9), "radius_mm": mm(PIPE_R),
                    "thickness_mm": mm(PIPE_WALL), "sweep_start_deg": (open_deg + 45.0) % 360.0,
                    "sweep_deg": PIPE_SWEEP_DEG, "edge": "rounded"})
    return out


def pipe_extension():
    """The leaky pipe's level continuation into the SW building: one arc of plan length
    PIPE_EXTENSION continuing the pipe's plan direction past PIPE_B, its axis at PIPE_B's z (no
    slope), radius PIPE_R, thickness PIPE_WALL, sweeping PIPE_SWEEP_DEG with its open quarter at 6
    o'clock (leaky_pipe's rule), rounded at the gap's lips. Its open floor lies on the top floor's
    slab; its closed top can be stood on."""
    ax, ay, _ = PIPE_A
    bx, by, bz = PIPE_B
    plan = math.hypot(bx - ax, by - ay)
    ux, uy = (bx - ax) / plan, (by - ay) / plan
    yaw = round(math.degrees(math.atan2(by - ay, bx - ax)) - 90.0, 6)
    open_deg = (180.0 - 30.0 * 6) % 360.0
    half = PIPE_EXTENSION / 2
    return {"kind": "arc", "center_mm": [mm(bx + ux * half), mm(by + uy * half), mm(bz)],
            "yaw_deg": yaw, "length_mm": mm(PIPE_EXTENSION), "slope": 0.0,
            "radius_mm": mm(PIPE_R), "thickness_mm": mm(PIPE_WALL),
            "sweep_start_deg": (open_deg + 45.0) % 360.0, "sweep_deg": PIPE_SWEEP_DEG,
            "edge": "rounded"}


def pipe_catch_ramp():
    """A ramp in the hole's downhill end, under the axis: a box yawed with the pipe,
    PIPE_CATCH_RAMP_HALF_W to either side of the axis, PIPE_CATCH_RAMP_LEN long in plan ending at
    the start of segment PIPE_CATCH_SEGMENT, its top at that segment's inner floor (axis z - PIPE_R)
    and PIPE_CATCH_RAMP_DEPTH tall, its top inset from the uphill side down to
    PIPE_CATCH_RAMP_TOP_LEN, so its face rises downhill to the floor. A rider who sank while
    dashing over the hole lands on it instead of the segment's front edge; it stays below the
    pipe's inner surface, so a rider on the walls never meets it."""
    ax, ay, az = PIPE_A
    bx, by, bz = PIPE_B
    plan = math.hypot(bx - ax, by - ay)
    t_end = PIPE_CATCH_SEGMENT / PIPE_SEGMENTS
    t_mid = t_end - PIPE_CATCH_RAMP_LEN / 2 / plan
    cx, cy = lerp(ax, bx, t_mid), lerp(ay, by, t_mid)
    top = lerp(az, bz, t_end) - PIPE_R
    yaw = round(math.degrees(math.atan2(by - ay, bx - ax)) - 90.0, 6)
    h = PIPE_CATCH_RAMP_LEN / 2
    record = box(cx - PIPE_CATCH_RAMP_HALF_W, cx + PIPE_CATCH_RAMP_HALF_W, cy - h, cy + h,
                 top - PIPE_CATCH_RAMP_DEPTH, top, yaw)
    record["top_inset_mm"] = [0, 0, mm(PIPE_CATCH_RAMP_LEN - PIPE_CATCH_RAMP_TOP_LEN), 0]
    return record


def booths():
    """(name, centre x, centre y, floor top, facing) per booth, facing "south", "east" or None.
    Per strip floor (top to large) its booths (BOOTH_FLOORS: the armour first) from
    BOOTH_FLOOR_INSET west of the floor's east edge, BOOTH_DX apart westward on STRIP_Y's middle,
    facing south. Then the ground cluster under the medium floor, facing south: one column per
    CLUSTER_PAYLOADS entry west to east, BOOTH_DX apart and centred on the medium floor's x
    middle, one row per CLUSTER_ROWS entry north to south from CLUSTER_Y0, CLUSTER_DY apart
    (each row west to east); then the melee row one CLUSTER_DY further south, each MELEE_ROW
    weapon in the cluster column it names. Then the west line, facing east, WEST_LINE_INSET east of
    the hall's west wall from WEST_LINE_Y0 southward WEST_LINE_DY apart: WEST_LINE_BOOTHS, then
    ARM_BOOTH_PREFIX + each SIZED_WEAPONS entry + "_s". Last the niche booth NICHE_BOOTH in the
    north wall's alcove (centre NICHE_X's middle, SW_Y1 + NICHE_DEPTH / 2, floor NICHE_FLOOR_Z),
    facing None."""
    quarters = floor_quarters()
    row_y = (STRIP_Y[0] + STRIP_Y[1]) / 2
    out = []
    for q, names in BOOTH_FLOORS:
        _, x1, top = quarters[q]
        out += [(n, x1 - BOOTH_FLOOR_INSET - BOOTH_DX * k, row_y, top, "south")
                for k, n in enumerate(names)]
    mx0, mx1, _ = quarters[2]
    col_x = {p: (mx0 + mx1) / 2 + (c - (len(CLUSTER_PAYLOADS) - 1) / 2) * BOOTH_DX
             for c, p in enumerate(CLUSTER_PAYLOADS)}
    for r, pattern in enumerate(CLUSTER_ROWS):
        y = CLUSTER_Y0 - r * CLUSTER_DY
        out += [(pattern % p, col_x[p], y, LOWLAND_Z, "south") for p in CLUSTER_PAYLOADS]
    melee_y = CLUSTER_Y0 - len(CLUSTER_ROWS) * CLUSTER_DY
    out += [(n, col_x[p], melee_y, LOWLAND_Z, "south") for n, p in MELEE_ROW.items()]
    west = WEST_LINE_BOOTHS + [ARM_BOOTH_PREFIX + w + "_s" for w in SIZED_WEAPONS]
    wx = HALL_X[0] + WEST_LINE_INSET
    out += [(n, wx, WEST_LINE_Y0 - WEST_LINE_DY * k, LOWLAND_Z, "east")
            for k, n in enumerate(west)]
    out.append((NICHE_BOOTH, (NICHE_X[0] + NICHE_X[1]) / 2, SW_Y1 + NICHE_DEPTH / 2,
                NICHE_FLOOR_Z, None))
    return out


def stand_y(cy):
    """The centre y of a south-facing booth's stand: north of the booth by STAND_GAP."""
    return cy + BOOTH_PAD / 2 + STAND_GAP + STAND_DEPTH / 2


def stand_x(cx):
    """The centre x of an east-facing booth's stand: west of the booth by STAND_GAP."""
    return cx - BOOTH_PAD / 2 - STAND_GAP - STAND_DEPTH / 2


def booth_stands():
    """A STAND_W x STAND_DEPTH lectern STAND_H tall on its floor's top per booth with a facing, on
    the side away from the hall's view: north of a south-facing booth, west of an east-facing
    one."""
    out = []
    for _, cx, cy, top, facing in booths():
        if facing == "south":
            out.append(box(cx - STAND_W / 2, cx + STAND_W / 2, stand_y(cy) - STAND_DEPTH / 2,
                           stand_y(cy) + STAND_DEPTH / 2, top, top + STAND_H))
        elif facing == "east":
            out.append(box(stand_x(cx) - STAND_DEPTH / 2, stand_x(cx) + STAND_DEPTH / 2,
                           cy - STAND_W / 2, cy + STAND_W / 2, top, top + STAND_H))
    return out


def sign(content, x, y, z, height, color, yaw_deg=None, max_distance=None):
    """One manifest sign record: content plus position, cap height, colour, optional yaw and
    draw distance."""
    record = dict(content)
    record["position_mm"] = [mm(x), mm(y), mm(z)]
    record["height_mm"] = mm(height)
    if yaw_deg is not None:
        record["yaw_deg"] = yaw_deg
    record["color"] = color
    if max_distance is not None:
        record["max_distance_mm"] = mm(max_distance)
    return record


def booth_content(name, show):
    """A booth's sign content: its suit (suit_<x> booths) or weapon (the ARM_BOOTH_PREFIX
    stripped), with show name or stats; an arm booth's name tag adds "prefix": ARM_TAG_PREFIX."""
    if name.startswith("suit_"):
        return {"suit": name[len("suit_"):], "show": show}
    if name.startswith(ARM_BOOTH_PREFIX):
        content = {"weapon": name[len(ARM_BOOTH_PREFIX):], "show": show}
        if show == "name":
            content["prefix"] = ARM_TAG_PREFIX
        return content
    return {"weapon": name, "show": show}


def tag_y(cy):
    """The y of a south-facing booth's name tag: TAG_BACK north of its zone."""
    return cy + BOOTH_PAD / 2 + TAG_BACK


def signs():
    """The map's signs: the course letters A-D over their pillars above the stoppers (B's above
    its tube at TUBE_TOP + LETTER_H, A's bottom at LETTER_A_BOTTOM, clear of leg A's wall on the
    sight line from the roof spawn), E over the
    roof's south-east part, F over the leaky pipe's middle (LETTER_H, turning to the camera); per
    booth with a facing a name tag TAG_Z above its floor TAG_BACK behind its zone and a stats block
    STATS_FACE_GAP off its stand's face toward the booth, both facing the booth's way (south: yaw
    SIGN_YAW_SOUTH; east: yaw 0)."""
    out = []
    for letter, p in zip("ABCD", PILLARS):
        cx, cy = p["center"]
        z = TOP_Z + p["stopper_h"] + LETTER_H
        if "tube_from_clock" in p:
            z = TUBE_TOP + LETTER_H
        if letter == "A":
            z = LETTER_A_BOTTOM + LETTER_H / 2
        out.append(sign({"text": letter}, cx, cy, z, LETTER_H, LETTER_COLOR))
    out.append(sign({"text": "E"}, ROOF_X[1] - LETTER_E_INSET[0], -ROOF_HALF_Y + LETTER_E_INSET[1],
                    TOP_Z + LETTER_H, LETTER_H, LETTER_COLOR))
    fx, fy, fz = (lerp(a, b, 0.5) for a, b in zip(PIPE_A, PIPE_B))
    out.append(sign({"text": "F"}, fx, fy, fz + PIPE_R + LETTER_H, LETTER_H, LETTER_COLOR))
    for name, cx, cy, top, facing in booths():
        if facing == "south":
            tag_xy, stats_xy, yaw = ((cx, tag_y(cy)),
                                     (cx, stand_y(cy) - STAND_DEPTH / 2 - STATS_FACE_GAP),
                                     SIGN_YAW_SOUTH)
        elif facing == "east":
            tag_xy, stats_xy, yaw = ((cx - BOOTH_PAD / 2 - TAG_BACK, cy),
                                     (stand_x(cx) + STAND_DEPTH / 2 + STATS_FACE_GAP, cy), 0.0)
        else:
            continue
        out.append(sign(booth_content(name, "name"), tag_xy[0], tag_xy[1], top + TAG_Z, TAG_H,
                        BOOTH_COLOR, yaw, TAG_RANGE))
        out.append(sign(booth_content(name, "stats"), stats_xy[0], stats_xy[1], top + STATS_Z,
                        STATS_H, STATS_COLOR, yaw, STATS_RANGE))
    return out


def clock_deg(hour):
    """The direction of clock hour `hour` in plan, degrees counter-clockwise from +x: 12 is north
    (90), 3 east (0), 6 south, 9 west."""
    return 90.0 - 30.0 * hour


def top_radius(pillar):
    """The pillar's top radius: R_CAP for a capped pillar, else R_A."""
    return R_CAP if pillar["cap"] else R_A


def pillar_ground(cx, cy):
    """The lowest terrain under a column of radius COLUMN_R at (cx, cy)."""
    return min(terrain_m(cx + dx, cy + dy) for dx in (-COLUMN_R, 0.0, COLUMN_R)
               for dy in (-COLUMN_R, 0.0, COLUMN_R))


def pillars():
    """Per PILLARS entry the column, then the stopper: STOPPER_SEGMENTS boxes sweeping
    STOPPER_SWEEP_DEG clockwise from `from_clock` on the top's rim, stopper_h tall, minus the
    segments whose centre angle lies strictly within `open_deg`'s half-width of its centre angle;
    then, for a pillar with `tube_from_clock`, the tube: STOPPER_SEGMENTS more boxes on the same
    ring sweeping STOPPER_SWEEP_DEG clockwise from that clock, from the stopper's top to
    TUBE_TOP."""
    out = []
    for p in PILLARS:
        cx, cy = p["center"]
        bottom = pillar_ground(cx, cy) - PILLAR_SEAT_DEPTH
        if p["cap"]:
            out.append(frustum(cx, cy, COLUMN_R, COLUMN_R, bottom, CAP_Z))
            out.append(frustum(cx, cy, R_CAP, R_CAP, CAP_Z, TOP_Z))
        else:
            out.append(frustum(cx, cy, R_A, R_A, bottom, TOP_Z))
        radius = top_radius(p) - STOPPER_T / 2
        start = clock_deg(p["from_clock"])
        step = -STOPPER_SWEEP_DEG / STOPPER_SEGMENTS
        half_len = radius * math.tan(math.radians(abs(step) / 2)) + STOPPER_OVERLAP
        for i in range(STOPPER_SEGMENTS):
            theta = start + (i + 0.5) * step
            if "open_deg" in p and abs((theta - p["open_deg"][0] + 180.0) % 360.0 - 180.0) < p["open_deg"][1]:
                continue
            px = cx + radius * math.cos(math.radians(theta))
            py = cy + radius * math.sin(math.radians(theta))
            record = box(px - half_len, px + half_len, py - STOPPER_T / 2, py + STOPPER_T / 2,
                         TOP_Z, TOP_Z + p["stopper_h"], yaw_deg=round(theta + 90.0, 6))
            out.append(record)
        if "tube_from_clock" in p:
            tube_start = clock_deg(p["tube_from_clock"])
            for i in range(STOPPER_SEGMENTS):
                theta = tube_start + (i + 0.5) * step
                px = cx + radius * math.cos(math.radians(theta))
                py = cy + radius * math.sin(math.radians(theta))
                out.append(box(px - half_len, px + half_len, py - STOPPER_T / 2,
                               py + STOPPER_T / 2, TOP_Z + p["stopper_h"], TUBE_TOP,
                               yaw_deg=round(theta + 90.0, 6)))
    return out


def structures():
    """Every structure record: the old step and house, the East building, pillars A-D with their
    stoppers (and pillar B's tube), leg A's wall, leg E's orb, the rubber pads, the SW building, the niche, the leaky
    pipe, its catch ramp and its extension, the booth stands, the tunnel's side walls, the
    half pipe, its lane-end ramps and its walkways."""
    return ([old_box(OLD_STEP), old_box(OLD_HOUSE)] + east_building() + pillars() +
            leg_a_walls() + leg_e_orbs() + rubber_pads() + sw_building() + niche() +
            leaky_pipe() + [pipe_catch_ramp()] + [pipe_extension()] + booth_stands() +
            tunnel_walls() + half_pipe() + lane_end_ramps() + tunnel_floor())


def rect(x0, x1, y0, y1):
    return [[mm(x0), mm(y0)], [mm(x1), mm(y0)], [mm(x1), mm(y1)], [mm(x0), mm(y1)]]


def course(name, footprint, z0, z1):
    zone = {"kind": "course", "name": name, "z_span_mm": [mm(z0), mm(z1)]}
    zone.update(footprint)
    return zone


def poly(x0, x1, y0, y1):
    return {"shape": "polygon", "points_mm": rect(x0, x1, y0, y1)}


def circle(cx, cy, r):
    return {"shape": "circle", "center_mm": [mm(cx), mm(cy)], "radius_mm": mm(r)}


def pipe_hole_zone():
    """The pipe_hole course zone: a polygon about the pipe axis from the start of segment
    PIPE_HOLE_ZONE_SEGMENTS[0] to the end of segment PIPE_HOLE_ZONE_SEGMENTS[1], PIPE_R +
    PIPE_HOLE_ZONE_MARGIN to either side of the axis, z from the lower end's axis z - PIPE_R -
    PIPE_HOLE_ZONE_MARGIN to the higher end's axis z + PIPE_R + PIPE_HOLE_ZONE_MARGIN."""
    ax, ay, az = PIPE_A
    bx, by, bz = PIPE_B
    t0 = PIPE_HOLE_ZONE_SEGMENTS[0] / PIPE_SEGMENTS
    t1 = (PIPE_HOLE_ZONE_SEGMENTS[1] + 1) / PIPE_SEGMENTS
    plan = math.hypot(bx - ax, by - ay)
    ux, uy = (bx - ax) / plan, (by - ay) / plan
    w = PIPE_R + PIPE_HOLE_ZONE_MARGIN
    nx, ny = -uy * w, ux * w
    p0 = (lerp(ax, bx, t0), lerp(ay, by, t0))
    p1 = (lerp(ax, bx, t1), lerp(ay, by, t1))
    pts = [(p0[0] - nx, p0[1] - ny), (p1[0] - nx, p1[1] - ny), (p1[0] + nx, p1[1] + ny),
           (p0[0] + nx, p0[1] + ny)]
    z0, z1 = sorted((lerp(az, bz, t0), lerp(az, bz, t1)))
    return course("pipe_hole", {"shape": "polygon", "points_mm": [[mm(x), mm(y)] for x, y in pts]},
                  z0 - w, z1 + w)


def zones():
    """Every course zone: the strip's old zones, gap, valley, the room entries and rooms,
    grenade_targets, boss, balcony_north, roof, roof_edge, the pillars, bowl, then one booth_<name>
    per booths() entry, a BOOTH_PAD square about its centre (span floor top to + BOOTH_ZONE_H),
    pipe_mouth on the roof's edge at the pipe's mouth (TOP_Z to + PIPE_MOUTH_ZONE_H) and top_floor
    (the top floor slab to + TOP_FLOOR_ZONE_H), tunnel_entrance (inside the SW building at the
    tunnel mouth, TUNNEL_FLOOR_Z to + TUNNEL_H), volcano_bottom (VOLCANO_BOTTOM_R about CRATER_C,
    same span) and crater_glow (the crater floor inside CRATER_R - CRATER_GLOW_INSET, TUNNEL_FLOOR_Z
    to + CRATER_GLOW_H), core_stand and deep_stand (STAND_RADIUS + 1 m about each flag stand of
    objectives(), the stand's z to + 3 m), then the BOT_ZONES circles on the hall floor at
    BOT_RANGE_Y (BOT_ZONE_Z), anchors of the target bots without spawn zones, and pipe_hole
    (pipe_hole_zone)."""
    out = []
    for name, xs, (z0, z1) in OLD_ZONES:
        if xs is None:
            out.append(course(name, circle(START_CENTER[0], START_CENTER[1], START_RADIUS), z0, z1))
        else:
            out.append(course(name, poly(xs[0], xs[1], -OLD_ZONE_HALF_Y, OLD_ZONE_HALF_Y), z0, z1))
    out.append(course("gap", poly(GAP_ZONE_X[0], GAP_ZONE_X[1], -GAP_ZONE_HALF_Y, GAP_ZONE_HALF_Y),
                      FLOOR_Z, FLOOR_Z + ZONE_H))
    out.append(course("valley", poly(VALLEY_X[0], VALLEY_X[1], -VALLEY_FLAT_Y, VALLEY_FLAT_Y),
                      VALLEY_ZONE_Z[0], VALLEY_ZONE_Z[1]))
    for i, room in enumerate(ROOMS):
        wall = room["x"][0] - WALL_T
        out.append(course("entry_%d" % (i + 1), poly(wall - 1, wall + 2, -DOOR_HALF_Y, DOOR_HALF_Y),
                          FLOOR_Z, FLOOR_Z + DOOR_H))
    for room in ROOMS:
        out.append(course(room["name"], poly(room["x"][0], room["x"][1], -room["half_y"],
                                             room["half_y"]), FLOOR_Z, FLOOR_Z + ROOM_ZONE_H))
    out.append(course("grenade_targets",
                      poly(GRENADE_TARGETS_X[0], GRENADE_TARGETS_X[1], -GRENADE_TARGETS_HALF_Y,
                           GRENADE_TARGETS_HALF_Y), FLOOR_Z, FLOOR_Z + GRENADE_TARGETS_H))
    out.append(course("boss", poly(BOSS_X[0], BOSS_X[1], -BOSS_HALF_Y, BOSS_HALF_Y), FLOOR_Z,
                      FLOOR_Z + BOSS_H))
    out.append(course("balcony_north", poly(BALCONY_NORTH_X[0], BALCONY_NORTH_X[1],
                                            BALCONY_NORTH_Y[0], BALCONY_NORTH_Y[1]),
                      FLOOR_Z, FLOOR_Z + ZONE_H))
    out.append(course("roof", poly(ROOF_X[0], ROOF_X[1], -ROOF_HALF_Y, ROOF_HALF_Y), TOP_Z,
                      TOP_Z + ZONE_H))
    out.append(course("roof_edge", poly(ROOF_EDGE_X[0], ROOF_EDGE_X[1], ROOF_EDGE_Y[0],
                                        ROOF_EDGE_Y[1]), TOP_Z, TOP_Z + ZONE_H))
    for p in PILLARS:
        out.append(course(p["name"], circle(p["center"][0], p["center"][1], top_radius(p)), TOP_Z,
                          TOP_Z + ZONE_H))
    out.append(course("bowl", poly(BOWL_ZONE["x"][0], BOWL_ZONE["x"][1], BOWL_ZONE["y"][0],
                                   BOWL_ZONE["y"][1]), BOWL_ZONE["z"][0], BOWL_ZONE["z"][1]))
    h = BOOTH_PAD / 2
    for name, cx, cy, top, _ in booths():
        out.append(course("booth_" + name, poly(cx - h, cx + h, cy - h, cy + h), top,
                          top + BOOTH_ZONE_H))
    out.append(course("pipe_mouth", poly(*PIPE_MOUTH_ZONE), TOP_Z, TOP_Z + PIPE_MOUTH_ZONE_H))
    out.append(course("top_floor", poly(*TOP_FLOOR_ZONE), FLOOR_TOPS[3],
                      FLOOR_TOPS[3] + TOP_FLOOR_ZONE_H))
    out.append(course("tunnel_entrance", poly(TUNNEL_X - TUNNEL_HALF_W, TUNNEL_X + TUNNEL_HALF_W,
                                              *TUNNEL_ENTRANCE_Y),
                      TUNNEL_FLOOR_Z, TUNNEL_FLOOR_Z + TUNNEL_H))
    out.append(course("volcano_bottom", circle(CRATER_C[0], CRATER_C[1], VOLCANO_BOTTOM_R),
                      TUNNEL_FLOOR_Z, TUNNEL_FLOOR_Z + TUNNEL_H))
    out.append(course("crater_glow", circle(CRATER_C[0], CRATER_C[1],
                                            CRATER_R - CRATER_GLOW_INSET),
                      TUNNEL_FLOOR_Z, TUNNEL_FLOOR_Z + CRATER_GLOW_H))
    for name, team in (("core_stand", 1), ("deep_stand", 2)):
        x, y, z = next(o["position_mm"] for o in objectives() if o["team"] == team)
        out.append(course(name, circle(x / 1000.0, y / 1000.0, STAND_RADIUS + 1.0), z / 1000.0,
                          z / 1000.0 + 3.0))
    for name, (cx, cy), r in BOT_ZONES:
        out.append(course(name, circle(cx, cy, r), *BOT_ZONE_Z))
    out.append(pipe_hole_zone())
    return out


def spawn_zones(zone_list):
    """A team-0 spawn zone per anchor, linked by index to its course zone in `zone_list` and
    spanning its surface +- SPAWN_HALF_SPAN, in this order (roof_edge before roof, whose polygon
    holds it, so a pick on roof_edge's disc finds roof_edge first): start, step, bowl_exit,
    building, gap, boss, room_4, roof_edge (at ROOF_EDGE_SPAWN) and top_floor (at TOP_FLOOR_SPAWN on
    the top floor slab) a circle of SPAWN_RADIUS; roof the polygon of the roof inset by 1 m (ROOF_X,
    ROOF_HALF_Y); volcano_bottom a circle of VOLCANO_BOTTOM_R - 1 m about CRATER_C on the crater
    floor; each pillar top a circle of top_radius - 1 m about its centre."""
    index = {z["name"]: i for i, z in enumerate(zone_list)}
    house_top = OLD_HOUSE["center"][2] + OLD_HOUSE["half"][2]
    room_4 = ROOMS[3]["x"]
    anchors = [
        ("start", START_CENTER, strip_z(START_CENTER[0])),
        ("step", (-150.0, 0.0), strip_z(-150.0)),
        ("bowl_exit", (-70.0, 0.0), strip_z(-70.0)),
        ("building", (-40.0, 0.0), house_top),
        ("gap", (62.0, 0.0), FLOOR_Z),
        ("boss", ((BOSS_X[0] + BOSS_X[1]) / 2, 0.0), FLOOR_Z),
        ("room_4", ((3 * room_4[0] + room_4[1]) / 4, 0.0), FLOOR_Z),
        ("roof_edge", ROOF_EDGE_SPAWN, TOP_Z),
        ("roof", poly(ROOF_X[0] + 1, ROOF_X[1] - 1, -ROOF_HALF_Y + 1, ROOF_HALF_Y - 1), TOP_Z),
        ("top_floor", TOP_FLOOR_SPAWN, FLOOR_TOPS[3]),
        ("volcano_bottom", circle(CRATER_C[0], CRATER_C[1], VOLCANO_BOTTOM_R - 1.0),
         TUNNEL_FLOOR_Z),
    ] + [(p["name"], circle(p["center"][0], p["center"][1], top_radius(p) - 1.0), TOP_Z)
         for p in PILLARS]
    out = []
    for name, where, surface in anchors:
        zone = where if isinstance(where, dict) else circle(where[0], where[1], SPAWN_RADIUS)
        zone.update({"zone": index[name], "team": 0,
                     "z_span_mm": [mm(surface - SPAWN_HALF_SPAN), mm(surface + SPAWN_HALF_SPAN)]})
        out.append(zone)
    return out


CORE_STAND_DEG = 135.0
CORE_STAND_R = CRATER_R + 2.0
# The flattest belt spot within 10 m of (-190, 24): the surface varies by under 0.1 m over the
# stand's disc there.
DEEP_STAND = (-182.0, 22.0)
STAND_RADIUS = 1.5


def objectives():
    """The two flag stands, absolute z (layer 0 lies under the surface, so ground_relative would
    sink them): CORE (team 1) on the crater wall's top at CORE_STAND_R about CRATER_C toward
    CORE_STAND_DEG (the rim's NW, in the map's corner), stood at RIM_Z; DEEP (team 2) at
    DEEP_STAND, north of the start and outside the 2D slice, stood on the highest quantised
    surface sample of the grid cells under its STAND_RADIUS disc, so the whole disc rests on or
    just above the ground."""
    a = math.radians(CORE_STAND_DEG)
    core = [mm(CRATER_C[0] + CORE_STAND_R * math.cos(a)),
            mm(CRATER_C[1] + CORE_STAND_R * math.sin(a)), mm(RIM_Z)]
    deep_z = max(Z_ZERO_MM + quantise(layer_m(2, sample_x(ix), sample_y(iy))) * Z_STEP_MM
                 for ix in range(NX) for iy in range(NY)
                 if abs(sample_x(ix) - DEEP_STAND[0]) < STAND_RADIUS + CELL_M
                 and abs(sample_y(iy) - DEEP_STAND[1]) < STAND_RADIUS + CELL_M)
    deep = [mm(DEEP_STAND[0]), mm(DEEP_STAND[1]), deep_z]
    return [{"kind": "flag_stand", "team": 1, "position_mm": core},
            {"kind": "flag_stand", "team": 2, "position_mm": deep}]


MAP_NAME = "ubd_tutorial"


def build():
    """The outputs as {file name: bytes}: the manifest and the three layer heightmaps. Layer 1
    (the tunnel's ceiling) is bounded and carries TUNNEL_STYLE's fill and grid colours; layers 0
    and 2 carry the default style. No layer has a kind mask."""
    png_names = [MAP_NAME + "_layer%d.png" % i for i in range(3)]
    manifest = {
        "name": MAP_NAME,
        "cell_size_mm": mm(CELL_M),
        "mirror": "none",
        "layers": [dict({"heightmap": n, "z_zero_mm": Z_ZERO_MM, "z_step_mm": Z_STEP_MM},
                        **({"bounded": True, "fill_color": TUNNEL_STYLE["fill_color"],
                            "grid_color": TUNNEL_STYLE["grid_color"]} if i == 1 else {}))
                   for i, n in enumerate(png_names)],
        "spawn_layer": 0,
        "overview_layer": 2,
        "regions": regions(),
        "structures": structures(),
        "zones": zones(),
        "spawn_zones": spawn_zones(zones()),
        "objectives": objectives(),
        "signs": signs(),
        "modes": ["two_flag"],
    }
    text = json.dumps(manifest, indent=2) + "\n"
    outputs = {MAP_NAME + ".json": text.encode()}
    for i, name in enumerate(png_names):
        outputs[name] = png16_bytes(terrain_grid(i))
    return outputs


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    error = layout_error()
    if error:
        print(error)
        return 1
    outputs = build()
    if "--check" in sys.argv[1:]:
        for name, data in outputs.items():
            path = os.path.join(here, name)
            if not os.path.exists(path) or open(path, "rb").read() != data:
                print(name + " differs")
                return 1
        return 0
    for name, data in outputs.items():
        with open(os.path.join(here, name), "wb") as f:
            f.write(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
