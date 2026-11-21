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
FLAG_MIN_ABOVE_TERRAIN_M = -0.5
HEIGHT_UNITS_PER_METER = 32.0
MAX_HEIGHT_UNIT = 65535
CARVE_SKY_MARGIN_MM = 1000.0
MM_DECIMALS = 3
FOLIAGE_RE = re.compile(r"vegetation|plant|tree|bush|ivy|grass|fern|icicle", re.IGNORECASE)
ROCK_RE = re.compile(r"landscape|rock|cliff(?!bldg)|mountain|iceberg|shard|boulder|skirt",
                     re.IGNORECASE)
HALF_PIPE_RE = re.compile(r"_HP(\d|_|$)", re.IGNORECASE)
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

    building_triangles = []
    building_instances = 0
    hulls = []
    pipes = []
    for mesh, triangles, lo, hi in placed:
        kind = instance_class(mesh["name"], mesh["hidden"], mesh["force_field"],
                              ((lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0),
                              max(hi[k] - lo[k] for k in range(3)), bounds)
        if kind == "building":
            building_triangles.extend(triangles)
            building_instances += 1
        elif kind == "hull":
            hulls.append((triangles, lo, hi))
        elif kind == "half_pipe":
            pipes.append(triangles)

    arcs = []
    cylinders = 0
    for group in _clusters(hulls, HULL_GAP_M):
        triangles = [t for i in group for t in hulls[i][0]]
        fit = fit_cylinder(triangles)
        if fit["length"] < HULL_MIN_LENGTH_M:
            building_triangles.extend(triangles)
            building_instances += len(group)
            continue
        cylinders += 1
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
        cut_z = fit["cut_z"]
        below = [t for t in triangles if all(p[2] < cut_z(p[0], p[1]) for p in t)]
        if below:
            building_triangles.extend(below)
            building_instances += 1

    boxes = []
    for lo, hi in tiled_shell_boxes(surface_cells(building_triangles), bounds):
        boxes.append({
            "kind": "box",
            "center_mm": manifest_xyz(tuple((lo[k] + hi[k]) / 2.0 for k in range(3))),
            "half_mm": [_mm((hi[k] - lo[k]) * 500.0) for k in range(3)],
            "ground_relative": False,
        })

    def terrain_mm(x_mm, y_mm):
        return 1000.0 * terrain_height_m(grid, (cx, cy), cell, x_mm / 1000.0 + cx,
                                         y_mm / 1000.0 + cy)

    z_max_mm = top_unit * 1000.0 / HEIGHT_UNITS_PER_METER + CARVE_SKY_MARGIN_MM
    square_mm = cell * 1000.0
    regions = []
    for k in terrain["holes"]:
        i, j = k % res_x, k // res_x
        x_mm = (ox + (i + 0.5) * cell - cx) * 1000.0
        y_mm = (-(oz + (j + 0.5) * cell) - cy) * 1000.0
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

    cleared = clear_flags(drop_buried(boxes, carved_terrain_mm), flags_mm, MIN_CLEARED_HEIGHT_MM)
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
    instance classes, ships, half pipes, buildings, flags, hole carves, assembly), written with
    indent 2 and a trailing newline. --style-from is read completely before anything is written
    (it may be the manifest being replaced) and copies layers[0]'s fill_color, grid_color,
    height_line_color, fade_color, fade_heights_mm and skybox.stars/sun when present.
    \\return 0 on success; 2 with `ta_to_source: <message>` on stderr on a bad command line, a
    missing or malformed bundle, cell_x != cell_z, not exactly 4 creativity walls, not exactly one
    flag stand per team, a flag more than 0.5 m under the terrain, a height unit above 65535, a
    half pipe wider than the trough diameter, or an unreadable --style-from."""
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
