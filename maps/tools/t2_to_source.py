#!/usr/bin/env python3
"""Converts an original Tribes 2 mission (.mis text, .ter heightfield, the placed .dif interiors)
into this engine's map source: a 16-bit grayscale PNG heightmap layer and a JSON manifest (flag
stands, pedestals, interior boxes, spawn zones, layer style, skybox, sun).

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

from classic_placement import (_footprint_holds, clear_flags, flag_objectives_and_pedestals,
                               interior_box, quarter_turns)
from ter_to_source import (SKYBOX_FACE_SIZE, SPAWN_BOX_MIN_BEHIND_M, TER_HEIGHT_UNITS_PER_METER,
                           Z_STEP_MM, Z_ZERO_MM,
                           classify_interior, crop_grid, parse_mis, read_ter, sample_grid_height_m,
                           spawn_boxes, write_png16)

DIF_VERSION = 44
DIF_BOX_OFFSET = 21
DIF_BOX_END = DIF_BOX_OFFSET + 24
BRIDGE_DECK_THICKNESS_M = 1.5
FLAG_MIN_ABOVE_TERRAIN_M = -0.5
SQUARE_SIZES_M = (8.0, 9.0)
HOLE_MIN_DEPTH_M = 0.5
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


def dif_bounds(data):
    """\\brief Detail 0's bounding box of a Tribes 2 interior (.dif), local metres, unscaled.
    \\detail u32 version, u8 preview flag, u32 detail count, then per detail u32 interior
    version, u32 detail level, u32 min pixels and the Box3F (min xyz, max xyz, f32 LE): the box is
    at bytes 21..45 when the preview flag is 0.
    \\return ((min x, min y, min z), (max x, max y, max z)).
    \\throws ValueError when the version is not 44, the preview flag is not 0, the detail count
    is 0, the data is too short (shorter than 45 bytes, or than the header field being read), or
    min >= max on some axis."""
    if len(data) < 9:
        raise ValueError(".dif too short: {} bytes".format(len(data)))
    version, preview, details = struct.unpack_from("<IBI", data, 0)
    if version != DIF_VERSION:
        raise ValueError(".dif version {}, expected {}".format(version, DIF_VERSION))
    if preview != 0:
        raise ValueError(".dif has a preview image (flag {}), unsupported".format(preview))
    if details == 0:
        raise ValueError(".dif has no detail level")
    if len(data) < DIF_BOX_END:
        raise ValueError(".dif too short: {} bytes, need {}".format(len(data), DIF_BOX_END))
    values = struct.unpack_from("<6f", data, DIF_BOX_OFFSET)
    low, high = tuple(values[:3]), tuple(values[3:])
    for axis in range(3):
        if not low[axis] < high[axis]:
            raise ValueError(".dif box min {} not below max {}".format(low, high))
    return low, high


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


def bridge_deck_bounds(bounds, scale):
    """\\brief A bridge piece's deck: the bounds' x/y unchanged, z from 0 to 1.5 / scale_z, so the
    scaled deck is 1.5 m thick and starts at the piece's origin height.
    \\pre scale_z > 0."""
    low, high = bounds
    return ((low[0], low[1], 0.0), (high[0], high[1], BRIDGE_DECK_THICKNESS_M / scale[2]))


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


def hole_carve(center_mm, square_mm, boxes, terrain_mm, z_max_mm):
    """\\brief The void z-span region a T2 hole square becomes, or None.
    \\pre center_mm: the square's centre (x, y) in manifest mm; square_mm > 0 its side; boxes: the
    map's interior boxes after the crop skip, before drop_buried and clear_flags; terrain_mm:
    terrain height at the centre.
    \\detail Among boxes whose yawed footprint holds the centre (FOOTPRINT_TOLERANCE_MM): if one
    has bottom < terrain_mm < top, None (solid reaches the surface); floor = max top of those with
    top <= terrain_mm; None if there is none or terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000.
    Else {"shape": "polygon", "points_mm": the square's four corners counter-clockwise starting at
    (cx - s/2, cy - s/2), "sign": "void", "extent": "z_span", "base_layer": 0, "z_min_mm": floor,
    "z_max_mm": z_max_mm}. The converter passes z_max_mm = highest crop-grid height (mm) + 1000."""
    cx, cy = center_mm
    floor = None
    for box in boxes:
        if not _footprint_holds(box, cx, cy):
            continue
        bottom = box["center_mm"][2] - box["half_mm"][2]
        top = box["center_mm"][2] + box["half_mm"][2]
        if bottom < terrain_mm < top:
            return None
        if top <= terrain_mm and (floor is None or top > floor):
            floor = top
    if floor is None or terrain_mm - floor < HOLE_MIN_DEPTH_M * 1000.0:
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

    boxes = []
    skipped = 0
    for name, position, rotation, scale in placements:
        kind = classify_interior(name)
        if kind is None:
            skipped += 1
            continue
        bounds = dif_bounds(_read_required(args.t2_data, name))
        if kind == "bridge":
            bounds = bridge_deck_bounds(bounds, scale)
        box = interior_box(position, t2_yaw(rotation), bounds, origin, scale)
        cx, cy, cz = box["center_mm"]
        if abs(cx) > crop_w * 500.0 or abs(cy) > crop_h * 500.0:
            skipped += 1
            continue
        ground_m = sample_grid_height_m(grid, origin, cx / 1000.0 + origin[0],
                                        cy / 1000.0 + origin[1], cell_m=cell_m)
        if cz + box["half_mm"][2] <= ground_m * 1000.0:
            skipped += 1
            continue
        boxes.append(box)

    for team, x, y, z in mission.flags:
        ground_m = sample_grid_height_m(grid, origin, x, y, cell_m=cell_m)
        if z - ground_m < FLAG_MIN_ABOVE_TERRAIN_M:
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) lies {:.2f} m under the "
                             "terrain".format(team, x, y, z, ground_m - z))
    flags_mm = [(team, (x - origin[0]) * 1000.0, (y - origin[1]) * 1000.0, z * 1000.0)
                for team, x, y, z in mission.flags]
    cleared = clear_flags(boxes, flags_mm)
    skipped += len(boxes) - len(cleared)
    objectives, pedestals = flag_objectives_and_pedestals(flags_mm)

    crop_area = (origin[0] - crop_w / 2.0, origin[1] - crop_h / 2.0, crop_w, crop_h)
    zones = spawn_boxes(crop_area, mission.flags, SPAWN_BOX_MIN_BEHIND_M)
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
        "layers": [layer],
        "structures": pedestals + cleared,
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": skybox,
        "rotate_quarter_turns": quarter_turns(mission.flags),
    }

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, args.name + ".json"), "w") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), grid)
    return "t2_to_source: grid {}x{}, interiors kept {} skipped {}".format(
        cols, rows, len(cleared), skipped)


def main(argv=None):
    """\\brief The CLI: converts --mission from --t2-data into --out/<name>.json and
    --out/<name>_layer0.png and prints one summary line (grid size, interiors kept and skipped).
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
    .mis, .ter or .dif, a .dif that is not version 44 or carries a preview, a parse_mis check
    with squareSize 8 or 9 accepted, a
    flag more than 0.5 m under the terrain, an unreadable --style-from)."""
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
