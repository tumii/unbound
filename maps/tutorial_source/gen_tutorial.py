#!/usr/bin/env python3
"""Generates the tutorial map, fourth pass (PLAN-tutorial-3d-parcours): a single 16-bit grayscale
PNG heightmap layer (stdlib only, the gen_testbed.py pattern) plus a JSON manifest naming the
course's structures and one unbound spawn zone at the start.

271 x 241 cells of 2 m (542 m x 482 m), x in [-270, 270] m, y in [-240, 240] m, centred on (0, 0).
The 2D course still runs along +x at y = 0 (the map's default Slice) exactly as before (grown by
this pass -- a longer, steeper ramp and a 50 m gap, see PROFILE_KNOTS), unchanged in kind: a
piecewise-linear profile z(x) (metres) plus a two-scale sinusoidal undulation z(x, y), full
amplitude/wavelength everywhere except a reduced ripple kept across the ramp/kicker/cliff chain
(RAMP_FOOT_X_M..SHORE_X_M) the ski/jet physics invariants are tuned against -- see
rampCliffWeight()/profile2d_z_m() below.

Past |y| = 40 m (half the base's own y extent) the terrain blends into a second, independent
profile: track_z_m(), a half-circle course around the arc centred on (TRACK_CENTER_M) that carries
the player back from the arena to their very first spawn -- hills to ski, a dash gate, a grind
wall, a half-pipe, a speed gate and a height beacon, framed by bowlRise()'s rising shoulders on
both sides so the route reads as an 80 m wide corridor a player cannot leave or cut across. See
terrain_z_m() for the blend and physics/tutorial_course.hpp for the coordinates (phases,
checkpoints, structure placements) read back by the sim/director side; world/tutorial_map_test.cc
pins the two against each other.

The named constants below (RAMP_FOOT_X_M, RAMP_END_X_M, RAMP_END_Z_M, KICKER_LIP_X_M,
KICKER_LIP_Z_M, CLIFF_FOOT_X_M, VALLEY_FLOOR_Z_M, SHORE_X_M, plus TRACK_KNOTS and the parcours
structures' own theta placements) are the knobs the plan's own retune allowance lets the coder
adjust to make the ski/kicker/jet chain and the parcours playable; any retune must be mirrored in
tutorial_course.hpp's own constants (k_valley_x_min_mm, phaseAdvanceXMm, checkpointForPhase, ...).

Run from anywhere: python3 maps/tutorial_source/gen_tutorial.py
"""
import json
import math
import os
import struct
import zlib

W = 271
H = 241
CELL_MM = 2000
CX = (W - 1) / 2.0
CY = (H - 1) / 2.0

Z_ZERO_MM = -60000
Z_STEP_MM = 2

PLATEAU_Z_M = 20.0  # the starting plateau (x <= -150)
BOWL_Z_M = 12.0  # the bowl floor (-120..-90)
BOWL_EXIT_Z_M = 18.0  # the bowl's east lip, also the house's ground, flat to RAMP_FOOT_X_M
RAMP_FOOT_X_M = -26.0  # where the terrain ramp starts, 4 m past the house's own footprint
RAMP_END_X_M = 6.0  # terrain ramp: 32 m over 20 m (32.0 deg) -- longer/steeper than before
RAMP_END_Z_M = -2.0
KICKER_LIP_X_M = 16.0  # natural kicker: 5 m over 10 m (26.6 deg), lip at 3 m
KICKER_LIP_Z_M = 3.0
CLIFF_FOOT_X_M = 24.0  # cliff: 52 m over 8 m
VALLEY_FLOOR_Z_M = -49.0  # more than 50 m below the kicker's lip (3 - (-49) == 52)
SHORE_X_M = 66.0  # where the valley floor ends and the ledge's own face begins -- 50 m from the
# kicker's lip (the draft's "longer distance to jump")

# Genuinely rolling hills (developer correction: "flowing hills, not flat surfaces") almost
# everywhere -- a few metres of relief over a 50-100 m wavelength, not the old 0.5 m/24 m ripple
# (texture, not terrain).
FULL_AMPLITUDE_M = 3.0
FULL_WAVELENGTH_X_M = 80.0
FULL_WAVELENGTH_Y_M = 60.0

# The old, small ripple: kept ONLY across the ramp/kicker/cliff chain (RAMP_FOOT_X_M..SHORE_X_M),
# where the ski/jet physics invariants (physics/tutorial_course_test.cc checks (a)-(d)) are tuned
# against slopes close to the pure profile -- "the ramp/kicker/cliff span may keep a reduced
# amplitude". Still never zero, so there is no flat span there either.
REDUCED_AMPLITUDE_M = 0.5
REDUCED_WAVELENGTH_M = 24.0

# Half-width (metres) of the smoothstep transition between the reduced-amplitude chain and the
# full-amplitude hills on either side of it, so the heightmap has no slope discontinuity at the
# hand-off.
BLEND_HALF_WIDTH_M = 10.0

# (x metres, z metres) knots for the 2D course's own walkable terrain; linear between
# consecutive pairs, clamped outside the first/last, filleted at PROFILE_FILLET_HALF_WIDTH_M (see
# profile_z_m below).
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

# Retune pass (developer decision 2026-09-12): every interior knot above gains a C1 fillet of this
# half-width (metres), rounding what used to be a sharp kink into a smooth blend between the two
# lines meeting at the knot (see profile_z_m). 0 means "keep the knot sharp" -- KICKER_LIP_X_M and
# CLIFF_FOOT_X_M must stay edges to launch/drop from, and SHORE_X_M is the profile's own last knot.
PROFILE_FILLET_HALF_WIDTH_M = {
    -150.0: 6.0,
    -120.0: 6.0,
    -90.0: 6.0,
    -70.0: 6.0,
    RAMP_FOOT_X_M: 4.0,
    RAMP_END_X_M: 5.0,
    KICKER_LIP_X_M: 0.0,
    CLIFF_FOOT_X_M: 0.0,
    SHORE_X_M: 0.0,
}

for _k in range(len(PROFILE_KNOTS) - 1):
    _xk, _ = PROFILE_KNOTS[_k]
    _xk1, _ = PROFILE_KNOTS[_k + 1]
    _hk = PROFILE_FILLET_HALF_WIDTH_M.get(_xk, 0.0)
    _hk1 = PROFILE_FILLET_HALF_WIDTH_M.get(_xk1, 0.0)
    assert _xk + _hk < _xk1 - _hk1, f"profile fillets overlap between {_xk} and {_xk1}"


def profileKnotLeftLine_m(knot_index, x_m):
    """The line through knots[knot_index - 1] and knots[knot_index], evaluated at x_m -- the
    profile's own extension for x < knots[0][0] (a flat line at knots[0]'s own z) when
    knot_index == 0."""
    if knot_index == 0:
        return PROFILE_KNOTS[0][1]
    x0, z0 = PROFILE_KNOTS[knot_index - 1]
    x1, z1 = PROFILE_KNOTS[knot_index]
    return z0 + (x_m - x0) / (x1 - x0) * (z1 - z0)


def profileKnotRightLine_m(knot_index, x_m):
    """The line through knots[knot_index] and knots[knot_index + 1], evaluated at x_m -- the
    profile's own extension for x > knots[-1][0] (a flat line at the last knot's own z) when
    knot_index is the last index."""
    if knot_index == len(PROFILE_KNOTS) - 1:
        return PROFILE_KNOTS[-1][1]
    x0, z0 = PROFILE_KNOTS[knot_index]
    x1, z1 = PROFILE_KNOTS[knot_index + 1]
    return z0 + (x_m - x0) / (x1 - x0) * (z1 - z0)


def profile_z_m(x_m):
    """The 2D course's own piecewise profile, C1-filleted at every knot with a nonzero
    PROFILE_FILLET_HALF_WIDTH_M: inside [x_k - h_k, x_k + h_k] the height blends smoothstep-wise
    from the line through the previous segment to the line through the next one, both of which
    pass through the knot itself, so profile_z_m(x_k) always equals the knot's own z. Linear
    between knots everywhere else, clamped outside the first/last."""
    if x_m <= PROFILE_KNOTS[0][0]:
        return PROFILE_KNOTS[0][1]
    if x_m >= PROFILE_KNOTS[-1][0]:
        return PROFILE_KNOTS[-1][1]
    for k, (xk, _) in enumerate(PROFILE_KNOTS):
        h = PROFILE_FILLET_HALF_WIDTH_M.get(xk, 0.0)
        if h > 0.0 and xk - h <= x_m <= xk + h:
            t = (x_m - (xk - h)) / (2.0 * h)
            return (1.0 - smoothstep_01(t)) * profileKnotLeftLine_m(
                k, x_m
            ) + smoothstep_01(t) * profileKnotRightLine_m(k, x_m)
    for (x0, z0), (x1, z1) in zip(PROFILE_KNOTS, PROFILE_KNOTS[1:]):
        if x0 <= x_m <= x1:
            t = (x_m - x0) / (x1 - x0)
            return z0 + t * (z1 - z0)
    return PROFILE_KNOTS[-1][1]


def smoothstep_01(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def rampCliffWeight(x_m):
    """0 inside [RAMP_FOOT_X_M, SHORE_X_M] (the reduced-amplitude ski/kicker/cliff chain,
    including the valley-floor bounce the ski-only invariant (a) checks), smoothstepping up to 1
    over BLEND_HALF_WIDTH_M on either side (full-amplitude hills everywhere beyond)."""
    if x_m < RAMP_FOOT_X_M:
        d_m = RAMP_FOOT_X_M - x_m
    elif x_m > SHORE_X_M:
        d_m = x_m - SHORE_X_M
    else:
        return 0.0
    return smoothstep_01(d_m / BLEND_HALF_WIDTH_M)


def undulation_m(x_m, y_m, amplitude_m, wavelength_x_m, wavelength_y_m):
    return (
        amplitude_m
        * math.sin(2.0 * math.pi * x_m / wavelength_x_m)
        * math.cos(2.0 * math.pi * y_m / wavelength_y_m)
    )


def profile2d_z_m(x_m, y_m):
    """The 2D course's own terrain height (metres): the piecewise profile plus the two-scale
    undulation, exactly as before this pass. Used everywhere |y| <= 40 m and blended out beyond
    (see terrain_z_m)."""
    base = profile_z_m(x_m)
    full = undulation_m(x_m, y_m, FULL_AMPLITUDE_M, FULL_WAVELENGTH_X_M, FULL_WAVELENGTH_Y_M)
    reduced = undulation_m(
        x_m, y_m, REDUCED_AMPLITUDE_M, REDUCED_WAVELENGTH_M, REDUCED_WAVELENGTH_M
    )
    w = rampCliffWeight(x_m)
    return base + w * full + (1.0 - w) * reduced


# The half-circle parcours track: centre and radius of the arc the course follows from the
# arena's own north side back to the player's very first spawn.
TRACK_CENTER_M = (30.0, 0.0)
TRACK_RADIUS_M = 220.0

# (theta degrees, z metres) knots for the track's own height around the arc; linear between
# consecutive pairs. 0 deg is the arena's own exit apron (the base plate's 7 m top, so the join is
# flush); 180 deg is the starting plateau's own height (20 m), so the track closes onto the very
# first spawn.
TRACK_KNOTS = [
    (0.0, 7.0),
    (20.0, 7.0),
    (32.0, -2.0),
    (55.0, -2.0),
    (85.0, -6.0),
    (110.0, -8.0),
    (135.0, -32.0),
    (162.0, 4.0),
    (180.0, 20.0),
]

# Retune pass (developer decision 2026-09-12): the arc-coordinate spans (theta degrees) each
# parcours station occupies, +-3/4 degrees around its own placement -- see stationFlatWeight below.
TRACK_STATION_FLAT_SPANS_DEG = [
    (51.0, 59.0),  # dash_wall (theta 55)
    (58.0, 90.0),  # grind_wall_<i> (theta 62..86)
    (86.0, 112.0),  # pipe_<i> (theta 90..108)
    (158.0, 166.0),  # the height beacon (k_p_height checkpoint, theta ~162)
    (174.0, 180.0),  # home (k_p_exit checkpoint, theta 180)
]

# The width (degrees) stationFlatWeight smoothsteps over beyond each flat span's own edge.
TRACK_STATION_FLAT_BLEND_DEG = 5.0

# The exit apron's own world point (just north of the arena, where the parcours begins) and the
# radius the terrain there stays flat (7 m, the arena plate's own top) before fading up into the
# track's undulation.
EXIT_APRON_X_M = 250.0
EXIT_APRON_Y_M = 62.0
EXIT_APRON_FLAT_RADIUS_M = 20.0
EXIT_APRON_BLEND_WIDTH_M = 15.0

# bowlRise's own corridor half-width and cap, metres -- see bowlRise() below.
TRACK_CORRIDOR_HALF_WIDTH_M = 40.0
TRACK_SHOULDER_SLOPE = 0.2
TRACK_SHOULDER_CAP_M = 40.0

# The 2D/track terrain blend's own half-width around |y| = 40 m (the base's own y extent) --
# see terrain_z_m() below.
TERRAIN_BLEND_HALF_WIDTH_M = 20.0


def trackTheta_deg(x_m, y_m):
    """atan2(y, x - TRACK_CENTER_M[0]) in degrees, clamped to [0, 180] -- the half-circle arc's
    own angular coordinate. South of the arc (y < 0) clamps to 0."""
    theta = math.degrees(math.atan2(y_m - TRACK_CENTER_M[1], x_m - TRACK_CENTER_M[0]))
    return max(0.0, min(180.0, theta))


def trackRadius_m(x_m, y_m):
    return math.hypot(x_m - TRACK_CENTER_M[0], y_m - TRACK_CENTER_M[1])


def trackKnot_z_m(theta_deg):
    if theta_deg <= TRACK_KNOTS[0][0]:
        return TRACK_KNOTS[0][1]
    if theta_deg >= TRACK_KNOTS[-1][0]:
        return TRACK_KNOTS[-1][1]
    for (t0, z0), (t1, z1) in zip(TRACK_KNOTS, TRACK_KNOTS[1:]):
        if t0 <= theta_deg <= t1:
            t = (theta_deg - t0) / (t1 - t0)
            return z0 + t * (z1 - z0)
    return TRACK_KNOTS[-1][1]


def bowlRise_m(r_m):
    """0 inside the 80 m wide corridor (|r - TRACK_RADIUS_M| <= TRACK_CORRIDOR_HALF_WIDTH_M),
    rising TRACK_SHOULDER_SLOPE metres per metre beyond it (capped) on both sides -- the shoulders
    that keep a player from cutting the circle or wandering off the map."""
    d_m = abs(r_m - TRACK_RADIUS_M) - TRACK_CORRIDOR_HALF_WIDTH_M
    if d_m <= 0.0:
        return 0.0
    return min(TRACK_SHOULDER_CAP_M, TRACK_SHOULDER_SLOPE * d_m)


def exitApronWeight(x_m, y_m):
    """0 within EXIT_APRON_FLAT_RADIUS_M of the exit apron point, smoothstepping to 1 over the
    next EXIT_APRON_BLEND_WIDTH_M -- so the ground at the arena plate's own north edge stays flat
    (the track knot there is already 7 m, the plate's own top) and joins it without a step."""
    dist_m = math.hypot(x_m - EXIT_APRON_X_M, y_m - EXIT_APRON_Y_M)
    return smoothstep_01((dist_m - EXIT_APRON_FLAT_RADIUS_M) / EXIT_APRON_BLEND_WIDTH_M)


def trackRoller_m(theta_deg):
    """Retune pass (developer decision 2026-09-12): the track's own relief, a function of the arc
    coordinate s_m (=TRACK_RADIUS_M * theta_rad) alone rather than of world x/y, so every crest and
    trough runs straight across the 80 m corridor and the sequence of them reads as a route instead
    of a tiled bump pattern. Two sine terms: 5 m at a 110 m spacing (the hills the course skis) plus
    2 m at 41 m (texture on top), the second phase-shifted 1 rad so the two never align at once."""
    s_m = TRACK_RADIUS_M * math.radians(theta_deg)
    return 5.0 * math.sin(2.0 * math.pi * s_m / 110.0) + 2.0 * math.sin(
        2.0 * math.pi * s_m / 41.0 + 1.0
    )


def stationFlatWeight(theta_deg):
    """0 inside any TRACK_STATION_FLAT_SPANS_DEG span, smoothstepping to 1 over
    TRACK_STATION_FLAT_BLEND_DEG beyond its own nearest edge -- so the parcours structures still
    seat on flat ground (trackRoller_m fades out under and around every station) and the beacon's
    straight-up jet test stays valid on level ground, while the roller relief plays everywhere
    else."""
    for lo_deg, hi_deg in TRACK_STATION_FLAT_SPANS_DEG:
        if lo_deg <= theta_deg <= hi_deg:
            return 0.0
    edge_distances_deg = []
    for lo_deg, hi_deg in TRACK_STATION_FLAT_SPANS_DEG:
        if theta_deg < lo_deg:
            edge_distances_deg.append(lo_deg - theta_deg)
        elif theta_deg > hi_deg:
            edge_distances_deg.append(theta_deg - hi_deg)
    return smoothstep_01(min(edge_distances_deg) / TRACK_STATION_FLAT_BLEND_DEG)


def track_z_m(x_m, y_m):
    theta_deg = trackTheta_deg(x_m, y_m)
    r_m = trackRadius_m(x_m, y_m)
    weight = exitApronWeight(x_m, y_m)
    roller_m = stationFlatWeight(theta_deg) * trackRoller_m(theta_deg)
    return trackKnot_z_m(theta_deg) + bowlRise_m(r_m) + weight * roller_m


def terrain_z_m(x_m, y_m):
    """The baked terrain: the 2D course's own profile at |y| <= 40 m, the half-circle parcours
    track at |y| >= 60 m, smoothstepped between -- see the plan's own Design section 3. Near the
    exit apron (within EXIT_APRON_FLAT_RADIUS_M + EXIT_APRON_BLEND_WIDTH_M of the apron point) the
    track terrain wins outright regardless of y (retune: the plan's own |y|-only blend leaves the
    apron's own checkpoint/spawn -- (246, 46) and (250, 50), both well inside that radius but only
    6-10 m north of the |y| = 40 threshold -- still mostly sampling the 2D profile's permanently
    clamped valley-floor value there, since the arena's own plate widens to y = 62 m while the
    blend's own y-threshold stays 40 m; reusing exitApronWeight's own falloff keeps this correction
    local to the apron, never reaching the y = 0 course line 62 m further south)."""
    w_y = smoothstep_01((abs(y_m) - TRACK_CORRIDOR_HALF_WIDTH_M) / TERRAIN_BLEND_HALF_WIDTH_M)
    w_apron = 1.0 - exitApronWeight(x_m, y_m)
    w = max(w_y, w_apron)
    return (1.0 - w) * profile2d_z_m(x_m, y_m) + w * track_z_m(x_m, y_m)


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


def box(center_mm, half_mm, yaw_deg=0.0):
    d = {"kind": "box", "center_mm": list(center_mm), "half_mm": list(half_mm)}
    if yaw_deg != 0.0:
        d["yaw_deg"] = yaw_deg
    return d


def boxFromTopBottomZ(cx_mm, cy_mm, half_x_mm, half_y_mm, top_z_mm, bottom_z_mm, yaw_deg=0.0):
    """A box() whose top/bottom FACES (not centre/half) are given directly -- used for the
    terrain-seated structures below, where the bottom is chosen relative to the local terrain
    knot and the top is a fixed gameplay height (roof/curb) that must not move."""
    half_z_mm = (top_z_mm - bottom_z_mm) / 2.0
    center_z_mm = (top_z_mm + bottom_z_mm) / 2.0
    return box((cx_mm, cy_mm, center_z_mm), (half_x_mm, half_y_mm, half_z_mm), yaw_deg)


def arc(center_mm, radius_mm, length_mm, sweep_deg, yaw_deg=0.0, thickness_mm=None, edge=None):
    d = {
        "kind": "arc",
        "center_mm": list(center_mm),
        "radius_mm": radius_mm,
        "length_mm": length_mm,
        "sweep_deg": sweep_deg,
    }
    if yaw_deg != 0.0:
        d["yaw_deg"] = yaw_deg
    if thickness_mm is not None:
        d["thickness_mm"] = thickness_mm
    if edge is not None:
        d["edge"] = edge
    return d


def trackPoint_m(theta_deg):
    """P(theta) = (30 + 220 cos theta, 220 sin theta) metres -- the arc's own placement curve for
    the parcours structures. A box's long axis is local X (world yaw directly), so a tangent-
    facing box wants yaw = theta + 90 degrees; an arc's run is local Y (world yaw + 90 degrees),
    so a tangent-facing arc (e.g. a pipe_<i>) wants yaw = theta instead -- see parcoursStructures().
    """
    theta_rad = math.radians(theta_deg)
    return (
        TRACK_CENTER_M[0] + TRACK_RADIUS_M * math.cos(theta_rad),
        TRACK_CENTER_M[1] + TRACK_RADIUS_M * math.sin(theta_rad),
    )


def parcoursStructures():
    """The dash wall, the five grind-wall segments and the four half-pipe segments -- every one
    seated TERRAIN_SEAT_MARGIN_M below the local (blended) terrain at its own centre, placed from
    the arc via trackPoint_m/theta + 90 degrees yaw."""
    TERRAIN_SEAT_MARGIN_M = 3.5
    structures = []

    dash_theta_deg = 55.0
    dash_x_m, dash_y_m = trackPoint_m(dash_theta_deg)
    dash_ground_m = terrain_z_m(dash_x_m, dash_y_m)
    structures.append(
        boxFromTopBottomZ(
            dash_x_m * 1000.0,
            dash_y_m * 1000.0,
            30000.0,
            2000.0,
            (dash_ground_m + 7.0) * 1000.0,
            (dash_ground_m - TERRAIN_SEAT_MARGIN_M) * 1000.0,
            dash_theta_deg + 90.0,
        )
    )

    for grind_theta_deg in (62.0, 68.0, 74.0, 80.0, 86.0):
        gx_m, gy_m = trackPoint_m(grind_theta_deg)
        ground_m = terrain_z_m(gx_m, gy_m)
        structures.append(
            boxFromTopBottomZ(
                gx_m * 1000.0,
                gy_m * 1000.0,
                20000.0,
                1000.0,
                (ground_m + 14.0) * 1000.0,
                (ground_m - TERRAIN_SEAT_MARGIN_M) * 1000.0,
                grind_theta_deg + 90.0,
            )
        )

    for pipe_theta_deg in (90.0, 96.0, 102.0, 108.0):
        px_m, py_m = trackPoint_m(pipe_theta_deg)
        ground_m = terrain_z_m(px_m, py_m)
        structures.append(
            arc(
                (px_m * 1000.0, py_m * 1000.0, ground_m * 1000.0 + 8000.0),
                8000.0,
                40000.0,
                180.0,
                # Developer correction (2026-09-12): an arc's length_mm runs along its LOCAL Y
                # axis (structure_primitive.hpp), which world-space points at yaw + 90 deg (see
                # rolling_hills.json's pipe ring, where yaw == the placement's own polar angle so
                # each segment's run lands tangent to the ring). The dash/grind walls are boxes,
                # whose long axis is local X (world yaw directly), so they correctly keep
                # theta + 90 deg; the pipe must use theta alone so its 40 m run is tangent to the
                # track instead of radial across it.
                yaw_deg=pipe_theta_deg,
                thickness_mm=500.0,
                edge="rounded",
            )
        )

    return structures


def main():
    out_dir = os.path.dirname(os.path.abspath(__file__))

    floor = [[height_sample(ix, iy) for ix in range(W)] for iy in range(H)]
    write_png16(os.path.join(out_dir, "tutorial_layer0.png"), floor)

    # TERRAIN_SEAT_MARGIN_M sinks every terrain-resting structure's own base at least this far
    # below the local profile knot -- more than FULL_AMPLITUDE_M (3 m), so the full-amplitude
    # hills can never open a gap under it at any y. The ledge is a deliberate overhang (not
    # terrain-resting) and the room/roof/arena structures rest on a plate, not the terrain layer,
    # so neither needs this.
    TERRAIN_SEAT_MARGIN_M = 3.5
    # SHORE_PLATE_OVERLAP_M: the bank's own top face used to sit exactly coplanar with the plate's
    # own underside -- a z-fighting join. Extending the bank this far up into the plate's solid
    # volume removes the coplanar join with no gameplay effect (the plate's own top face is still
    # what the player stands on).
    SHORE_PLATE_OVERLAP_M = 0.5

    structures = [
        # step: developer playtest correction (2026-09-07) -- shorter than the original
        # TERRAIN_SEAT_MARGIN_M derivation, unchanged by this pass (the plateau's own profile is
        # untouched).
        boxFromTopBottomZ(-164000, 0, 1000, 40000, 19650.0, 17650.0),
        # house: roof fixed at 24 m (pinned by k_gap's sectionSpawn/spawnSurfaceHeight tests),
        # base sunk to 14.5 m so it stays seated across its own footprint's full-amplitude hills.
        # Unchanged by this pass -- RAMP_FOOT_X_M moved further east of the house's own footprint.
        boxFromTopBottomZ(
            -40000, 0, 10000, 40000, 24000.0, (BOWL_EXIT_Z_M - TERRAIN_SEAT_MARGIN_M) * 1000.0
        ),
        box((62000, 0, 5000), (4000, 40000, 2000)),  # ledge (the 8 m overhang, x 58..66)
        # The far shore: a single solid bank spanning the shore plate's own footprint (x 66..168),
        # rising from the valley floor (-49 m) up to just past the plate's own underside (3 m,
        # SHORE_PLATE_OVERLAP_M into its solid volume), which the plate (3..7 m) then rests on
        # with that overlap. Closes the valley into a pit ending at the bank's west face --
        # no walkable route east of the plate other than the plate itself. Sinks
        # TERRAIN_SEAT_MARGIN_M below the valley floor knot so it stays seated across the
        # full-amplitude hills out there too.
        boxFromTopBottomZ(
            117000,
            0,
            51000,
            40000,
            (3.0 + SHORE_PLATE_OVERLAP_M) * 1000.0,
            (VALLEY_FLOOR_Z_M - TERRAIN_SEAT_MARGIN_M) * 1000.0,
        ),  # shore_bank
        box((117000, 0, 5000), (51000, 40000, 2000)),  # shore_plate (x 66..168, top 7 m)
        # arena_bank/arena_plate: the arena's own floor, the same z relation as the shore
        # bank/plate but widened north (center_y 11000, half_y 51000 -> y -40..+62 m) so the
        # parcours' exit apron (physics/tutorial_course.hpp's k_p_leave checkpoint, just north of
        # the arena) joins it flush.
        boxFromTopBottomZ(
            212000,
            11000,
            44000,
            51000,
            (3.0 + SHORE_PLATE_OVERLAP_M) * 1000.0,
            (VALLEY_FLOOR_Z_M - TERRAIN_SEAT_MARGIN_M) * 1000.0,
        ),  # arena_bank
        box((212000, 11000, 5000), (44000, 51000, 2000)),  # arena_plate
        box((77000, 0, 33100), (1000, 40000, 23900)),  # tunnel_wall -- the base's west face
        box((92000, 0, 10200), (14000, 40000, 1000)),  # room1_ceiling -- room 1's low ceiling
        box((122000, 0, 12000), (44000, 40000, 1000)),  # base_roof -- rooms 2/3's own roof
        box((107000, 0, 10100), (1000, 40000, 900)),  # lintel_a -- room 1 / room 2 doorway
        box((137000, 0, 10100), (1000, 40000, 900)),  # lintel_b -- room 2 / room 3 doorway
        box((167000, 0, 31100), (1000, 40000, 21900)),  # corridor_barrier -- the base's east face
        box((210000, 0, 28000), (42000, 40000, 1000)),  # arena_roof
        box((254000, 0, 17000), (2000, 40000, 10000)),  # arena_wall
    ]
    structures += parcoursStructures()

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
