#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Converts an original Tribes 1 mission (.mis text, .ted terrain volume, .dis/.dig interiors in
the GameData zips) into this engine's map source: a 16-bit grayscale PNG heightmap layer and a
JSON manifest (flag stands, interior structures, spawn zones, layer style, skybox, sun).

Usage:
    python3 maps/tools/t1_to_source.py --game-data GameData --mission Raindance \\
        --name t1_raindance --out maps/t1_raindance_source --skybox skybox/t1_raindance_sky.png

maps/tools/README.md describes the inputs, the rules and the exit codes.
"""
import argparse
import json
import math
import os
import re
import struct
import sys
from dataclasses import dataclass

from classic_placement import STRUCTURE_OUTLINE_RGBA
from classic_placement import (FLAG_FLOOR_ABOVE_MM, FLAG_FLOOR_BELOW_MM, MIN_CLEARED_HEIGHT_MM,
                               clear_flag_headroom, drop_buried, flag_floor, flag_objectives,
                               interior_local_m, place_fitted, quarter_turns, twin_flags,
                               unify_burial)
from darkstar_volume import (TerrainBlock, interior_dig_names, open_volume, read_terrain_block,
                             read_terrain_index)
from interior_fit import classic_shapes, sealed_flags
from interior_solid import dig_bsp
from ter_to_source import (CROP_MARGIN_M, SKYBOX_FACE_SIZE, SPAWN_BOX_MIN_BEHIND_M, Z_STEP_MM,
                           classify_interior, spawn_boxes, write_png16)

MAX_LEVEL = 65535
DROP_POINT_MIN_ABOVE_M = -0.5
TILT_WARN_RAD = 1e-3
INTERIOR_KEY = "_interior"
FILE_KEY = "_file"
PIECE_KEY = "_piece"
# ISSUE 26-12-15-14 Classic ice terrain reads as grey rock
LAYER_STYLES = {
    "lush.dml": {
        "fill_color": [0.42, 0.46, 0.4, 0.5],
        "grid_color": [0.65, 0.78, 0.6, 0.25],
        "height_line_color": [0.2, 0.24, 0.2, 0.4],
    },
    "mars.dml": {
        "fill_color": [0.55, 0.36, 0.27, 0.5],
        "grid_color": [0.78, 0.55, 0.42, 0.25],
        "height_line_color": [0.3, 0.18, 0.12, 0.4],
    },
    "desert.dml": {
        "fill_color": [0.6, 0.5, 0.36, 0.5],
        "grid_color": [0.82, 0.72, 0.55, 0.25],
        "height_line_color": [0.32, 0.25, 0.16, 0.4],
    },
    "ice.dml": {
        "fill_color": [0.72, 0.76, 0.8, 0.5],
        "grid_color": [0.88, 0.92, 0.96, 0.25],
        "height_line_color": [0.35, 0.4, 0.48, 0.4],
    },
}
SUN_COLOR = [1.0, 1.0, 1.0]
SNOWFALL_SUN = {"diameter_deg": 0, "intensity": 0.6, "ambient": 1.05}
CLEAR_SUN = {"intensity": 1.35, "ambient": 0.8}

_TOKEN_RE = re.compile(
    r'instant\s+(\w+)\s*(?:"([^"]*)")?\s*\{|(\w+)\s*=\s*"([^"]*)"\s*;|\}\s*;')
_TEAM_RE = re.compile(r"^team(\d+)$")


@dataclass(frozen=True)
class T1Mission:
    """\\brief The parts of a T1 mission the converter reads; positions in mission metres.
    \\detail terrain_position_m: SimTerrain (px, py, pz). ted_stem: tedFileName without directory
    and extension. area_m: MissionCenterPos (x, y, w, h). flags: ((team 1|2, x, y, z), ...)
    sorted by team. interiors: ((fileName, (x, y, z), (rx, ry, rz) radians), ...) in file order.
    drop_points: ((x, y, z), ...). sun: Planet (azimuth, incidence) in degrees, or None.
    has_snowfall: True when the mission has a Snowfall object."""
    terrain_position_m: tuple
    ted_stem: str
    area_m: tuple
    flags: tuple
    interiors: tuple
    drop_points: tuple
    sun: object
    has_snowfall: bool


# ISSUE 26-12-15-16 T1 missions whose flag is sealed inside an interior
def _vector(text, count):
    """\\brief `count` floats from a space-separated mission value.
    \\throws ValueError when the value does not hold exactly `count` numbers."""
    if text is None:
        raise ValueError("Missing vector value")
    values = tuple(float(part) for part in text.split())
    if len(values) != count:
        raise ValueError("Expected {} numbers, got {!r}".format(count, text))
    return values


def _parse_objects(text):
    """\\brief Every `instant` object of a T1 mission as (class lower-case, name, fields with
    lower-case keys, enclosing (class lower-case, name) path outermost first)."""
    objects = []
    stack = []
    for match in _TOKEN_RE.finditer(text):
        if match.group(1):
            stack.append((match.group(1).lower(), match.group(2) or "", {}))
        elif match.group(3):
            if stack:
                stack[-1][2][match.group(3).lower()] = match.group(4)
        elif stack:
            cls, name, fields = stack.pop()
            objects.append((cls, name, fields, [(c, n) for c, n, _ in stack]))
    return objects


def _team_of(path):
    """\\brief N + 1 for the innermost enclosing TeamGroup "teamN", None without one."""
    for cls, name in reversed(path):
        if cls == "teamgroup":
            match = _TEAM_RE.match(name.lower())
            if match:
                return int(match.group(1)) + 1
    return None


def _is_drop_point_path(path):
    """\\brief True when some enclosing group is a DropPointGroup or named "DropPoints" and none
    is named "ObserverDropPoints"."""
    names = [name.lower() for _cls, name in path]
    if "observerdroppoints" in names:
        return False
    return any(cls == "droppointgroup" or name.lower() == "droppoints" for cls, name in path)


def parse_t1_mission(text):
    """\\brief Reads a T1 text mission.
    \\detail Objects nest by braces (`instant <Class> ["<name>"] { key = "value"; ... };`); keys
    and class names compare case-insensitively. A flag is an Item whose dataBlock is "flag"
    (case-insensitive); its team is N + 1 for the innermost enclosing TeamGroup "teamN". Drop
    points are Markers with some enclosing DropPointGroup or group named "DropPoints"; a Marker
    under a group named "ObserverDropPoints" is never one. Interiors are InteriorShapes
    (fileName, position, rotation radians; rotation (0, 0, 0) when absent), in file order. `sun`
    is the first Planet's (azimuth, incidence) in degrees, None without a Planet; `has_snowfall`
    is True when a Snowfall object exists. `ted_stem` is the SimTerrain's tedFileName without
    directory and extension.
    Keys read: SimTerrain tedFileName and position (default "0 0 0"); MissionCenterPos x, y, w, h;
    Item dataBlock and position; InteriorShape fileName (default ""), position and rotation;
    Marker position; Planet azimuth and incidence (each default 0).
    \\throws ValueError (exit 2 in main) without a SimTerrain (or its tedFileName) or
    MissionCenterPos, when MissionCenterPos lacks x, y, w or h, when a flag Item, InteriorShape or
    drop-point Marker lacks a position, on a malformed number, or unless the flags are exactly
    one for team 1 and one for team 2 (a flag outside both teams counts against that)."""
    objects = _parse_objects(text)
    terrain = next((o for o in objects if o[0] == "simterrain"), None)
    if terrain is None:
        raise ValueError("Mission has no SimTerrain")
    center = next((o for o in objects if o[0] == "missioncenterpos"), None)
    if center is None:
        raise ValueError("Mission has no MissionCenterPos")
    fields = center[2]
    missing = [key for key in ("x", "y", "w", "h") if key not in fields]
    if missing:
        raise ValueError("MissionCenterPos lacks {}".format(", ".join(missing)))
    area = (float(fields["x"]), float(fields["y"]), float(fields["w"]), float(fields["h"]))
    ted_file = terrain[2].get("tedfilename", "")
    ted_stem = os.path.splitext(os.path.basename(ted_file.replace("\\", "/")))[0]
    if not ted_stem:
        raise ValueError("SimTerrain has no tedFileName")

    flags = []
    for cls, _name, item, path in objects:
        if cls == "item" and item.get("datablock", "").lower() == "flag":
            flags.append((_team_of(path),) + _vector(item.get("position"), 3))
    teams = sorted(str(flag[0]) for flag in flags)
    if teams != ["1", "2"]:
        raise ValueError("Mission needs exactly one flag for team 1 and one for team 2, found "
                         "teams {}".format(teams))
    flags.sort(key=lambda flag: flag[0])

    interiors = tuple(
        (shape.get("filename", ""), _vector(shape.get("position"), 3),
         _vector(shape.get("rotation", "0 0 0"), 3))
        for cls, _name, shape, _path in objects if cls == "interiorshape")
    drop_points = tuple(
        _vector(marker.get("position"), 3)
        for cls, _name, marker, path in objects if cls == "marker" and _is_drop_point_path(path))
    planet = next((o for o in objects if o[0] == "planet"), None)
    sun = None
    if planet is not None:
        sun = (float(planet[2].get("azimuth", "0")), float(planet[2].get("incidence", "0")))
    return T1Mission(
        terrain_position_m=_vector(terrain[2].get("position", "0 0 0"), 3),
        ted_stem=ted_stem,
        area_m=area,
        flags=tuple(flags),
        interiors=interiors,
        drop_points=drop_points,
        sun=sun,
        has_snowfall=any(o[0] == "snowfall" for o in objects),
    )


def _block_height(block, column, row):
    """\\brief The block's height at integer (column, row), both taken modulo `size`."""
    size = block.size
    return block.heights_m[(row % size) * (size + 1) + (column % size)]


def terrain_height_m(block, unit_m, position_m, x_m, y_m):
    """\\brief Terrain height at a lattice point of the endlessly repeated block.
    \\pre (x - px) and (y - py) are integer multiples of unit_m.
    \\detail Column ((x - px)/unit) mod size, row ((y - py)/unit) mod size (negative offsets
    wrap), plus pz."""
    column = int(round((x_m - position_m[0]) / unit_m))
    row = int(round((y_m - position_m[1]) / unit_m))
    return _block_height(block, column, row) + position_m[2]


def _terrain_bilinear_m(block, unit_m, position_m, x_m, y_m):
    """\\brief Terrain height anywhere on the endlessly repeated block, bilinear between the four
    surrounding lattice points."""
    column_f = (x_m - position_m[0]) / unit_m
    row_f = (y_m - position_m[1]) / unit_m
    column, row = math.floor(column_f), math.floor(row_f)
    u, v = column_f - column, row_f - row
    south = (1.0 - u) * _block_height(block, column, row) + u * _block_height(block, column + 1, row)
    north = ((1.0 - u) * _block_height(block, column, row + 1)
             + u * _block_height(block, column + 1, row + 1))
    return (1.0 - v) * south + v * north + position_m[2]


def crop_t1_grid(mission, block, unit_m):
    """\\brief The cropped height grid (metres, row 0 = south, column 0 = west), its centre
    (cx, cy) in mission metres and its extent rectangle (x0, y0, w, h).
    \\detail The area grown by CROP_MARGIN_M per side, snapped outward to the lattice
    (points px + i*unit, py + j*unit); a sample count per axis of (span / unit) + 1; heights
    sampled exactly at lattice points by terrain_height_m."""
    px, py, _pz = mission.terrain_position_m
    ax, ay, aw, ah = mission.area_m
    i0 = math.floor((ax - CROP_MARGIN_M - px) / unit_m)
    i1 = math.ceil((ax + aw + CROP_MARGIN_M - px) / unit_m)
    j0 = math.floor((ay - CROP_MARGIN_M - py) / unit_m)
    j1 = math.ceil((ay + ah + CROP_MARGIN_M - py) / unit_m)
    x0, y0 = px + i0 * unit_m, py + j0 * unit_m
    width, height = (i1 - i0) * unit_m, (j1 - j0) * unit_m
    grid = [[terrain_height_m(block, unit_m, mission.terrain_position_m,
                              px + i * unit_m, py + j * unit_m) for i in range(i0, i1 + 1)]
            for j in range(j0, j1 + 1)]
    return grid, (x0 + width / 2.0, y0 + height / 2.0), (x0, y0, width, height)


def _find_file(game_data, name):
    """\\brief The path of `name` (case-insensitive) in game_data/missions/, then game_data/;
    None when absent."""
    for folder in (os.path.join(game_data, "missions"), game_data):
        if not os.path.isdir(folder):
            continue
        for entry in sorted(os.listdir(folder)):
            if entry.lower() == name.lower() and os.path.isfile(os.path.join(folder, entry)):
                return os.path.join(folder, entry)
    return None


def _zip_paths(game_data, mission_name):
    """\\brief `<mission>.zip` first, then every other *.zip in game_data/missions/ and
    game_data/, sorted by name."""
    first = _find_file(game_data, mission_name + ".zip")
    paths = [first] if first else []
    for folder in (os.path.join(game_data, "missions"), game_data):
        if not os.path.isdir(folder):
            continue
        for entry in sorted(os.listdir(folder)):
            path = os.path.join(folder, entry)
            if entry.lower().endswith(".zip") and os.path.isfile(path) and path not in paths:
                paths.append(path)
    return paths


class _Volumes:
    """\\brief Looks members up across the game-data zips in _zip_paths order, opening each zip
    once on first need."""

    def __init__(self, paths):
        """\\brief Remembers the zip paths; nothing is opened yet."""
        self._paths = list(paths)
        self._opened = []

    def read(self, name):
        """\\brief The bytes of the first member called `name` (case-insensitive).
        \\throws ValueError when no zip holds it."""
        key = name.lower()
        for members in self._opened:
            if key in members:
                return members[key]()
        while self._paths:
            members = open_volume(self._paths.pop(0))
            self._opened.append(members)
            if key in members:
                return members[key]()
        raise ValueError("No game-data zip holds {}".format(name))


def _sun(mission):
    """\\brief The manifest's skybox.sun dict, None without a Planet."""
    if mission.sun is None:
        return None
    azimuth, incidence = mission.sun
    sun = {"azimuth_deg": (90.0 - azimuth) % 360.0, "elevation_deg": incidence}
    lighting = SNOWFALL_SUN if mission.has_snowfall else CLEAR_SUN
    if "diameter_deg" in lighting:
        sun["diameter_deg"] = lighting["diameter_deg"]
    sun["color"] = list(SUN_COLOR)
    sun["intensity"] = lighting["intensity"]
    sun["ambient"] = lighting["ambient"]
    return sun


def _convert(args):
    """\\brief Runs every Design step for parsed CLI `args`; returns the summary line.
    \\throws ValueError on any input or validation error."""
    mis_path = _find_file(args.game_data, args.mission + ".mis")
    if mis_path is None:
        raise ValueError("No {}.mis in {}".format(args.mission, args.game_data))
    with open(mis_path, encoding="latin-1") as handle:
        mission = parse_t1_mission(handle.read())

    ted_path = _find_file(args.game_data, mission.ted_stem + ".ted")
    if ted_path is None:
        raise ValueError("No {}.ted in {}".format(mission.ted_stem, args.game_data))
    ted = open_volume(ted_path)
    dtf_name = mission.ted_stem.lower() + ".dtf"
    if dtf_name not in ted:
        raise ValueError("{} holds no {}".format(ted_path, dtf_name))
    index = read_terrain_index(ted[dtf_name]())
    block_numbers = sorted(set(index.block_map))
    if len(block_numbers) != 1:
        raise ValueError("Terrain uses {} distinct blocks, one is supported".format(
            len(block_numbers)))
    dtb_name = "{}#{}.dtb".format(mission.ted_stem.lower(), block_numbers[0])
    if dtb_name not in ted:
        raise ValueError("{} holds no {}".format(ted_path, dtb_name))
    block = read_terrain_block(ted[dtb_name]())
    unit_m = index.unit_m
    style = LAYER_STYLES.get(index.material_list.lower())
    if style is None:
        raise ValueError("No layer style for material list {!r}".format(index.material_list))

    grid, origin, extent = crop_t1_grid(mission, block, unit_m)
    low_m = min(min(row) for row in grid)
    z_zero_mm = 1000.0 * math.floor(low_m) if low_m < 0.0 else 0.0
    levels = []
    for row in grid:
        level_row = []
        for height_m in row:
            level = int(round((height_m * 1000.0 - z_zero_mm) / Z_STEP_MM))
            if level > MAX_LEVEL:
                raise ValueError("Height {:.2f} m exceeds the 16-bit layer".format(height_m))
            level_row.append(level)
        levels.append(level_row)

    for x_m, y_m, z_m in mission.drop_points:
        above = z_m - _terrain_bilinear_m(block, unit_m, mission.terrain_position_m, x_m, y_m)
        if above < DROP_POINT_MIN_ABOVE_M:
            raise ValueError("Drop point ({:.2f}, {:.2f}, {:.2f}) lies {:.2f} m under the "
                             "terrain".format(x_m, y_m, z_m, -above))

    volumes = _Volumes(_zip_paths(args.game_data, args.mission))
    half_w_mm, half_h_mm = extent[2] * 500.0, extent[3] * 500.0
    bsps = {}
    copies = []
    for index, (file_name, position, rotation) in enumerate(mission.interiors):
        if classify_interior(file_name) is None:
            continue
        digs = interior_dig_names(volumes.read(os.path.basename(file_name)))
        if not digs:
            raise ValueError("{} lists no .dig".format(file_name))
        key = digs[0].lower()
        if key not in bsps:
            bsps[key] = dig_bsp(volumes.read(digs[0]))
        if abs(rotation[0]) > TILT_WARN_RAD or abs(rotation[1]) > TILT_WARN_RAD:
            print("t1_to_source: warning: {} tilt ({:.3f}, {:.3f}) rad ignored".format(
                file_name, rotation[0], rotation[1]), file=sys.stderr)
        copies.append((index, key, position, (rotation[2], 0.0, 0.0)))

    flags_mm = [(team, (x - origin[0]) * 1000.0, (y - origin[1]) * 1000.0, z * 1000.0)
                for team, x, y, z in mission.flags]
    flag_points = {}
    flag_owners = {}
    for flag, (_team, fx, fy, fz) in zip(mission.flags, flags_mm):
        for _index, key, position, angles in copies:
            local = interior_local_m(position, angles, (fx, fy, fz), origin)
            bsp = bsps[key]
            if bsp.low[0] <= local[0] <= bsp.high[0] and bsp.low[1] <= local[1] <= bsp.high[1]:
                flag_points.setdefault(key, []).append(local)
                flag_owners.setdefault(key, []).append(flag)
    for key, points in flag_points.items():
        for sealed in sealed_flags(bsps[key], tuple(points)):
            team, x, y, z = flag_owners[key][sealed]
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) is sealed inside interior "
                             "{}".format(team, x, y, z, key))
    shapes = {key: classic_shapes(bsp, tuple(flag_points.get(key, ())))
              for key, bsp in bsps.items()}

    fragments = 0
    placed = []
    for index, key, position, angles in copies:
        shape = shapes[key]
        structures = place_fitted(position, angles, shape[1], origin)
        fragments += shape[-1]
        for piece, structure in enumerate(structures):
            cx, cy, _ = structure["center_mm"]
            if abs(cx) > half_w_mm or abs(cy) > half_h_mm:
                continue
            structure[INTERIOR_KEY] = index
            structure[FILE_KEY] = key
            structure[PIECE_KEY] = piece
            placed.append(structure)

    def ground_mm(x_mm, y_mm):
        return 1000.0 * _terrain_bilinear_m(block, unit_m, mission.terrain_position_m,
                                            x_mm / 1000.0 + origin[0], y_mm / 1000.0 + origin[1])

    kept_structures = unify_burial(placed, drop_buried(placed, ground_mm))
    copy_of = {index: (key, position, angles, origin, (1.0, 1.0, 1.0))
               for index, key, position, angles in copies}
    floors = [flag_floor(kept_structures, ground_mm, flag[1:]) for flag in flags_mm]
    flags_mm = twin_flags(flags_mm, {
        flag[0]: copy_of[floor[1][INTERIOR_KEY]]
        for flag, floor in zip(flags_mm, floors) if floor is not None and floor[1] is not None})
    floors_mm = []
    for team, x, y, z in flags_mm:
        floor = flag_floor(kept_structures, ground_mm, (x, y, z))
        if floor is None:
            raise ValueError("Team {} flag ({:.2f}, {:.2f}, {:.2f}) has no floor within {:.1f} m "
                             "below to {:.1f} m above it".format(
                                 team, x / 1000.0 + origin[0], y / 1000.0 + origin[1],
                                 z / 1000.0, FLAG_FLOOR_BELOW_MM / 1000.0,
                                 FLAG_FLOOR_ABOVE_MM / 1000.0))
        floors_mm.append((team, x, y, floor[0]))
    cleared = clear_flag_headroom(kept_structures, floors_mm, MIN_CLEARED_HEIGHT_MM)
    kept = len({structure.pop(INTERIOR_KEY) for structure in cleared})
    for structure in cleared:
        del structure[FILE_KEY], structure[PIECE_KEY]
    skipped = len(mission.interiors) - kept
    objectives = flag_objectives(floors_mm)

    stands_m = [(team, x / 1000.0 + origin[0], y / 1000.0 + origin[1], z / 1000.0)
                for team, x, y, z in floors_mm]
    zones = spawn_boxes(extent, stands_m, SPAWN_BOX_MIN_BEHIND_M)
    spawn_zones = [{
        "shape": "polygon",
        "points_mm": [[(x - origin[0]) * 1000.0, (y - origin[1]) * 1000.0] for x, y in zones[team]],
        "team": team,
    } for team in (1, 2)]

    layer = {"heightmap": "{}_layer0.png".format(args.name), "z_zero_mm": z_zero_mm,
             "z_step_mm": Z_STEP_MM}
    layer.update({key: list(value) for key, value in style.items()})
    skybox = {"equirect": args.skybox, "face_size": SKYBOX_FACE_SIZE, "yaw_deg": 0.0,
              "stars": False}
    sun = _sun(mission)
    if sun is not None:
        skybox["sun"] = sun
    manifest = {
        "name": args.name,
        "cell_size_mm": int(unit_m * 1000),
        "mirror": "none",
        "structure_outline_color": list(STRUCTURE_OUTLINE_RGBA),
        "layers": [layer],
        "structures": cleared,
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": skybox,
        "rotate_quarter_turns": quarter_turns(mission.flags),
    }
    manifest["modes"] = ["two_flag"]

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, args.name + ".json"), "w") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), levels)
    wedges = sum(1 for structure in cleared if structure["kind"] == "wedge")
    frusta = sum(1 for structure in cleared if structure["kind"] == "frustum")
    fitted = sum(1 for shape in shapes.values() if shape[0] == "fit")
    return ("t1_to_source: block range {:.2f}..{:.2f} m, grid {}x{}, interiors kept {} skipped "
            "{}, boxes {}, wedges {}, frusta {}, fitted {}, fragments dropped {}".format(
                min(block.heights_m), max(block.heights_m), len(grid[0]), len(grid), kept, skipped,
                len(cleared) - wedges - frusta, wedges, frusta, fitted, fragments))


def main(argv=None):
    """\\brief The CLI: converts --mission from --game-data into --out/<name>.json and
    --out/<name>_layer0.png and prints one summary line (block range, grid size, interiors kept
    and skipped, interior boxes written including tapered boxes (`boxes B`), interior wedges
    written (`wedges W`), interior frustums written (`frusta R`), interior files using the fitted
    shapes (`fitted F`), detached fragment pieces dropped summed over every placed non-rock
    interior).
    \\return 0 on success, 2 with a message on stderr on any input or validation error (missing
    file, unreadable volume, missing .dis or .dig, a .dig that interior_solid.dig_bsp rejects,
    unsupported terrain or material list, height out of the 16-bit range, a drop point more than
    0.5 m under the terrain, a flag with no floor within 1.5 m below to 0.5 m above it (`flag ...
    has no floor within`), a flag whose point 0.5 m up is sealed inside an interior it stands in
    (interior_fit.sealed_flags; `flag ... is sealed inside interior`))."""
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game-data", dest="game_data", required=True,
                        help="GameData tree or flat folder holding the mission's files")
    parser.add_argument("--mission", required=True, help="mission base name, e.g. Raindance")
    parser.add_argument("--name", required=True, help="map stem, e.g. t1_raindance")
    parser.add_argument("--out", required=True, help="output folder (<name>_source)")
    parser.add_argument("--skybox", required=True,
                        help="skybox equirect path relative to --out, written verbatim")
    try:
        args = parser.parse_args(argv)
    except SystemExit as exit_:
        return 0 if exit_.code == 0 else 2
    try:
        summary = _convert(args)
    except (ValueError, KeyError, OSError, struct.error) as error:
        print("t1_to_source: {}".format(error), file=sys.stderr)
        return 2
    print(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
