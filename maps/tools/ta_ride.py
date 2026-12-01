# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The ride network of a Tribes: Ascend aqueduct: the half pipes and the mirrored pairs of
waterway half sections grouped into axis lines, each line's sampled floor split into
constant-slope trough arcs, and level quarter-turn bends where two perpendicular lines end at
one floor height. Pure stdlib; used by ta_to_source.py. Lengths are metres in this engine's frame
(x, y horizontal, z up) unless a name says mm."""
import collections
import math
import statistics
from dataclasses import dataclass
from typing import Callable

from mesh_solid import TROUGH_CUT_MARGIN_M, TROUGH_THICKNESS_M

TROUGH_RADIUS_M = 11.0
SECTION_MAX_ALONG_M = 10.5
PAIR_EPS_M = 0.05
PARALLEL_SIN = 0.01
LINE_OFFSET_M = 0.2
SPAN_GAP_M = 0.1
PROFILE_STEP_M = 0.5
PROFILE_INSET_M = 0.25
PROFILE_OFFSET_M = 0.3
PROFILE_TOL_M = 0.05
LEVEL_SNAP_M = 0.05
DELTA_INSET_M = 1.0
CORNER_PERPENDICULAR = 0.01
CORNER_MAX_M = 40.0
CORNER_MATCH_M = 0.5
CORNER_SLOPE_MAX = 0.07
CORNER_FLOOR_M = 0.05
BEND_SECTORS = 8
CARVE_GROW_M = 0.25
CARVE_MARGIN_M = 0.5
BUCKET_M = 2.0
MM_DECIMALS = 3


@dataclass(frozen=True)
class RideSection:
    """\\brief One waterway half section instance: yaw_rad of its axis (our frame), origin
    (x, y, z) metres, mirrored (bool), triangles (our frame)."""
    yaw_rad: float
    origin: tuple
    mirrored: bool
    triangles: list


@dataclass(frozen=True)
class RideArc:
    """\\brief A constant-slope run of one axis line: start and end (x, y, floor) metres, the
    floor being the sampled ride floor; direction from start to end (along the line's direction,
    +x or +y)."""
    start: tuple
    end: tuple


@dataclass(frozen=True)
class RideBend:
    """\\brief A level quarter-turn corner: centre (x, y), bend_radius metres, yaw_deg (the
    direction of phi = 0, counter-clockwise to phi = 90), floor metres."""
    centre: tuple
    bend_radius: float
    yaw_deg: float
    floor: float


@dataclass(frozen=True)
class RideNetwork:
    """\\brief arcs (list of RideArc, line order then increasing position along the line), bends
    (list of RideBend, in the order found), delta (axis height minus sampled floor, metres), chord
    (metres), lines (list of (d, p) axis lines: unit direction and a point, both (x, y)), and
    cut_z(x, y) (see ride_network)."""
    arcs: list
    bends: list
    delta: float
    chord: float
    lines: list
    cut_z: Callable


def _mm(value):
    """\\brief value rounded to MM_DECIMALS, with -0.0 written as 0.0."""
    return round(value, MM_DECIMALS) + 0.0


def _along(triangles, origin, d):
    """\\brief (min, max) of (p - origin)·d over the triangles' vertices, (x, y) only."""
    values = [(q[0] - origin[0]) * d[0] + (q[1] - origin[1]) * d[1] for t in triangles for q in t]
    return min(values), max(values)


def section_pairs(sections):
    """\\brief (pairs, dropped): the mirrored pairs of half sections and the indices of the rest.
    \\detail A section is a candidate when its triangles span at most SECTION_MAX_ALONG_M along
    its axis (projection on (cos yaw, sin yaw) through its origin). Candidates are paired greedily
    in input order: i with the first later unpaired j whose origin lies within PAIR_EPS_M (3D),
    whose axis is parallel (|sin(yaw_i - yaw_j)| <= PARALLEL_SIN) and whose mirrored flag differs.
    A pair is (yaw_i, origin_i, triangles_i + triangles_j), pairs in the order of their i.
    dropped: indices of non-candidates and unpaired candidates, ascending. Pure."""
    candidate = []
    for s in sections:
        lo, hi = _along(s.triangles, s.origin, (math.cos(s.yaw_rad), math.sin(s.yaw_rad)))
        candidate.append(hi - lo <= SECTION_MAX_ALONG_M)
    paired = set()
    pairs = []
    for i, a in enumerate(sections):
        if not candidate[i] or i in paired:
            continue
        for j in range(i + 1, len(sections)):
            b = sections[j]
            if (candidate[j] and j not in paired and math.dist(a.origin, b.origin) <= PAIR_EPS_M
                    and abs(math.sin(a.yaw_rad - b.yaw_rad)) <= PARALLEL_SIN
                    and a.mirrored != b.mirrored):
                paired.update((i, j))
                pairs.append((a.yaw_rad, a.origin, list(a.triangles) + list(b.triangles)))
                break
    dropped = [k for k in range(len(sections)) if k not in paired]
    return pairs, dropped


def profile_segments(samples, s0, s1):
    """\\brief The constant-slope runs (a0, a1, f0, f1) of a floor profile over [s0, s1], in
    increasing a.
    \\pre samples: (a, floor) with strictly increasing a, at least 2, all within [s0, s1].
    \\detail Greedy from the first sample: a run grows sample by sample while every sample between
    its first and its current last lies within PROFILE_TOL_M of the straight line through those
    two; when sample j breaks it, the run ends at sample j - 1 and the next run starts there (runs
    share their break sample, so consecutive runs meet exactly). The first run is extended to s0
    and the last to s1 along their own slope. Then, in increasing a, every run whose
    |f1 - f0| <= LEVEL_SNAP_M is made level at (f0 + f1) / 2 and its neighbours' shared ends move
    to that height (a later snapped run uses the heights left by the earlier ones). Pure."""
    breaks = []
    i0, j = 0, 1
    while j < len(samples):
        a0, f0 = samples[i0]
        a1, f1 = samples[j]
        if all(abs(samples[q][1] - (f0 + (f1 - f0) * (samples[q][0] - a0) / (a1 - a0)))
               <= PROFILE_TOL_M for q in range(i0 + 1, j)):
            j += 1
            continue
        breaks.append((i0, j - 1))
        i0 = j - 1
        j = i0 + 1
    breaks.append((i0, len(samples) - 1))
    runs = []
    for n, (i, k) in enumerate(breaks):
        a0, f0 = samples[i]
        a1, f1 = samples[k]
        slope = (f1 - f0) / (a1 - a0)
        if n == 0:
            f0 -= slope * (a0 - s0)
            a0 = s0
        if n == len(breaks) - 1:
            f1 += slope * (s1 - a1)
            a1 = s1
        runs.append([a0, a1, f0, f1])
    for n, run in enumerate(runs):
        if abs(run[3] - run[2]) <= LEVEL_SNAP_M:
            level = (run[2] + run[3]) / 2.0
            run[2] = run[3] = level
            if n > 0:
                runs[n - 1][3] = level
            if n + 1 < len(runs):
                runs[n + 1][2] = level
    return [tuple(run) for run in runs]


def corner_bend(end1, end2):
    """\\brief The RideBend joining two open line ends, or None.
    \\detail An end is (point (x, y), outward unit direction o along its line, floor, slope of its
    run). None unless |o1·o2| <= 0.01 (perpendicular), |slope| <= CORNER_SLOPE_MAX at both,
    |floor1 - floor2| <= CORNER_FLOOR_M, and the lines' intersection P lies ahead of both ends
    at distances d1, d2 > 0 with |d1 - d2| <= CORNER_MATCH_M and max(d1, d2) <= CORNER_MAX_M.
    Then r = (d1 + d2) / 2, centre C = P - r (o1 + o2), floor = (floor1 + floor2) / 2, and yaw_deg
    is the angle of (end - C) / r of the end from which the other lies counter-clockwise (the
    cross product of the two unit vectors > 0). With d1 = d2 the bend's ends C + r u(yaw) and
    C + r u(yaw + 90) are the two end points. Pure."""
    (q1, o1, f1, k1), (q2, o2, f2, k2) = end1, end2
    if abs(o1[0] * o2[0] + o1[1] * o2[1]) > CORNER_PERPENDICULAR:
        return None
    if abs(k1) > CORNER_SLOPE_MAX or abs(k2) > CORNER_SLOPE_MAX or abs(f1 - f2) > CORNER_FLOOR_M:
        return None
    den = -o1[0] * o2[1] + o1[1] * o2[0]
    rx, ry = q2[0] - q1[0], q2[1] - q1[1]
    d1 = (-rx * o2[1] + ry * o2[0]) / den
    d2 = (o1[0] * ry - o1[1] * rx) / den
    if d1 <= 0.0 or d2 <= 0.0 or abs(d1 - d2) > CORNER_MATCH_M or max(d1, d2) > CORNER_MAX_M:
        return None
    r = (d1 + d2) / 2.0
    p = (q1[0] + d1 * o1[0], q1[1] + d1 * o1[1])
    c = (p[0] - r * (o1[0] + o2[0]), p[1] - r * (o1[1] + o2[1]))
    v1 = ((q1[0] - c[0]) / r, (q1[1] - c[1]) / r)
    v2 = ((q2[0] - c[0]) / r, (q2[1] - c[1]) / r)
    start = v1 if v1[0] * v2[1] - v1[1] * v2[0] > 0.0 else v2
    return RideBend(c, r, math.degrees(math.atan2(start[1], start[0])) + 0.0, (f1 + f2) / 2.0)


def _bucket(triangles):
    """\\brief {(gx, gy): triangles} on a BUCKET_M grid, each triangle under every cell its x/y
    AABB meets."""
    out = collections.defaultdict(list)
    for t in triangles:
        for gx in range(math.floor(min(p[0] for p in t) / BUCKET_M),
                        math.floor(max(p[0] for p in t) / BUCKET_M) + 1):
            for gy in range(math.floor(min(p[1] for p in t) / BUCKET_M),
                            math.floor(max(p[1] for p in t) / BUCKET_M) + 1):
                out[(gx, gy)].append(t)
    return out


def _ray_top(buckets, x, y):
    """\\brief The highest z of a triangle over (x, y), or None; triangles seen edge-on in x/y
    are ignored."""
    best = None
    for a, b, c in buckets.get((math.floor(x / BUCKET_M), math.floor(y / BUCKET_M)), ()):
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12:
            continue
        l1 = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
        l2 = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
        l3 = 1.0 - l1 - l2
        if min(l1, l2, l3) < -1e-9:
            continue
        z = l1 * a[2] + l2 * b[2] + l3 * c[2]
        if best is None or z > best:
            best = z
    return best


def ride_network(pairs, pipe_fits):
    """\\brief The RideNetwork of the section pairs and the half pipes.
    \\detail pairs as section_pairs returns them; pipe_fits: (triangles, mesh_solid.fit_trough
    fit) per half pipe. Members: each pair (axis (cos yaw, sin yaw) through its origin), then each
    half pipe (its fit's yaw and centre). Lines: a member joins the first line whose direction is
    parallel (PARALLEL_SIN) and whose offset from the member's point is <= LINE_OFFSET_M, else it
    starts a new line through its point; a line's direction is made to point +x (or +y when x is
    0). Per line, members' spans (projection of their triangles on the line) are merged into
    intervals (gap <= SPAN_GAP_M). Per interval, the floor profile is sampled every
    PROFILE_STEP_M from s0 + 0.25 to s1 - 0.25: the highest triangle of the line's members under
    each of the two points PROFILE_OFFSET_M either side of the axis, averaged over those that hit
    (a position where neither hits gives no sample); an interval with fewer than 2 samples gives
    no arc and no ends; otherwise profile_segments gives its arcs. delta = median over the half
    pipes' samples (their span less 1 m at each end) of (fit axis height there - sampled floor);
    chord = median of the half pipes' fit chords. Corners: open interval ends (both ends of every
    interval, each with its run's floor and slope) are tried pairwise in order (line order, then
    start before end), each end used once, with corner_bend. cut_z(x, y) = the sampled floor at
    the projection of (x, y) on the nearest line (perpendicular distance; linear between its arc
    ends, a projection beyond the line's arcs taking the nearest arc end's floor) + delta -
    TROUGH_RADIUS_M - mesh_solid.TROUGH_THICKNESS_M - mesh_solid.TROUGH_CUT_MARGIN_M. Empty
    pairs and pipe_fits give an empty network (delta and chord 0). Deterministic.
    \\throws ValueError when pipe_fits is empty and pairs is not (delta has no reference)."""
    if not pipe_fits:
        if pairs:
            raise ValueError("ride sections without a half pipe: the axis offset has no reference")
        return RideNetwork([], [], 0.0, 0.0, [], lambda x, y: 0.0)
    members = [((math.cos(yaw), math.sin(yaw)), (o[0], o[1]), tris, None)
               for yaw, o, tris in pairs]
    members += [((math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"])),
                 (fit["center"][0], fit["center"][1]), tris, fit) for tris, fit in pipe_fits]
    chord = statistics.median(fit["chord"] for _tris, fit in pipe_fits)
    lines = []
    for k, (d, pt, _tris, _fit) in enumerate(members):
        if d[0] < -1e-9 or (abs(d[0]) <= 1e-9 and d[1] < 0.0):
            d = (-d[0], -d[1])
        for line in lines:
            ld, lp = line["d"], line["p"]
            if (abs(ld[0] * d[1] - ld[1] * d[0]) <= PARALLEL_SIN
                    and abs(-(pt[0] - lp[0]) * ld[1] + (pt[1] - lp[1]) * ld[0])
                    <= LINE_OFFSET_M):
                line["m"].append(k)
                break
        else:
            lines.append({"d": d, "p": pt, "m": [k]})
    deltas = []
    arcs, ends, line_runs = [], [], []
    for li, line in enumerate(lines):
        d, p = line["d"], line["p"]
        spans, tris_all = [], []
        for k in line["m"]:
            tris_all.extend(members[k][2])
            lo, hi = _along(members[k][2], p, d)
            spans.append((lo, hi, k))
        spans.sort()
        intervals = []
        for s0, s1, _k in spans:
            if intervals and s0 <= intervals[-1][1] + SPAN_GAP_M:
                intervals[-1][1] = max(intervals[-1][1], s1)
            else:
                intervals.append([s0, s1])
        buckets = _bucket(tris_all)
        runs = []
        for s0, s1 in intervals:
            samples = []
            n = 0
            while s0 + PROFILE_INSET_M + n * PROFILE_STEP_M <= s1 - PROFILE_INSET_M + 1e-9:
                a = s0 + PROFILE_INSET_M + n * PROFILE_STEP_M
                n += 1
                hits = []
                for off in (-PROFILE_OFFSET_M, PROFILE_OFFSET_M):
                    z = _ray_top(buckets, p[0] + a * d[0] - off * d[1],
                                 p[1] + a * d[1] + off * d[0])
                    if z is not None:
                        hits.append(z)
                if hits:
                    samples.append((a, sum(hits) / len(hits)))
            for k0, k1, k in spans:
                fit = members[k][3]
                if fit is None:
                    continue
                u = (math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"]))
                for a, f in samples:
                    if k0 + DELTA_INSET_M <= a <= k1 - DELTA_INSET_M:
                        x, y = p[0] + a * d[0], p[1] + a * d[1]
                        along = (x - fit["center"][0]) * u[0] + (y - fit["center"][1]) * u[1]
                        deltas.append(fit["center"][2] + fit["slope"] * along - f)
            if len(samples) < 2:
                continue
            segs = profile_segments(samples, s0, s1)
            runs.extend(segs)
            for a0, a1, f0, f1 in segs:
                arcs.append(RideArc((p[0] + a0 * d[0], p[1] + a0 * d[1], f0),
                                    (p[0] + a1 * d[0], p[1] + a1 * d[1], f1)))
            first, last = segs[0], segs[-1]
            ends.append(((p[0] + s0 * d[0], p[1] + s0 * d[1]), (-d[0], -d[1]), first[2],
                         (first[3] - first[2]) / (first[1] - first[0])))
            ends.append(((p[0] + s1 * d[0], p[1] + s1 * d[1]), d, last[3],
                         (last[3] - last[2]) / (last[1] - last[0])))
        line_runs.append(runs)
    delta = statistics.median(deltas) if deltas else 0.0
    bends = []
    used = set()
    for i in range(len(ends)):
        for j in range(i + 1, len(ends)):
            if i in used or j in used:
                continue
            bend = corner_bend(ends[i], ends[j])
            if bend is not None:
                used.update((i, j))
                bends.append(bend)
    axis_lines = [(line["d"], line["p"]) for line in lines]
    below = delta - TROUGH_RADIUS_M - TROUGH_THICKNESS_M - TROUGH_CUT_MARGIN_M

    def cut_z(x, y):
        best = None
        for (d, p), runs in zip(axis_lines, line_runs):
            if not runs:
                continue
            off = abs(-(x - p[0]) * d[1] + (y - p[1]) * d[0])
            if best is None or off < best[0]:
                best = (off, (x - p[0]) * d[0] + (y - p[1]) * d[1], runs)
        if best is None:
            return below
        _off, a, runs = best
        if a <= runs[0][0]:
            return runs[0][2] + below
        for a0, a1, f0, f1 in runs:
            if a <= a1:
                if a < a0:
                    return f0 + below
                return f0 + (f1 - f0) * (a - a0) / (a1 - a0) + below
        return runs[-1][3] + below

    return RideNetwork(arcs, bends, delta, chord, axis_lines, cut_z)


def arc_fit(arc, delta, chord):
    """\\brief A fit_trough-shaped dict for _arc_band, _trough_carves and _trough_thickness:
    center = (midpoint x, y, mean floor + delta), yaw_rad = direction angle (start to end),
    length = horizontal length, slope = (f1 - f0) / length, chord. Pure."""
    (x0, y0, f0), (x1, y1, f1) = arc.start, arc.end
    length = math.hypot(x1 - x0, y1 - y0)
    return {
        "center": ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (f0 + f1) / 2.0 + delta),
        "yaw_rad": math.atan2(y1 - y0, x1 - x0),
        "length": length,
        "slope": (f1 - f0) / length,
        "chord": chord,
    }


def _sweep_deg(chord):
    """\\brief 2 asin(chord / (2 TROUGH_RADIUS_M)) in degrees, rounded to MM_DECIMALS."""
    return _mm(2.0 * math.degrees(math.asin(chord / (2.0 * TROUGH_RADIUS_M))))


def arc_structure(arc, delta, chord, thickness_m, frame):
    """\\brief The manifest arc: {"kind": "arc", "center_mm": the axis at mid-length (frame =
    (cx, cy, z_off) maps our frame to manifest mm: ((x - cx), (y - cy), (z + z_off)) * 1000),
    "yaw_deg": direction - 90, "length_mm", "radius_mm": 11000.0, "sweep_deg": 2 asin(chord / 22)
    in degrees (rounded to 1e-3), "sweep_start_deg": -sweep / 2, "concave": True, "thickness_mm",
    "slope": rounded to 1e-6 (0.0 for a level arc), "ground_relative": False}, mm rounded to 1e-3.
    Pure."""
    cx, cy, z_off = frame
    fit = arc_fit(arc, delta, chord)
    fx, fy, fz = fit["center"]
    sweep = _sweep_deg(chord)
    return {
        "kind": "arc",
        "center_mm": [_mm((fx - cx) * 1000.0), _mm((fy - cy) * 1000.0),
                      _mm((fz + z_off) * 1000.0)],
        "yaw_deg": _mm(math.degrees(fit["yaw_rad"]) - 90.0),
        "length_mm": _mm(fit["length"] * 1000.0),
        "radius_mm": TROUGH_RADIUS_M * 1000.0,
        "sweep_deg": sweep,
        "sweep_start_deg": -sweep / 2.0,
        "concave": True,
        "thickness_mm": _mm(thickness_m * 1000.0),
        "slope": round(fit["slope"], 6) + 0.0,
        "ground_relative": False,
    }


def bend_structure(bend, delta, chord, thickness_m, frame):
    """\\brief The manifest bend: {"kind": "bend", "center_mm": (C, floor + delta), "yaw_deg",
    "radius_mm": 11000.0, "sweep_deg", "sweep_start_deg": -sweep / 2, "concave": True,
    "thickness_mm", "bend_radius_mm", "bend_deg": 90.0, "ground_relative": False}, frame and
    rounding as arc_structure. Its two ends (C + r u(yaw), C + r u(yaw + 90) at the axis height)
    coincide with the joined arcs' end axis points. Pure."""
    cx, cy, z_off = frame
    sweep = _sweep_deg(chord)
    return {
        "kind": "bend",
        "center_mm": [_mm((bend.centre[0] - cx) * 1000.0), _mm((bend.centre[1] - cy) * 1000.0),
                      _mm((bend.floor + delta + z_off) * 1000.0)],
        "yaw_deg": _mm(bend.yaw_deg),
        "radius_mm": TROUGH_RADIUS_M * 1000.0,
        "sweep_deg": sweep,
        "sweep_start_deg": -sweep / 2.0,
        "concave": True,
        "thickness_mm": _mm(thickness_m * 1000.0),
        "bend_radius_mm": _mm(bend.bend_radius * 1000.0),
        "bend_deg": 90.0,
        "ground_relative": False,
    }


def bend_carves(bend, delta, chord, frame, z_max_mm):
    """\\brief The BEND_SECTORS void z_span polygons over a bend's open trough, in increasing phi.
    \\detail With w = chord / 2 and r_in = bend_radius - w - CARVE_GROW_M, sector k spans the
    angles from phi_k = k * 90 / BEND_SECTORS degrees from yaw to phi_k+1, each internal edge
    (every edge but phi = 0 and phi = 90) pushed outward by the angle CARVE_GROW_M / r_in
    radians, so neighbouring sectors overlap by 2 CARVE_GROW_M along the inner rim (as the arcs'
    carve rectangles overlap) and share no edge; the two outer edges lie on the bend's end
    planes, which the joined arcs' carves overlap by CARVE_GROW_M. Over its angles [t0, t1] the
    sector's points are C + r_in u(t0), C + r_out u(t0), C + r_out u(t1), C + r_in u(t1), with
    r_out = (bend_radius + w + CARVE_GROW_M) / cos((t1 - t0) / 2) (so its straight outer edge
    stays outside the circle of radius bend_radius + w + CARVE_GROW_M): convex and
    counter-clockwise. Each region is {"shape": "polygon", "points_mm" (frame as arc_structure,
    rounded to 1e-3), "sign": "void", "extent": "z_span", "base_layer": 0, "z_min_mm": floor +
    delta - TROUGH_RADIUS_M - CARVE_MARGIN_M, "z_max_mm": z_max_mm}. Pure.
    \\pre CARVE_GROW_M / r_in radians is less than 90 / BEND_SECTORS degrees (r_in above about
    1.27 m), so no sector reaches behind an end plane.
    \\throws ValueError when that precondition fails."""
    cx, cy, z_off = frame
    w = chord / 2.0
    r_in = bend.bend_radius - w - CARVE_GROW_M
    if r_in <= 0.0 or math.degrees(CARVE_GROW_M / r_in) >= 90.0 / BEND_SECTORS:
        raise ValueError("bend radius {:.3f} m is too tight for its carve sectors".format(
            bend.bend_radius))
    overlap = math.degrees(CARVE_GROW_M / r_in)
    z_min = _mm((bend.floor + delta - TROUGH_RADIUS_M - CARVE_MARGIN_M + z_off) * 1000.0)

    def point(radius, phi):
        ang = math.radians(bend.yaw_deg + phi)
        return [_mm((bend.centre[0] + radius * math.cos(ang) - cx) * 1000.0),
                _mm((bend.centre[1] + radius * math.sin(ang) - cy) * 1000.0)]

    regions = []
    for k in range(BEND_SECTORS):
        t0 = 90.0 * k / BEND_SECTORS - (overlap if k > 0 else 0.0)
        t1 = 90.0 * (k + 1) / BEND_SECTORS + (overlap if k + 1 < BEND_SECTORS else 0.0)
        r_out = (bend.bend_radius + w + CARVE_GROW_M) / math.cos(math.radians((t1 - t0) / 2.0))
        regions.append({
            "shape": "polygon",
            "points_mm": [point(r_in, t0), point(r_out, t0), point(r_out, t1), point(r_in, t1)],
            "sign": "void",
            "extent": "z_span",
            "base_layer": 0,
            "z_min_mm": z_min,
            "z_max_mm": z_max_mm,
        })
    return regions
