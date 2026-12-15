#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Converts one extracted Tribes: Ascend level bundle (<level>.ta.json and <level>.heights.f32,
written by ta_dump.ts) into this engine's map source: a 16-bit grayscale PNG heightmap layer and a
JSON manifest (terrain hole carves, flag stands on their floor, spawn zones, play bounds, building
solids (buildings as fitted boxes, tapered boxes, wedges and frustums; a terrain sculpt mesh the
merge gate refuses and band-cut groups as voxel boxes; open around the flags, team 2's base copied
from team 1's on a symmetric map), rocks and cliffs as terrain features, ship cylinders and the
aqueduct ride's troughs and bends). A terrain sculpt mesh that caps the terrain is merged into the
heightmap.

Usage:
    python3 maps/tools/ta_to_source.py --ta-data maps/classic_import/ta/extract \\
        --level TrCTF-ArxNovena --name ta_arx_novena --out maps/ta_arx_novena_source \\
        --skybox skybox/ta_arx_novena_sky.png \\
        [--style-from maps/ta_arx_novena_source/ta_arx_novena.json]

maps/tools/README.md describes the inputs, the rules and the exit codes.
"""
import argparse
import collections
import json
import math
import os
import re
import statistics
import struct
import sys

import mesh_fit
import ta_rocks
from classic_placement import STRUCTURE_OUTLINE_RGBA, structure_rotation
from classic_placement import (MIN_CLEARED_HEIGHT_MM, clear_flag_headroom, drop_buried, flag_pad,
                               flag_floor, flag_objectives, place_fitted, quarter_turns)
from mesh_solid import fit_cylinder, fit_trough, surface_cells, tiled_shell_boxes
from ta_ride import (CARVE_GROW_M, CARVE_MARGIN_M, TROUGH_RADIUS_M, RideSection, arc_fit,
                     arc_structure, bend_carves, bend_structure, ride_network, section_pairs)
from t2_to_source import _style, hole_carve, terrain_height_m
from ta_rocks import ROCK_FEATURE_MIN_RISE_M, ROCK_REST_GAP_M, importer_to_ours
from ter_to_source import (SKYBOX_FACE_SIZE, SPAWN_BOX_MIN_BEHIND_M, Z_STEP_MM, spawn_boxes,
                           write_png16)

SMALL_M = 3.0
HULL_GAP_M = 2.0
HULL_MIN_LENGTH_M = 50.0
# ISSUE 26-11-22-05 the core bore shows in corvette end caps
CYLINDER_CORE_M = 1.0
TROUGH_THICKNESS_M = 1.0
TROUGH_MAX_THICKNESS_M = 16.0
TROUGH_SUPPORT_SAMPLE_M = 2.0
BEND_THICKNESS_GAP_M = 0.01
BEND_SPLIT_M = 4.0
ROCK_FOOTPRINT_TOLERANCE_M = 0.5
LOW_PATCH_MM = 1500.0
CONTACT_MM = 1.0
SPLIT_EPS_M = 1e-6
ALIGN_EPS = 1e-3
TROUGH_CARVE_SEGMENT_M = 8.0
TROUGH_CARVE_MARGIN_M = CARVE_MARGIN_M
TROUGH_CARVE_GROW_M = CARVE_GROW_M
FLAG_MIN_ABOVE_TERRAIN_M = -0.5
FLAG_FLOOR_BELOW_MM = 1500.0
GROUP_BAND_MARGIN_M = 2.0
NEAR_FLAG_R_M = 40.0
NEAR_FLAG_BELOW_M = 5.0
NEAR_FLAG_ABOVE_M = 20.0
NEAR_OPENING_M = 0
NEAR_MERGE_CELL_M = 1
CARRY_SAMPLES = 4
BASE_SQUARE_HALF_M = 60.0
SYMMETRY_RADIUS_M = 60.0
SYMMETRY_TOLERANCE_M = 0.5
SYMMETRY_MIN_FRACTION = 0.8
MIRROR_AXIS_MAX_DEG = 0.5
HEIGHT_UNITS_PER_METER = 32.0
MAX_HEIGHT_UNIT = 65535
CARVE_SKY_MARGIN_MM = 1000.0
MM_DECIMALS = 3
FOLIAGE_RE = re.compile(r"vegetation|plant|tree|bush|ivy|grass|fern|icicle", re.IGNORECASE)
ROCK_RE = re.compile(r"landscape|rock|cliff(?!bldg)|mountain|iceberg|shard|boulder|skirt",
                     re.IGNORECASE)
HALF_PIPE_RE = re.compile(r"^(?!.*aquaduct).*_HP(\d|_|$)", re.IGNORECASE)
HULL_RE = re.compile(r"Corvette_(\d|0\dA|01Top|Jet|Ring|Combined|Gate0\d|IneteriorFloor|Plate01)"
                     r"|ShipPart", re.IGNORECASE)
WALL_RE = re.compile(r"creativitywall", re.IGNORECASE)
WATER_RE = re.compile(r"water", re.IGNORECASE)
RAMP_RE = re.compile(r"_WW_Ramp$", re.IGNORECASE)
RIDE_FAMILY_RE = re.compile(r"_WW", re.IGNORECASE)
BSP_RE = re.compile(r"_bsp$", re.IGNORECASE)


def instance_class(name, hidden, force_field, centre_xy, extent_m, bounds):
    """\\brief "skip" | "half_pipe" | "hull" | "ride_ramp" | "ride_section" | "building" by the
    first matching rule: hidden or force_field -> skip; centre outside bounds -> skip; extent_m <
    SMALL_M -> skip; name matches FOLIAGE_RE or ROCK_RE -> skip; WATER_RE (`water` anywhere) ->
    skip; HALF_PIPE_RE -> half_pipe; HULL_RE -> hull; RAMP_RE (ends in `_WW_Ramp`) -> ride_ramp;
    RIDE_FAMILY_RE (`_WW` anywhere) -> ride_section; else building. HALF_PIPE_RE matches `_HP`
    followed by a digit, `_` or the end, except in names containing `aquaduct` (Arx Novena's
    aqueduct bodies are buildings), so `SM_ArxNovena_WW_HP_01` is a half pipe. A skipped rock can
    still become a rock feature (main).
    \\detail extent_m: the largest AABB extent; centre_xy in our frame; bounds = (bx0, bx1, by0,
    by1) as tiled_shell_boxes takes them. A centre on a bound counts as inside. Every pattern is
    case-insensitive."""
    bx0, bx1, by0, by1 = bounds
    if hidden or force_field:
        return "skip"
    if not (bx0 <= centre_xy[0] <= bx1 and by0 <= centre_xy[1] <= by1):
        return "skip"
    if extent_m < SMALL_M:
        return "skip"
    if FOLIAGE_RE.search(name) or ROCK_RE.search(name) or WATER_RE.search(name):
        return "skip"
    if HALF_PIPE_RE.search(name):
        return "half_pipe"
    if HULL_RE.search(name):
        return "hull"
    if RAMP_RE.search(name):
        return "ride_ramp"
    if RIDE_FAMILY_RE.search(name):
        return "ride_section"
    return "building"


def _world_triangles(mesh, m):
    """\\brief The mesh's triangles placed by the 3x4 row-major matrix m, in our frame."""
    pos = mesh["positions"]
    points = []
    for i in range(0, len(pos), 3):
        x, y, z = pos[i], pos[i + 1], pos[i + 2]
        points.append(importer_to_ours((m[0] * x + m[1] * y + m[2] * z + m[3],
                                        m[4] * x + m[5] * y + m[6] * z + m[7],
                                        m[8] * x + m[9] * y + m[10] * z + m[11])))
    idx = mesh["indices"]
    return [(points[idx[i]], points[idx[i + 1]], points[idx[i + 2]])
            for i in range(0, len(idx) - 2, 3)]


def _ride_section(m, triangles):
    """\\brief The ta_ride.RideSection of an instance placed by the 3x4 row-major matrix m.
    \\detail The axis is the instance's local x axis in our frame: importer column 0 (m[0], m[4],
    m[8]) mapped to (m[0], -m[8], m[4]), reversed for a mirrored instance (determinant of the 3x3
    part < 0); yaw_rad is its angle in x/y. The origin is the translation in our frame,
    (m[3], -m[11], m[7])."""
    det = (m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8])
           + m[2] * (m[4] * m[9] - m[5] * m[8]))
    sign = -1.0 if det < 0.0 else 1.0
    return RideSection(math.atan2(-sign * m[8], sign * m[0]), (m[3], -m[11], m[7]), det < 0.0,
                       triangles)


def _aabb(triangles):
    """\\brief (lo, hi) corner 3-tuples of the triangles' vertices."""
    return (tuple(min(p[k] for t in triangles for p in t) for k in range(3)),
            tuple(max(p[k] for t in triangles for p in t) for k in range(3)))


def _clusters(items, gap):
    """\\brief Index groups of items (triangles, lo, hi) whose AABBs lie at most gap apart on all
    three axes, joined transitively; groups in order of their first member."""
    parent = list(range(len(items)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i in range(len(items)):
        for j in range(i + 1, len(items)):
            la, ha, lb, hb = items[i][1], items[i][2], items[j][1], items[j][2]
            if all(la[k] - gap <= hb[k] and lb[k] - gap <= ha[k] for k in range(3)):
                ri, rj = find(i), find(j)
                if ri != rj:
                    parent[max(ri, rj)] = min(ri, rj)
    groups = collections.OrderedDict()
    for i in range(len(items)):
        groups.setdefault(find(i), []).append(i)
    return list(groups.values())


def _column_bottoms(cells):
    """\\brief {(ix, iy): lowest iz} over the cells (ix, iy, iz)."""
    bottoms = {}
    for ix, iy, iz in cells:
        if iz < bottoms.get((ix, iy), iz + 1):
            bottoms[(ix, iy)] = iz
    return bottoms


# ISSUE 26-11-22-03 ta_katabatic ice-tunnel mouths filled by the hole rule
def _hole_closed(square, cell, raised, res_x, rocks):
    """\\brief Whether hole square `square` = (i, j, x, y, ground) gets no carve: one of its corner
    nodes (i, j), (i + 1, j), (i, j + 1), (i + 1, j + 1) is in `raised` (flat indices j * res_x +
    i of the nodes the sculpt merge raised), or some rock (lo, hi) of `rocks` has an x/y AABB
    overlapping the square (side `cell` about (x, y), touching counts) and its bottom lo z below
    ground + ROCK_REST_GAP_M.
    \\detail ground is the terrain at the square's centre in our frame. A rock reaching into a hole
    fills it, as the terrain sculpt does over a raised node, so the carve would open a hole
    nothing covers."""
    i, j, x, y, ground = square
    if any((j + dj) * res_x + i + di in raised for di in (0, 1) for dj in (0, 1)):
        return True
    half = cell / 2.0
    return any(lo[0] <= x + half and x - half <= hi[0] and lo[1] <= y + half and y - half <= hi[1]
               and lo[2] < ground + ROCK_REST_GAP_M for lo, hi in rocks)


def _rock_features(rocks, buildings, manifest_xyz):
    """\\brief [(look, blocks)] of the feature rocks, in their order: each rock's cover placed by
    its instance (ta_rocks.place_cover), then its support blocks.
    \\pre rocks: (mesh index, mesh, m, triangles, lo, hi) per feature rock in instance order;
    buildings: (triangles, lo, hi) per building instance; manifest_xyz maps a point in our frame
    (metres) to manifest [x, y, z] mm.
    \\detail look is "cliff" when ta_rocks.CLIFF_RE finds the mesh name, else "rock". One
    ta_rocks.asset_cover per mesh index, with s_max the largest instance_frame scale among the
    feature rocks of that mesh. Support: a building B and rock F form a pair when their x/y AABBs
    overlap with each grown by ROCK_FOOTPRINT_TOLERANCE_M, F's bottom lies below B's and F's top >=
    B's bottom - ROCK_REST_GAP_M; contact_columns of B's column bottoms (_column_bottoms of its
    surface_cells) and F's surface_cells; support_boxes of F's placed cover plus the support
    blocks F already got from earlier buildings; each support box becomes an untilted box (yaw_deg
    0, no pitch_deg or roll_deg, ground_relative false), appended to F's blocks in building
    order, so a feature's blocks are its cover first, then its support blocks. Building bottoms
    and support tops are whole-metre cell indices (the floor of surface_cells), so a support top
    can lie up to 1 m below the building's real lowest face. Blocks are dicts as place_cover
    writes."""
    s_max = {}
    for index, _mesh, m, _tris, _lo, _hi in rocks:
        s_max[index] = max(s_max.get(index, 0.0), max(ta_rocks.instance_frame(m)[0]))
    covers = {}
    rock_cells = {}
    building_bottoms = {}
    tol = ROCK_FOOTPRINT_TOLERANCE_M
    features = []
    for number, (index, mesh, m, tris, lo, hi) in enumerate(rocks):
        if index not in covers:
            covers[index] = ta_rocks.asset_cover(mesh["positions"], mesh["indices"],
                                                 s_max[index])
        boxes = ta_rocks.placed_boxes(covers[index], m)
        blocks = ta_rocks.place_cover(covers[index], m, manifest_xyz)
        for b_index, (b_tris, b_lo, b_hi) in enumerate(buildings):
            if not (all(lo[k] - 2.0 * tol <= b_hi[k] and b_lo[k] - 2.0 * tol <= hi[k]
                        for k in range(2))
                    and lo[2] < b_lo[2] and hi[2] >= b_lo[2] - ROCK_REST_GAP_M):
                continue
            if b_index not in building_bottoms:
                building_bottoms[b_index] = _column_bottoms(surface_cells(b_tris))
            if number not in rock_cells:
                rock_cells[number] = surface_cells(tris)
            contacts = ta_rocks.contact_columns(building_bottoms[b_index], rock_cells[number])
            for s_lo, s_hi in ta_rocks.support_boxes(boxes, contacts):
                centre = tuple((s_lo[k] + s_hi[k]) / 2.0 for k in range(3))
                half = tuple((s_hi[k] - s_lo[k]) / 2.0 for k in range(3))
                boxes.append((centre, ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)), half))
                blocks.append({
                    "kind": "box",
                    "center_mm": manifest_xyz(centre),
                    "half_mm": [_mm(h * 1000.0) for h in half],
                    "yaw_deg": 0.0,
                    "ground_relative": False,
                })
        look = "cliff" if ta_rocks.CLIFF_RE.search(mesh["name"]) else "rock"
        features.append((look, blocks))
    return features


def _oriented(box):
    """\\brief The manifest box dict `box` as a ta_rocks oriented box (centre, axes, half) in
    manifest metres: axes the columns of classic_placement.structure_rotation of its yaw_deg,
    pitch_deg and roll_deg (absent = 0)."""
    r = structure_rotation(*(box.get(key, 0.0) for key in ("yaw_deg", "pitch_deg", "roll_deg")))
    return (tuple(v / 1000.0 for v in box["center_mm"]),
            tuple(tuple(r[row][col] for row in range(3)) for col in range(3)),
            tuple(v / 1000.0 for v in box["half_mm"]))


def _surface_points(box):
    """\\brief Sample points (x, y, z), manifest metres, on the six faces of oriented box `box`
    (as _oriented returns): per face a (CARRY_SAMPLES + 1)^2 lattice, edges and corners
    included."""
    centre, axes, half = box
    n = CARRY_SAMPLES
    points = []
    for face in range(3):
        u, v = [a for a in range(3) if a != face]
        for sign in (-1.0, 1.0):
            for i in range(n + 1):
                for j in range(n + 1):
                    local = [0.0, 0.0, 0.0]
                    local[face] = sign * half[face]
                    local[u] = (2.0 * i / n - 1.0) * half[u]
                    local[v] = (2.0 * j / n - 1.0) * half[v]
                    points.append(tuple(centre[k] + sum(local[a] * axes[a][k] for a in range(3))
                                        for k in range(3)))
    return points


# ISSUE 26-12-15-06 TA rock features that rested on a rock or beside a building are dropped
def carried_features(entries, structures, terrain_mm):
    """\\brief The feature entries that touch the terrain or another solid, in order: a rock that
    touches nothing is dropped.
    \\pre entries: manifest feature dicts with box blocks; structures: manifest structure dicts;
    terrain_mm(x_mm, y_mm) the carved terrain height.
    \\detail The samples of an entry are the _surface_points of all its blocks. An entry is
    grounded when some sample (x, y, z) lies at most ROCK_REST_GAP_M (in metres) above the
    terrain at (x, y), or below it (a block sunk into a slope is grounded). Then, repeated until
    nothing changes, an entry is carried when some sample (x, y, z) lies on the vertical line
    through (x, y) inside, or at most ROCK_REST_GAP_M (in metres) above, the z-span
    (ta_rocks.column_span: z0 <= z <= z1 + ROCK_REST_GAP_M) of a box structure (any tilt) or of a
    block of a grounded or carried entry; a higher box on the same line never hides a lower one.
    Every other entry (a rock that rested only on a mesh this converter does not route) is
    dropped. Structures of other kinds never carry."""
    gap = ROCK_REST_GAP_M
    blocks = [[_oriented(b) for b in e["blocks"]] for e in entries]
    points = [[p for b in bl for p in _surface_points(b)] for bl in blocks]
    solids = [_oriented(s) for s in structures if s["kind"] == "box" and "half_mm" in s]
    kept = set(i for i, pts in enumerate(points)
               if any(z - terrain_mm(x * 1000.0, y * 1000.0) / 1000.0 <= gap for x, y, z in pts))

    def near(pts, boxes):
        lo = [min(p[k] for p in pts) - gap for k in range(3)]
        hi = [max(p[k] for p in pts) + gap for k in range(3)]
        return [b for b in boxes
                if all(lo[k] - sum(b[2]) <= b[0][k] <= hi[k] + sum(b[2]) for k in range(3))]

    def touches(pts, boxes):
        for box in near(pts, boxes):
            for x, y, z in pts:
                span = ta_rocks.column_span(box, x, y)
                if span is not None and span[0] <= z <= span[1] + gap:
                    return True
        return False

    changed = True
    while changed:
        changed = False
        for i, pts in enumerate(points):
            if i not in kept and touches(pts, solids + [b for j in kept for b in blocks[j]]):
                kept.add(i)
                changed = True
    return [e for i, e in enumerate(entries) if i in kept]


def seat_on_merged(structures, raised_mm, cell_mm, terrain_mm):
    """\\brief structures with every box left hanging over the merged sculpt reaching down to
    the terrain: a list of new dicts, in order (inputs are not modified).
    \\pre raised_mm: (x, y) manifest mm of the terrain nodes the sculpt merge raised; cell_mm the
    node spacing; terrain_mm(x_mm, y_mm) the carved terrain height.
    \\detail Only an untilted, untapered box (kind "box", no non-zero pitch_deg or roll_deg, no
    top_inset_mm) whose axis-aligned footprint rectangle (its yawed footprint's bounds), grown by
    cell_mm, holds a raised node is judged. Its footprint rectangle is sampled every cell_mm / 2
    (edges included); with t the least terrain height over the samples, a box whose bottom lies
    above t by more than 0 and at most ROCK_REST_GAP_M (in metres) gets its bottom lowered to t,
    its top kept (centre z and half z recomputed); a box whose bottom is already at or below t
    is left unchanged. The merge lowers the ground under what stood on the sculpt's voxel floor
    (its top on a 1 m lattice above the sculpt's surface); this seats it again. Other structures
    are returned unchanged."""
    gap_mm = ROCK_REST_GAP_M * 1000.0
    result = []
    for s in structures:
        if (s["kind"] != "box" or s.get("pitch_deg", 0.0) or s.get("roll_deg", 0.0)
                or "top_inset_mm" in s):
            result.append(s)
            continue
        yaw = math.radians(s.get("yaw_deg", 0.0))
        hx, hy, hz = s["half_mm"]
        ex = abs(hx * math.cos(yaw)) + abs(hy * math.sin(yaw))
        ey = abs(hx * math.sin(yaw)) + abs(hy * math.cos(yaw))
        x, y, z = s["center_mm"]
        if not any(abs(px - x) <= ex + cell_mm and abs(py - y) <= ey + cell_mm
                   for px, py in raised_mm):
            result.append(s)
            continue
        nx = max(1, math.ceil(2.0 * ex / (cell_mm / 2.0)))
        ny = max(1, math.ceil(2.0 * ey / (cell_mm / 2.0)))
        low = min(terrain_mm(x - ex + 2.0 * ex * a / nx, y - ey + 2.0 * ey * b / ny)
                  for a in range(nx + 1) for b in range(ny + 1))
        bottom, top = z - hz, z + hz
        if not 0.0 < bottom - low <= gap_mm:
            result.append(s)
            continue
        seated = dict(s)
        seated["center_mm"] = [x, y, _mm((top + low) / 2.0)]
        seated["half_mm"] = [hx, hy, _mm((top - low) / 2.0)]
        result.append(seated)
    return result


def _trough_thickness(fit, cells):
    """\\brief The shell thickness (m) of a trough arc, deep enough to reach the building voxels
    under it.
    \\detail Samples every TROUGH_SUPPORT_SAMPLE_M along the trough's centre line; under each,
    the highest voxel in the column from TROUGH_THICKNESS_M to TROUGH_MAX_THICKNESS_M below the
    ride floor (axis height - TROUGH_RADIUS_M, following the slope). The thickness is the median,
    over the samples that have such a voxel, of the distance from the ride floor down to its top,
    and at least TROUGH_THICKNESS_M; with no voxel under any sample it is TROUGH_THICKNESS_M. The
    median reaches the deck of an arched viaduct and leaves its arch openings open."""
    u = (math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"]))
    fx, fy, axis_z = fit["center"]
    length = fit["length"]
    steps = max(1, int(length // TROUGH_SUPPORT_SAMPLE_M))
    depths = []
    for n in range(steps + 1):
        a = -length / 2.0 + length * n / steps
        floor = axis_z - TROUGH_RADIUS_M + fit["slope"] * a
        ix, iy = math.floor(fx + a * u[0]), math.floor(fy + a * u[1])
        for iz in range(math.floor(floor - TROUGH_THICKNESS_M) - 1,
                        math.floor(floor - TROUGH_MAX_THICKNESS_M) - 1, -1):
            if (ix, iy, iz) in cells:
                depths.append(floor - (iz + 1))
                break
    if not depths:
        return TROUGH_THICKNESS_M
    return max(TROUGH_THICKNESS_M, statistics.median(depths))


def network_thickness(network, network_fits, cells):
    """\\brief The one shell thickness (m) of every arc and bend of a ride network.
    \\detail The median of _trough_thickness over network_fits (ta_ride.arc_fit of each network
    arc, in order), clamped to at most min over the bends of (bend_radius - TROUGH_RADIUS_M -
    BEND_THICKNESS_GAP_M), so a concave bend keeps bend_radius >= radius + thickness, and to at
    least TROUGH_THICKNESS_M. TROUGH_THICKNESS_M when the network has no arc. cells: the set of
    occupied 1 m voxels (ix, iy, iz), ints, in our frame (surface_cells of the building
    triangles), as _trough_thickness reads them.
    \\throws ValueError when a bend's radius is below TROUGH_RADIUS_M + TROUGH_THICKNESS_M +
    BEND_THICKNESS_GAP_M, so even the least thickness would break bend_radius >= radius +
    thickness."""
    if not network_fits:
        return TROUGH_THICKNESS_M
    thickness = statistics.median(_trough_thickness(fit, cells) for fit in network_fits)
    for bend in network.bends:
        thickness = min(thickness, bend.bend_radius - TROUGH_RADIUS_M - BEND_THICKNESS_GAP_M)
    thickness = max(TROUGH_THICKNESS_M, thickness)
    for bend in network.bends:
        if bend.bend_radius < TROUGH_RADIUS_M + thickness + BEND_THICKNESS_GAP_M:
            raise ValueError("bend radius {:.3f} m is too tight for the {:.0f} m trough".format(
                bend.bend_radius, TROUGH_RADIUS_M))
    return thickness


def _box_from_range(box, x0, x1, y0, y1, z0, z1):
    """\\brief A copy of box (manifest mm) spanning [x0, x1] x [y0, y1] x [z0, z1]."""
    out = dict(box)
    out["center_mm"] = [_mm((x0 + x1) / 2.0), _mm((y0 + y1) / 2.0), _mm((z0 + z1) / 2.0)]
    out["half_mm"] = [_mm((x1 - x0) / 2.0), _mm((y1 - y0) / 2.0), _mm((z1 - z0) / 2.0)]
    return out


def _split_ranges(lo, hi, splits):
    """\\brief The consecutive ranges (mm) of [lo, hi] cut at the split values, in increasing
    order; a split value is used only when it lies at least CONTACT_MM above the last edge kept
    and at least CONTACT_MM below hi, so no range is thinner than CONTACT_MM (lo and hi
    themselves always bound the ranges; a range thinner than that stays only when hi - lo
    is)."""
    edges = [lo]
    for value in sorted(splits):
        if edges[-1] + CONTACT_MM <= value <= hi - CONTACT_MM:
            edges.append(value)
    edges.append(hi)
    return list(zip(edges[:-1], edges[1:]))


# ISSUE 26-11-22-05 slivers on sloped troughs, oblique cylinders cut whole footprints
def _arc_band(boxes, fit, frame, closed):
    """\\brief The boxes (manifest mm), in order, with the space of an arc cut out of them.
    \\detail fit: a fit_cylinder dict (closed, radius r = fit radius, the band is the whole
    cylinder) or a fit_trough dict (not closed, radius R = TROUGH_RADIUS_M, the band is the
    trough's open segment: inside the ride circle and below the rim chord). frame = (cx, cy,
    z_off) maps our frame to manifest mm. The axis runs along u = (cos yaw, sin yaw) with half
    length L/2, rising by the fit's slope (0 for a cylinder); a = (p - center)·u,
    b = (p - center)·v.
    A u within ALIGN_EPS (a component, about 0.06 degrees) of the x or y axis is snapped to it.
    When u is parallel to x or y, a box's footprint is first split at the lines a = ±L/2 and
    b = ±w (w = r for a cylinder, chord / 2 for a trough; _split_ranges, so a line within
    CONTACT_MM of an edge or of another line is not used); otherwise the box is one piece. A piece
    whose footprint reaches |a| < L/2 and |b| < w gets the band [lo, hi] with bmin the least |b|
    of the piece (0 when it straddles the axis): lo = axis_low - sqrt(radius^2 - bmin^2) and
    hi = axis_high + sqrt(r^2 - bmin^2) for a cylinder or the rim height axis_high - sqrt(R^2 -
    (chord/2)^2) for a trough, with axis_low and axis_high the axis heights at the two ends of the
    piece's a range; a piece that meets the axis range or the width only within SPLIT_EPS_M (as
    the pieces beside a split line do) is untouched. The piece keeps its parts below lo and
    above hi (a box that passes through a
    cylinder comes back as two boxes, one wholly inside it as none); every other piece and every
    untouched box is returned unchanged, an untouched box as the same object."""
    cx, cy, z_off = frame
    u = (math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"]))
    if abs(u[1]) < ALIGN_EPS:
        u = (math.copysign(1.0, u[0]), 0.0)
    elif abs(u[0]) < ALIGN_EPS:
        u = (0.0, math.copysign(1.0, u[1]))
    v = (-u[1], u[0])
    fx, fy, fz = fit["center"]
    half_len = fit["length"] / 2.0
    slope = fit.get("slope", 0.0)
    if closed:
        radius = width = fit["radius"]
    else:
        radius = TROUGH_RADIUS_M
        width = fit["chord"] / 2.0
    aligned_x = u[1] == 0.0
    aligned_y = u[0] == 0.0

    def world_mm(along, across):
        return ((fx + along * u[0] + across * v[0] - cx) * 1000.0,
                (fy + along * u[1] + across * v[1] - cy) * 1000.0)

    xs_split, ys_split = [], []
    if aligned_x or aligned_y:
        for along in (-half_len, half_len):
            px, py = world_mm(along, 0.0)
            (xs_split if aligned_x else ys_split).append(px if aligned_x else py)
        for across in (-width, width):
            px, py = world_mm(0.0, across)
            (ys_split if aligned_x else xs_split).append(py if aligned_x else px)

    def band(x0, x1, y0, y1):
        corners = [(x / 1000.0 + cx - fx, y / 1000.0 + cy - fy) for x in (x0, x1) for y in (y0, y1)]
        a_vals = [p[0] * u[0] + p[1] * u[1] for p in corners]
        b_vals = [p[0] * v[0] + p[1] * v[1] for p in corners]
        a0, a1 = max(min(a_vals), -half_len), min(max(a_vals), half_len)
        b0, b1 = min(b_vals), max(b_vals)
        bmin = 0.0 if b0 <= 0.0 <= b1 else min(abs(b0), abs(b1))
        if a1 - a0 <= SPLIT_EPS_M or bmin >= width - SPLIT_EPS_M:
            return None
        axis_low = fz + min(slope * a0, slope * a1)
        axis_high = fz + max(slope * a0, slope * a1)
        lo = axis_low - math.sqrt(radius * radius - bmin * bmin)
        if closed:
            hi = axis_high + math.sqrt(radius * radius - bmin * bmin)
        else:
            hi = axis_high - math.sqrt(radius * radius - width * width)
        return (lo + z_off) * 1000.0, (hi + z_off) * 1000.0

    kept = []
    for box in boxes:
        (bx, by, bz), (hx, hy, hz) = box["center_mm"], box["half_mm"]
        bottom, top = bz - hz, bz + hz
        pieces = []
        changed = False
        for x0, x1 in _split_ranges(bx - hx, bx + hx, xs_split):
            for y0, y1 in _split_ranges(by - hy, by + hy, ys_split):
                limits = band(x0, x1, y0, y1)
                if limits is None or top <= limits[0] or bottom >= limits[1]:
                    pieces.append((x0, x1, y0, y1, bottom, top))
                    continue
                changed = True
                if limits[0] > bottom:
                    pieces.append((x0, x1, y0, y1, bottom, limits[0]))
                if limits[1] < top:
                    pieces.append((x0, x1, y0, y1, limits[1], top))
        if not changed:
            kept.append(box)
            continue
        kept.extend(_box_from_range(box, *piece) for piece in pieces)
    return kept


def bend_band(boxes, bend_fit, frame):
    """\\brief The boxes (manifest mm), in order, with the open trough space of a level
    quarter-turn bend cut out of them.
    \\detail bend_fit: dict "center" (x, y, axis z) our frame, "bend_radius" r, "yaw_deg" (phi = 0
    direction; the quarter runs counter-clockwise to yaw + 90) and "chord"; w = chord / 2.
    frame = (cx, cy, z_off) maps our frame to manifest mm. The quadrant square runs from
    C - g (u(yaw) + u(yaw + 90)) to C + (r + w + g) (u(yaw) + u(yaw + 90)), C the centre and
    g = TROUGH_CARVE_GROW_M (0.25 m): the margin behind the bend's end planes overlaps the joined
    arcs' bands, so no sliver between an arc's end and the bend stays uncut. A box whose
    footprint overlaps the square is split at the square's edges and on lines every BEND_SPLIT_M
    (4 m) from the square's low corner (its least x and y), through _split_ranges. Each piece
    inside the square (within CONTACT_MM, the split rule's tolerance, so a box edge less than
    CONTACT_MM outside the square still counts as inside) whose footprint distance range
    [dmin, dmax] from C overlaps [r - w, r + w] by more than SPLIT_EPS_M loses its
    part between lo = axis - sqrt(R^2 - bmin^2) and the rim height axis - sqrt(R^2 - w^2)
    (R = TROUGH_RADIUS_M), with bmin = the least |d - r| over the footprint (0 when it straddles
    radius r); a piece below or above that range is kept whole. A box no piece of which is cut is
    returned unchanged as the same object; otherwise all its pieces are returned, the cut ones as
    their parts below lo and above the rim. A yaw within ALIGN_EPS (a sine of about 0.06 degrees)
    of a multiple of 90 is snapped to it, as _arc_band snaps an axis.
    \\throws ValueError when yaw_deg is farther than that from a multiple of 90 degrees."""
    cx, cy, z_off = frame
    yaw = bend_fit["yaw_deg"]
    if abs(math.sin(math.radians(2.0 * yaw))) > 2.0 * ALIGN_EPS:
        raise ValueError("bend yaw {} is not a multiple of 90 degrees".format(yaw))
    q = int(round(yaw / 90.0)) % 4
    fx, fy, axis = bend_fit["center"]
    r = bend_fit["bend_radius"]
    w = bend_fit["chord"] / 2.0
    side = r + w + TROUGH_CARVE_GROW_M
    sx, sy = [(1, 1), (-1, 1), (-1, -1), (1, -1)][q]
    g = TROUGH_CARVE_GROW_M
    x_lo, x_hi = sorted(((fx - sx * g - cx) * 1000.0, (fx + sx * side - cx) * 1000.0))
    y_lo, y_hi = sorted(((fy - sy * g - cy) * 1000.0, (fy + sy * side - cy) * 1000.0))
    step_mm = BEND_SPLIT_M * 1000.0
    rim = (axis - math.sqrt(TROUGH_RADIUS_M ** 2 - w * w) + z_off) * 1000.0

    def splits(lo, hi):
        values = [lo, hi]
        k = 1
        while lo + k * step_mm < hi:
            values.append(lo + k * step_mm)
            k += 1
        return values

    xs_split, ys_split = splits(x_lo, x_hi), splits(y_lo, y_hi)

    def band(x0, x1, y0, y1):
        if x0 < x_lo - CONTACT_MM or x1 > x_hi + CONTACT_MM:
            return None
        if y0 < y_lo - CONTACT_MM or y1 > y_hi + CONTACT_MM:
            return None
        px = [x / 1000.0 + cx - fx for x in (x0, x1)]
        py = [y / 1000.0 + cy - fy for y in (y0, y1)]
        nx = 0.0 if px[0] <= 0.0 <= px[1] else min(px, key=abs)
        ny = 0.0 if py[0] <= 0.0 <= py[1] else min(py, key=abs)
        dmin = math.hypot(nx, ny)
        dmax = math.hypot(max(abs(v) for v in px), max(abs(v) for v in py))
        if min(dmax, r + w) - max(dmin, r - w) <= SPLIT_EPS_M:
            return None
        bmin = 0.0 if dmin <= r <= dmax else min(abs(dmin - r), abs(dmax - r))
        lo = (axis - math.sqrt(TROUGH_RADIUS_M ** 2 - bmin * bmin) + z_off) * 1000.0
        return lo, rim

    kept = []
    for box in boxes:
        (bx, by, bz), (hx, hy, hz) = box["center_mm"], box["half_mm"]
        if bx + hx <= x_lo or bx - hx >= x_hi or by + hy <= y_lo or by - hy >= y_hi:
            kept.append(box)
            continue
        bottom, top = bz - hz, bz + hz
        pieces = []
        changed = False
        for x0, x1 in _split_ranges(bx - hx, bx + hx, xs_split):
            for y0, y1 in _split_ranges(by - hy, by + hy, ys_split):
                limits = band(x0, x1, y0, y1)
                if limits is None or top <= limits[0] or bottom >= limits[1]:
                    pieces.append((x0, x1, y0, y1, bottom, top))
                    continue
                changed = True
                if limits[0] > bottom:
                    pieces.append((x0, x1, y0, y1, bottom, limits[0]))
                if limits[1] < top:
                    pieces.append((x0, x1, y0, y1, limits[1], top))
        if not changed:
            kept.append(box)
            continue
        kept.extend(_box_from_range(box, *piece) for piece in pieces)
    return kept


def _bend_fit(bend, delta, chord):
    """\\brief The bend_band dict of ride network bend `bend`: centre (x, y, floor + delta),
    bend_radius, yaw_deg and chord."""
    return {"center": (bend.centre[0], bend.centre[1], bend.floor + delta),
            "bend_radius": bend.bend_radius, "yaw_deg": bend.yaw_deg, "chord": chord}


def meets_band(lo, hi, frame, cylinder_fits, network_fits, bends, delta, chord):
    """\\brief Whether a ride or cylinder band reaches into the AABB (lo, hi) (metres, our frame)
    grown by GROUP_BAND_MARGIN_M on every side.
    \\pre frame = (cx, cy, z_off) maps our frame to manifest mm: (x, y, z) m goes to
    ((x - cx) * 1000, (y - cy) * 1000, (z + z_off) * 1000) mm. cylinder_fits:
    mesh_solid.fit_cylinder dicts, center (x, y, z) in our frame in metres, yaw_rad the axis
    direction (axis along x at 0), length and radius in metres. network_fits: ta_ride.arc_fit
    dicts. bends: ta_ride network bends (centre, floor, bend_radius, yaw_deg); delta and chord
    the network's.
    \\detail The grown AABB as one axis-aligned manifest box dict (in frame's mm) goes through _arc_band(·, fit, frame, True) for each cylinder fit,
    _arc_band(·, fit, frame, False) for each network fit and bend_band for each bend (the dict
    _convert builds from bend, delta and chord), in that order. True iff the result is not
    exactly the one input box. With no fits and no bends: False. Pure."""
    cx, cy, z_off = frame
    g = GROUP_BAND_MARGIN_M
    box = {"kind": "box",
           "center_mm": [((lo[0] + hi[0]) / 2.0 - cx) * 1000.0,
                         ((lo[1] + hi[1]) / 2.0 - cy) * 1000.0,
                         ((lo[2] + hi[2]) / 2.0 + z_off) * 1000.0],
           "half_mm": [((hi[k] - lo[k]) / 2.0 + g) * 1000.0 for k in range(3)],
           "ground_relative": False}
    boxes = [box]
    for fit in cylinder_fits:
        boxes = _arc_band(boxes, fit, frame, True)
    for fit in network_fits:
        boxes = _arc_band(boxes, fit, frame, False)
    for bend in bends:
        boxes = bend_band(boxes, _bend_fit(bend, delta, chord), frame)
    return not (len(boxes) == 1 and boxes[0] == box)


def _trough_carves(fit, frame, z_max_mm):
    """\\brief Void z_span regions (manifest mm) over a trough's open segment that keep the
    terrain inside the trough below its ride surface.
    \\detail The trough (a fit_trough dict, our frame; frame = (cx, cy, z_off)) is cut along its
    axis into n = ceil(length / TROUGH_CARVE_SEGMENT_M) equal segments. Each segment gives one
    region {"shape": "polygon", "points_mm": the rectangle a in [a0 - g, a1 + g], b in
    [-chord/2 - g, chord/2 + g] (g = TROUGH_CARVE_GROW_M, so the rims and the trough ends lie
    inside, not on the edge) counter-clockwise (u, v as in fit_cylinder, snapped to x or y
    within ALIGN_EPS as
    _arc_band does), "sign": "void", "extent": "z_span", "base_layer": 0, "z_min_mm": the lower
    of the ride floor heights (axis - TROUGH_RADIUS_M, following the slope) at a0 and a1, minus
    TROUGH_CARVE_MARGIN_M, "z_max_mm": z_max_mm}, in increasing a. The ride surface lies at or
    above the ride floor everywhere across the chord, so terrain lowered to z_min_mm stays under
    it."""
    cx, cy, z_off = frame
    u = (math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"]))
    if abs(u[1]) < ALIGN_EPS:
        u = (math.copysign(1.0, u[0]), 0.0)
    elif abs(u[0]) < ALIGN_EPS:
        u = (0.0, math.copysign(1.0, u[1]))
    v = (-u[1], u[0])
    fx, fy, fz = fit["center"]
    length = fit["length"]
    w = fit["chord"] / 2.0
    n = max(1, int(math.ceil(length / TROUGH_CARVE_SEGMENT_M)))
    regions = []
    for k in range(n):
        a0 = -length / 2.0 + length * k / n
        a1 = -length / 2.0 + length * (k + 1) / n
        floor = fz - TROUGH_RADIUS_M + min(fit["slope"] * a0, fit["slope"] * a1)
        g = TROUGH_CARVE_GROW_M
        corners = [(a0 - g, -w - g), (a1 + g, -w - g), (a1 + g, w + g), (a0 - g, w + g)]
        regions.append({
            "shape": "polygon",
            "points_mm": [[_mm((fx + a * u[0] + b * v[0] - cx) * 1000.0),
                           _mm((fy + a * u[1] + b * v[1] - cy) * 1000.0)] for a, b in corners],
            "sign": "void",
            "extent": "z_span",
            "base_layer": 0,
            "z_min_mm": _mm((floor - TROUGH_CARVE_MARGIN_M + z_off) * 1000.0),
            "z_max_mm": z_max_mm,
        })
    return regions


def _inside_polygon(points, x, y):
    """\\brief True when (x, y) lies inside or on the convex counter-clockwise polygon."""
    count = len(points)
    for i in range(count):
        (x0, y0), (x1, y1) = points[i], points[(i + 1) % count]
        if (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0) < -1e-6:
            return False
    return True


def _footprint_max_terrain_mm(box, height_mm, step_mm):
    """\\brief The highest height_mm over the box's footprint, sampled on a lattice of at most
    step_mm plus the footprint's edges and corners."""
    (bx, by, _bz), (hx, hy, _hz) = box["center_mm"], box["half_mm"]
    nx = max(1, int(math.ceil(2.0 * hx / step_mm)))
    ny = max(1, int(math.ceil(2.0 * hy / step_mm)))
    return max(height_mm(bx - hx + 2.0 * hx * i / nx, by - hy + 2.0 * hy * j / ny)
               for i in range(nx + 1) for j in range(ny + 1))


def _box_groups(boxes):
    """\\brief Index groups of the boxes (manifest mm, axis-aligned) that touch: two boxes join
    when their extents overlap or meet within CONTACT_MM on all three axes, transitively; groups
    in order of their first member."""
    lo = [[b["center_mm"][k] - b["half_mm"][k] for k in range(3)] for b in boxes]
    hi = [[b["center_mm"][k] + b["half_mm"][k] for k in range(3)] for b in boxes]
    parent = list(range(len(boxes)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    bucket_mm = 16000.0
    buckets = collections.defaultdict(list)
    for i in range(len(boxes)):
        for gx in range(int(math.floor((lo[i][0] - CONTACT_MM) / bucket_mm)),
                        int(math.floor((hi[i][0] + CONTACT_MM) / bucket_mm)) + 1):
            for gy in range(int(math.floor((lo[i][1] - CONTACT_MM) / bucket_mm)),
                            int(math.floor((hi[i][1] + CONTACT_MM) / bucket_mm)) + 1):
                buckets[(gx, gy)].append(i)
    for members in buckets.values():
        for n, i in enumerate(members):
            for j in members[n + 1:]:
                if all(lo[i][k] - CONTACT_MM <= hi[j][k] and lo[j][k] - CONTACT_MM <= hi[i][k]
                       for k in range(3)):
                    ri, rj = find(i), find(j)
                    if ri != rj:
                        parent[max(ri, rj)] = min(ri, rj)
    groups = collections.OrderedDict()
    for i in range(len(boxes)):
        groups.setdefault(find(i), []).append(i)
    return list(groups.values())


def drop_low_patches(boxes, height_mm, step_mm):
    """\\brief The boxes (manifest mm) without the low patches, in order: a connected group
    (_box_groups) every box of which has its top less than LOW_PATCH_MM (1.5 m) above the highest
    height_mm under its footprint (_footprint_max_terrain_mm at step_mm) is dropped whole. Such a
    group touches no box that rises clear of the ground, so nothing rests on it; groups with any
    taller box, which include every base floor something stands on, are kept whole. Pure; the
    kept boxes are the input objects."""
    dropped = set()
    for members in _box_groups(boxes):
        if all(boxes[i]["center_mm"][2] + boxes[i]["half_mm"][2]
               < _footprint_max_terrain_mm(boxes[i], height_mm, step_mm) + LOW_PATCH_MM
               for i in members):
            dropped.update(members)
    return [box for i, box in enumerate(boxes) if i not in dropped]


def _mm(value):
    """\\brief value rounded to MM_DECIMALS."""
    return round(value, MM_DECIMALS)


def _read_bundle(ta_data, level):
    """\\brief (bundle dict, heights tuple) of `level` in ta_data.
    \\throws ValueError, OSError on a missing or malformed file."""
    with open(os.path.join(ta_data, level + ".ta.json")) as handle:
        bundle = json.load(handle)
    if not isinstance(bundle, dict):
        raise ValueError("{}.ta.json is not a bundle object".format(level))
    terrain = bundle["terrain"]
    with open(os.path.join(ta_data, terrain["heights"]), "rb") as handle:
        raw = handle.read()
    count = terrain["res_x"] * terrain["res_z"]
    if len(raw) != 4 * count:
        raise ValueError("{} holds {} bytes, expected {}".format(terrain["heights"], len(raw),
                                                                 4 * count))
    return bundle, struct.unpack("<{}f".format(count), raw)


def near_flag(cell, stands_m):
    """\\brief Whether 1 m cell (ix, iy, iz) belongs to a flag's open region: its centre
    (ix + 0.5, iy + 0.5, iz + 0.5) lies within NEAR_FLAG_R_M horizontally of some stand (x, y, z)
    of stands_m and z - NEAR_FLAG_BELOW_M <= centre z <= z + NEAR_FLAG_ABOVE_M (all bounds
    inclusive). False for an empty stands_m.
    \\pre cell: three ints; stands_m: iterable of (x, y, z) floats, metres, ours frame."""
    px, py, pz = cell[0] + 0.5, cell[1] + 0.5, cell[2] + 0.5
    return any(math.hypot(px - x, py - y) <= NEAR_FLAG_R_M
               and z - NEAR_FLAG_BELOW_M <= pz <= z + NEAR_FLAG_ABOVE_M
               for x, y, z in stands_m)


def building_boxes(cells, bounds, stands_m):
    """\\brief The building boxes ((x0, y0, z0), (x1, y1, z1)), metres: today's shell of the cells
    outside every flag's open region followed by an open shell of the cells inside it.
    \\pre as mesh_solid.tiled_shell_boxes for cells and bounds; stands_m as near_flag.
    \\detail far = tiled_shell_boxes({c in cells: not near_flag(c)}, bounds) with its defaults
    (6 m opening, 2 m merge); near = tiled_shell_boxes({c in cells: near_flag(c)}, bounds,
    opening_m=NEAR_OPENING_M, cell_m=NEAR_MERGE_CELL_M); returns far + near in that order. So
    every cell lies in some box; a room near a flag stays empty unless it is fully enclosed
    (6-connected air never reaching the grid's outside); a room away from the flags with all
    openings under 6 m is filled. Near and far boxes may overlap by up to one 2 m cell at the
    region's edge. With no near cells the result equals tiled_shell_boxes(cells, bounds). Pure."""
    stands = list(stands_m)
    near = {c for c in cells if near_flag(c, stands)}
    far = {c for c in cells if c not in near}
    result = list(tiled_shell_boxes(far, bounds))
    if near:
        result.extend(tiled_shell_boxes(near, bounds, opening_m=NEAR_OPENING_M,
                                        cell_m=NEAR_MERGE_CELL_M))
    return result


def _image_xy(x, y, mode, centre):
    """\\brief The image of point (x, y) under mode ("point", "mirror_x", "mirror_y") about
    centre (ox, oy)."""
    ox, oy = centre
    if mode == "point":
        return 2.0 * ox - x, 2.0 * oy - y
    if mode == "mirror_x":
        return 2.0 * ox - x, y
    return x, 2.0 * oy - y


def symmetry_mode(instances, stands_m):
    """\\brief (mode, fractions): the reflection under which the building instances near the two
    flags pair up, or None, and the pairing fraction of every candidate.
    \\pre instances: iterable of (mesh_index, mesh_name, lo, hi) with lo, hi the instance's AABB
    corners (x, y, z), metres, ours frame; stands_m: exactly two (x, y, z), team 1 first, at
    distinct (x, y).
    \\detail O = the stands' (x, y) midpoint, f = unit vector from stand 1 to stand 2 in x/y.
    Candidates in order: "point" always; "mirror_x" when |f.y| < sin(MIRROR_AXIS_MAX_DEG);
    "mirror_y" when |f.x| < sin(MIRROR_AXIS_MAX_DEG). An instance whose name ends in "_bsp"
    (any case) is ignored. c = the AABB centre; the near set holds instances whose c lies within
    SYMMETRY_RADIUS_M horizontally of either stand. For a candidate, an instance of the near set
    is paired when some instance (near or not) with the same mesh_index has its c within
    SYMMETRY_TOLERANCE_M horizontally of image_xy(c) and |dz| <= SYMMETRY_TOLERANCE_M; the
    fraction is paired / near count, 0.0 for an empty near set. mode is the candidate with the
    largest fraction (ties to the earlier candidate) when that fraction >= SYMMETRY_MIN_FRACTION,
    else None. fractions maps each candidate name to its fraction."""
    (x1, y1, _z1), (x2, y2, _z2) = stands_m
    centre = ((x1 + x2) / 2.0, (y1 + y2) / 2.0)
    length = math.hypot(x2 - x1, y2 - y1)
    fx, fy = (x2 - x1) / length, (y2 - y1) / length
    limit = math.sin(math.radians(MIRROR_AXIS_MAX_DEG))
    candidates = ["point"]
    if abs(fy) < limit:
        candidates.append("mirror_x")
    if abs(fx) < limit:
        candidates.append("mirror_y")
    centres = [(index, tuple((lo[k] + hi[k]) / 2.0 for k in range(3)))
               for index, name, lo, hi in instances if not name.lower().endswith("_bsp")]
    near = [(index, c) for index, c in centres
            if any(math.hypot(c[0] - sx, c[1] - sy) <= SYMMETRY_RADIUS_M
                   for sx, sy, _sz in stands_m)]
    fractions = {}
    for mode in candidates:
        paired = 0
        for index, c in near:
            ix, iy = _image_xy(c[0], c[1], mode, centre)
            if any(other == index and math.hypot(d[0] - ix, d[1] - iy) <= SYMMETRY_TOLERANCE_M
                   and abs(d[2] - c[2]) <= SYMMETRY_TOLERANCE_M for other, d in centres):
                paired += 1
        fractions[mode] = paired / len(near) if near else 0.0
    best = max(candidates, key=lambda m: (fractions[m], -candidates.index(m)))
    return (best if fractions[best] >= SYMMETRY_MIN_FRACTION else None), fractions


def image_box(lo, hi, mode, centre):
    """\\brief The image of axis-aligned box (lo, hi) under mode about centre = (ox, oy): "point"
    maps (x, y) to (2ox - x, 2oy - y), "mirror_x" maps x to 2ox - x, "mirror_y" maps y to
    2oy - y; z is unchanged. Returns (lo', hi') with lo' < hi' per axis (corners re-sorted).
    \\pre mode one of the three names; lo < hi per axis. A violation is undefined."""
    ax, ay = _image_xy(lo[0], lo[1], mode, centre)
    bx, by = _image_xy(hi[0], hi[1], mode, centre)
    return ((min(ax, bx), min(ay, by), lo[2]), (max(ax, bx), max(ay, by), hi[2]))


def copy_base(boxes, stands_m, mode):
    """\\brief boxes with team 2's base square replaced by the image of team 1's.
    \\pre boxes: list of ((x0, y0, z0), (x1, y1, z1)), metres, ours frame, lo < hi; stands_m and
    mode as symmetry_mode returns them (mode not None).
    \\throws ValueError when the two base squares overlap with positive area.
    \\detail S1 = the square of half side BASE_SQUARE_HALF_M about stand 1's (x, y); S2 =
    image_box(S1) about the stands' midpoint. Output: first, for each input box in order, the
    parts of it outside S2 in x/y (z unchanged): the slab with x < S2.x0, the slab with x >
    S2.x1, then over the overlapping x range the slab with y < S2.y0 and the slab with y > S2.y1,
    each only when non-empty; a box not meeting S2 with positive area is returned unchanged.
    Then, for each input box in order that meets S1 with positive area, image_box of its
    intersection with S1 (z unchanged). So after the call no box meets S2's interior except the
    images, and S2's content is exactly S1's mirrored. Pure."""
    (x1, y1, _z1), (x2, y2, _z2) = stands_m
    centre = ((x1 + x2) / 2.0, (y1 + y2) / 2.0)
    h = BASE_SQUARE_HALF_M
    s1 = ((x1 - h, y1 - h, 0.0), (x1 + h, y1 + h, 1.0))
    s2 = image_box(s1[0], s1[1], mode, centre)

    def meets(lo, hi, square):
        return (lo[0] < square[1][0] and hi[0] > square[0][0]
                and lo[1] < square[1][1] and hi[1] > square[0][1])

    if meets(s1[0], s1[1], s2):
        raise ValueError("base squares about the flags overlap")
    (sx0, sy0, _a), (sx1, sy1, _b) = s2
    result = []
    for lo, hi in boxes:
        if not meets(lo, hi, s2):
            result.append((lo, hi))
            continue
        if lo[0] < sx0:
            result.append((lo, (sx0, hi[1], hi[2])))
        if hi[0] > sx1:
            result.append(((sx1, lo[1], lo[2]), hi))
        mx0, mx1 = max(lo[0], sx0), min(hi[0], sx1)
        if lo[1] < sy0:
            result.append(((mx0, lo[1], lo[2]), (mx1, sy0, hi[2])))
        if hi[1] > sy1:
            result.append(((mx0, sy1, lo[2]), (mx1, hi[1], hi[2])))
    for lo, hi in boxes:
        if meets(lo, hi, s1):
            clo = (max(lo[0], s1[0][0]), max(lo[1], s1[0][1]), lo[2])
            chi = (min(hi[0], s1[1][0]), min(hi[1], s1[1][1]), hi[2])
            result.append(image_box(clo, chi, mode, centre))
    return result


def copy_base_pieces(pieces, stands_m, mode):
    """\\brief (out, twins): pieces with team 2's base square replaced by the image of team
    1's, by piece centre, and the index pairs of each original and its image in out.
    \\pre pieces: interior_fit.FitPiece, metres, ours frame; stands_m, mode as symmetry_mode
    returns them (mode not None).
    \\throws ValueError when the two base squares overlap with positive area (copy_base's rule).
    \\detail S1 = [x1 - BASE_SQUARE_HALF_M, x1 + BASE_SQUARE_HALF_M) x [y1 - ..., y1 + ...)
    about stand 1; S2 = its image (image_box) about the stands' (x, y) midpoint. out: the
    pieces whose centre (x, y) is not in S2 (half-open like S1), in order (m of them), then
    mesh_fit.image_piece(p, mode, midpoint) for each of those whose centre is in S1, in order.
    twins: for the k-th S1 piece, at index i in out, the pair (i, m + k), in increasing i; []
    when no piece is centred in S1. A piece straddling a square's edge goes by its centre
    alone. Pure."""
    (x1, y1, _z1), (x2, y2, _z2) = stands_m
    centre = ((x1 + x2) / 2.0, (y1 + y2) / 2.0)
    h = BASE_SQUARE_HALF_M
    s1 = ((x1 - h, y1 - h, 0.0), (x1 + h, y1 + h, 1.0))
    s2 = image_box(s1[0], s1[1], mode, centre)
    if (s1[0][0] < s2[1][0] and s1[1][0] > s2[0][0]
            and s1[0][1] < s2[1][1] and s1[1][1] > s2[0][1]):
        raise ValueError("base squares about the flags overlap")

    def inside(p, square):
        return square[0][0] <= p[0] < square[1][0] and square[0][1] <= p[1] < square[1][1]

    kept = [p for p in pieces if not inside(p.centre, s2)]
    originals = [i for i, p in enumerate(kept) if inside(p.centre, s1)]
    images = [mesh_fit.image_piece(kept[i], mode, centre) for i in originals]
    twins = [(i, len(kept) + k) for k, i in enumerate(originals)]
    return kept + images, twins


def drop_buried_twins(structures, twins, height_mm):
    """\\brief The structures classic_placement.drop_buried keeps, plus each structure whose
    twin it keeps, in order.
    \\pre twins: pairs (i, j) of distinct indices into structures, each index in at most one
    pair; structures and height_mm as drop_buried takes them.
    \\detail Structure s is kept iff drop_buried keeps s, or s is in a pair whose other member
    drop_buried keeps. So a pair goes only when both are buried; a structure in no pair follows
    drop_buried. With twins empty, the result equals drop_buried(structures, height_mm). Pure;
    the kept structures are the input objects."""
    unburied = {id(s) for s in drop_buried(structures, height_mm)}
    keep = [id(s) in unburied for s in structures]
    for i, j in twins:
        keep[i] = keep[j] = keep[i] or keep[j]
    return [s for s, k in zip(structures, keep) if k]


def _rounded(structure):
    """\\brief structure with every float value, and every float in a list value, rounded by
    _mm."""
    result = {}
    for key, value in structure.items():
        if isinstance(value, float):
            value = _mm(value)
        elif isinstance(value, list):
            value = [_mm(v) if isinstance(v, float) else v for v in value]
        result[key] = value
    return result


# ISSUE 26-11-23-07 Decide: Drydock's central hull stays a stepped voxel shell
# ISSUE 26-12-15-25 TA classic conversions without --style-from get the default olive terrain and sun
def _convert(args):
    """\\brief Runs every conversion rule for parsed CLI `args`; returns the summary line.
    \\throws ValueError (and KeyError, OSError, TypeError, IndexError on a malformed bundle) on any
    input or validation error."""
    layer_style, skybox_style = _style(args.style_from)
    bundle, heights = _read_bundle(args.ta_data, args.level)
    terrain = bundle["terrain"]
    res_x, res_z = terrain["res_x"], terrain["res_z"]
    cell = terrain["cell_x"]
    if cell != terrain["cell_z"]:
        raise ValueError("terrain cell_x {} differs from cell_z {}".format(cell, terrain["cell_z"]))
    ox, oz = terrain["origin_x"], terrain["origin_z"]
    cx = ox + (res_x - 1) * cell / 2.0
    cy = -(oz + (res_z - 1) * cell / 2.0)
    z_off = -math.floor(min(heights))

    def manifest_xyz(p):
        return [_mm((p[0] - cx) * 1000.0), _mm((p[1] - cy) * 1000.0),
                _mm((p[2] + z_off) * 1000.0)]

    def height_grid(values):
        return [[int(round((h + z_off) * HEIGHT_UNITS_PER_METER))
                 for h in values[j * res_x:(j + 1) * res_x]]
                for j in range(res_z - 1, -1, -1)]

    meshes = bundle["meshes"]
    placed = []
    walls = []
    for inst in bundle["instances"]:
        mesh = meshes[inst["mesh"]]
        triangles = _world_triangles(mesh, inst["m"])
        if not triangles:
            continue
        lo, hi = _aabb(triangles)
        placed.append((inst, mesh, triangles, lo, hi))
        if WALL_RE.search(mesh["name"]):
            walls.append(((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0))
    if len(walls) != 4:
        # ISSUE 26-12-15-28 TA levels without creativity walls do not convert
        raise ValueError("{} creativity walls, expected exactly 4".format(len(walls)))
    bounds = (min(w[0] for w in walls), max(w[0] for w in walls),
              min(w[1] for w in walls), max(w[1] for w in walls))
    classes = []
    sculpt_triangles = []
    for _inst, mesh, triangles, lo, hi in placed:
        centre_xy = ((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0)
        extent = max(hi[k] - lo[k] for k in range(3))
        kind = instance_class(mesh["name"], mesh["hidden"], mesh["force_field"], centre_xy,
                              extent, bounds)
        is_rock = (kind == "skip" and ROCK_RE.search(mesh["name"])
                   and not FOLIAGE_RE.search(mesh["name"])
                   and instance_class("", mesh["hidden"], mesh["force_field"], centre_xy, extent,
                                      bounds) == "building")
        classes.append((kind, is_rock))
        if kind == "building" and BSP_RE.search(mesh["name"]):
            sculpt_triangles.extend(triangles)
    merged, raised = ta_rocks.sculpt_merge(heights, res_x, res_z, (ox, oz), cell, bounds,
                                           sculpt_triangles)
    unmerged_grid = height_grid(heights)
    grid = unmerged_grid if merged is None else height_grid(merged)
    top_unit = max(max(row) for row in grid)
    if top_unit > MAX_HEIGHT_UNIT:
        raise ValueError("height unit {} exceeds {}".format(top_unit, MAX_HEIGHT_UNIT))

    def terrain_mm(x_mm, y_mm):
        return 1000.0 * terrain_height_m(grid, (cx, cy), cell, x_mm / 1000.0 + cx,
                                         y_mm / 1000.0 + cy)

    building_triangles = []
    fit_groups = []
    voxel_triangles = []
    building_instances = 0
    hulls = []
    pipes = []
    ramps = []
    sections = []
    rocks = []
    feature_rocks = []
    supports = []
    instances = []
    for (inst, mesh, triangles, lo, hi), (kind, is_rock) in zip(placed, classes):
        if is_rock:
            rocks.append((lo, hi))
            ground = max(terrain_height_m(unmerged_grid, (cx, cy), cell, x, y)
                         for x in (lo[0], (lo[0] + hi[0]) / 2.0, hi[0])
                         for y in (lo[1], (lo[1] + hi[1]) / 2.0, hi[1])) - z_off
            if hi[2] - ground >= ROCK_FEATURE_MIN_RISE_M:
                feature_rocks.append((inst["mesh"], mesh, inst["m"], triangles, lo, hi))
        if kind == "building" and merged is not None and BSP_RE.search(mesh["name"]):
            continue
        if kind == "building":
            building_triangles.extend(triangles)
            if BSP_RE.search(mesh["name"]):
                voxel_triangles.extend(triangles)
            else:
                fit_groups.append(triangles)
            building_instances += 1
            instances.append((inst["mesh"], mesh["name"], lo, hi))
            supports.append((triangles, lo, hi))
        elif kind == "hull":
            hulls.append((triangles, lo, hi))
        elif kind == "half_pipe":
            pipes.append(triangles)
        elif kind == "ride_ramp":
            ramps.append(triangles)
        elif kind == "ride_section":
            sections.append(_ride_section(inst["m"], triangles))

    arcs = []
    cylinders = 0
    cylinder_fits = []
    for group in _clusters(hulls, HULL_GAP_M):
        triangles = [t for i in group for t in hulls[i][0]]
        fit = fit_cylinder(triangles)
        if fit["length"] < HULL_MIN_LENGTH_M:
            building_triangles.extend(triangles)
            fit_groups.append(triangles)
            building_instances += len(group)
            continue
        cylinders += 1
        cylinder_fits.append(fit)
        arcs.append({
            "kind": "arc",
            "center_mm": manifest_xyz(fit["center"]),
            "yaw_deg": _mm(math.degrees(fit["yaw_rad"]) - 90.0),
            "length_mm": _mm(fit["length"] * 1000.0),
            "radius_mm": _mm(fit["radius"] * 1000.0),
            "sweep_deg": 360.0,
            "concave": False,
            "thickness_mm": _mm((fit["radius"] - CYLINDER_CORE_M) * 1000.0),
            "ground_relative": False,
        })
    pipe_fits = []
    for triangles in pipes:
        fit = fit_trough(triangles, TROUGH_RADIUS_M)
        pipe_fits.append((triangles, fit))
        cut_z = fit["cut_z"]
        below = [t for t in triangles if all(p[2] < cut_z(p[0], p[1]) for p in t)]
        if below:
            building_triangles.extend(below)
            fit_groups.append(below)
            building_instances += 1
    pairs, _dropped = section_pairs(sections)
    network = ride_network(pairs, pipe_fits)
    for _yaw, _origin, triangles in pairs:
        below = [t for t in triangles if all(p[2] < network.cut_z(p[0], p[1]) for p in t)]
        if below:
            building_triangles.extend(below)
            fit_groups.append(below)
            building_instances += 1
    ramp_fits = []
    for triangles in ramps:
        fit = fit_trough(triangles, TROUGH_RADIUS_M)
        sweep = _mm(fit["sweep_deg"])
        ramp_fits.append(({
            "kind": "arc",
            "center_mm": manifest_xyz(fit["center"]),
            "yaw_deg": _mm(math.degrees(fit["yaw_rad"]) - 90.0),
            "length_mm": _mm(fit["length"] * 1000.0),
            "radius_mm": TROUGH_RADIUS_M * 1000.0,
            "sweep_deg": sweep,
            "sweep_start_deg": -sweep / 2.0,
            "concave": True,
            "thickness_mm": TROUGH_THICKNESS_M * 1000.0,
            "slope": round(fit["slope"], 6),
            "ground_relative": False,
        }, fit))

    hole_squares = []
    for k in terrain["holes"]:
        i, j = k % res_x, k // res_x
        hx, hy = ox + (i + 0.5) * cell, -(oz + (j + 0.5) * cell)
        ground = terrain_mm((hx - cx) * 1000.0, (hy - cy) * 1000.0) / 1000.0 - z_off
        if not _hole_closed((i, j, hx, hy, ground), cell, raised, res_x, rocks):
            hole_squares.append((hx, hy, ground))
    features = _rock_features(feature_rocks, supports, manifest_xyz)

    cells = surface_cells(building_triangles)
    for arc, fit in ramp_fits:
        arc["thickness_mm"] = _mm(_trough_thickness(fit, cells) * 1000.0)
    frame = (cx, cy, z_off)
    delta, chord = network.delta, network.chord
    network_fits = [arc_fit(arc, delta, chord) for arc in network.arcs]
    unbanded = []
    for group in fit_groups:
        if meets_band(*_aabb(group), frame, cylinder_fits, network_fits, network.bends, delta,
                      chord):
            voxel_triangles.extend(group)
        else:
            unbanded.append(group)
    fit_groups = unbanded
    thickness = network_thickness(network, network_fits, cells)
    troughs = [arc_structure(arc, delta, chord, thickness, frame) for arc in network.arcs]
    bends = [bend_structure(bend, delta, chord, thickness, frame) for bend in network.bends]

    stands = [e for e in bundle["entities"] if e["kind"] == "flag_stand"]
    teams = collections.Counter(e["team"] for e in stands)
    if sorted(teams.items()) != [(0, 1), (1, 1)]:
        raise ValueError("flag stands per team {}, expected exactly one for team 0 and one for "
                         "team 1".format(dict(sorted(teams.items()))))
    flags_mm = []
    stands_m = []
    for stand in sorted(stands, key=lambda e: e["team"]):
        x, y, z = manifest_xyz(importer_to_ours((stand["x"], stand["y"], stand["z"])))
        ground_mm = terrain_mm(x, y)
        if (z - ground_mm) / 1000.0 < FLAG_MIN_ABOVE_TERRAIN_M:
            raise ValueError("Team {} flag lies {:.2f} m under the terrain".format(
                stand["team"], (ground_mm - z) / 1000.0))
        flags_mm.append((stand["team"] + 1, x, y, z))
        stands_m.append(importer_to_ours((stand["x"], stand["y"], stand["z"])))

    shell = building_boxes(surface_cells(voxel_triangles), bounds, stands_m)
    mode, _fractions = symmetry_mode(instances, stands_m)
    if mode is not None:
        shell = copy_base(shell, stands_m, mode)
    boxes = []
    for lo, hi in shell:
        boxes.append({
            "kind": "box",
            "center_mm": manifest_xyz(tuple((lo[k] + hi[k]) / 2.0 for k in range(3))),
            "half_mm": [_mm((hi[k] - lo[k]) * 500.0) for k in range(3)],
            "ground_relative": False,
        })

    for fit in cylinder_fits:
        boxes = _arc_band(boxes, fit, (cx, cy, z_off), True)
    for fit in network_fits:
        boxes = _arc_band(boxes, fit, frame, False)
    for bend in network.bends:
        boxes = bend_band(boxes, _bend_fit(bend, delta, chord), frame)

    open_boxes = [((x - NEAR_FLAG_R_M, y - NEAR_FLAG_R_M, z - NEAR_FLAG_BELOW_M),
                   (x + NEAR_FLAG_R_M, y + NEAR_FLAG_R_M, z + NEAR_FLAG_ABOVE_M))
                  for x, y, z in stands_m]
    pieces = mesh_fit.fit_world(fit_groups, stands_m, open_boxes,
                                lambda c: near_flag(c, stands_m))
    twins = []
    if mode is not None:
        pieces, twins = copy_base_pieces(pieces, stands_m, mode)
    fitted = [_rounded(structure) for structure in
              place_fitted((0.0, 0.0, float(z_off)), (0.0, 0.0, 0.0), pieces, (cx, cy, 0.0))]
    upright = [structure for structure in fitted
               if structure["kind"] == "box" and "top_inset_mm" not in structure]

    z_max_mm = top_unit * 1000.0 / HEIGHT_UNITS_PER_METER + CARVE_SKY_MARGIN_MM
    square_mm = cell * 1000.0
    regions = []
    for hx, hy, _ground in hole_squares:
        x_mm = (hx - cx) * 1000.0
        y_mm = (hy - cy) * 1000.0
        region = hole_carve((x_mm, y_mm), square_mm, boxes + upright, terrain_mm(x_mm, y_mm),
                            z_max_mm)
        if region is not None:
            regions.append(region)
    for fit in network_fits:
        regions.extend(_trough_carves(fit, frame, z_max_mm))
    for bend in network.bends:
        regions.extend(bend_carves(bend, delta, chord, frame, z_max_mm))

    def carved_terrain_mm(x_mm, y_mm):
        height = terrain_mm(x_mm, y_mm)
        for region in regions:
            if _inside_polygon(region["points_mm"], x_mm, y_mm):
                height = min(height, region["z_min_mm"])
        return height

    voxel = drop_low_patches(drop_buried(boxes, carved_terrain_mm), carved_terrain_mm,
                             cell * 500.0)
    fitted = drop_buried_twins(fitted, twins, carved_terrain_mm)
    structures = voxel + fitted
    floors_mm = []
    pads = []
    for team, x, y, z in flags_mm:
        floor = flag_floor(structures, carved_terrain_mm, (x, y, z),
                           below_mm=FLAG_FLOOR_BELOW_MM)
        if floor is None:
            # ISSUE 26-12-15-29 ta_crossfire: team 1 flag has no floor
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) has no floor within {:.1f} m "
                             "below to 0.5 m above it".format(team, x / 1000.0, y / 1000.0,
                                                               z / 1000.0,
                                                               FLAG_FLOOR_BELOW_MM / 1000.0))
        if floor[1] is None:
            pad = flag_pad(carved_terrain_mm, x, y)
            pads.append(pad)
            floor = (pad["center_mm"][2] + pad["half_mm"][2], pad)
        floors_mm.append((team, x, y, floor[0]))
    cleared_fitted = clear_flag_headroom(fitted, floors_mm, MIN_CLEARED_HEIGHT_MM)
    cleared = (clear_flag_headroom(voxel, floors_mm, MIN_CLEARED_HEIGHT_MM) + cleared_fitted
               + [_rounded(pad) for pad in pads])
    raised_mm = [((ox + (k % res_x) * cell - cx) * 1000.0,
                  (-(oz + (k // res_x) * cell) - cy) * 1000.0) for k in raised]
    if raised_mm:
        cleared = seat_on_merged(cleared, raised_mm, cell * 1000.0, carved_terrain_mm)
    buried = []
    for look, blocks in features:
        kept = drop_buried(blocks, carved_terrain_mm)
        if raised_mm:
            kept = seat_on_merged(kept, raised_mm, cell * 1000.0, carved_terrain_mm)
        if kept:
            buried.append({"look": look, "blocks": kept})
    feature_entries = []
    for entry in carried_features(buried, cleared + arcs, carved_terrain_mm):
        kept = clear_flag_headroom(entry["blocks"], floors_mm, MIN_CLEARED_HEIGHT_MM)
        if kept:
            feature_entries.append({"look": entry["look"], "blocks": kept})
    objectives = flag_objectives(floors_mm)
    flags_m = [(team, x / 1000.0, y / 1000.0, z / 1000.0) for team, x, y, z in floors_mm]
    bx0, bx1, by0, by1 = bounds
    zones = spawn_boxes((bx0 - cx, by0 - cy, bx1 - bx0, by1 - by0), flags_m,
                        SPAWN_BOX_MIN_BEHIND_M)
    spawn_zones = [{
        "shape": "polygon",
        "points_mm": [[_mm(x * 1000.0), _mm(y * 1000.0)] for x, y in zones[team]],
        "team": team,
    } for team in (1, 2)]

    layer = {"heightmap": "{}_layer0.png".format(args.name), "z_zero_mm": 0.0,
             "z_step_mm": Z_STEP_MM}
    layer.update(layer_style)
    skybox = {"equirect": args.skybox, "face_size": SKYBOX_FACE_SIZE, "yaw_deg": 0.0}
    skybox.update(skybox_style)
    manifest = {
        "name": args.name,
        "cell_size_mm": int(round(cell * 1000.0)),
        "mirror": "none",
        "structure_outline_color": list(STRUCTURE_OUTLINE_RGBA),
        "layers": [layer],
        "structures": cleared + arcs + troughs + bends + [a for a, _f in ramp_fits],
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": skybox,
        "rotate_quarter_turns": quarter_turns(flags_mm),
        "play_bounds": {"shape": "rectangle",
                        "x_mm": [_mm((bx0 - cx) * 1000.0), _mm((bx1 - cx) * 1000.0)],
                        "y_mm": [_mm((by0 - cy) * 1000.0), _mm((by1 - cy) * 1000.0)]},
    }
    if feature_entries:
        manifest["features"] = feature_entries
    if regions:
        manifest["regions"] = regions
    manifest["modes"] = ["two_flag"]

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, args.name + ".json"), "w") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), grid)
    return ("ta_to_source: grid {}x{}, bounds {:.0f} x {:.0f} m, buildings {} instances, solids {} "
            "(fitted {}), features {} (blocks {}), cylinders {}, troughs {}, bends {}, "
            "carves {}".format(
                res_x, res_z, bx1 - bx0, by1 - by0, building_instances, len(cleared),
                len(cleared_fitted), len(feature_entries),
                sum(len(e["blocks"]) for e in feature_entries), cylinders,
                len(troughs) + len(ramp_fits), len(bends),
                len(regions)))


def main(argv=None):
    """\\brief The CLI: converts --level from --ta-data into --out/<name>.json and
    --out/<name>_layer0.png and prints one summary line `ta_to_source: grid CxR, bounds X x Y m,
    buildings B instances, solids N (fitted F), features G (blocks L), cylinders K, troughs T,
    bends E, carves H` (B counts building instances (a merged terrain sculpt mesh not among them),
    hull instances of short clusters, half pipes and section pairs with kept viaduct triangles; N
    the building solids after drop_buried (drop_buried_twins for fitted solids), drop_low_patches
    and clear_flag_headroom, F those of them from the fit path; G the manifest's feature entries
    and L their blocks, both counted after burial, seat_on_merged, carried_features and headroom;
    K the ship cylinders; T the trough arcs: ride network arcs plus ramp arcs; E the ride network
    bends; H the carve regions: hole carves plus the network arc and bend carves).
    \\detail Manifest content as maps/tools/README.md states (frame, terrain grid, terrain sculpt
    merge, play bounds, instance classes, rock features, ships, half pipes, buildings, flags, hole
    carves, assembly), written with indent 2 and a trailing newline. Terrain sculpt: the
    triangles of every building-class instance whose mesh name matches BSP_RE go to
    ta_rocks.sculpt_merge with the bundle's heights; when it merges, the merged heights make the
    terrain grid (png, terrain heights, burial, carves and flag floors all read it) and those
    instances take no building route (no fit, no voxel, not counted in B, not in symmetry_mode);
    else the heights stay and the sculpt instances are buildings on the voxel path. Building
    solids take one of two
    paths. The fit path takes one triangle group per building instance whose mesh name does not
    match BSP_RE, per short hull cluster, and per half pipe's and section pair's kept viaduct
    triangles, unless meets_band finds a cylinder, network arc or bend band within
    GROUP_BAND_MARGIN_M of the group's AABB; those groups are fitted together by
    mesh_fit.fit_world (open regions: near_flag's box about each stand) into boxes, tapered boxes,
    wedges and frustums, placed with classic_placement.place_fitted and every float rounded to
    MM_DECIMALS. The voxel path takes the BSP_RE instances (terrain sculpt meshes the merge left
    out) and the band-cut groups, through building_boxes: cells near a flag (near_flag) get
    an open shell, the others the 6 m shell. When symmetry_mode finds a reflection pairing the
    building instances near the flags, copy_base replaces team 2's base square by the image of
    team 1's in the voxel boxes before any band or carve, and copy_base_pieces does the same for
    the fitted pieces by piece centre. A rock is an instance whose mesh name matches ROCK_RE and
    not FOLIAGE_RE and that passes the hidden, force field, bounds and size tests; it is never a
    building solid. A rock whose AABB top rises at least ROCK_FEATURE_MIN_RISE_M above the highest
    terrain height of the unmerged grid at the nine points {lo, mid, hi} x {lo, mid, hi} of its
    x/y AABB becomes one manifest `features` entry, in instance order (_rock_features: look, then
    blocks: the cover first, then the support blocks under resting buildings in building order); a
    lower rock gives nothing. Each feature's
    blocks go through drop_buried against the carved terrain, then (when the sculpt merged)
    seat_on_merged, then carried_features drops every feature that touches neither the terrain nor a
    box structure nor another kept feature, then clear_flag_headroom with the flag floors
    (features are never floors); a feature left without blocks is dropped, and `features` is
    absent when none is left. When the sculpt merged, seat_on_merged also lowers to the carved
    terrain the bottom of every untilted building box left hanging up to ROCK_REST_GAP_M over the
    merged ground (after clear_flag_headroom). Ship cylinder arcs:
    yaw_deg = fit yaw - 90, length_mm and radius_mm from fit_cylinder, sweep_deg 360, concave
    false, thickness_mm = radius - CYLINDER_CORE_M (1 m), ground_relative false. Water meshes are
    skipped. The half pipes and the mirrored pairs of waterway half sections (_ride_section,
    ta_ride.section_pairs; other waterway sections are dropped) form the ride network
    (ta_ride.ride_network): one arc per network arc (ta_ride.arc_structure) and one bend per
    corner (ta_ride.bend_structure), all with network_thickness. A half pipe's triangles wholly
    below its fit's cut_z and a pair's triangles wholly below the network's cut_z stay building
    triangles. Each ramp becomes one arc fitted by fit_trough: yaw_deg = fit yaw - 90, radius_mm
    11000, sweep_deg from fit_trough, sweep_start_deg = -sweep_deg / 2, concave true, slope,
    ground_relative false, thickness_mm from _trough_thickness (1000 when nothing lies under it);
    its other triangles are dropped, and it cuts and carves nothing. Structures: voxel boxes,
    fitted solids, cylinder arcs, network arcs (line order, then increasing position), bends, ramp
    arcs. The space of every cylinder and of every network arc's open segment is cut out of the
    voxel boxes, a box passing through it split in two (_arc_band), and so is every bend's
    (bend_band). A hole square gets no carve when _hole_closed finds a sculpt-raised corner node or
    a rock reaching into it; the others' carves (hole_carve) read the banded voxel boxes and the
    fitted boxes without top insets. A solid is kept iff its top lies above the carved terrain
    (terrain lowered to
    each carve's z_min_mm inside its square) somewhere under its footprint
    (classic_placement.drop_buried), except that a fitted piece copied into team 2's base square
    and its original go together, both kept unless both are buried (drop_buried_twins); then
    every connected group of voxel boxes all less than 1.5 m above the carved terrain's highest
    point under them is dropped (drop_low_patches,
    sampled every half cell; fitted solids are not judged); then each flag stands on its floor
    among all solids: flag_floor with a window from FLAG_FLOOR_BELOW_MM (1.5 m) below to 0.5 m
    above the bundle's stand, no pedestal; a flag whose floor is the terrain gets a
    classic_placement.flag_pad (appended to the building solids after headroom, counted in N) and
    stands on its top; clear_flag_headroom opens the headroom column over
    each floor; the objectives and spawn zones use the floor. After the hole carves, each
    network arc adds the void z_span regions of _trough_carves and each bend those of
    ta_ride.bend_carves, so the terrain inside the ride stays below its ride surface; the carved
    terrain counts them as well. --style-from is read completely before anything is written
    (it may be the manifest being replaced) and copies layers[0]'s fill_color, grid_color,
    height_line_color, fade_color, fade_heights_mm and skybox.stars/sun when present.
    \\return 0 on success; 2 with `ta_to_source: <message>` on stderr on a bad command line, a
    missing or malformed bundle, cell_x != cell_z, not exactly 4 creativity walls, not exactly one
    flag stand per team, a flag more than 0.5 m under the terrain, a flag with no floor within
    1.5 m below to 0.5 m above its stand, base squares that overlap (copy_base), a fit tile grid
    above mesh_fit.MAX_TILE_CELLS, a height unit above 65535, a
    half pipe or ramp wider than the trough diameter, section pairs without a half pipe, a bend
    whose yaw is not within ALIGN_EPS of a multiple of 90 degrees, a bend whose radius is below
    TROUGH_RADIUS_M + TROUGH_THICKNESS_M + BEND_THICKNESS_GAP_M (network_thickness), a bend too
    tight for its carve sectors (ta_ride.bend_carves), spawn_boxes' ValueError (a
    clipped spawn box thinner than 1 m, or a quarter of the flag distance not beyond 50 m), or an
    unreadable --style-from."""
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ta-data", dest="ta_data", required=True,
                        help="folder with <level>.ta.json and <level>.heights.f32")
    parser.add_argument("--level", required=True, help="level name, e.g. TrCTF-ArxNovena")
    parser.add_argument("--name", required=True, help="map stem, e.g. ta_arx_novena")
    parser.add_argument("--out", required=True, help="output folder (<name>_source)")
    parser.add_argument("--skybox", required=True,
                        help="skybox equirect path relative to --out, written verbatim")
    parser.add_argument("--style-from", dest="style_from",
                        help="existing manifest whose layer colours and skybox stars/sun are "
                             "copied")
    try:
        args = parser.parse_args(argv)
    except SystemExit as exit_:
        return 0 if exit_.code == 0 else 2
    try:
        summary = _convert(args)
    except (ValueError, KeyError, OSError, TypeError, IndexError, struct.error) as error:
        print("ta_to_source: {}".format(error), file=sys.stderr)
        return 2
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
