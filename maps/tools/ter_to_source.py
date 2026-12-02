#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Converts a freeware Tribes 2 mission (.mis TorqueScript + .ter heightfield)
into this engine's authorable map source: a 16-bit grayscale PNG heightmap
layer plus a JSON manifest (flag-stand objectives, pedestal/base-block
structures, per-team spawn-zone strips, a skybox reference).

Four mutually exclusive input routes (main()'s docstring has the exact flag
combinations): route A, --mis + --ter, a real Tribes 2 mission and its .ter
heightfield; route B, --heightmap-png, a .mis-less Tribes 2 heightmap-only
pack (8-bit RGB, green channel is height); route C, --heightmap-png16, the
Tribes 1 pack (16-bit grayscale PNG, --mis optional for mission metadata);
route D, --r16, the Tribes: Ascend pack (a raw little-endian u16 heightmap,
needs --r16-size). Pure stdlib for route A; B/C need Pillow, imported lazily
so it stays the only dependency those routes add. See maps/tools/README.md
for where to obtain each input and the full fetch-to-bake pipeline.

--skybox is a manifest reference only (written verbatim as skybox.equirect),
not fetched here: it may point at a small procedural sky
maps/tools/gen_sky.py generates, run separately after this script, or at a
real fetched equirect JPG (see README.md's Skybox section).

The shipped classic maps are converted by t2_to_source.py (Tribes 2) and
t1_to_source.py (Tribes 1), which place the real interior boxes.

--upsample <factor> (default 1, today's behaviour) bakes a smoother terrain
mesh by Catmull-Rom-resampling the source 256x256/8 m grid to a
(256-1)*factor+1/(8/factor m) grid before cropping -- see upsample_grid's
docstring.

Usage:
    python3 maps/tools/ter_to_source.py --mis Katabatic.mis --ter Katabatic.ter \\
        --name t2_katabatic --skybox skybox/katabatic_sky.png --out maps/t2_katabatic_source
"""
import argparse
import copy
import json
import math
import os
import re
import struct
import sys
import zlib
from dataclasses import dataclass, field

# --- Constants -----------------

TER_HEADER_BYTES = 1
TER_GRID_SIZE = 256
TER_HEIGHT_BYTES = TER_GRID_SIZE * TER_GRID_SIZE * 2
TER_HEIGHT_UNITS_PER_METER = 32.0

CELL_M = 8.0
CROP_MARGIN_M = 64.0

Z_STEP_MM = 1000.0 / TER_HEIGHT_UNITS_PER_METER  # 31.25: exact u16/32 m step
Z_ZERO_MM = 0.0

PEDESTAL_HALF_MM = [4000.0, 4000.0, 500.0]
PEDESTAL_Z_OFFSET_MM = 500.0
# Base-block half-extents ("just blocks for orientation"): a generic building, a tall thin tower and
# a
# flat landing pad, keyed by classify_interior's own three non-None kinds.
INTERIOR_HALF_MM = [12000.0, 12000.0, 5000.0]
TOWER_HALF_MM = [5000.0, 5000.0, 12000.0]
PAD_HALF_MM = [10000.0, 10000.0, 1500.0]
FLAG_Z_OFFSET_MM = 1000.0
# Spawn box geometry ("always at least 50 m behind the own flag"): a rectangle behind each flag
# rather
# than an edge-to-edge strip, since a classic map often has a lot of room past the play field.
SPAWN_BOX_ACROSS_FRACTION = 0.25  # half-width across the base axis, as a fraction of L
SPAWN_BOX_REAR_FRACTION = 0.25  # rear edge behind the flag, as a fraction of L
SPAWN_BOX_MIN_BEHIND_M = 50.0  # front edge, at least this far behind the flag
# A Tribes 2 bridge span's stand-in deck (a fixed 60 x 12 x 1.5 m deck): the
# .mis gives only position + yaw, so a fixed deck stands in.
BRIDGE_HALF_MM = [30000.0, 6000.0, 750.0]
FLAG_SELF_CHECK_TOLERANCE_M = 2.0
SKYBOX_FACE_SIZE = 512

# Height decode for the --heightmap-png route: the pack's green channel alone, at an UNMEASURED
# metres-per-unit scale -- the pack normalises height per map, and there is
# no .mis/.ter for this route to read a true scale from (see
# read_heightmap_png's docstring). Chosen to give a plausible Tribes 2
# elevation range -- a seed, not a measurement.
HEIGHTMAP_PNG_METRES_PER_UNIT = (20.0 * 256.0 / 255.0 + 1.0) / TER_HEIGHT_UNITS_PER_METER

# --heightmap-png route (a .mis-less heightmap-only pack): a stand-in for the real mission's own
# SW-corner
# origin and MissionArea, since neither exists for this input. The origin
# matches the T2 convention this same map's true TerrainBlock.position would
# most likely have used (Katabatic's own, is "typically -1024 -1024 0"); the mission area is the
# full grid's own
# (256 - 1) * CELL_M vertex-to-vertex extent shrunk by CROP_MARGIN_M on every
# side, so crop_grid's own margin restores that same extent -- crop_grid's
# own sample-count convention then reads back 255 samples per axis, not the
# source 256, since a span of (256 - 1) * CELL_M literally spans 255 cells;
# the one far-edge row/column this drops falls inside CROP_MARGIN_M either
# way, never clamped. See maps/tools/README.md.
HEIGHTMAP_PNG_TERRAIN_ORIGIN_M = (-1024.0, -1024.0, 0.0)
# Engineering seed, no design source: how far in from the map edge the stub
# flag sits, as a fraction of the grid. Picked to clear the crop margin with
# room to spare; not tuned against any real T2 base placement.
HEIGHTMAP_PNG_FLAG_BAND_FRACTION = 0.15

# --heightmap-png16 (Tribes 1) / --r16 (Tribes: Ascend) routes: both decode a
# 16-bit level grid to metres via levels_to_heights.
PNG16_MAX = 65535


class ConverterError(ValueError):
    """A mission/terrain file failed validation (bad squareSize, wrong flag
    count, missing block, ...). main() reports this and exits 2."""


# --- .ter -------------------------------------------------------------------


def read_ter(data, header_bytes=TER_HEADER_BYTES):
    """Decodes a Tribes 2 .ter heightfield.

    \\pre `data` is the raw file bytes; `header_bytes >= 0`.
    \\detail Bytes `header_bytes .. header_bytes + 131072` are 256x256
    little-endian u16 samples, row-major, height in metres = value / 32.
    Returns a 256-row list of 256-float lists, `heights[row][col]`.
    \\throws ValueError if `data` is shorter than `header_bytes + 131072`.
    """
    min_bytes = header_bytes + TER_HEIGHT_BYTES
    if len(data) < min_bytes:
        raise ValueError(
            "ter file too short: {} bytes, need >= {}".format(len(data), min_bytes))
    heights = [[0.0] * TER_GRID_SIZE for _ in range(TER_GRID_SIZE)]
    offset = header_bytes
    for row in range(TER_GRID_SIZE):
        for col in range(TER_GRID_SIZE):
            value = struct.unpack_from("<H", data, offset)[0]
            heights[row][col] = value / TER_HEIGHT_UNITS_PER_METER
            offset += 2
    return heights


# --- --heightmap-png (a .mis-less heightmap-only pack) ------------------------


def read_heightmap_png(path):
    """Decodes a heightmap-only Tribes 2 pack image: a 256x256 8-bit RGB PNG
    whose green channel alone is the height. Height in metres = G *
    HEIGHTMAP_PNG_METRES_PER_UNIT, row-major, `heights[row][col]` -- same
    row/column convention as read_ter (row 0 is whichever edge the .ter's own
    row 0 is; the convention is south, and this
    route does not reorder rows, so a transposed/mirrored read shows up as a flag on the wrong
    side; see maps/tools/README.md).

    \\detail R is not a height high byte (unlike read_ter's little-endian u16): G rises
    smoothly with height while R is a coarse copy of G, roughly `round(G * 20 / 255)`, so
    treating R as a high byte would inject spurious 256-unit (8 m) risers into an otherwise
    smooth slope. The encoding is the 8-bit G
    channel alone; this pack normalises height per map (a Tribes 2 modding
    convention, so different maps' packs are not on a shared absolute
    scale), and there is no `.mis`/`.ter` for this route to read a true
    scale from, so HEIGHTMAP_PNG_METRES_PER_UNIT is a SEED with no ground
    truth -- chosen only to give a plausible Tribes 2
    elevation range, not a measured pack scale. Getting the real scale
    would need the `.mis`/`.ter` route instead (see maps/tools/README.md).
    Blue mirrors red on every pixel of the three classic maps' own PNGs
    (verified on a real pack); this is checked here as a pack-format sanity
    check only -- red and blue play no part in the height decode.

    \\pre Pillow is installed (`pip install pillow`) -- only this input route
    needs it; the rest of this script, including the --mis/--ter route, stays
    pure stdlib.
    \\throws ValueError if Pillow is not importable, if the image does not
    decode to exactly TER_GRID_SIZE x TER_GRID_SIZE, or if any pixel's blue
    channel does not equal its red (the pack-format sanity check above).
    """
    try:
        from PIL import Image
    except ImportError as e:
        raise ValueError(
            "Pillow is required for --heightmap-png (pip install pillow); the --mis/--ter "
            "route does not need it ({})".format(e))
    image = Image.open(path).convert("RGB")
    width, height = image.size
    if width != TER_GRID_SIZE or height != TER_GRID_SIZE:
        raise ValueError("heightmap PNG {} is {}x{}, expected {}x{}".format(
            path, width, height, TER_GRID_SIZE, TER_GRID_SIZE))
    pixels = image.load()
    heights = [[0.0] * TER_GRID_SIZE for _ in range(TER_GRID_SIZE)]
    for row in range(TER_GRID_SIZE):
        for col in range(TER_GRID_SIZE):
            r, g, b = pixels[col, row]
            if b != r:
                raise ValueError(
                    "heightmap PNG {} pixel (col {}, row {}) has blue {} != red {}; this route "
                    "assumes the pack's blue channel mirrors its red (a pack-format sanity "
                    "check, not part of the height decode -- see read_heightmap_png's "
                    "docstring)".format(path, col, row, b, r))
            heights[row][col] = g * HEIGHTMAP_PNG_METRES_PER_UNIT
    return heights


def read_heightmap_png16(path):
    """Decodes a 16-bit grayscale PNG heightmap (the Tribes 1 pack) into raw
    integer levels.

    \\pre Pillow is installed (lazy import, this route only).
    \\detail Returns `levels[row][col]`, ints in [0, 65535], row 0 = the
    image's top row. A 257x257 image is trimmed to 256x256 after checking
    that row 256 equals row 0 and column 256 equals column 0 (the T1 pack's
    wrap sample); any other size is returned unchanged (non-square allowed).
    \\throws ValueError if Pillow is missing, the image is not 16-bit
    grayscale (mode "I;16"/"I"), or a 257x257 image's wrap row/column
    differs.
    """
    try:
        from PIL import Image
    except ImportError as e:
        raise ValueError(
            "Pillow is required for --heightmap-png16 (pip install pillow); the --mis/--ter and "
            "--r16 routes do not need it ({})".format(e))
    image = Image.open(path)
    if image.mode not in ("I;16", "I;16B", "I"):
        raise ValueError(
            "heightmap PNG {} has mode {}, expected 16-bit grayscale (I;16/I)".format(
                path, image.mode))
    width, height = image.size
    pixels = image.load()
    levels = [[int(pixels[col, row]) for col in range(width)] for row in range(height)]
    if width == 257 and height == 257:
        if levels[0] != levels[256]:
            raise ValueError(
                "heightmap PNG {} is 257x257 but row 256 != row 0 (expected the T1 pack's wrap "
                "sample)".format(path))
        col0 = [levels[row][0] for row in range(257)]
        col256 = [levels[row][256] for row in range(257)]
        if col0 != col256:
            raise ValueError(
                "heightmap PNG {} is 257x257 but column 256 != column 0 (expected the T1 pack's "
                "wrap sample)".format(path))
        levels = [row[:256] for row in levels[:256]]
    return levels


def read_r16(data, width, height):
    """Decodes a raw little-endian u16 heightmap (the Tribes: Ascend pack).

    \\pre `width >= 2`, `height >= 2`.
    \\detail Returns `levels[row][col]` ints, row 0 = the first `width`
    samples of the file. Pure stdlib.
    \\throws ValueError if `len(data) != width * height * 2`.
    """
    expected = width * height * 2
    if len(data) != expected:
        raise ValueError(
            "r16 data is {} bytes, expected {} for {}x{}".format(
                len(data), expected, width, height))
    levels = [[0] * width for _ in range(height)]
    offset = 0
    for row in range(height):
        for col in range(width):
            levels[row][col] = struct.unpack_from("<H", data, offset)[0]
            offset += 2
    return levels


def levels_to_heights(levels, lo_m, hi_m, normalise=False):
    """Maps integer levels to metres, `lo_m + t * (hi_m - lo_m)`.

    \\pre `hi_m >= lo_m`; `levels` rectangular, values in [0, 65535].
    \\detail `t = v / 65535` when `normalise` is False (route C: the source
    is already normalised); `t = (v - vmin) / (vmax - vmin)` over the grid's
    own min/max when True (route D), with `vmax == vmin` giving `lo_m`
    everywhere. Returns floats, same shape.
    \\throws ValueError if `hi_m < lo_m`.
    """
    if hi_m < lo_m:
        raise ValueError("--height-range-m LO HI needs LO <= HI, got {} {}".format(lo_m, hi_m))
    span = hi_m - lo_m
    if normalise:
        flat = [v for row in levels for v in row]
        vmin = min(flat)
        vmax = max(flat)
        if vmax == vmin:
            return [[lo_m for _v in row] for row in levels]
        vrange = vmax - vmin
        return [[lo_m + (v - vmin) / vrange * span for v in row] for row in levels]
    return [[lo_m + v / PNG16_MAX * span for v in row] for row in levels]


def flip_rows(grid):
    """Returns `grid` with its row order reversed (row 0 becomes the last row).
    Pure; any rectangular list-of-lists."""
    return list(reversed(grid))


def choose_base_axis(heights):
    """Picks a stand-in "base axis" for a heightmap that carries no .mis (no
    authored flag positions to derive one from): whichever world axis (x or
    y) has the larger elevation contrast between its two outer
    HEIGHTMAP_PNG_FLAG_BAND_FRACTION bands.

    \\pre `heights` is rectangular (rows x cols, rows, cols >= 2); a square grid is not required.
    \\detail Band size per axis is `round(len_along_axis *
    HEIGHTMAP_PNG_FLAG_BAND_FRACTION)`, min 1. Row means (one per row,
    averaged across columns) and column means (one per column, averaged
    across rows) each yield a contrast: the absolute difference between the
    mean of the first band's rows/columns and the mean of the last band's.
    Returns "x" when the column contrast is strictly greater than the row
    contrast, "y" otherwise (the tie-break, so a perfectly flat or symmetric
    heightmap still picks a deterministic axis).
    """
    rows = len(heights)
    cols = len(heights[0]) if rows else 0
    row_band = max(1, int(round(rows * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    col_band = max(1, int(round(cols * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    row_means = [sum(heights[row]) / cols for row in range(rows)]
    col_means = [sum(heights[row][col] for row in range(rows)) / rows for col in range(cols)]
    row_contrast = abs(sum(row_means[-row_band:]) / row_band - sum(row_means[:row_band]) / row_band)
    col_contrast = abs(sum(col_means[-col_band:]) / col_band - sum(col_means[:col_band]) / col_band)
    return "x" if col_contrast > row_contrast else "y"


def stub_mission_from_heightmap(heights, origin_m=None, cell_m=CELL_M):
    """Builds a stand-in Mission for a grid with no .mis: no MissionArea, no
    FlagStand, no InteriorInstance to read.

    \\pre `heights` rectangular `rows x cols`, rows, cols >= 2, metres,
    `heights[row][col]`; `cell_m > 0`.
    \\detail `origin_m=None` centres the grid on the world origin:
    `(-(cols-1)*cell_m/2, -(rows-1)*cell_m/2, 0)`; an explicit origin (the
    --heightmap-png route passes HEIGHTMAP_PNG_TERRAIN_ORIGIN_M) is used as
    the SW corner instead. `square_size_m = cell_m`. `area_m` is the grid's
    own vertex-to-vertex extent (`(cols - 1) * cell_m` by `(rows - 1) *
    cell_m` -- `N - 1` cells span `N` samples, the same convention
    crop_grid/build_manifest use for a cropped grid's own extent) shrunk by
    CROP_MARGIN_M on every edge, so crop_grid's own margin restores exactly
    the full terrain, lossless and never clamped. One flag per team is
    placed on the map's south/west edge (team 1) and north/east edge (team
    2), HEIGHTMAP_PNG_FLAG_BAND_FRACTION of the grid in from that edge, on
    whichever world axis choose_base_axis(heights) picks; the cross-axis
    coordinate is the grid's own centre column/row (`cols // 2` /
    `rows // 2`) for both flags, so the two are exactly equidistant from the
    map centre by construction. A flag's z is read directly off `heights` at
    its cell (self-consistent, since there is no independently authored z to
    check it against -- `main` re-samples it once more from the actually
    cropped grid before the usual self-check, which then always agrees). No
    interiors.
    """
    rows = len(heights)
    cols = len(heights[0]) if rows else 0
    if origin_m is None:
        ox = -(cols - 1) * cell_m / 2.0
        oy = -(rows - 1) * cell_m / 2.0
        oz = 0.0
    else:
        ox, oy, oz = origin_m

    row_band = max(1, int(round(rows * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    col_band = max(1, int(round(cols * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    full_extent_x_m = (cols - 1) * cell_m
    full_extent_y_m = (rows - 1) * cell_m
    area_m = (ox + CROP_MARGIN_M, oy + CROP_MARGIN_M,
              full_extent_x_m - 2.0 * CROP_MARGIN_M, full_extent_y_m - 2.0 * CROP_MARGIN_M)

    axis = choose_base_axis(heights)
    mid_col = cols // 2
    mid_row = rows // 2

    def world_x(col):
        return ox + col * cell_m

    def world_y(row):
        return oy + row * cell_m

    if axis == "y":
        lo_index = row_band // 2
        hi_index = rows - row_band // 2
        row1, col1 = lo_index, mid_col
        row2, col2 = hi_index, mid_col
    else:
        lo_index = col_band // 2
        hi_index = cols - col_band // 2
        row1, col1 = mid_row, lo_index
        row2, col2 = mid_row, hi_index

    flags = [
        (1, world_x(col1), world_y(row1), heights[row1][col1]),
        (2, world_x(col2), world_y(row2), heights[row2][col2]),
    ]
    return Mission(terrain_origin_m=(ox, oy, oz), square_size_m=cell_m, area_m=area_m, flags=flags,
                   interiors=[])


# --- .mis --------------------------------------------------------------------

_BLOCK_OPEN_RE = re.compile(r"new\s+(\w+)\s*\(([^)]*)\)\s*\{")
_FIELD_RE = re.compile(r'(\w+)\s*=\s*"([^"]*)"\s*;')
_TEAM_GROUP_RE = re.compile(r"^team([12])$", re.IGNORECASE)


def _iter_blocks(text):
    """Yields (class_name, object_name, start, end, body) for every
    `new Class(name) { ... }` block in `text`, at any nesting depth, tracking
    brace depth from the block's own opening brace to find its matching
    close.

    \\detail `start`/`end` are the block's own character offsets in `text`
    (`start` at "new", `end` just past the matching closing "}"), so a
    caller can recover nesting (an ancestor's span contains a descendant's)
    without building an explicit tree.
    """
    for m in _BLOCK_OPEN_RE.finditer(text):
        class_name = m.group(1)
        object_name = m.group(2).strip()
        depth = 1
        i = m.end()
        n = len(text)
        while depth > 0 and i < n:
            c = text[i]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
            i += 1
        body = text[m.end():i - 1]
        yield class_name, object_name, m.start(), i, body


def _fields_of(body):
    return dict(_FIELD_RE.findall(body))


def _enclosing_team(blocks, start, end):
    """Finds the team a nested block belongs to by its enclosing SimGroups.

    \\pre `blocks` is the full `list(_iter_blocks(text))` of the same
    mission; `start`/`end` are one block's own span within it (as yielded by
    `_iter_blocks`).
    \\detail Among every `SimGroup` block whose span contains `[start, end)`,
    picks the one with the smallest span (the innermost) whose object name
    matches `^team([12])$` case-insensitively (`SimGroup(Team1)`,
    `SimGroup(team2)`); a `SimGroup` ancestor that does not match this
    pattern (e.g. a base's own sub-group) is skipped in favour of a matching
    one further out. Returns `1` or `2`, or `None` if no enclosing `SimGroup`
    matches.
    """
    candidates = []
    for class_name, object_name, bstart, bend, _body in blocks:
        if class_name != "SimGroup":
            continue
        if bstart <= start and bend >= end:
            m = _TEAM_GROUP_RE.match(object_name)
            if m:
                candidates.append((bend - bstart, int(m.group(1))))
    if not candidates:
        return None
    candidates.sort(key=lambda c: c[0])
    return candidates[0][1]


@dataclass
class Mission:
    terrain_origin_m: tuple
    square_size_m: float
    area_m: tuple
    flags: list = field(default_factory=list)  # (team, x, y, z)
    interiors: list = field(default_factory=list)  # (x, y, z, yaw_deg, file)


def parse_mis(text, square_sizes=(8.0,)):
    """Parses a Tribes 2 .mis TorqueScript mission file.

    \\detail As before for TerrainBlock/MissionArea/InteriorInstance. A flag
    is an `Item` whose `dataBlock` lower-cases to "flag" or "flagstand"; its
    team is the item's own `team` field when present, else the innermost
    enclosing `SimGroup` whose object name matches `^team([12])$` ignoring
    case (`SimGroup(Team1)`, `SimGroup(team2)`); an item with neither is
    ignored. Nested groups are tracked by brace depth, so a flag inside
    `Team1 > MainBase1 > MainBase1Misc` is team 1. Item object names are
    irrelevant (`new Item()` is fine).
    \\pre `square_sizes`: the accepted TerrainBlock.squareSize values in
    metres; the default (8.0,) accepts only the 8 m grid.
    \\throws ValueError (ConverterError) if MissionArea or TerrainBlock is
    missing, squareSize is not in `square_sizes` (the message lists the
    accepted values), or the flags are not exactly one per team 1 and 2.

    \\detail Yaw sign: a `.mis`
    InteriorInstance's `rotation "0 0 1 <deg>"` angle is NOT the same sign as this converter's own
    world CCW yaw. Evidence: on `DangerousCrossing_nef.mis` the bridge deck pieces run along a
    measured direction of atan2(dy, dx) = -32.3 deg between their own positions, while their
    `rotation` field reads `"0 0 1 32.29"` -- the raw angle is the NEGATIVE of the true yaw. This
    parser returns the already-negated (world CCW) yaw for every InteriorInstance, for both listed
    rotation axes.
    """
    blocks = list(_iter_blocks(text))

    terrain_origin_m = None
    square_size_m = None
    area_m = None
    flags = []
    interiors = []

    for class_name, _object_name, start, end, body in blocks:
        fields = _fields_of(body)
        if class_name == "TerrainBlock":
            position = fields.get("position")
            if position is not None:
                terrain_origin_m = tuple(float(v) for v in position.split())
            square_size = fields.get("squareSize")
            if square_size is not None:
                square_size_m = float(square_size)
        elif class_name == "MissionArea":
            area = fields.get("area")
            if area is not None:
                area_m = tuple(float(v) for v in area.split())
        elif class_name == "Item":
            data_block = fields.get("dataBlock", "")
            if data_block.lower() in ("flag", "flagstand"):
                position = fields.get("position")
                if position is None:
                    continue
                team_field = fields.get("team")
                if team_field is not None:
                    team = int(float(team_field))
                else:
                    team = _enclosing_team(blocks, start, end)
                if team is None:
                    continue
                x, y, z = (float(v) for v in position.split())
                flags.append((team, x, y, z))
        elif class_name == "InteriorInstance":
            position = fields.get("position")
            rotation = fields.get("rotation")
            interior_file = fields.get("interiorFile", "")
            if position is not None and rotation is not None:
                x, y, z = (float(v) for v in position.split())
                ax, ay, az, deg = (float(v) for v in rotation.split())
                # Negated relative to the raw mission angle: see parse_mis's own \\detail above.
                if (ax, ay, az) == (0.0, 0.0, 1.0):
                    yaw_deg = -deg
                elif (ax, ay, az) == (0.0, 0.0, -1.0):
                    yaw_deg = deg
                else:
                    yaw_deg = 0.0
                interiors.append((x, y, z, yaw_deg, interior_file))

    if area_m is None:
        raise ConverterError("mission has no MissionArea block")
    if terrain_origin_m is None or square_size_m is None:
        raise ConverterError("mission has no TerrainBlock block")
    if square_size_m not in square_sizes:
        raise ConverterError("TerrainBlock.squareSize is {}, expected one of {}".format(
            square_size_m, ", ".join("{:g}".format(size) for size in square_sizes)))
    teams = sorted(f[0] for f in flags)
    if len(flags) != 2 or teams != [1, 2]:
        raise ConverterError(
            "mission must have exactly two flag stands, on teams 1 and 2; found {}".format(
                [f[0] for f in flags]))

    return Mission(terrain_origin_m=terrain_origin_m, square_size_m=square_size_m,
                   area_m=area_m, flags=flags, interiors=interiors)


# --- Upsample (bake-time smooth heightfield refinement: real smoothness through upscaling rather
# than smooth vertex normals) -----------------


def _catmull_rom_1d(values, factor):
    """Upsamples a 1D sequence at unit spacing into `(len(values) - 1) *
    factor + 1` samples at `1 / factor` spacing, via the cubic Catmull-Rom
    kernel (C1, interpolating).

    \\pre `len(values) >= 2`; `factor >= 1` an integer.
    \\detail For output index `j`, let `pos = j / factor`, `i = floor(pos)`,
    `t = pos - i`; the sample is `w0*p0 + w1*p1 + w2*p2 + w3*p3` with
    `p0..p3 = values[i-1..i+2]` and the four Catmull-Rom weights
    `w0 = -0.5t^3 + t^2 - 0.5t`, `w1 = 1.5t^3 - 2.5t^2 + 1`,
    `w2 = -1.5t^3 + 2t^2 + 0.5t`, `w3 = 0.5t^3 - 0.5t^2` (these sum to 1 for
    every t, and at t=0 reduce to (0, 1, 0, 0), so every output sample at
    `j = i * factor` equals `values[i]` exactly -- the kernel is
    interpolating, not merely approximating). An index outside `[0,
    len(values) - 1]` (p0 before the first sample, p3 after the last) CLAMPS
    to that edge sample rather than wrapping or linearly extrapolating; the
    one place this is visible is the first and last source cell, where a
    linear ramp's upsampled half-step is not exactly on the line (the
    clamped neighbour is not the true, off-grid extrapolated point) -- every
    interior cell is unaffected, since a real p0/p3 exists there.
    `factor == 1` returns `list(values)` (the identity upsample).
    """
    n = len(values)
    if factor == 1:
        return list(values)
    out_n = (n - 1) * factor + 1
    out = [0.0] * out_n
    for j in range(out_n):
        pos = j / factor
        i = int(math.floor(pos))
        if i > n - 2:
            i = n - 2
        t = pos - i
        p0 = values[max(0, i - 1)]
        p1 = values[i]
        p2 = values[min(n - 1, i + 1)]
        p3 = values[min(n - 1, i + 2)]
        w0 = -0.5 * t**3 + t**2 - 0.5 * t
        w1 = 1.5 * t**3 - 2.5 * t**2 + 1.0
        w2 = -1.5 * t**3 + 2.0 * t**2 + 0.5 * t
        w3 = 0.5 * t**3 - 0.5 * t**2
        out[j] = w0 * p0 + w1 * p1 + w2 * p2 + w3 * p3
    return out


def upsample_grid(heights, factor):
    """Bicubic (separable Catmull-Rom) upsample of a square heights grid.

    \\pre `heights` is `size x size` (metres, `heights[row][col]`), `size >=
    2`; `factor >= 1` an integer.
    \\detail Applies `_catmull_rom_1d` along columns (each row independently,
    growing every row from `size` to `(size - 1) * factor + 1` samples), then
    again along rows (each of those columns independently, growing the row
    count the same way) -- a separable 2D convolution; doing rows before
    columns gives the identical result, since 1D Catmull-Rom is linear and
    the two passes operate on independent axes. The returned `((size - 1) *
    factor + 1)`-square grid spans the SAME physical extent as `heights`
    (`(size - 1) * factor` new cells at `1 / factor` the spacing covers
    exactly `size - 1` old cells), and passes through every original sample
    at `(row * factor, col * factor)` exactly (`_catmull_rom_1d`'s t=0 case,
    in both passes). Both axes' edges clamp per `_catmull_rom_1d` -- no
    wraparound, no extrapolation past the grid. `factor == 1` returns a copy
    of `heights`, unchanged.
    """
    if factor == 1:
        return [list(row) for row in heights]
    cols_upsampled = [_catmull_rom_1d(row, factor) for row in heights]
    new_cols = len(cols_upsampled[0])
    size = len(heights)
    new_rows = (size - 1) * factor + 1
    grid = [[0.0] * new_cols for _ in range(new_rows)]
    for col in range(new_cols):
        column = [cols_upsampled[row][col] for row in range(size)]
        upsampled_column = _catmull_rom_1d(column, factor)
        for row, value in enumerate(upsampled_column):
            grid[row][col] = value
    return grid


# --- Crop ---------------------------------------------------------------------


def crop_grid(heights, mission, source_cell_m=None, output_cell_m=CELL_M, factor=1, wrap=False):
    """Crops `heights` (a `read_ter`-shaped grid, `source_cell_m` metres per
    cell) to the mission's playable area, expanded by CROP_MARGIN_M on every
    side and snapped to `output_cell_m` cells.

    \\pre `source_cell_m` (metres per `heights` cell; `None`, the default,
    uses `mission.square_size_m` -- the .ter/.mis native 8 m grid) and
    `output_cell_m` (metres per cropped-grid cell; CELL_M, 8 m, by default)
    let a caller crop an already-`upsample_grid`-refined `heights` (finer
    spacing than the mission's own) into an equally fine output grid by
    passing both as the refined spacing; `factor` (an integer >= 1, the same
    factor `upsample_grid` was given) must accompany them. `output_cell_m`
    is a whole multiple of `source_cell_m` for the vertex guarantee below
    (otherwise samples still start on a vertex but later ones may fall
    between vertices and round to the nearest). With `wrap` True, `heights`
    holds exactly one period of the terrain (a 256-square .ter), and an
    out-of-range index repeats with that period, `len(heights)` rows and
    `len(heights[0])` columns.
    \\detail The per-axis sample
    count is `(base - 1) * factor + 1`, where `base = round(span /
    mission.square_size_m)` is the factor=1 sample count -- the
    same "(N - 1) * factor + 1" rule `upsample_grid` itself applies to the
    raw grid -- rather than `round(span / output_cell_m)` independently:
    `mission.area_m` (e.g. `stub_mission_from_heightmap`'s) is sized in
    `mission.square_size_m` units, so re-deriving the sample count at a
    DIFFERENT `output_cell_m` would silently pad one extra clamped-edge row
    and column whenever `output_cell_m != mission.square_size_m` (`factor ==
    1` reproduces `round(span / output_cell_m)` exactly, since `base` IS
    that count and `factor` is 1). The samples never fall between `heights`
    vertices: per axis, the west (south) sample `c - (cols - 1) / 2 *
    output_cell_m` (`c` the MissionArea's centre on that axis) is moved to the nearest `heights` vertex `origin + k *
    source_cell_m` (by less than half a source cell, ties towards +x / +y),
    and grid cell (row, col) samples the terrain at world `(x0 + col *
    output_cell_m, y0 + row * output_cell_m)` from that snapped corner
    `(x0, y0)` -- row 0 is the south (min-y) edge, col 0 the west (min-x)
    edge. When `output_cell_m` is a whole multiple of `source_cell_m` (every
    caller passes them equal), every sample is exactly one `heights` vertex,
    so neighbouring output samples are distinct source samples whatever the
    parity of the count. A sample index outside `heights` (each axis
    independently; `heights` need not be square -- e.g. a 529x585 .r16) is
    clamped to that edge's value when `wrap` is False, and taken modulo the
    axis's sample count when `wrap` is True (a Torque terrain repeats with
    that period in both directions, so `heights` must then hold exactly one
    period, as a 256-square .ter does), never an error. Returns `(grid_u16,
    origin_m)`; `origin_m` is the centre of the snapped samples, `(x0 +
    (cols - 1) / 2 * output_cell_m, y0 + (rows - 1) / 2 * output_cell_m)`,
    within half a source cell of the MissionArea's centre;
    `grid_u16[row][col] = clamp(round(h * TER_HEIGHT_UNITS_PER_METER), 0,
    65535)`, `h` the sampled height in metres (Python's round, half to
    even).
    """
    ax, ay, aw, ah = mission.area_m
    ox, oy, _oz = mission.terrain_origin_m
    cell = source_cell_m if source_cell_m is not None else mission.square_size_m

    span_x = aw + 2.0 * CROP_MARGIN_M
    span_y = ah + 2.0 * CROP_MARGIN_M
    cols_base = int(round(span_x / mission.square_size_m))
    rows_base = int(round(span_y / mission.square_size_m))
    cols = (cols_base - 1) * factor + 1
    rows = (rows_base - 1) * factor + 1

    def snapped_start(centre, count, origin):
        k = (centre - (count - 1) / 2.0 * output_cell_m - origin) / cell
        return origin + math.floor(k + 0.5) * cell

    def source_index(world, origin, size):
        index = int(round((world - origin) / cell))
        if wrap:
            return index % size
        return max(0, min(size - 1, index))

    x0 = snapped_start(ax + aw / 2.0, cols, ox)
    y0 = snapped_start(ay + ah / 2.0, rows, oy)

    terrain_rows = len(heights)
    terrain_cols = len(heights[0]) if terrain_rows else 0
    grid = [[0] * cols for _ in range(rows)]
    for row in range(rows):
        src_row = source_index(y0 + row * output_cell_m, oy, terrain_rows)
        for col in range(cols):
            src_col = source_index(x0 + col * output_cell_m, ox, terrain_cols)
            height_m = heights[src_row][src_col]
            level = int(round(height_m * TER_HEIGHT_UNITS_PER_METER))
            grid[row][col] = max(0, min(65535, level))

    return grid, (x0 + (cols - 1) / 2.0 * output_cell_m, y0 + (rows - 1) / 2.0 * output_cell_m)


def sample_grid_height_m(grid, origin_m, x_m, y_m, cell_m=CELL_M):
    """Bilinear-free nearest-cell height (metres) at world `(x_m, y_m)`,
    sampling the same `grid`/`origin_m` crop_grid produced (row 0 = south,
    col 0 = west, centred on `origin_m`, `cell_m` metres per cell -- pass
    the same `output_cell_m` crop_grid was given). Clamps to the grid
    edge."""
    rows = len(grid)
    cols = len(grid[0]) if rows else 0
    ox, oy = origin_m
    col = (x_m - ox) / cell_m + (cols - 1) / 2.0
    row = (y_m - oy) / cell_m + (rows - 1) / 2.0
    col_i = max(0, min(cols - 1, int(round(col))))
    row_i = max(0, min(rows - 1, int(round(row))))
    return grid[row_i][col_i] / TER_HEIGHT_UNITS_PER_METER


# --- Spawn boxes ----------------------------------------------------------------


def spawn_boxes(area, flags, min_behind):
    """One spawn rectangle behind each flag, replacing spawn_strips.

    \\pre `area` is `(x, y, w, h)`; `flags` holds exactly one `(team, x, y, z)` for team 1 and one
    for team 2, all in the same units as `min_behind` (metres from build_manifest, millimetres
    from rezone_manifest); `SPAWN_BOX_REAR_FRACTION * L > min_behind` where L is the flag-to-flag
    distance, else ValueError.
    \\detail Axis = x when |dx| >= |dy| else y (d = flag2 - flag1). For a team with own flag f and
    enemy flag e, s = sign(e - f) along the axis: the box runs along the axis from
    f - s * SPAWN_BOX_REAR_FRACTION * L (rear) to f - s * min_behind (front), and across it
    f +- SPAWN_BOX_ACROSS_FRACTION * L, intersected with `area`. ValueError when the clipped box is
    thinner than 1 unit in either dimension. Returns {1: poly, 2: poly}, each
    [(x0, y0), (x1, y0), (x1, y1), (x0, y1)] with x0 < x1 and y0 < y1.
    """
    ax, ay, aw, ah = area
    by_team = {team: (x, y) for team, x, y, _z in flags}
    x1, y1 = by_team[1]
    x2, y2 = by_team[2]
    dx, dy = x2 - x1, y2 - y1
    length = math.hypot(dx, dy)
    axis_is_x = abs(dx) >= abs(dy)

    if SPAWN_BOX_REAR_FRACTION * length <= min_behind:
        raise ValueError(
            "spawn_boxes: SPAWN_BOX_REAR_FRACTION * L ({}) must exceed min_behind ({})".format(
                SPAWN_BOX_REAR_FRACTION * length, min_behind))

    if axis_is_x:
        axis_lo, axis_hi = ax, ax + aw
        cross_lo, cross_hi = ay, ay + ah
    else:
        axis_lo, axis_hi = ay, ay + ah
        cross_lo, cross_hi = ax, ax + aw

    def rect_poly(x0, y0, x1_, y1_):
        return [(x0, y0), (x1_, y0), (x1_, y1_), (x0, y1_)]

    boxes = {}
    for team, other in ((1, 2), (2, 1)):
        fx, fy = by_team[team]
        ex, ey = by_team[other]
        f_axis = fx if axis_is_x else fy
        e_axis = ex if axis_is_x else ey
        f_cross = fy if axis_is_x else fx
        s = 1.0 if e_axis - f_axis >= 0.0 else -1.0

        rear = f_axis - s * SPAWN_BOX_REAR_FRACTION * length
        front = f_axis - s * min_behind
        box_axis_lo = min(rear, front)
        box_axis_hi = max(rear, front)
        box_cross_lo = f_cross - SPAWN_BOX_ACROSS_FRACTION * length
        box_cross_hi = f_cross + SPAWN_BOX_ACROSS_FRACTION * length

        clipped_axis_lo = max(box_axis_lo, axis_lo)
        clipped_axis_hi = min(box_axis_hi, axis_hi)
        clipped_cross_lo = max(box_cross_lo, cross_lo)
        clipped_cross_hi = min(box_cross_hi, cross_hi)
        if clipped_axis_hi - clipped_axis_lo < 1.0 or clipped_cross_hi - clipped_cross_lo < 1.0:
            raise ValueError(
                "spawn_boxes: team {}'s clipped spawn box is thinner than 1 unit".format(team))

        if axis_is_x:
            boxes[team] = rect_poly(clipped_axis_lo, clipped_cross_lo, clipped_axis_hi,
                                    clipped_cross_hi)
        else:
            boxes[team] = rect_poly(clipped_cross_lo, clipped_axis_lo, clipped_cross_hi,
                                    clipped_axis_hi)

    return boxes


def read_png_size(path):
    """(cols, rows) from a PNG's IHDR (bytes 16..24, big-endian), the only thing --rezone needs
    from the heightmap. \\throws ValueError on a file without the PNG signature."""
    with open(path, "rb") as f:
        header = f.read(24)
    if len(header) < 24 or header[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("{}: not a PNG file".format(path))
    width, height = struct.unpack(">II", header[16:24])
    return width, height


def unsample_grid(levels, factor, offset):
    """The samples of `levels` (rows of u16 levels, `levels[row][col]`) at rows and columns
    `offset, offset + factor, ...` up to the last index minus `offset`.

    \\pre `factor >= 2`; `0 <= offset < factor`; `levels` rectangular with `W` columns and `H`
    rows; `(W - 1 - 2 * offset) % factor == 0` and `(H - 1 - 2 * offset) % factor == 0`. Raises
    ValueError naming the first failed condition otherwise.
    \\detail Returns `(H - 1 - 2 * offset) // factor + 1` rows of `(W - 1 - 2 * offset) // factor
    + 1` values, `result[r][c] == levels[offset + r * factor][offset + c * factor]`, values
    unchanged. So with `offset == 0` it inverts `upsample_grid`'s sample placement (originals at
    multiples of `factor`), and a grid cropped so that originals sit at `offset` is recovered
    without its outermost `offset` rings.
    """
    if factor < 2:
        raise ValueError("unsample: factor {} must be >= 2".format(factor))
    if offset < 0 or offset >= factor:
        raise ValueError("unsample: offset {} must satisfy 0 <= offset < factor {}".format(
            offset, factor))
    height = len(levels)
    width = len(levels[0]) if height else 0
    if height == 0 or width == 0 or any(len(row) != width for row in levels):
        raise ValueError("unsample: grid must be rectangular and non-empty")
    if width - 1 - 2 * offset < 0 or (width - 1 - 2 * offset) % factor != 0:
        raise ValueError("unsample: width {}: (W - 1 - 2 * offset) must be a non-negative "
                         "multiple of factor {}".format(width, factor))
    if height - 1 - 2 * offset < 0 or (height - 1 - 2 * offset) % factor != 0:
        raise ValueError("unsample: height {}: (H - 1 - 2 * offset) must be a non-negative "
                         "multiple of factor {}".format(height, factor))
    return [[levels[row][col] for col in range(offset, width - offset, factor)]
            for row in range(offset, height - offset, factor)]


def unsample_manifest(manifest, factor):
    """`manifest` with `cell_size_mm` multiplied by `factor` and `refine` (1 when absent)
    multiplied by `factor`; every other key and the key order unchanged. Returns a new dict.

    \\pre `manifest["cell_size_mm"]` a positive int; `refine`, when present, a positive int;
    exactly one entry in `manifest["layers"]`. Raises ValueError otherwise.
    \\detail An absent `refine` is inserted right after `cell_size_mm`.
    """
    def positive_int(value):
        return isinstance(value, int) and not isinstance(value, bool) and value > 0

    if not positive_int(manifest.get("cell_size_mm")):
        raise ValueError("unsample: manifest cell_size_mm must be a positive int")
    if "refine" in manifest and not positive_int(manifest["refine"]):
        raise ValueError("unsample: manifest refine must be a positive int")
    layers = manifest.get("layers")
    if not isinstance(layers, list) or len(layers) != 1:
        raise ValueError("unsample: manifest must have exactly one layer")
    refine = manifest.get("refine", 1) * factor
    result = {}
    for key, value in manifest.items():
        if key == "cell_size_mm":
            result[key] = value * factor
            if "refine" not in manifest:
                result["refine"] = refine
        elif key == "refine":
            result[key] = refine
        else:
            result[key] = copy.deepcopy(value)
    return result


def rezone_manifest(manifest, cols, rows):
    """The manifest dict with its team-1 and team-2 spawn zones replaced by spawn_boxes over the
    map's own extent, other zones kept.

    \\pre `manifest["objectives"]` has exactly one flag_stand for team 1 and one for team 2 (else
    ValueError); `manifest["cell_size_mm"]` present; cols, rows >= 2.
    \\detail area = (-w/2, -h/2, w, h) mm with w = (cols - 1) * cell_size_mm, h likewise (map_compile's
    fence-post extent, centred on the origin); flags are the objectives' position_mm x/y;
    min_behind = SPAWN_BOX_MIN_BEHIND_M * 1000. Zones with team 1 or 2 are removed, the two new
    polygon zones appended as {"shape": "polygon", "points_mm": [...], "team": t} in team order;
    every other zone is kept in place. Pure: returns a new dict, the input is not mutated.
    """
    cell_size_mm = manifest["cell_size_mm"]
    width_mm = (cols - 1) * cell_size_mm
    depth_mm = (rows - 1) * cell_size_mm
    area = (-width_mm / 2.0, -depth_mm / 2.0, width_mm, depth_mm)

    flags = []
    for objective in manifest.get("objectives", []):
        if objective.get("kind") != "flag_stand":
            continue
        team = objective.get("team")
        if team not in (1, 2):
            continue
        x_mm, y_mm, z_mm = objective["position_mm"]
        flags.append((team, x_mm, y_mm, z_mm))
    if sorted(team for team, _x, _y, _z in flags) != [1, 2]:
        raise ValueError(
            "rezone_manifest: manifest.objectives must have exactly one flag_stand for team 1 "
            "and one for team 2")

    boxes = spawn_boxes(area, flags, SPAWN_BOX_MIN_BEHIND_M * 1000.0)

    out = copy.deepcopy(manifest)
    zones = [z for z in out.get("spawn_zones", []) if z.get("team") not in (1, 2)]
    for team in (1, 2):
        points_mm = [[x, y] for x, y in boxes[team]]
        zones.append({"shape": "polygon", "points_mm": points_mm, "team": team})
    out["spawn_zones"] = zones
    return out


# --- Manifest ------------------------------------------------------------------


def classify_interior(interior_file):
    """Maps an InteriorInstance's file name to a block class.

    \\detail Lower-cased basename (path and extension stripped): containing
    "rock" or "spir" -> None; "brdg" or "bridge" -> "bridge"; "towr" or
    "tower" -> "tower"; "vpad" -> "pad"; anything else -> "building". Checked
    in that order (a "rocktower" is None, a "rockbridge" is None).
    """
    stem = os.path.splitext(os.path.basename(interior_file))[0].lower()
    if "rock" in stem or "spir" in stem:
        return None
    if "brdg" in stem or "bridge" in stem:
        return "bridge"
    if "towr" in stem or "tower" in stem:
        return "tower"
    if "vpad" in stem:
        return "pad"
    return "building"


def interior_half_mm(kind):
    """`"tower"` -> TOWER_HALF_MM, `"pad"` -> PAD_HALF_MM, `"building"` ->
    INTERIOR_HALF_MM, `"bridge"` -> BRIDGE_HALF_MM; copies, never the module
    list. \\throws KeyError otherwise."""
    if kind == "tower":
        return list(TOWER_HALF_MM)
    if kind == "pad":
        return list(PAD_HALF_MM)
    if kind == "building":
        return list(INTERIOR_HALF_MM)
    if kind == "bridge":
        return list(BRIDGE_HALF_MM)
    raise KeyError(kind)


def build_manifest(name, mission, grid, origin_m, skybox_path, cell_m=CELL_M):
    """Builds the JSON-ready manifest dict for a converted map.

    \\pre `cell_m` (metres per `grid` cell; CELL_M, 8 m, by default) matches
    the `output_cell_m` `grid` was cropped at -- pass the same finer spacing
    used with an upsample_grid-refined grid.
    \\detail `grid`/`origin_m` are crop_grid's output; `skybox_path` is
    written verbatim as `skybox.equirect`. One `flag_stand` objective and one
    ground-relative pedestal box (PEDESTAL_HALF_MM) per team, positioned at
    the flag's (grid-local) x/y and, for the objective, terrain height (from
    `grid`) plus FLAG_Z_OFFSET_MM; one box per interior anywhere on the map
    whose `classify_interior` is not None (rocks and spires are skipped; no
    radius filter): ground-relative for "tower"/"pad"/"building"
    (`half_mm` from `interior_half_mm`, `center_mm` z the half-extent's own
    z, so the box sits on the ground), absolute-z and NOT ground-relative
    for "bridge" (`center_mm` z the mission's own interior z in millimetres
    -- a bridge spans a chasm, so ground_relative would sink the deck to the
    chasm floor), yawed per `mission.interiors`'s resolved `yaw_deg`; the
    two spawn_boxes zones (SPAWN_BOX_MIN_BEHIND_M in metres), computed over
    the grid's own vertex-to-vertex extent (`(cols - 1) * cell_m` by
    `(rows - 1) * cell_m` -- matching map_compile_lib's `width_m`/`depth_m`,
    an (N - 1)-cells-per-N-samples heightfield, not an N-cells one) so every
    zone vertex stays inside the baked map; `mirror` "none"; a single
    heightmap layer named `"<name>_layer0.png"` decoded at `z_zero_mm 0`,
    `z_step_mm` Z_STEP_MM (31.25, the exact u16/32 m step); `cell_size_mm`
    `round(cell_m * 1000)` (map_compile_lib's `cell_size_mm` is a JSON
    integer millimetre pitch).
    """
    rows = len(grid)
    cols = len(grid[0]) if rows else 0
    ox, oy = origin_m

    def local_mm(x_m, y_m):
        return (x_m - ox) * 1000.0, (y_m - oy) * 1000.0

    objectives = []
    structures = []
    for team, fx, fy, _fz in sorted(mission.flags, key=lambda f: f[0]):
        lx_mm, ly_mm = local_mm(fx, fy)
        ground_m = sample_grid_height_m(grid, origin_m, fx, fy, cell_m=cell_m)
        objectives.append({
            "kind": "flag_stand",
            "team": team,
            "position_mm": [lx_mm, ly_mm, ground_m * 1000.0 + FLAG_Z_OFFSET_MM],
        })
        structures.append({
            "kind": "box",
            "center_mm": [lx_mm, ly_mm, PEDESTAL_Z_OFFSET_MM],
            "half_mm": list(PEDESTAL_HALF_MM),
            "ground_relative": True,
        })

    for ix, iy, iz, yaw_deg, ifile in mission.interiors:
        kind = classify_interior(ifile)
        if kind is None:
            continue
        half_mm = interior_half_mm(kind)
        lx_mm, ly_mm = local_mm(ix, iy)
        if kind == "bridge":
            # A bridge spans a chasm: absolute mission z, never ground_relative (which would sink
            # the deck to the chasm floor).
            structure = {
                "kind": "box",
                "center_mm": [lx_mm, ly_mm, iz * 1000.0],
                "half_mm": half_mm,
                "ground_relative": False,
            }
        else:
            structure = {
                "kind": "box",
                "center_mm": [lx_mm, ly_mm, half_mm[2]],
                "half_mm": half_mm,
                "ground_relative": True,
            }
        if yaw_deg != 0.0:
            structure["yaw_deg"] = yaw_deg
        structures.append(structure)

    crop_w = (cols - 1) * cell_m
    crop_h = (rows - 1) * cell_m
    crop_area = (ox - crop_w / 2.0, oy - crop_h / 2.0, crop_w, crop_h)
    boxes = spawn_boxes(crop_area, mission.flags, SPAWN_BOX_MIN_BEHIND_M)
    spawn_zones = []
    for team in (1, 2):
        points_mm = []
        for px, py in boxes[team]:
            lx_mm, ly_mm = local_mm(px, py)
            points_mm.append([lx_mm, ly_mm])
        spawn_zones.append({"shape": "polygon", "points_mm": points_mm, "team": team})

    manifest = {
        "name": name,
        "cell_size_mm": int(round(cell_m * 1000.0)),
        "mirror": "none",
        "layers": [{
            "heightmap": "{}_layer0.png".format(name),
            "z_zero_mm": Z_ZERO_MM,
            "z_step_mm": Z_STEP_MM,
        }],
        "structures": structures,
        "spawn_zones": spawn_zones,
        "objectives": objectives,
        "skybox": {
            "equirect": skybox_path,
            "face_size": SKYBOX_FACE_SIZE,
            "yaw_deg": 0.0,
        },
    }
    return manifest


# --- PNG I/O (stdlib-only, matches maps/*_source/gen_*.py's writer) -----------


def write_png16(path, grid):
    """Writes `grid` (row 0 = south, u16 samples) as a 16-bit grayscale PNG,
    rows written north-to-south (grid row 0 written LAST) so
    map_compile_lib's flip-on-load reproduces `grid`'s row order exactly."""
    height = len(grid)
    width = len(grid[0]) if height else 0

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", width, height, 16, 0, 0, 0, 0)
    raw = b"".join(
        b"\x00" + b"".join(struct.pack(">H", grid[height - 1 - row][col]) for col in range(width))
        for row in range(height)
    )
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


# --- CLI -----------------------------------------------------------------------


def _self_check_flags(mission, grid, origin_m, cell_m=CELL_M,
                       tolerance_m=FLAG_SELF_CHECK_TOLERANCE_M):
    for team, fx, fy, fz in mission.flags:
        ground_m = sample_grid_height_m(grid, origin_m, fx, fy, cell_m=cell_m)
        if abs(ground_m - fz) > tolerance_m:
            print(
                "ter_to_source: self-check failed for team {} flag: terrain height {:.2f} m, "
                "flag z {:.2f} m (mission position), more than {} m apart".format(
                    team, ground_m, fz, tolerance_m),
                file=sys.stderr)
            return False
    return True


# ISSUE 26-09-04-04 ter_to_source.py: PNG16 input and upsample test
def main(argv=None):
    """CLI. Exit 0 on success, 2 on any usage/validation/self-check error
    (message on stderr). Route selection: exactly one of --mis+--ter,
    --heightmap-png, --heightmap-png16, --r16 (+--r16-size W H);
    --height-range-m LO HI required by the png16 and r16 routes and rejected
    by the others; --mis allowed with --heightmap-png16 (mission metadata)
    and rejected with --r16/--heightmap-png; --cell-m must equal the .mis
    squareSize when a .mis is read; --upsample >= 1; --flag-tolerance-m > 0;
    --flip-rows reverses the source rows before cropping. Writes
    `<name>.json` + `<name>_layer0.png`.

    --rezone <manifest.json> is a separate mode, exclusive with every route flag and with
    --name/--skybox/--out: reads the manifest, sizes its layer 0 PNG via read_png_size (path
    resolved relative to the manifest), rewrites its team-1/2 spawn zones via rezone_manifest, and
    writes the manifest back in place (indent 2, trailing newline), printing both boxes. Exit 2
    with a message on any ValueError (including a malformed manifest) or when combined with a
    route flag or --name/--skybox/--out.

    --unsample <manifest.json> [--factor F] [--offset O] is a separate mode, exclusive with every
    route flag, --rezone and --name/--skybox/--out: reads the manifest and its single layer's
    16-bit heightmap (read_heightmap_png16, path relative to the manifest), writes the heightmap
    in place reduced by unsample_grid(F, O) and the manifest via unsample_manifest(F) (indent 2,
    trailing newline), and prints the old and new grid and cell. Exit 2 with one line on stderr
    for a bad argument, a failed precondition or a heightmap that is not 16-bit grayscale, leaving
    both files untouched.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mis", help="path to the .mis mission file (route A, with --ter; or "
                                       "route C, with --heightmap-png16)")
    parser.add_argument("--ter", help="path to the .ter heightfield file (route A, with --mis)")
    parser.add_argument("--heightmap-png", dest="heightmap_png",
                        help="path to a 256x256 heightmap-only PNG (route B, no .mis) -- Pillow "
                             "required")
    parser.add_argument("--heightmap-png16", dest="heightmap_png16",
                        help="path to a 16-bit grayscale PNG heightmap (route C, the Tribes 1 "
                             "pack) -- Pillow required; needs --height-range-m; --mis optional")
    parser.add_argument("--r16", help="path to a raw little-endian u16 heightmap (route D, the "
                                       "Tribes: Ascend pack) -- needs --r16-size and "
                                       "--height-range-m")
    parser.add_argument("--r16-size", dest="r16_size", type=int, nargs=2, metavar=("W", "H"),
                        help="--r16's width and height in samples")
    parser.add_argument("--height-range-m", dest="height_range_m", type=float, nargs=2,
                        metavar=("LO", "HI"),
                        help="metres a route C/D heightmap's level range maps to")
    parser.add_argument("--cell-m", dest="cell_m", type=float, default=CELL_M,
                        help="source sample pitch in metres (default {}): the stub-mission "
                             "routes' own Mission.square_size_m, and checked against a .mis's own "
                             "squareSize when one is read".format(CELL_M))
    parser.add_argument("--flip-rows", dest="flip_rows", action="store_true",
                        help="reverse the source grid's row order right after reading, before "
                             "cropping -- for a source whose row 0 is north")
    parser.add_argument("--name", help="the map's short name, e.g. t2_katabatic (required unless "
                                       "--rezone)")
    parser.add_argument("--skybox",
                        help="skybox equirect path, relative to --out (e.g. skybox/katabatic_sky.png "
                             "for a gen_sky.py-generated sky, or skybox/<asset>.jpg for a fetched "
                             "Poly Haven equirect) (required unless --rezone)")
    parser.add_argument("--out", help="output directory (<name>_source) (required unless --rezone)")
    parser.add_argument("--rezone", metavar="MANIFEST_JSON",
                        help="rewrite an existing manifest's team-1/2 spawn zones from its own "
                             "objectives + heightmap size, in place; exclusive with every route "
                             "flag and with --name/--skybox/--out")
    parser.add_argument("--unsample", metavar="MANIFEST_JSON",
                        help="keep every --factor-th sample from --offset of an existing map's "
                             "single layer heightmap and multiply its manifest's cell_size_mm and "
                             "refine by --factor, in place; exclusive with every route flag, "
                             "--rezone and --name/--skybox/--out")
    parser.add_argument("--factor", type=int, default=2,
                        help="--unsample's sample stride (default 2)")
    parser.add_argument("--offset", type=int, default=0,
                        help="--unsample's index of the first kept row and column (default 0)")
    parser.add_argument("--upsample", type=int, default=1,
                        help="bake-time smooth heightfield refinement factor (default 1, today's "
                             "behaviour): the source 256x256 grid at 8 m is resampled by Catmull-Rom "
                             "to (256 - 1) * factor + 1 samples at 8 / factor m before cropping -- "
                             "see upsample_grid's docstring")
    parser.add_argument("--ter-header-bytes", dest="ter_header_bytes", type=int,
                        default=TER_HEADER_BYTES,
                        help="byte offset of the .ter's height samples (route A only, default {}) "
                             "-- see read_ter's docstring".format(TER_HEADER_BYTES))
    parser.add_argument("--flag-tolerance-m", dest="flag_tolerance_m", type=float,
                        default=FLAG_SELF_CHECK_TOLERANCE_M,
                        help="max metres between a flag's authored z and the cropped terrain's own "
                             "height under it before the self-check fails (default {})".format(
                                 FLAG_SELF_CHECK_TOLERANCE_M))
    args = parser.parse_args(argv)

    has_ter = args.ter is not None
    has_mis = args.mis is not None
    has_png = args.heightmap_png is not None
    has_png16 = args.heightmap_png16 is not None
    has_r16 = args.r16 is not None
    has_other = args.name is not None or args.skybox is not None or args.out is not None

    if args.unsample is not None:
        if (has_ter or has_mis or has_png or has_png16 or has_r16 or has_other
                or args.rezone is not None):
            print("ter_to_source: --unsample is exclusive with every route flag, --rezone and "
                  "--name/--skybox/--out", file=sys.stderr)
            return 2
        try:
            with open(args.unsample, "r") as f:
                manifest = json.load(f)
            unsampled = unsample_manifest(manifest, args.factor)
            manifest_dir = os.path.dirname(os.path.abspath(args.unsample))
            heightmap_path = os.path.join(manifest_dir, manifest["layers"][0]["heightmap"])
            levels = read_heightmap_png16(heightmap_path)
            grid = unsample_grid(levels[::-1], args.factor, args.offset)
        except (ValueError, KeyError, TypeError, OSError, json.JSONDecodeError) as e:
            print("ter_to_source: --unsample: {}".format(e), file=sys.stderr)
            return 2
        write_png16(heightmap_path, grid)
        with open(args.unsample, "w") as f:
            json.dump(unsampled, f, indent=2)
            f.write("\n")
        print("grid {} x {} -> {} x {}, cell_size_mm {} -> {}, refine {} -> {}".format(
            len(levels[0]), len(levels), len(grid[0]), len(grid), manifest["cell_size_mm"],
            unsampled["cell_size_mm"], manifest.get("refine", 1), unsampled["refine"]))
        return 0

    if args.rezone is not None:
        if has_ter or has_mis or has_png or has_png16 or has_r16 or has_other:
            print("ter_to_source: --rezone is exclusive with every route flag and with "
                  "--name/--skybox/--out", file=sys.stderr)
            return 2
        try:
            with open(args.rezone, "r") as f:
                manifest = json.load(f)
            manifest_dir = os.path.dirname(os.path.abspath(args.rezone))
            heightmap_path = os.path.join(manifest_dir, manifest["layers"][0]["heightmap"])
            cols, rows = read_png_size(heightmap_path)
            rezoned = rezone_manifest(manifest, cols, rows)
        except (ValueError, KeyError, OSError, json.JSONDecodeError) as e:
            print("ter_to_source: --rezone: {}".format(e), file=sys.stderr)
            return 2
        with open(args.rezone, "w") as f:
            json.dump(rezoned, f, indent=2)
            f.write("\n")
        zones_by_team = {z["team"]: z["points_mm"] for z in rezoned["spawn_zones"]
                         if z.get("team") in (1, 2)}
        for team in (1, 2):
            print("team {} spawn box: {}".format(team, zones_by_team[team]))
        return 0

    if args.name is None or args.skybox is None or args.out is None:
        print("ter_to_source: --name, --skybox and --out are all required unless --rezone is "
              "given", file=sys.stderr)
        return 2

    if sum([has_ter, has_png, has_png16, has_r16]) != 1:
        print("ter_to_source: pass exactly one of --mis+--ter, --heightmap-png, "
              "--heightmap-png16, --r16", file=sys.stderr)
        return 2
    if has_ter and not has_mis:
        print("ter_to_source: --ter needs --mis", file=sys.stderr)
        return 2
    if has_mis and not has_ter and not has_png16:
        print("ter_to_source: --mis needs --ter (route A) or --heightmap-png16 (route C)",
              file=sys.stderr)
        return 2
    if has_mis and (has_png or has_r16):
        print("ter_to_source: --mis is rejected with --heightmap-png/--r16", file=sys.stderr)
        return 2
    if has_r16 and args.r16_size is None:
        print("ter_to_source: --r16 needs --r16-size W H", file=sys.stderr)
        return 2
    if (has_png16 or has_r16) and args.height_range_m is None:
        print("ter_to_source: --heightmap-png16/--r16 need --height-range-m LO HI",
              file=sys.stderr)
        return 2
    if (has_ter or has_png) and args.height_range_m is not None:
        print("ter_to_source: --height-range-m is rejected with --mis+--ter/--heightmap-png",
              file=sys.stderr)
        return 2
    if args.upsample < 1:
        print("ter_to_source: --upsample must be a positive integer", file=sys.stderr)
        return 2
    if args.flag_tolerance_m <= 0:
        print("ter_to_source: --flag-tolerance-m must be positive", file=sys.stderr)
        return 2

    resnap_flags_after_crop = False
    mission = None
    try:
        if has_ter:
            with open(args.mis, "r", encoding="utf-8", errors="replace") as f:
                mis_text = f.read()
            with open(args.ter, "rb") as f:
                ter_data = f.read()
            mission = parse_mis(mis_text)
            heights = read_ter(ter_data, header_bytes=args.ter_header_bytes)
        elif has_png:
            heights = read_heightmap_png(args.heightmap_png)
            mission = stub_mission_from_heightmap(heights, origin_m=HEIGHTMAP_PNG_TERRAIN_ORIGIN_M)
            resnap_flags_after_crop = True
        elif has_png16:
            levels = read_heightmap_png16(args.heightmap_png16)
            heights = levels_to_heights(levels, args.height_range_m[0], args.height_range_m[1],
                                        normalise=False)
            if has_mis:
                with open(args.mis, "r", encoding="utf-8", errors="replace") as f:
                    mis_text = f.read()
                mission = parse_mis(mis_text)
            else:
                mission = stub_mission_from_heightmap(heights, cell_m=args.cell_m)
                resnap_flags_after_crop = True
        else:
            with open(args.r16, "rb") as f:
                r16_data = f.read()
            levels = read_r16(r16_data, args.r16_size[0], args.r16_size[1])
            heights = levels_to_heights(levels, args.height_range_m[0], args.height_range_m[1],
                                        normalise=True)
            mission = stub_mission_from_heightmap(heights, cell_m=args.cell_m)
            resnap_flags_after_crop = True
    except ValueError as e:
        print("ter_to_source: {}".format(e), file=sys.stderr)
        return 2

    mis_was_read = has_ter or (has_png16 and has_mis)
    if mis_was_read and args.cell_m != mission.square_size_m:
        print("ter_to_source: --cell-m {} does not match the .mis squareSize {}".format(
            args.cell_m, mission.square_size_m), file=sys.stderr)
        return 2

    if args.flip_rows:
        heights = flip_rows(heights)

    # The upsample factor never changes the mission's own world-metre
    # geometry (flags, area, spawn strips) -- only the heightfield's own
    # cell pitch, applied to the raw grid before crop_grid samples it, and
    # threaded through as crop_grid/sample_grid_height_m/build_manifest's
    # cell_m so the cropped grid and the manifest's cell_size_mm both carry
    # the finer spacing.
    cell_m = mission.square_size_m / args.upsample
    if args.upsample != 1:
        heights = upsample_grid(heights, args.upsample)

    grid, origin_m = crop_grid(heights, mission, source_cell_m=cell_m, output_cell_m=cell_m,
                               factor=args.upsample)
    if resnap_flags_after_crop:
        # No independently authored z exists for a stub mission (see
        # stub_mission_from_heightmap); re-sample it from the actually
        # cropped grid so the self-check below compares like with like.
        mission.flags = [
            (team, fx, fy, sample_grid_height_m(grid, origin_m, fx, fy, cell_m=cell_m))
            for team, fx, fy, _fz in mission.flags]
    if not _self_check_flags(mission, grid, origin_m, cell_m=cell_m,
                             tolerance_m=args.flag_tolerance_m):
        return 2

    manifest = build_manifest(args.name, mission, grid, origin_m, args.skybox, cell_m=cell_m)

    os.makedirs(args.out, exist_ok=True)
    write_png16(os.path.join(args.out, "{}_layer0.png".format(args.name)), grid)
    with open(os.path.join(args.out, "{}.json".format(args.name)), "w") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print("wrote {}.json + {}_layer0.png ({}x{}) to {}".format(
        args.name, args.name, len(grid[0]), len(grid), args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
