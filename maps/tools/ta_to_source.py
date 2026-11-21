#!/usr/bin/env python3
"""Converts one extracted Tribes: Ascend level bundle (<level>.ta.json and <level>.heights.f32,
written by ta_dump.ts) into this engine's map source: a 16-bit grayscale PNG heightmap layer and a
JSON manifest (terrain hole carves, flag stands with pedestals, spawn zones, play bounds, building
boxes, ship cylinders and half-pipe troughs).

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

from classic_placement import (MIN_CLEARED_HEIGHT_MM, clear_flags, drop_buried,
                               flag_objectives_and_pedestals, quarter_turns)
from mesh_solid import fit_cylinder, fit_trough, surface_cells, tiled_shell_boxes
from t2_to_source import _style, hole_carve, terrain_height_m
from ter_to_source import (SKYBOX_FACE_SIZE, SPAWN_BOX_MIN_BEHIND_M, Z_STEP_MM, spawn_boxes,
                           write_png16)

SMALL_M = 3.0
HULL_GAP_M = 2.0
HULL_MIN_LENGTH_M = 50.0
CYLINDER_CORE_M = 1.0
TROUGH_RADIUS_M = 11.0
TROUGH_THICKNESS_M = 1.0
TROUGH_MAX_THICKNESS_M = 16.0
TROUGH_SUPPORT_SAMPLE_M = 2.0
ROCK_REST_GAP_M = 1.0
ROCK_FOOTPRINT_TOLERANCE_M = 0.5
SURFACE_PUDDLE_MM = 500.0
FLAG_MIN_ABOVE_TERRAIN_M = -0.5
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


def importer_to_ours(p):
    """\\brief (x, y, z) importer map frame (metres, y up) -> (x, -z, y), this engine's frame."""
    return (p[0], -p[2], p[1])


def instance_class(name, hidden, force_field, centre_xy, extent_m, bounds):
    """\\brief "skip" | "half_pipe" | "hull" | "building" by the first matching rule: hidden or
    force_field -> skip; centre outside bounds -> skip; extent_m < SMALL_M -> skip; name matches
    FOLIAGE_RE or ROCK_RE -> skip; HALF_PIPE_RE -> half_pipe; HULL_RE -> hull; else building.
    HALF_PIPE_RE matches `_HP` followed by a digit, `_` or the end, except in names containing
    `aquaduct` (Arx Novena's aqueduct bodies are buildings). A skipped rock can still be
    voxelized by the converter's load-bearing rule (main).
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
    if FOLIAGE_RE.search(name) or ROCK_RE.search(name):
        return "skip"
    if HALF_PIPE_RE.search(name):
        return "half_pipe"
    if HULL_RE.search(name):
        return "hull"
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


def _load_bearing_rocks(rocks, supported, hole_squares, cell):
    """\\brief Indices (ascending) of the rocks (triangles, lo, hi) that bear a load.
    \\detail A rock bears a load when (a) it rests under a supported item: their x/y AABBs overlap
    (each grown by ROCK_FOOTPRINT_TOLERANCE_M), the rock's bottom lies below the item's bottom and
    its top reaches at least to ROCK_REST_GAP_M under the item's bottom; supported items are the
    building instances' AABBs (lo, hi) and, transitively, every load-bearing rock; or (b) a hole
    square (x, y, terrain z in our frame, side `cell`) overlaps its x/y AABB and its bottom lies
    below that terrain z + ROCK_REST_GAP_M, so the carve opens under or into it."""
    tol = ROCK_FOOTPRINT_TOLERANCE_M
    half = cell / 2.0

    def overlaps(lo_a, hi_a, lo_b, hi_b, grow):
        return all(lo_a[k] - grow <= hi_b[k] and lo_b[k] - grow <= hi_a[k] for k in range(2))

    chosen = set()
    queue = list(supported)
    for index, (_tris, lo, hi) in enumerate(rocks):
        for hx, hy, ground in hole_squares:
            if (overlaps(lo, hi, (hx - half, hy - half), (hx + half, hy + half), 0.0)
                    and lo[2] < ground + ROCK_REST_GAP_M):
                chosen.add(index)
                queue.append((lo, hi))
                break
    while queue:
        s_lo, s_hi = queue.pop()
        for index, (_tris, lo, hi) in enumerate(rocks):
            if index in chosen:
                continue
            if (overlaps(lo, hi, s_lo, s_hi, 2.0 * tol) and lo[2] < s_lo[2]
                    and hi[2] >= s_lo[2] - ROCK_REST_GAP_M):
                chosen.add(index)
                queue.append((lo, hi))
    return sorted(chosen)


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


def _clip_under(boxes, fit, radius, slope, frame, closed=False):
    """\\brief The boxes (manifest mm) with every box that reaches into the horizontal cylinder of
    `fit` from below cut to the cylinder's underside (and, when `closed`, every box reaching into
    it from above raised to its top side), in order.
    \\detail fit: our-frame center, yaw_rad and length; radius in m; the axis rises by `slope`
    per metre along it; frame = (cx, cy, z_off) maps our frame to manifest mm. A box is affected
    when its bottom lies below the axis height and its x/y corners reach |a| < length / 2 along
    the axis and |b| < radius across it. Its top becomes the lowest underside height over its
    footprint, axis_z - sqrt(radius^2 - bmin^2), with bmin the least |b| of the footprint (0 when
    it straddles the axis) and axis_z taken at the lower end of the footprint's a range; a box
    whose bottom is then not below that height is dropped, which drops every box lying wholly
    inside a closed cylinder from below the axis. With `closed` (a ship cylinder) a box whose
    bottom lies at or above the axis is treated the same way from above: its bottom rises to the
    highest top-side height over its footprint, axis_z + sqrt(radius^2 - bmin^2) (axis_z at the
    higher end of the a range), and it is dropped when its top is then not above that height.
    Other boxes are returned unchanged."""
    cx, cy, z_off = frame
    u = (math.cos(fit["yaw_rad"]), math.sin(fit["yaw_rad"]))
    v = (-u[1], u[0])
    fx, fy, fz = fit["center"]
    half_len = fit["length"] / 2.0
    kept = []
    for box in boxes:
        (bx, by, bz), (hx, hy, hz) = box["center_mm"], box["half_mm"]
        corners = [((bx + sx * hx) / 1000.0 + cx - fx, (by + sy * hy) / 1000.0 + cy - fy)
                   for sx in (-1, 1) for sy in (-1, 1)]
        a_vals = [p[0] * u[0] + p[1] * u[1] for p in corners]
        b_vals = [p[0] * v[0] + p[1] * v[1] for p in corners]
        a0, a1 = max(min(a_vals), -half_len), min(max(a_vals), half_len)
        b0, b1 = min(b_vals), max(b_vals)
        bmin = 0.0 if b0 <= 0.0 <= b1 else min(abs(b0), abs(b1))
        bottom, top = (bz - hz) / 1000.0 - z_off, (bz + hz) / 1000.0 - z_off
        axis_low = fz + min(slope * a0, slope * a1)
        if a0 >= a1 or bmin >= radius:
            kept.append(box)
            continue
        if bottom >= axis_low:
            overside = fz + max(slope * a0, slope * a1) + math.sqrt(radius * radius - bmin * bmin)
            if not closed or bottom >= overside:
                kept.append(box)
            elif top > overside:
                new_bottom_mm = (overside + z_off) * 1000.0
                new_top_mm = bz + hz
                box = dict(box)
                box["center_mm"] = [bx, by, _mm((new_top_mm + new_bottom_mm) / 2.0)]
                box["half_mm"] = [hx, hy, _mm((new_top_mm - new_bottom_mm) / 2.0)]
                kept.append(box)
            continue
        underside = axis_low - math.sqrt(radius * radius - bmin * bmin)
        if top <= underside:
            kept.append(box)
            continue
        if bottom >= underside:
            continue
        new_top_mm = (underside + z_off) * 1000.0
        new_bottom_mm = bz - hz
        box = dict(box)
        box["center_mm"] = [bx, by, _mm((new_top_mm + new_bottom_mm) / 2.0)]
        box["half_mm"] = [hx, hy, _mm((new_top_mm - new_bottom_mm) / 2.0)]
        kept.append(box)
    return kept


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
    grid = []
    for r in range(res_z):
        j = res_z - 1 - r
        row = [int(round((h + z_off) * HEIGHT_UNITS_PER_METER))
               for h in heights[j * res_x:(j + 1) * res_x]]
        grid.append(row)
    top_unit = max(max(row) for row in grid)
    if top_unit > MAX_HEIGHT_UNIT:
        raise ValueError("height unit {} exceeds {}".format(top_unit, MAX_HEIGHT_UNIT))

    def manifest_xyz(p):
        return [_mm((p[0] - cx) * 1000.0), _mm((p[1] - cy) * 1000.0),
                _mm((p[2] + z_off) * 1000.0)]

    meshes = bundle["meshes"]
    placed = []
    walls = []
    for inst in bundle["instances"]:
        mesh = meshes[inst["mesh"]]
        triangles = _world_triangles(mesh, inst["m"])
        if not triangles:
            continue
        lo, hi = _aabb(triangles)
        placed.append((mesh, triangles, lo, hi))
        if WALL_RE.search(mesh["name"]):
            walls.append(((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0))
    if len(walls) != 4:
        raise ValueError("{} creativity walls, expected exactly 4".format(len(walls)))
    bounds = (min(w[0] for w in walls), max(w[0] for w in walls),
              min(w[1] for w in walls), max(w[1] for w in walls))

    def terrain_mm(x_mm, y_mm):
        return 1000.0 * terrain_height_m(grid, (cx, cy), cell, x_mm / 1000.0 + cx,
                                         y_mm / 1000.0 + cy)

    building_triangles = []
    building_instances = 0
    hulls = []
    pipes = []
    rocks = []
    supported = []
    for mesh, triangles, lo, hi in placed:
        centre_xy = ((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0)
        extent = max(hi[k] - lo[k] for k in range(3))
        kind = instance_class(mesh["name"], mesh["hidden"], mesh["force_field"], centre_xy,
                              extent, bounds)
        if (kind == "skip" and ROCK_RE.search(mesh["name"])
                and not FOLIAGE_RE.search(mesh["name"])
                and instance_class("", mesh["hidden"], mesh["force_field"], centre_xy, extent,
                                   bounds) == "building"):
            rocks.append((triangles, lo, hi))
        if kind == "building":
            building_triangles.extend(triangles)
            building_instances += 1
            supported.append((lo, hi))
        elif kind == "hull":
            hulls.append((triangles, lo, hi))
        elif kind == "half_pipe":
            pipes.append(triangles)

    arcs = []
    cylinders = 0
    cylinder_fits = []
    for group in _clusters(hulls, HULL_GAP_M):
        triangles = [t for i in group for t in hulls[i][0]]
        fit = fit_cylinder(triangles)
        if fit["length"] < HULL_MIN_LENGTH_M:
            building_triangles.extend(triangles)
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
    trough_fits = []
    for triangles in pipes:
        fit = fit_trough(triangles, TROUGH_RADIUS_M)
        sweep = _mm(fit["sweep_deg"])
        arcs.append({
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
        })
        trough_fits.append((arcs[-1], fit))
        cut_z = fit["cut_z"]
        below = [t for t in triangles if all(p[2] < cut_z(p[0], p[1]) for p in t)]
        if below:
            building_triangles.extend(below)
            building_instances += 1

    hole_squares = []
    for k in terrain["holes"]:
        i, j = k % res_x, k // res_x
        hx, hy = ox + (i + 0.5) * cell, -(oz + (j + 0.5) * cell)
        ground = terrain_mm((hx - cx) * 1000.0, (hy - cy) * 1000.0) / 1000.0 - z_off
        hole_squares.append((hx, hy, ground))
    for index in _load_bearing_rocks(rocks, supported, hole_squares, cell):
        building_triangles.extend(rocks[index][0])
        building_instances += 1

    cells = surface_cells(building_triangles)
    for arc, fit in trough_fits:
        arc["thickness_mm"] = _mm(_trough_thickness(fit, cells) * 1000.0)

    boxes = []
    for lo, hi in tiled_shell_boxes(cells, bounds):
        boxes.append({
            "kind": "box",
            "center_mm": manifest_xyz(tuple((lo[k] + hi[k]) / 2.0 for k in range(3))),
            "half_mm": [_mm((hi[k] - lo[k]) * 500.0) for k in range(3)],
            "ground_relative": False,
        })

    for fit in cylinder_fits:
        boxes = _clip_under(boxes, fit, fit["radius"], 0.0, (cx, cy, z_off), closed=True)
    for _arc, fit in trough_fits:
        boxes = _clip_under(boxes, fit, TROUGH_RADIUS_M, fit["slope"], (cx, cy, z_off))

    z_max_mm = top_unit * 1000.0 / HEIGHT_UNITS_PER_METER + CARVE_SKY_MARGIN_MM
    square_mm = cell * 1000.0
    regions = []
    for hx, hy, _ground in hole_squares:
        x_mm = (hx - cx) * 1000.0
        y_mm = (hy - cy) * 1000.0
        region = hole_carve((x_mm, y_mm), square_mm, boxes, terrain_mm(x_mm, y_mm), z_max_mm)
        if region is not None:
            regions.append(region)

    def carved_terrain_mm(x_mm, y_mm):
        height = terrain_mm(x_mm, y_mm)
        for region in regions:
            (x0, y0), _, (x1, y1), _ = region["points_mm"]
            if x0 <= x_mm <= x1 and y0 <= y_mm <= y1:
                height = min(height, region["z_min_mm"])
        return height

    stands = [e for e in bundle["entities"] if e["kind"] == "flag_stand"]
    teams = collections.Counter(e["team"] for e in stands)
    if sorted(teams.items()) != [(0, 1), (1, 1)]:
        raise ValueError("flag stands per team {}, expected exactly one for team 0 and one for "
                         "team 1".format(dict(sorted(teams.items()))))
    flags_mm = []
    for stand in sorted(stands, key=lambda e: e["team"]):
        x, y, z = manifest_xyz(importer_to_ours((stand["x"], stand["y"], stand["z"])))
        ground_mm = terrain_mm(x, y)
        if (z - ground_mm) / 1000.0 < FLAG_MIN_ABOVE_TERRAIN_M:
            raise ValueError("Team {} flag lies {:.2f} m under the terrain".format(
                stand["team"], (ground_mm - z) / 1000.0))
        flags_mm.append((stand["team"] + 1, x, y, z))

    def puddle_terrain_mm(x_mm, y_mm):
        return carved_terrain_mm(x_mm, y_mm) + SURFACE_PUDDLE_MM

    cleared = clear_flags(drop_buried(boxes, puddle_terrain_mm), flags_mm, MIN_CLEARED_HEIGHT_MM)
    objectives, pedestals = flag_objectives_and_pedestals(flags_mm)
    flags_m = [(team, x / 1000.0, y / 1000.0, z / 1000.0) for team, x, y, z in flags_mm]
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
        "layers": [layer],
        "structures": pedestals + cleared + arcs,
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": skybox,
        "rotate_quarter_turns": quarter_turns(flags_mm),
        "play_bounds": {"shape": "rectangle",
                        "x_mm": [_mm((bx0 - cx) * 1000.0), _mm((bx1 - cx) * 1000.0)],
                        "y_mm": [_mm((by0 - cy) * 1000.0), _mm((by1 - cy) * 1000.0)]},
    }
    if regions:
        manifest["regions"] = regions

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, args.name + ".json"), "w") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), grid)
    return ("ta_to_source: grid {}x{}, bounds {:.0f} x {:.0f} m, buildings {} instances, boxes {}, "
            "cylinders {}, carves {}".format(res_x, res_z, bx1 - bx0, by1 - by0,
                                             building_instances, len(cleared), cylinders,
                                             len(regions)))


def main(argv=None):
    """\\brief The CLI: converts --level from --ta-data into --out/<name>.json and
    --out/<name>_layer0.png and prints one summary line `ta_to_source: grid CxR, bounds X x Y m,
    buildings B instances, boxes N, cylinders K, carves H` (B counts building instances, hull
    instances of short clusters and half pipes with kept viaduct triangles; N the building boxes
    after drop_buried and clear_flags; K the ship cylinders; H the hole carves).
    \\detail Manifest content as maps/tools/README.md states (frame, terrain grid, play bounds,
    instance classes, load-bearing rocks, ships, half pipes, buildings, flags, hole carves,
    assembly), written with indent 2 and a trailing newline. A rock or cliff instance (ROCK_RE)
    that passes the hidden, bounds and size tests is voxelized as a building when a building
    rests on it or a hole carve opens under or into it (_load_bearing_rocks). Ship cylinder arcs:
    yaw_deg = fit yaw - 90, length_mm and radius_mm from fit_cylinder, sweep_deg 360, concave
    false, thickness_mm = radius - CYLINDER_CORE_M (1 m), ground_relative false. Trough arcs:
    yaw_deg = fit yaw - 90, radius_mm 11000, sweep_deg from fit_trough, sweep_start_deg =
    -sweep_deg / 2, concave true, slope, ground_relative false, thickness_mm from
    _trough_thickness (1000 when nothing lies under the trough). Building boxes reaching into a
    cylinder or trough from below are cut to its underside, and boxes reaching into a
    cylinder from above are raised to its top side (_clip_under). A box is kept iff its
    top lies more than SURFACE_PUDDLE_MM (0.5 m) above the carved terrain (terrain lowered to
    each carve's z_min_mm inside its square) somewhere under its footprint, sampled as
    classic_placement.drop_buried does; then clear_flags clips the boxes over each flag. --style-from is read completely before anything is written
    (it may be the manifest being replaced) and copies layers[0]'s fill_color, grid_color,
    height_line_color, fade_color, fade_heights_mm and skybox.stars/sun when present.
    \\return 0 on success; 2 with `ta_to_source: <message>` on stderr on a bad command line, a
    missing or malformed bundle, cell_x != cell_z, not exactly 4 creativity walls, not exactly one
    flag stand per team, a flag more than 0.5 m under the terrain, a height unit above 65535, a
    half pipe wider than the trough diameter, spawn_boxes' ValueError (a clipped spawn box thinner
    than 1 m, or a quarter of the flag distance not beyond 50 m), or an unreadable --style-from."""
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
