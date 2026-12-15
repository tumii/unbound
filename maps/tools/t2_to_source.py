#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Converts an original Tribes 2 mission (.mis text, .ter heightfield, the placed .dif interiors)
into this engine's map source: a 16-bit grayscale PNG heightmap layer and a JSON manifest (flag
stands, interior structures, terrain hole carves, spawn zones, layer style, skybox, sun).

Usage:
    python3 maps/tools/t2_to_source.py --t2-data maps/classic_import/t2 --mission Katabatic \\
        --name t2_katabatic --out maps/t2_katabatic_source --skybox skybox/katabatic_sky.png \\
        [--style-from maps/t2_katabatic_source/t2_katabatic.json]

maps/tools/README.md describes the inputs, the rules and the exit codes.
"""
import argparse
import copy
import dataclasses
import json
import math
import os
import re
import struct
import sys

from classic_placement import STRUCTURE_OUTLINE_RGBA
from classic_placement import (FLAG_FLOOR_ABOVE_MM, FLAG_FLOOR_BELOW_MM, MIN_CLEARED_HEIGHT_MM,
                               _footprint_holds, clear_flag_headroom, drop_buried, flag_floor,
                               flag_objectives, interior_local_m, is_tilted, place_fitted,
                               quarter_turns, twin_flags, unify_burial)
from interior_fit import classic_shapes, sealed_flags
from interior_solid import dif_bsp
from ter_to_source import (SKYBOX_FACE_SIZE, SPAWN_BOX_MIN_BEHIND_M, TER_HEIGHT_UNITS_PER_METER,
                           Z_STEP_MM, Z_ZERO_MM,
                           classify_interior, crop_grid, parse_mis, read_ter, sample_grid_height_m,
                           spawn_boxes, write_png16)

FLAG_MIN_ABOVE_TERRAIN_M = -0.5
SQUARE_SIZES_M = (8.0, 9.0)
TILT_MIN_DEG = 0.05
HOLE_MIN_DEPTH_M = 0.5
CARVE_SKY_MARGIN_MM = 1000.0
INTERIOR_KEY = "_interior"
FILE_KEY = "_file"
PIECE_KEY = "_piece"
TERRAIN_ORIGIN_SQUARES = -128
DEFAULT_LAYER_STYLE = {
    "fill_color": [0.42, 0.46, 0.4, 0.5],
    "grid_color": [0.65, 0.78, 0.6, 0.25],
    "height_line_color": [0.2, 0.24, 0.2, 0.4],
}
DEFAULT_SUN = {
    "azimuth_deg": 135.0,
    "elevation_deg": 45.0,
    "color": [1.0, 1.0, 1.0],
    "intensity": 1.35,
    "ambient": 0.8,
}
STYLE_LAYER_KEYS = ("fill_color", "grid_color", "height_line_color", "fade_color",
                    "fade_heights_mm")
STYLE_SKYBOX_KEYS = ("stars", "sun")
SEARCH_FOLDERS = ("missions", "terrains", "interiors")

_BLOCK_RE = re.compile(r"new\s+InteriorInstance\s*\([^)]*\)\s*\{([^{}]*)\}", re.IGNORECASE)
_FIELD_RE = re.compile(r'(\w+)\s*=\s*"([^"]*)"\s*;')
_EMPTY_SQUARES_RE = re.compile(r'emptySquares\s*=\s*"([^"]*)"\s*;', re.IGNORECASE)


def t2_yaw(rotation):
    """\\brief The heading in radians (CCW from +x) of a T2 rotation, the four numbers
    (ax, ay, az, deg) of a mission's `rotation` field.
    \\detail The interior turns by -deg about the normalised axis. The yaw
    is atan2 of the (x, y) of that rotation applied to local +x (Rodrigues), so axis (0, 0, 1)
    gives -radians(deg), axis (0, 0, -1) gives +radians(deg), a zero angle gives 0 (whatever the
    axis), and a tilted axis gives its heading.
    \\throws ValueError for a zero-length axis with a nonzero angle."""
    ax, ay, az, deg = rotation
    if deg == 0.0:
        return 0.0
    length = math.sqrt(ax * ax + ay * ay + az * az)
    if length == 0.0:
        raise ValueError("rotation axis is zero with angle {}".format(deg))
    nx, ny, nz = ax / length, ay / length, az / length
    theta = -math.radians(deg)
    c, s = math.cos(theta), math.sin(theta)
    x = c + nx * nx * (1.0 - c)
    y = nz * s + nx * ny * (1.0 - c)
    return math.atan2(y, x)


def t2_angles(rotation):
    """\\brief (yaw, pitch, roll) in radians of a T2 `rotation` (ax, ay, az, deg), such that
    Rz(yaw)·Ry(pitch)·Rx(roll) is the turn by -deg about the normalised axis.
    \\detail R by Rodrigues with angle -radians(deg); yaw = atan2(R[1][0], R[0][0]) (equals
    t2_yaw(rotation)), pitch = asin(-R[2][0]), roll = atan2(R[2][1], R[2][2]). A zero angle gives
    (0, 0, 0) whatever the axis. Axis (1, 0, 0) with deg 30 gives roll -30 degrees; axis
    (0, 1, 0) with deg 30 gives pitch -30 degrees; axis (0, 0, 1) gives pitch = roll = 0.
    \\throws ValueError for a zero-length axis with a nonzero angle, or when |R[2][0]| >
    1 - 1e-9 (pitch at +-90 degrees, where yaw and roll are not separable)."""
    ax, ay, az, deg = rotation
    if deg == 0.0:
        return 0.0, 0.0, 0.0
    length = math.sqrt(ax * ax + ay * ay + az * az)
    if length == 0.0:
        raise ValueError("rotation axis is zero with angle {}".format(deg))
    n = (ax / length, ay / length, az / length)
    theta = -math.radians(deg)
    c, s = math.cos(theta), math.sin(theta)
    t = 1.0 - c
    r10 = n[2] * s + n[0] * n[1] * t
    r00 = c + n[0] * n[0] * t
    r20 = n[0] * n[2] * t - n[1] * s
    r21 = n[1] * n[2] * t + n[0] * s
    r22 = c + n[2] * n[2] * t
    if abs(r20) > 1.0 - 1e-9:
        raise ValueError("rotation {} pitches to +-90 degrees".format(rotation))
    return math.atan2(r10, r00), math.asin(-r20), math.atan2(r21, r22)


def _floats(text, count, label):
    """\\brief `count` whitespace-separated floats of a field value.
    \\throws ValueError when there are not exactly `count` numbers."""
    parts = text.split()
    if len(parts) != count:
        raise ValueError("{} {!r}: expected {} numbers".format(label, text, count))
    return tuple(float(part) for part in parts)


def parse_t2_interiors(text):
    """\\brief Every InteriorInstance of a T2 mission as (interior file base name, position,
    rotation, scale), in file order; block and field names compare case-insensitively.
    \\detail rotation defaults to (1, 0, 0, 0), scale to (1, 1, 1); an instance without position
    is skipped. The base name drops any directory of `interiorFile` (either slash).
    \\throws ValueError when position, rotation or scale does not hold 3, 4 or 3 numbers."""
    result = []
    for match in _BLOCK_RE.finditer(text):
        fields = {key.lower(): value for key, value in _FIELD_RE.findall(match.group(1))}
        if "position" not in fields:
            continue
        name = fields.get("interiorfile", "").replace("\\", "/").split("/")[-1]
        position = _floats(fields["position"], 3, "position")
        rotation = _floats(fields.get("rotation", "1 0 0 0"), 4, "rotation")
        scale = _floats(fields.get("scale", "1 1 1"), 3, "scale")
        result.append((name, position, rotation, scale))
    return result


def empty_squares(text):
    """\\brief The terrain hole squares of a T2 mission's TerrainBlock `emptySquares` field as
    (x, y) square indices, runs expanded, in field order; [] without the field.
    \\detail The field is the first `emptySquares = "<numbers>";` (case-insensitive name). Each
    number v: x = v & 0xFF, y = (v >> 8) & 0xFF, run n = v >> 16; squares (x + s, y) for s in
    range(max(1, n)), x + s not wrapped (it may exceed 255).
    \\throws ValueError when a field entry is not an integer."""
    match = _EMPTY_SQUARES_RE.search(text)
    if match is None:
        return []
    squares = []
    for part in match.group(1).split():
        value = int(part)
        x, y, run = value & 0xFF, (value >> 8) & 0xFF, value >> 16
        squares.extend((x + step, y) for step in range(max(1, run)))
    return squares


def terrain_height_m(grid, origin_m, cell_m, x_m, y_m):
    """\\brief Bilinear terrain height (m) at mission (x, y) over a crop_grid grid (row 0 south,
    column 0 west, centred on origin_m, cell_m per cell), clamped to the grid; equals
    sample_grid_height_m at every grid vertex.
    \\pre the grid has at least one row and one column."""
    rows, cols = len(grid), len(grid[0])
    col = min(max((x_m - origin_m[0]) / cell_m + (cols - 1) / 2.0, 0.0), cols - 1.0)
    row = min(max((y_m - origin_m[1]) / cell_m + (rows - 1) / 2.0, 0.0), rows - 1.0)
    c0, r0 = min(int(col), max(cols - 2, 0)), min(int(row), max(rows - 2, 0))
    c1, r1 = min(c0 + 1, cols - 1), min(r0 + 1, rows - 1)
    fc, fr = col - c0, row - r0
    height = (grid[r0][c0] * (1.0 - fc) * (1.0 - fr) + grid[r0][c1] * fc * (1.0 - fr)
              + grid[r1][c0] * (1.0 - fc) * fr + grid[r1][c1] * fc * fr)
    return height / TER_HEIGHT_UNITS_PER_METER


# ISSUE 26-12-15-11 Riverdance: terrain still shows through the team-1 base floor
def hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm, carve_through=False):
    """\\brief The void z-span region a T2 hole square becomes, or None.
    \\pre center_mm: the square's centre (x, y) in manifest mm; square_mm > 0 its side; boxes: the
    map's upright untapered interior boxes after the crop skip, before drop_buried and
    clear_flag_headroom; terrain_mm: terrain height at the centre.
    \\detail Holders: the boxes whose yawed footprint holds the centre (FOOTPRINT_TOLERANCE_MM).
    If a holder has bottom < terrain_mm < top: with carve_through False, None (solid reaches the
    surface); with carve_through True, floor = the lowest bottom among such holders (no minimum
    depth). Else floor = max top of the holders with top <= terrain_mm; None if there is none or
    terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000. Region: {"shape": "polygon", "points_mm": the
    square's four corners counter-clockwise starting at (cx - s/2, cy - s/2), "sign": "void",
    "extent": "z_span", "base_layer": 0, "z_min_mm": floor, "z_max_mm": z_max_mm}. The T2
    converter passes carve_through True and z_max_mm = highest crop-grid height (mm) + 1000; the
    TA converter passes carve_through False."""
    cx, cy = center_mm
    floor = None
    through = None
    for box in boxes:
        if not _footprint_holds(box, cx, cy):
            continue
        bottom = box["center_mm"][2] - box["half_mm"][2]
        top = box["center_mm"][2] + box["half_mm"][2]
        if bottom < terrain_mm < top:
            if not carve_through:
                return None
            through = bottom if through is None else min(through, bottom)
        elif top <= terrain_mm and (floor is None or top > floor):
            floor = top
    if through is not None:
        floor = through
    elif floor is None or terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000.0:
        return None
    half = square_mm / 2.0
    return {
        "shape": "polygon",
        "points_mm": [[cx - half, cy - half], [cx + half, cy - half], [cx + half, cy + half],
                      [cx - half, cy + half]],
        "sign": "void",
        "extent": "z_span",
        "base_layer": 0,
        "z_min_mm": floor,
        "z_max_mm": z_max_mm,
    }


def _find_file(t2_data, name):
    """\\brief The path of `name` (case-insensitive) in t2_data/missions/, terrains/, interiors/,
    then t2_data/; None when absent."""
    folders = [os.path.join(t2_data, folder) for folder in SEARCH_FOLDERS] + [t2_data]
    for folder in folders:
        if not os.path.isdir(folder):
            continue
        for entry in sorted(os.listdir(folder)):
            if entry.lower() == name.lower() and os.path.isfile(os.path.join(folder, entry)):
                return os.path.join(folder, entry)
    return None


def _read_required(t2_data, name):
    """\\brief The bytes of `name` found by _find_file.
    \\throws ValueError when it is absent."""
    path = _find_file(t2_data, name)
    if path is None:
        raise ValueError("No {} in {}".format(name, t2_data))
    with open(path, "rb") as handle:
        return handle.read()


def _style(style_from):
    """\\brief (layer style keys, skybox style keys): copied from manifest `style_from` when given
    (only the keys it has), else the defaults.
    \\throws ValueError, OSError on an unreadable or malformed manifest."""
    if style_from is None:
        return copy.deepcopy(DEFAULT_LAYER_STYLE), {"stars": False, "sun": copy.deepcopy(DEFAULT_SUN)}
    with open(style_from) as handle:
        source = json.load(handle)
    if not isinstance(source, dict):
        raise ValueError("{} is not a manifest object".format(style_from))
    layers = source.get("layers") or [{}]
    skybox = source.get("skybox") or {}
    layer_style = {key: layers[0][key] for key in STYLE_LAYER_KEYS if key in layers[0]}
    skybox_style = {key: skybox[key] for key in STYLE_SKYBOX_KEYS if key in skybox}
    return layer_style, skybox_style


# ISSUE 26-12-15-15 Quagmire: base footing tips stick out of the slope
# ISSUE 26-12-15-17 T2 missions whose flag lies under the terrain
# ISSUE 26-12-15-18 T2 missions whose flag has no floor
# ISSUE 26-12-15-19 T2 boxes written rolled by 180 degrees
def _convert(args):
    """\\brief Runs every Design step for parsed CLI `args`; returns the summary line.
    \\throws ValueError on any input or validation error."""
    layer_style, skybox_style = _style(args.style_from)
    mis_text = _read_required(args.t2_data, args.mission + ".mis").decode("latin-1")
    mission = parse_mis(mis_text, square_sizes=SQUARE_SIZES_M)
    cell_m = mission.square_size_m
    terrain_xy_m = TERRAIN_ORIGIN_SQUARES * cell_m
    mission = dataclasses.replace(
        mission, terrain_origin_m=(terrain_xy_m, terrain_xy_m, mission.terrain_origin_m[2]))
    placements = parse_t2_interiors(mis_text)
    ter_path = _find_file(args.t2_data, args.mission + ".ter")
    if ter_path is None:
        raise ValueError("No {}.ter in {}".format(args.mission, args.t2_data))
    with open(ter_path, "rb") as handle:
        heights = read_ter(handle.read())
    grid, origin = crop_grid(heights, mission, output_cell_m=cell_m, wrap=True)
    rows, cols = len(grid), len(grid[0])
    crop_w, crop_h = (cols - 1) * cell_m, (rows - 1) * cell_m

    bsps = {}
    copies = []
    round_ok = {}
    for index, (name, position, rotation, scale) in enumerate(placements):
        if classify_interior(name) is None:
            continue
        key = name.lower()
        if key not in bsps:
            bsps[key] = dif_bsp(_read_required(args.t2_data, name))
        angles = t2_angles(rotation)
        tilted = max(abs(angles[1]), abs(angles[2])) > math.radians(TILT_MIN_DEG)
        if not tilted:
            angles = (t2_yaw(rotation), 0.0, 0.0)
        round_ok[key] = round_ok.get(key, True) and not tilted
        copies.append((index, key, position, angles, scale, tilted))

    flags_mm = [(team, (x - origin[0]) * 1000.0, (y - origin[1]) * 1000.0, z * 1000.0)
                for team, x, y, z in mission.flags]
    flag_points = {}
    flag_owners = {}
    for flag, (_team, fx, fy, fz) in zip(mission.flags, flags_mm):
        for _index, key, position, angles, scale, _tilted in copies:
            local = interior_local_m(position, angles, (fx, fy, fz), origin, scale)
            bsp = bsps[key]
            if bsp.low[0] <= local[0] <= bsp.high[0] and bsp.low[1] <= local[1] <= bsp.high[1]:
                flag_points.setdefault(key, []).append(local)
                flag_owners.setdefault(key, []).append(flag)
    for key, points in flag_points.items():
        for sealed in sealed_flags(bsps[key], tuple(points)):
            team, x, y, z = flag_owners[key][sealed]
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) is sealed inside interior "
                             "{}".format(team, x, y, z, key))
    shapes = {key: classic_shapes(bsp, tuple(flag_points.get(key, ())), round_ok[key])
              for key, bsp in bsps.items()}

    fragments = 0
    boxes = []
    for index, key, position, angles, scale, _tilted in copies:
        shape = shapes[key]
        placed = place_fitted(position, angles, shape[1], origin, scale)
        fragments += shape[-1]
        for piece, box in enumerate(placed):
            cx, cy, _ = box["center_mm"]
            if abs(cx) > crop_w * 500.0 or abs(cy) > crop_h * 500.0:
                continue
            box[INTERIOR_KEY] = index
            box[FILE_KEY] = key
            box[PIECE_KEY] = piece
            boxes.append(box)

    def terrain_mm(x_mm, y_mm):
        return 1000.0 * terrain_height_m(grid, origin, cell_m, x_mm / 1000.0 + origin[0],
                                         y_mm / 1000.0 + origin[1])

    z_max_mm = max(max(row) for row in grid) * 1000.0 / TER_HEIGHT_UNITS_PER_METER
    z_max_mm += CARVE_SKY_MARGIN_MM
    square_mm = cell_m * 1000.0
    upright = [box for box in boxes
               if box["kind"] == "box" and not is_tilted(box) and "top_inset_mm" not in box]
    regions = []
    for sx, sy in empty_squares(mis_text):
        for tx in (-256, 0, 256):
            for ty in (-256, 0, 256):
                x_mm = ((terrain_xy_m + (sx + tx + 0.5) * cell_m) - origin[0]) * 1000.0
                y_mm = ((terrain_xy_m + (sy + ty + 0.5) * cell_m) - origin[1]) * 1000.0
                if any(_footprint_holds(box, x_mm, y_mm) for box in upright):
                    break
            else:
                continue
            break
        else:
            continue
        region = hole_carve((x_mm, y_mm), square_mm, upright, terrain_mm(x_mm, y_mm), z_max_mm,
                            carve_through=True)
        if region is not None:
            regions.append(region)

    def carved_terrain_mm(x_mm, y_mm):
        height = terrain_mm(x_mm, y_mm)
        for region in regions:
            (x0, y0), _, (x1, y1), _ = region["points_mm"]
            if x0 <= x_mm <= x1 and y0 <= y_mm <= y1:
                height = min(height, region["z_min_mm"])
        return height

    for team, x, y, z in mission.flags:
        ground_m = sample_grid_height_m(grid, origin, x, y, cell_m=cell_m)
        if z - ground_m < FLAG_MIN_ABOVE_TERRAIN_M:
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) lies {:.2f} m under the "
                             "terrain".format(team, x, y, z, ground_m - z))
    kept_structures = unify_burial(boxes, drop_buried(boxes, carved_terrain_mm))
    copy_of = {index: (key, position, angles, origin, scale)
               for index, key, position, angles, scale, _tilted in copies}
    floors = [flag_floor(kept_structures, carved_terrain_mm, flag[1:]) for flag in flags_mm]
    flags_mm = twin_flags(flags_mm, {
        flag[0]: copy_of[floor[1][INTERIOR_KEY]]
        for flag, floor in zip(flags_mm, floors) if floor is not None and floor[1] is not None})
    floors_mm = []
    for team, x, y, z in flags_mm:
        floor = flag_floor(kept_structures, carved_terrain_mm, (x, y, z))
        if floor is None:
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) has no floor within {:.1f} m "
                             "below to {:.1f} m above it".format(
                                 team, x / 1000.0 + origin[0], y / 1000.0 + origin[1],
                                 z / 1000.0, FLAG_FLOOR_BELOW_MM / 1000.0,
                                 FLAG_FLOOR_ABOVE_MM / 1000.0))
        floors_mm.append((team, x, y, floor[0]))
    cleared = clear_flag_headroom(kept_structures, floors_mm, MIN_CLEARED_HEIGHT_MM)
    kept = len({box.pop(INTERIOR_KEY) for box in cleared})
    for box in cleared:
        del box[FILE_KEY], box[PIECE_KEY]
    skipped = len(placements) - kept
    objectives = flag_objectives(floors_mm)

    crop_area = (origin[0] - crop_w / 2.0, origin[1] - crop_h / 2.0, crop_w, crop_h)
    stands_m = [(team, x / 1000.0 + origin[0], y / 1000.0 + origin[1], z / 1000.0)
                for team, x, y, z in floors_mm]
    zones = spawn_boxes(crop_area, stands_m, SPAWN_BOX_MIN_BEHIND_M)
    spawn_zones = [{
        "shape": "polygon",
        "points_mm": [[(x - origin[0]) * 1000.0, (y - origin[1]) * 1000.0] for x, y in zones[team]],
        "team": team,
    } for team in (1, 2)]

    layer = {"heightmap": "{}_layer0.png".format(args.name), "z_zero_mm": Z_ZERO_MM,
             "z_step_mm": Z_STEP_MM}
    layer.update(layer_style)
    skybox = {"equirect": args.skybox, "face_size": SKYBOX_FACE_SIZE, "yaw_deg": 0.0}
    skybox.update(skybox_style)
    manifest = {
        "name": args.name,
        "cell_size_mm": int(round(cell_m * 1000.0)),
        "mirror": "none",
        "structure_outline_color": list(STRUCTURE_OUTLINE_RGBA),
        "layers": [layer],
        "structures": cleared,
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": skybox,
        "rotate_quarter_turns": quarter_turns(mission.flags),
    }
    if regions:
        manifest["regions"] = regions
    manifest["modes"] = ["two_flag"]

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, args.name + ".json"), "w") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), grid)
    wedges = sum(1 for structure in cleared if structure["kind"] == "wedge")
    frusta = sum(1 for structure in cleared if structure["kind"] == "frustum")
    fitted = sum(1 for shape in shapes.values() if shape[0] == "fit")
    return ("t2_to_source: grid {}x{}, interiors kept {} skipped {}, boxes {}, wedges {}, "
            "frusta {}, fitted {}, carves {}, fragments dropped {}".format(
                cols, rows, kept, skipped, len(cleared) - wedges - frusta, wedges, frusta, fitted,
                len(regions), fragments))


def main(argv=None):
    """\\brief The CLI: converts --mission from --t2-data into --out/<name>.json and
    --out/<name>_layer0.png and prints one summary line (grid size, interiors kept and skipped,
    interior boxes including tapered boxes (`boxes B`), interior wedges (`wedges W`), interior
    frustums (`frusta R`), interior files using the fitted shapes (`fitted F`) and terrain carves
    written, detached fragment pieces dropped summed over every placed non-rock interior).
    \\detail --style-from reads an existing manifest completely before anything is written, so it
    may be the manifest --out overwrites; it copies layers[0]'s fill_color, grid_color,
    height_line_color, fade_color, fade_heights_mm and skybox.stars/sun when present, and no
    defaults are added for keys it lacks. Without it the lush seed colours, stars false and the
    default sun are written. The mission's squareSize (8 or 9 m) is the cell size of the grid and
    of cell_size_mm; the terrain's origin x and y are both -128 squares (-128 x squareSize m), the
    engine's placement of the 256-square terrain, whatever the TerrainBlock position says.
    The heightmap is the .ter at full resolution: neighbouring PNG samples are neighbouring .ter
    vertices (sample (row, col), row 0 south, is .ter sample [(r0 + row) mod 256][(c0 + col) mod
    256] for one integer offset (r0, c0) per map, crop_grid with wrap). A MissionArea that reaches
    past the terrain's edge reads the terrain repeated, as the engine tiles it.
    \\return 0 on success, 2 with a message on stderr on any input or validation error (missing
    .mis, .ter or .dif, a .dif that interior_solid.dif_bsp rejects, a parse_mis check
    with squareSize 8 or 9 accepted, a
    flag more than 0.5 m under the terrain, a flag with no floor within 1.5 m below to 0.5 m above
    it (`flag ... has no floor within`), a flag whose point 0.5 m up is sealed inside an interior
    it stands in (interior_fit.sealed_flags; `flag ... is sealed inside interior`), an unreadable
    --style-from)."""
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--t2-data", dest="t2_data", required=True,
                        help="folder with missions/, terrains/, interiors/ or the files flat")
    parser.add_argument("--mission", required=True, help="mission base name, e.g. Katabatic")
    parser.add_argument("--name", required=True, help="map stem, e.g. t2_katabatic")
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
    except (ValueError, KeyError, OSError, struct.error) as error:
        print("t2_to_source: {}".format(error), file=sys.stderr)
        return 2
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
