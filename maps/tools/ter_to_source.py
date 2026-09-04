#!/usr/bin/env python3
"""Converts a freeware Tribes 2 mission (.mis TorqueScript + .ter heightfield)
into this engine's authorable map source: a 16-bit grayscale PNG heightmap
layer plus a JSON manifest (flag-stand objectives, pedestal/base-block
structures, per-team spawn-zone strips, a skybox reference).

Pure stdlib, like maps/*_source/gen_*.py, for the --mis/--ter route. The
--heightmap-png route (a .mis-less heightmap-only pack) needs Pillow, imported
lazily so it stays the only route that does. See maps/tools/README.md for
where to obtain either input and the full fetch-to-bake pipeline.

--skybox is a manifest reference only (written verbatim as skybox.equirect),
not fetched here: katabatic_t2/raindance_t2 now point it at a small
procedural sky maps/tools/gen_sky.py generates (a fetched Poly Haven photo
never read as a convincing sky dome for those two, 2026-09-04 playtest),
run separately after this script; dangerous_crossing_t2/rolling_hills still
point it at a real fetched equirect JPG (see README.md's Skybox section).

--upsample <factor> (default 1, today's behaviour) bakes a smoother terrain
mesh by Catmull-Rom-resampling the source 256x256/8 m grid to a
(256-1)*factor+1/(8/factor m) grid before cropping -- see upsample_grid's
docstring, and docs/ISSUES.md "Tribes 2 terrain is faceted".

Usage:
    python3 maps/tools/ter_to_source.py --mis Katabatic.mis --ter Katabatic.ter \\
        --name katabatic_t2 --skybox skybox/katabatic_sky.png --out maps/katabatic_t2_source
"""
import argparse
import json
import math
import os
import re
import struct
import sys
import zlib
from dataclasses import dataclass, field

# --- Constants (docs/plans/PLAN-classic-maps.md "Numbers") -----------------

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
# Base-block half-extents (docs/plans/PLAN-classic-maps-t1-ta.md's Design,
# "just blocks for orientation"): a generic building, a tall thin tower and a
# flat landing pad, keyed by classify_interior's own three non-None kinds.
INTERIOR_HALF_MM = [12000.0, 12000.0, 5000.0]
TOWER_HALF_MM = [5000.0, 5000.0, 12000.0]
PAD_HALF_MM = [10000.0, 10000.0, 1500.0]
FLAG_Z_OFFSET_MM = 1000.0
SPAWN_STRIP_FRACTION = 0.10
FLAG_SELF_CHECK_TOLERANCE_M = 2.0
SKYBOX_FACE_SIZE = 512

# Height decode for the --heightmap-png route (ISSUES "Tribes 2 terrain is
# faceted", 2026-09-04): the pack's green channel alone, at an UNMEASURED
# metres-per-unit scale -- the pack normalises height per map, and there is
# no .mis/.ter for this route to read a true scale from (see
# read_heightmap_png's docstring for how the earlier, wrong decode was
# found). Chosen so the overall height range matches what that earlier
# (R * 256 + G) / 32 decode produced -- a seed, not a measurement.
HEIGHTMAP_PNG_METRES_PER_UNIT = (20.0 * 256.0 / 255.0 + 1.0) / TER_HEIGHT_UNITS_PER_METER

# --heightmap-png route (a .mis-less heightmap-only pack; ISSUES "Classic-maps
# engine-half leftovers" (d)): a stand-in for the real mission's own SW-corner
# origin and MissionArea, since neither exists for this input. The origin
# matches the T2 convention this same map's true TerrainBlock.position would
# most likely have used (Katabatic's own, per PLAN-classic-maps.md's Design,
# is "typically -1024 -1024 0"); the mission area is the full grid's own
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
    row 0 is; PLAN-classic-maps.md's Design fixes that to south, and this
    route does not reorder rows, so a transposed/mirrored read shows up at
    the playtest's "check the flag on YOUR side" step, per
    maps/tools/README.md).

    \\detail 2026-09-04: an earlier decode read height = (R * 256 + G) / 32,
    treating R as the height's high byte the way read_ter's little-endian u16
    does. That was wrong -- inspecting a real pack row showed G rising
    smoothly with height while R never wraps the way a genuine high byte
    would; R is instead a coarse copy of G, roughly `round(G * 20 / 255)`,
    so every R step the (R * 256 + G) formula injected a spurious 256-unit
    (8 m) riser into an otherwise smooth slope -- exactly the terraced-
    staircase symptom this decode fixes. The true encoding is the 8-bit G
    channel alone; this pack normalises height per map (a Tribes 2 modding
    convention, so different maps' packs are not on a shared absolute
    scale), and there is no `.mis`/`.ter` for this route to read a true
    scale from, so HEIGHTMAP_PNG_METRES_PER_UNIT is a SEED with no ground
    truth -- chosen only so the overall height range matches what the
    earlier (wrong) decode happened to produce (a plausible Tribes 2
    elevation range), not a measured pack scale. Getting the real scale
    would need the `.mis`/`.ter` route instead (see maps/tools/README.md).
    Blue mirrors red on every pixel of the three classic maps' own PNGs
    (verified 2026-09-04); this is checked here as a pack-format sanity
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


def choose_base_axis(heights):
    """Picks a stand-in "base axis" for a heightmap that carries no .mis (no
    authored flag positions to derive one from): whichever world axis (x or
    y) has the larger elevation contrast between its two outer
    HEIGHTMAP_PNG_FLAG_BAND_FRACTION bands.

    \\pre `heights` is square (TER_GRID_SIZE x TER_GRID_SIZE), metres,
    `heights[row][col]`.
    \\detail Row means (one per row, averaged across columns) and column
    means (one per column, averaged across rows) each yield a contrast: the
    absolute difference between the mean of the first band's rows/columns and
    the mean of the last band's. Returns "x" when the column contrast is
    strictly greater than the row contrast, "y" otherwise (the tie-break, so
    a perfectly flat or symmetric heightmap still picks a deterministic
    axis).
    """
    size = len(heights)
    band = max(1, int(round(size * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    row_means = [sum(heights[row]) / size for row in range(size)]
    col_means = [sum(heights[row][col] for row in range(size)) / size for col in range(size)]
    row_contrast = abs(sum(row_means[-band:]) / band - sum(row_means[:band]) / band)
    col_contrast = abs(sum(col_means[-band:]) / band - sum(col_means[:band]) / band)
    return "x" if col_contrast > row_contrast else "y"


def stub_mission_from_heightmap(heights, origin_m=HEIGHTMAP_PNG_TERRAIN_ORIGIN_M):
    """Builds a stand-in Mission for a heightmap that carries no .mis: no
    MissionArea, no FlagStand, no InteriorInstance to read.

    \\pre `heights` is square (TER_GRID_SIZE x TER_GRID_SIZE), metres,
    `heights[row][col]`, `origin_m` the block's SW corner (x, y, z) metres.
    \\detail `area_m` is the full grid's own vertex-to-vertex extent
    ((TER_GRID_SIZE - 1) * CELL_M per side -- TER_GRID_SIZE - 1 cells span
    TER_GRID_SIZE samples, the same convention crop_grid/build_manifest use
    for a cropped grid's own extent) shrunk by CROP_MARGIN_M on every edge,
    so crop_grid's own margin restores exactly the full terrain, lossless
    and never clamped. One flag per team
    is placed on the map's south/west edge (team 1) and north/east edge
    (team 2), HEIGHTMAP_PNG_FLAG_BAND_FRACTION of the grid in from that edge,
    on whichever world axis choose_base_axis(heights) picks; the cross-axis
    coordinate is the grid's own centre column/row for both flags, so the two
    are exactly equidistant from the map centre by construction. A flag's z
    is read directly off `heights` at its cell (self-consistent, since there
    is no independently authored z to check it against -- `main` re-samples
    it once more from the actually cropped grid before the usual self-check,
    which then always agrees). No interiors (the pack carries none).
    """
    size = len(heights)
    band = max(1, int(round(size * HEIGHTMAP_PNG_FLAG_BAND_FRACTION)))
    ox, oy, _oz = origin_m
    full_extent_m = (size - 1) * CELL_M
    area_m = (ox + CROP_MARGIN_M, oy + CROP_MARGIN_M, full_extent_m - 2.0 * CROP_MARGIN_M,
              full_extent_m - 2.0 * CROP_MARGIN_M)

    axis = choose_base_axis(heights)
    mid = size // 2
    lo_index = band // 2
    hi_index = size - band // 2

    def world_x(col):
        return ox + col * CELL_M

    def world_y(row):
        return oy + row * CELL_M

    if axis == "y":
        row1, col1 = lo_index, mid
        row2, col2 = hi_index, mid
    else:
        row1, col1 = mid, lo_index
        row2, col2 = mid, hi_index

    flags = [
        (1, world_x(col1), world_y(row1), heights[row1][col1]),
        (2, world_x(col2), world_y(row2), heights[row2][col2]),
    ]
    return Mission(terrain_origin_m=origin_m, square_size_m=CELL_M, area_m=area_m, flags=flags,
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


def parse_mis(text):
    """Parses a Tribes 2 .mis TorqueScript mission file.

    \\detail As before for TerrainBlock/MissionArea/InteriorInstance. A flag
    is an `Item` whose `dataBlock` lower-cases to "flag" or "flagstand"; its
    team is the item's own `team` field when present, else the innermost
    enclosing `SimGroup` whose object name matches `^team([12])$` ignoring
    case (`SimGroup(Team1)`, `SimGroup(team2)`); an item with neither is
    ignored. Nested groups are tracked by brace depth, so a flag inside
    `Team1 > MainBase1 > MainBase1Misc` is team 1. Item object names are
    irrelevant (`new Item()` is fine).
    \\throws ValueError (ConverterError) if MissionArea or TerrainBlock is
    missing, squareSize != 8, or the flags are not exactly one per team 1 and
    2.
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
                if (ax, ay, az) == (0.0, 0.0, 1.0):
                    yaw_deg = deg
                elif (ax, ay, az) == (0.0, 0.0, -1.0):
                    yaw_deg = -deg
                else:
                    yaw_deg = 0.0
                interiors.append((x, y, z, yaw_deg, interior_file))

    if area_m is None:
        raise ConverterError("mission has no MissionArea block")
    if terrain_origin_m is None or square_size_m is None:
        raise ConverterError("mission has no TerrainBlock block")
    if square_size_m != 8.0:
        raise ConverterError(
            "TerrainBlock.squareSize is {}, expected 8".format(square_size_m))
    teams = sorted(f[0] for f in flags)
    if len(flags) != 2 or teams != [1, 2]:
        raise ConverterError(
            "mission must have exactly two flag stands, on teams 1 and 2; found {}".format(
                [f[0] for f in flags]))

    return Mission(terrain_origin_m=terrain_origin_m, square_size_m=square_size_m,
                   area_m=area_m, flags=flags, interiors=interiors)


# --- Upsample (bake-time smooth heightfield refinement, docs/ISSUES.md
# "Tribes 2 terrain is faceted", developer decision 2026-09-04: "real
# smoothness through upscaling" over smooth vertex normals) -----------------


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


def crop_grid(heights, mission, source_cell_m=None, output_cell_m=CELL_M, factor=1):
    """Crops `heights` (a `read_ter`-shaped grid, `source_cell_m` metres per
    cell) to the mission's playable area, expanded by CROP_MARGIN_M on every
    side and snapped to `output_cell_m` cells.

    \\pre `source_cell_m` (metres per `heights` cell; `None`, the default,
    uses `mission.square_size_m` -- the .ter/.mis native 8 m grid) and
    `output_cell_m` (metres per cropped-grid cell; CELL_M, 8 m, by default)
    let a caller crop an already-`upsample_grid`-refined `heights` (finer
    spacing than the mission's own) into an equally fine output grid by
    passing both as the refined spacing; `factor` (an integer >= 1, the same
    factor `upsample_grid` was given) must accompany them.
    \\detail World origin (returned as `origin_m`) is the MissionArea's own
    centre `(area.x + area.w / 2, area.y + area.h / 2)`. The per-axis sample
    count is `(base - 1) * factor + 1`, where `base = round(span /
    mission.square_size_m)` is the factor=1 (today's) sample count -- the
    same "(N - 1) * factor + 1" rule `upsample_grid` itself applies to the
    raw grid -- rather than `round(span / output_cell_m)` independently:
    `mission.area_m` (e.g. `stub_mission_from_heightmap`'s) is sized in
    `mission.square_size_m` units, so re-deriving the sample count at a
    DIFFERENT `output_cell_m` would silently pad one extra clamped-edge row
    and column whenever `output_cell_m != mission.square_size_m` (`factor ==
    1` reproduces `round(span / output_cell_m)` exactly, since `base` IS
    that count and `factor` is 1). Grid cell (row, col) samples the terrain
    at world `(cx + (col - (cols - 1) / 2) * output_cell_m, cy + (row -
    (rows - 1) / 2) * output_cell_m)` -- row 0 is the south (min-y) edge,
    col 0 the west (min-x) edge -- rounded to the nearest `heights` cell (at
    `source_cell_m` spacing) and clamped to `heights`'s own extent on each
    axis (a crop point outside `heights` reads that edge's value, never an
    error). Returns `(grid_u16, origin_m)`; `grid_u16[row][col]` is a u16 in
    [0, 65535].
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

    cx = ax + aw / 2.0
    cy = ay + ah / 2.0

    terrain_size = len(heights)
    grid = [[0] * cols for _ in range(rows)]
    for row in range(rows):
        world_y = cy + (row - (rows - 1) / 2.0) * output_cell_m
        src_row = int(round((world_y - oy) / cell))
        src_row = max(0, min(terrain_size - 1, src_row))
        for col in range(cols):
            world_x = cx + (col - (cols - 1) / 2.0) * output_cell_m
            src_col = int(round((world_x - ox) / cell))
            src_col = max(0, min(terrain_size - 1, src_col))
            height_m = heights[src_row][src_col]
            level = int(round(height_m * TER_HEIGHT_UNITS_PER_METER))
            grid[row][col] = max(0, min(65535, level))

    return grid, (cx, cy)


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


# --- Spawn strips --------------------------------------------------------------


def spawn_strips(area, flags):
    """Ten-percent base-to-base spawn strips for a two-flag map.

    \\pre `area` is `(x, y, w, h)` in metres (the cropped map's own extent,
    world/local -- same units flags use); `flags` has exactly one entry per
    team 1 and team 2, `(team, x, y, z)`.
    \\detail `d`, the direction from team 1's flag to team 2's flag, snaps to
    whichever world axis (x or y) has the larger magnitude; team 2's strip is
    the SPAWN_STRIP_FRACTION slice of `area` at the `+d` edge (full width
    across the other axis), team 1's the mirrored slice at the `-d` edge.
    Returns `{1: polygon, 2: polygon}`, each polygon a 4-point
    `[(x, y), ...]` rectangle in the same units as `area`.
    """
    ax, ay, aw, ah = area
    by_team = {team: (x, y) for team, x, y, _z in flags}
    x1, y1 = by_team[1]
    x2, y2 = by_team[2]
    dx, dy = x2 - x1, y2 - y1

    def rect_poly(x0, y0, x1_, y1_):
        return [(x0, y0), (x1_, y0), (x1_, y1_), (x0, y1_)]

    if abs(dx) >= abs(dy):
        strip_w = aw * SPAWN_STRIP_FRACTION
        if dx >= 0:
            team2 = rect_poly(ax + aw - strip_w, ay, ax + aw, ay + ah)
            team1 = rect_poly(ax, ay, ax + strip_w, ay + ah)
        else:
            team2 = rect_poly(ax, ay, ax + strip_w, ay + ah)
            team1 = rect_poly(ax + aw - strip_w, ay, ax + aw, ay + ah)
    else:
        strip_h = ah * SPAWN_STRIP_FRACTION
        if dy >= 0:
            team2 = rect_poly(ax, ay + ah - strip_h, ax + aw, ay + ah)
            team1 = rect_poly(ax, ay, ax + aw, ay + strip_h)
        else:
            team2 = rect_poly(ax, ay, ax + aw, ay + strip_h)
            team1 = rect_poly(ax, ay + ah - strip_h, ax + aw, ay + ah)

    return {1: team1, 2: team2}


# --- Manifest ------------------------------------------------------------------


def classify_interior(interior_file):
    """Maps an InteriorInstance's file name to a block class.

    \\detail Lower-cased basename (path and extension stripped): containing
    "rock" or "spir" -> None; "brdg" or "bridge" -> None; "towr" or "tower"
    -> "tower"; "vpad" -> "pad"; anything else -> "building". Checked in that
    order (a "rocktower" is None).
    """
    stem = os.path.splitext(os.path.basename(interior_file))[0].lower()
    if "rock" in stem or "spir" in stem:
        return None
    if "brdg" in stem or "bridge" in stem:
        return None
    if "towr" in stem or "tower" in stem:
        return "tower"
    if "vpad" in stem:
        return "pad"
    return "building"


def interior_half_mm(kind):
    """`"tower"` -> TOWER_HALF_MM, `"pad"` -> PAD_HALF_MM, `"building"` ->
    INTERIOR_HALF_MM; copies, never the module list. \\throws KeyError
    otherwise."""
    if kind == "tower":
        return list(TOWER_HALF_MM)
    if kind == "pad":
        return list(PAD_HALF_MM)
    if kind == "building":
        return list(INTERIOR_HALF_MM)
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
    `grid`) plus FLAG_Z_OFFSET_MM; one ground-relative box per interior
    anywhere on the map whose `classify_interior` is not None (rocks,
    spires and bridges are skipped; no radius filter), `half_mm` from
    `interior_half_mm`, `center_mm` z the half-extent's own z (so the box
    sits on the ground when `ground_relative`), yawed per
    `mission.interiors`'s resolved `yaw_deg`; the two spawn_strips zones,
    computed over the grid's own vertex-to-vertex extent (`(cols - 1) *
    cell_m` by `(rows - 1) * cell_m` -- matching map_compile_lib's
    `width_m`/`depth_m`, an (N - 1)-cells-per-N-samples heightfield, not an
    N-cells one) so every zone vertex stays inside the baked map; `mirror`
    "none"; a single heightmap layer named `"<name>_layer0.png"` decoded at
    `z_zero_mm 0`, `z_step_mm` Z_STEP_MM (31.25, the exact u16/32 m step);
    `cell_size_mm` `round(cell_m * 1000)` (map_compile_lib's `cell_size_mm`
    is a JSON integer millimetre pitch).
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

    for ix, iy, _iz, yaw_deg, ifile in mission.interiors:
        kind = classify_interior(ifile)
        if kind is None:
            continue
        half_mm = interior_half_mm(kind)
        lx_mm, ly_mm = local_mm(ix, iy)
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
    strips = spawn_strips(crop_area, mission.flags)
    spawn_zones = []
    for team in (1, 2):
        points_mm = []
        for px, py in strips[team]:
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


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mis", help="path to the .mis mission file (with --ter)")
    parser.add_argument("--ter", help="path to the .ter heightfield file (with --mis)")
    parser.add_argument("--heightmap-png", dest="heightmap_png",
                        help="path to a 256x256 heightmap-only PNG (no .mis) -- Pillow required, "
                             "mutually exclusive with --mis/--ter")
    parser.add_argument("--name", required=True, help="the map's short name, e.g. katabatic_t2")
    parser.add_argument("--skybox", required=True,
                        help="skybox equirect path, relative to --out (e.g. skybox/katabatic_sky.png "
                             "for a gen_sky.py-generated sky, or skybox/<asset>.jpg for a fetched "
                             "Poly Haven equirect)")
    parser.add_argument("--out", required=True, help="output directory (<name>_source)")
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

    have_mis_ter = args.mis is not None and args.ter is not None
    have_one_of_mis_ter = args.mis is not None or args.ter is not None
    if args.heightmap_png is not None and have_one_of_mis_ter:
        print("ter_to_source: pass either --heightmap-png, or both --mis and --ter, not both",
              file=sys.stderr)
        return 2
    if args.heightmap_png is None and not have_mis_ter:
        print("ter_to_source: pass either --heightmap-png, or both --mis and --ter",
              file=sys.stderr)
        return 2
    if args.upsample < 1:
        print("ter_to_source: --upsample must be a positive integer", file=sys.stderr)
        return 2

    resnap_flags_after_crop = False
    try:
        if args.heightmap_png is not None:
            heights = read_heightmap_png(args.heightmap_png)
            mission = stub_mission_from_heightmap(heights)
            resnap_flags_after_crop = True
        else:
            with open(args.mis, "r", encoding="utf-8", errors="replace") as f:
                mis_text = f.read()
            with open(args.ter, "rb") as f:
                ter_data = f.read()
            mission = parse_mis(mis_text)
            heights = read_ter(ter_data, header_bytes=args.ter_header_bytes)
    except ValueError as e:
        print("ter_to_source: {}".format(e), file=sys.stderr)
        return 2

    # The upsample factor never changes the mission's own world-metre
    # geometry (flags, area, spawn strips) -- only the heightfield's own
    # cell pitch, applied to the raw 256x256 grid before crop_grid samples
    # it, and threaded through as crop_grid/sample_grid_height_m/
    # build_manifest's cell_m so the cropped grid and the manifest's
    # cell_size_mm both carry the finer spacing.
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
