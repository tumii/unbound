# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tribes: Ascend rocks and terrain sculpt for ta_to_source.py: the per-asset box cover of a rock
mesh, its placement per instance as tilted feature blocks, the support blocks under buildings
resting on a rock, and the merge of a level's sculpt mesh into the terrain heights. Pure stdlib
apart from mesh_fit and interior_solid. Lengths are metres in this engine's frame (x, y
horizontal, z up) unless a name says mm."""
import collections
import math
import re

import interior_solid
import mesh_fit

ROCK_FEATURE_MIN_RISE_M = 0.5
ROCK_CELLS_PER_EXTENT = 12
ROCK_MAX_CELL_M = 4.0
ROCK_COVER_FRACTION = 0.9
ROCK_REST_GAP_M = 1.0
SUPPORT_TOLERANCE_M = 0.5
SCULPT_RAISE_MIN_M = 0.5
CLIFF_RE = re.compile(r"cliff(?!bldg)", re.IGNORECASE)
SCULPT_CAVE_GAP_M = 2.5
SCULPT_MERGE_MAX_CAVE_FRACTION = 0.02
SCULPT_LAYER_MERGE_M = 1e-3
GIMBAL_EPS = 1e-9
BARYCENTRIC_EPS = 1e-9
DEGENERATE_EPS = 1e-12
MM_DECIMALS = 3


def importer_to_ours(p):
    """\\brief (x, y, z) importer map frame (metres, y up) -> (x, -z, y), this engine's frame."""
    return (p[0], -p[2], p[1])


def ours_to_importer(p):
    """\\brief The inverse of importer_to_ours: (x, y, z) in our frame -> (x, z, -y)."""
    return (p[0], p[2], -p[1])


def _world(m, p):
    """\\brief Point p (our frame, instance-local) placed by the row-major 3x4 importer matrix m,
    in our frame: importer_to_ours(M . ours_to_importer(p) + t)."""
    q = ours_to_importer(p)
    return importer_to_ours((m[0] * q[0] + m[1] * q[1] + m[2] * q[2] + m[3],
                             m[4] * q[0] + m[5] * q[1] + m[6] * q[2] + m[7],
                             m[8] * q[0] + m[9] * q[1] + m[10] * q[2] + m[11]))


def _frame(m):
    """\\brief (scales, rotation rows R, mirrored) of instance matrix m in our frame, R's first
    column negated when mirrored (as instance_frame states)."""
    origin = _world(m, (0.0, 0.0, 0.0))
    cols = []
    for k in range(3):
        e = [0.0, 0.0, 0.0]
        e[k] = 1.0
        w = _world(m, tuple(e))
        cols.append(tuple(w[i] - origin[i] for i in range(3)))
    scales = tuple(math.sqrt(sum(v * v for v in col)) for col in cols)
    r_cols = [tuple(v / scales[k] for v in cols[k]) for k in range(3)]
    a, b, c = r_cols
    det = (a[0] * (b[1] * c[2] - b[2] * c[1]) - b[0] * (a[1] * c[2] - a[2] * c[1])
           + c[0] * (a[1] * b[2] - a[2] * b[1]))
    mirrored = det < 0.0
    if mirrored:
        r_cols[0] = tuple(-v for v in r_cols[0])
    rows = tuple(tuple(r_cols[col][row] for col in range(3)) for row in range(3))
    return scales, rows, mirrored


def instance_frame(m):
    """\\brief (scales, (yaw_deg, pitch_deg, roll_deg), mirrored) of a bundle instance matrix.
    \\pre m: 12 floats, row-major 3x4 (M | t) in the importer frame; M's columns orthogonal (no
    shear) and non-zero.
    \\detail Columns L e_k of the linear part in our frame (importer_to_ours . M .
    ours_to_importer), scales s_k = |L e_k| in our axes order, R = L diag(1/s); mirrored when
    det R < 0, then R's first column negated, so R is proper (det +1). Angles with R = Rz(yaw)
    Ry(pitch) Rx(roll): pitch = asin(-R[2][0]) in [-90, 90]; at |R[2][0]| > 1 - 1e-9 yaw =
    atan2(-R[0][1], R[1][1]) and roll = 0; else yaw = atan2(R[1][0], R[0][0]), roll =
    atan2(R[2][1], R[2][2]); yaw and roll in [-180, 180]. So classic_placement._rotation(yaw,
    pitch, roll) reproduces R within 1e-9. The identity gives ((1, 1, 1), (0, 0, 0), False)."""
    scales, r, mirrored = _frame(m)
    pitch = math.asin(max(-1.0, min(1.0, -r[2][0])))
    if abs(r[2][0]) > 1.0 - GIMBAL_EPS:
        yaw = math.atan2(-r[0][1], r[1][1])
        roll = 0.0
    else:
        yaw = math.atan2(r[1][0], r[0][0])
        roll = math.atan2(r[2][1], r[2][2])
    return scales, (math.degrees(yaw), math.degrees(pitch), math.degrees(roll)), mirrored


def _one_layer_grid(cells):
    """\\brief (interior_solid.VoxelGrid holding cells (i, j, k) with one empty cell of padding on
    every side, the absolute index of its cell (0, 0, 0))."""
    lo = [min(c[k] for c in cells) - 1 for k in range(3)]
    dims = tuple(max(c[k] for c in cells) + 2 - lo[k] for k in range(3))
    data = bytearray(dims[0] * dims[1] * dims[2])
    for c in cells:
        i, j, k = c[0] - lo[0], c[1] - lo[1], c[2] - lo[2]
        data[(k * dims[1] + j) * dims[0] + i] = 1
    return interior_solid.VoxelGrid(tuple(lo), dims, 1, data), lo


def _cell_set(box):
    """\\brief The cells (i, j, k) of the half-open cell range box (i0, i1, j0, j1, k0, k1)."""
    return frozenset((i, j, k) for i in range(box[0], box[1]) for j in range(box[2], box[3])
                     for k in range(box[4], box[5]))


# ISSUE 26-12-15-07 Large TA cliffs still read as stacked boxes
# ISSUE 26-12-15-20 Drydock frame cost regressed after the diagonal fit regeneration
def asset_cover(positions, indices, s_max):
    """\\brief The box cover of one rock mesh asset in its own frame: [(centre, half)] in metres,
    local axes = importer_to_ours of the mesh's axes.
    \\pre positions (flat x, y, z importer floats) and indices (triangles) form a mesh with at
    least one triangle; s_max > 0 is the largest axis scale among the instances that use it.
    \\detail cell = min(E / ROCK_CELLS_PER_EXTENT, ROCK_MAX_CELL_M / s_max), E the largest local
    extent; the triangles are taken in cell units from the local minimum lo. cells: when
    mesh_fit.mesh_components of the whole asset's triangles has at least one open component,
    the column fill of S = mesh_fit.mesh_cells(triangles) over the whole asset (closed
    components included): for each (i, j) holding a cell of S, every (i, j, k) with k from the
    least to the greatest k of S in that column; when every component is closed,
    mesh_fit.parity_cells, or mesh_fit.mesh_cells when that is empty. Candidates = the boxes of
    interior_solid.merge_boxes over every MERGE_ORDERS entry, in absolute cell indices,
    deduplicated and sorted ascending as (i0, i1, j0, j1, k0, k1); greedy: while the covered
    cells are fewer than ROCK_COVER_FRACTION x |cells|, take the candidate covering the most
    uncovered cells (the first in sorted order on ties), stopping when none adds a cell. Box
    (i0, i1, ...) becomes centre lo + cell ((i0 + i1) / 2, (j0 + j1) / 2, (k0 + k1) / 2), half
    cell ((i1 - i0) / 2, (j1 - j0) / 2, (k1 - k0) / 2); boxes in pick order.
    Properties: every box lies inside the cells' union; boxes do not repeat; the covered cell
    count >= ROCK_COVER_FRACTION x |cells| unless the candidates run out; deterministic. A cell
    counts when its centre is inside, so a box can reach up to cell / 2 past the mesh face on
    each side. A closed axis-aligned cube mesh gives one box equal to the cube's cell-rounded
    interior. The same cube with one vertical face removed fills every cell column of the cube,
    so its boxes' total volume is at least 0.85 of the cube's volume and one box holds the
    cube's centre. A closed cube plus an open horizontal sheet inside it (over part of its
    footprint) likewise fills every column of the cube, giving a total box volume of at least
    0.85 of the cube's volume. An empty cells set gives [] (only possible on the closed-only
    path, when parity and mesh_cells both give no cell)."""
    points = [importer_to_ours((positions[i], positions[i + 1], positions[i + 2]))
              for i in range(0, len(positions) - 2, 3)]
    lo = [min(p[k] for p in points) for k in range(3)]
    extent = max(max(p[k] for p in points) - lo[k] for k in range(3))
    cell = min(extent / ROCK_CELLS_PER_EXTENT, ROCK_MAX_CELL_M / s_max)
    triangles = [tuple(tuple((points[indices[i + v]][k] - lo[k]) / cell for k in range(3))
                       for v in range(3))
                 for i in range(0, len(indices) - 2, 3)]
    if mesh_fit.mesh_components(triangles)[1]:
        span = {}
        for i, j, k in mesh_fit.mesh_cells(triangles):
            k0, k1 = span.get((i, j), (k, k))
            span[(i, j)] = (min(k0, k), max(k1, k))
        cells = {(i, j, k) for (i, j), (k0, k1) in span.items() for k in range(k0, k1 + 1)}
    else:
        cells = set(mesh_fit.parity_cells(triangles))
        if not cells:
            cells = set(mesh_fit.mesh_cells(triangles))
    if not cells:
        return []
    grid, off = _one_layer_grid(cells)
    candidates = set()
    for order in interior_solid.MERGE_ORDERS:
        for b in interior_solid.merge_boxes(grid, order):
            candidates.add((b[0] + off[0], b[1] + off[0], b[2] + off[1], b[3] + off[1],
                            b[4] + off[2], b[5] + off[2]))
    boxes = [(b, _cell_set(b)) for b in sorted(candidates)]
    covered = set()
    picked = []
    while len(covered) < ROCK_COVER_FRACTION * len(cells):
        best = max(boxes, key=lambda bc: len(bc[1] - covered))
        if not best[1] - covered:
            break
        covered |= best[1]
        picked.append(best[0])
    return [((lo[0] + cell * (i0 + i1) / 2.0, lo[1] + cell * (j0 + j1) / 2.0,
              lo[2] + cell * (k0 + k1) / 2.0),
             (cell * (i1 - i0) / 2.0, cell * (j1 - j0) / 2.0, cell * (k1 - k0) / 2.0))
            for i0, i1, j0, j1, k0, k1 in picked]


def placed_boxes(cover, m):
    """\\brief The cover boxes placed by instance matrix m as world oriented boxes (centre, axes,
    half) in our frame, metres: centre the instance's world point of the local centre, axes the
    unit columns of instance_frame's R (first negated when mirrored), half (s_0 h_0, s_1 h_1,
    s_2 h_2). place_cover writes exactly these. Same order as cover.
    \\pre as place_cover."""
    scales, r, _mirrored = _frame(m)
    axes = tuple(tuple(r[row][col] for row in range(3)) for col in range(3))
    return [(_world(m, centre), axes, tuple(scales[k] * half[k] for k in range(3)))
            for centre, half in cover]


def place_cover(cover, m, to_manifest_mm):
    """\\brief The manifest box structures of `cover` placed by instance matrix m.
    \\pre cover as asset_cover returns; m as instance_frame takes; to_manifest_mm maps a point
    in our frame (metres) to manifest [x, y, z] mm.
    \\detail Per box of placed_boxes, in order: kind "box", center_mm = to_manifest_mm(centre),
    half_mm = (s_0 h_0, s_1 h_1, s_2 h_2) x 1000, yaw_deg/pitch_deg/roll_deg = instance_frame(m)'s
    angles (pitch_deg and roll_deg left out when they round to 0, the manifest default, as the
    map editor writes them), ground_relative false, every float rounded to three decimals. For
    every box and every local point q with |q_k| < 0.999 h_k, the placed box contains
    world(centre + q) (engine rule
    structureContainsPoint), and a point at local (1.001 h_0, 0, 0) is outside."""
    _scales, angles, _mirrored = instance_frame(m)
    yaw, pitch, roll = (round(a, MM_DECIMALS) for a in angles)
    tilt = {key: value for key, value in (("pitch_deg", pitch), ("roll_deg", roll)) if value != 0.0}
    return [dict({
        "kind": "box",
        "center_mm": [round(v, MM_DECIMALS) for v in to_manifest_mm(centre)],
        "half_mm": [round(h * 1000.0, MM_DECIMALS) for h in half],
        "yaw_deg": yaw,
    }, **tilt, ground_relative=False) for centre, _axes, half in placed_boxes(cover, m)]


def column_span(box, x, y):
    """\\brief (z0, z1), z0 <= z1, the part of the vertical line through (x, y) inside the
    oriented box `box` (centre, axes, half) as placed_boxes returns, or None when the line misses
    it. Inclusive at the faces.
    \\detail Slab intersection per local axis; a horizontal local axis (|z component| < 1e-12)
    whose slab the line lies outside misses the box."""
    centre, axes, half = box
    d = (x - centre[0], y - centre[1], -centre[2])
    t0, t1 = -math.inf, math.inf
    for a, h in zip(axes, half):
        p = d[0] * a[0] + d[1] * a[1] + d[2] * a[2]
        if abs(a[2]) < DEGENERATE_EPS:
            if abs(p) > h:
                return None
            continue
        lo_t, hi_t = (-h - p) / a[2], (h - p) / a[2]
        t0, t1 = max(t0, min(lo_t, hi_t)), min(t1, max(lo_t, hi_t))
        if t0 > t1:
            return None
    return t0, t1


def column_top(boxes, x, y):
    """\\brief The highest z of the vertical line through (x, y) inside any of `boxes` (as
    placed_boxes returns), or None when the line misses them all. Inclusive at the faces.
    \\detail The largest z1 of column_span over the boxes; exact for oriented boxes."""
    tops = [span[1] for span in (column_span(box, x, y) for box in boxes) if span is not None]
    return max(tops) if tops else None


def contact_columns(bottoms, rock_cells):
    """\\brief {(ix, iy): (bottom, iz_r)} of the columns where a building rests on a rock.
    \\pre bottoms: {(ix, iy): lowest z index of the building's surface cells}; rock_cells: the
    rock's 1 m surface cells (mesh_solid.surface_cells).
    \\detail A column is in the result when some rock cell (ix, iy, iz) has 0 <= bottom - iz <= 1 +
    ROCK_REST_GAP_M; iz_r is the largest such iz. A rock cell above the bottom never counts.
    bottom and iz_r are whole-metre cell indices (the floor of the surface sample's z), so a
    bottom can lie up to 1 m under the building's real lowest face. Pure."""
    column_zs = collections.defaultdict(list)
    for ix, iy, iz in rock_cells:
        column_zs[(ix, iy)].append(iz)
    result = {}
    for column, bottom in bottoms.items():
        hits = [iz for iz in column_zs.get(column, ()) if 0 <= bottom - iz <= 1 + ROCK_REST_GAP_M]
        if hits:
            result[column] = (bottom, max(hits))
    return result


def support_boxes(boxes, contacts):
    """\\brief The support blocks of one building/rock pair: [(lo, hi)] axis-aligned world boxes in
    metres, in merge_boxes order.
    \\pre boxes as placed_boxes returns for the rock's feature; contacts as contact_columns
    returns.
    \\detail A column needs support when column_top(boxes, ix + 0.5, iy + 0.5) is None or <
    bottom - SUPPORT_TOLERANCE_M. Those columns form a one-layer grid cut by
    interior_solid.merge_boxes(grid, (0, 1, 2)); each rectangle [ix0, ix1) x [iy0, iy1) gives lo =
    (ix0, iy0, z0), hi = (ix1, iy1, z1), z1 = the least bottom over its columns, z0 = min(least
    iz_r over its columns, z1 - 1). No contact needing support gives []. Every support box's top
    equals the least building bottom of its columns, and after adding them every contact column
    has a block top >= bottom - SUPPORT_TOLERANCE_M. bottom and iz_r are whole-metre cell
    indices (contact_columns), so a support top can lie up to 1 m below the building's real
    lowest face. Pure."""
    needing = {}
    for (ix, iy), (bottom, iz_r) in contacts.items():
        top = column_top(boxes, ix + 0.5, iy + 0.5)
        if top is None or top < bottom - SUPPORT_TOLERANCE_M:
            needing[(ix, iy)] = (bottom, iz_r)
    if not needing:
        return []
    grid, off = _one_layer_grid([(ix, iy, 0) for ix, iy in needing])
    result = []
    for i0, i1, j0, j1, _k0, _k1 in interior_solid.merge_boxes(grid, (0, 1, 2)):
        ix0, ix1, iy0, iy1 = i0 + off[0], i1 + off[0], j0 + off[1], j1 + off[1]
        columns = [needing[(ix, iy)] for ix in range(ix0, ix1) for iy in range(iy0, iy1)]
        z1 = float(min(bottom for bottom, _iz in columns))
        z0 = min(float(min(iz for _bottom, iz in columns)), z1 - 1.0)
        result.append(((float(ix0), float(iy0), z0), (float(ix1), float(iy1), z1)))
    return result


def _node_layers(triangles, res_x, res_z, origin, cell):
    """\\brief {(i, j): sorted z of every triangle whose x/y projection holds node (i, j)}, values
    within SCULPT_LAYER_MERGE_M merged; nodes no triangle holds are absent.
    \\detail Barycentric, inclusive within BARYCENTRIC_EPS; triangles with a projected area below
    DEGENERATE_EPS skipped; nodes outside the lattice ignored."""
    ox, oz = origin
    hits = collections.defaultdict(list)
    for a, b, c in triangles:
        det = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(det) < DEGENERATE_EPS:
            continue
        xs, ys = (a[0], b[0], c[0]), (a[1], b[1], c[1])
        i0 = max(0, math.ceil((min(xs) - ox) / cell))
        i1 = min(res_x - 1, math.floor((max(xs) - ox) / cell))
        j0 = max(0, math.ceil((-max(ys) - oz) / cell))
        j1 = min(res_z - 1, math.floor((-min(ys) - oz) / cell))
        for i in range(i0, i1 + 1):
            x = ox + i * cell
            for j in range(j0, j1 + 1):
                y = -(oz + j * cell)
                l1 = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / det
                l2 = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / det
                if (l1 < -BARYCENTRIC_EPS or l2 < -BARYCENTRIC_EPS
                        or l1 + l2 > 1.0 + BARYCENTRIC_EPS):
                    continue
                hits[(i, j)].append(a[2] + l1 * (b[2] - a[2]) + l2 * (c[2] - a[2]))
    layers = {}
    for key, zs in hits.items():
        zs.sort()
        merged = []
        for z in zs:
            if not merged or z - merged[-1] > SCULPT_LAYER_MERGE_M:
                merged.append(z)
        layers[key] = merged
    return layers


def sculpt_merge(heights, res_x, res_z, origin, cell, bounds, triangles):
    """\\brief (merged heights or None, raised node indices) for one level's sculpt triangles.
    \\pre heights row-major j * res_x + i (importer heights, y up); origin (origin_x, origin_z);
    node (i, j) at our (origin_x + i cell, -(origin_z + j cell)); bounds (x0, x1, y0, y1) in our
    frame; triangles in our frame.
    \\detail Per node, the sorted z of every triangle whose x/y projection holds it (barycentric,
    inclusive; degenerate projections skipped; merged within 1 mm); raised when the top (largest
    z) > height + SCULPT_RAISE_MIN_M; a raised node is a cave when, numbering its z from 0, some
    odd k has z[k] > height + SCULPT_RAISE_MIN_M and z[k + 1] - z[k] >= SCULPT_CAVE_GAP_M (an
    exit and the next entry). A node is inside the bounds when x0 <= x <= x1 and y0 <= y <= y1.
    Returns (None, empty set) when no node inside the bounds is raised or caves / raised, both
    counted inside the bounds, > SCULPT_MERGE_MAX_CAVE_FRACTION; else (a list copy of heights with
    every raised node, inside the bounds or not, set to its top, the set of the raised nodes' flat
    indices j * res_x + i). Pure."""
    x0, x1, y0, y1 = bounds
    raised = {}
    raised_in = caves_in = 0
    for (i, j), zs in _node_layers(triangles, res_x, res_z, origin, cell).items():
        index = j * res_x + i
        height = heights[index]
        if zs[-1] <= height + SCULPT_RAISE_MIN_M:
            continue
        raised[index] = zs[-1]
        x, y = origin[0] + i * cell, -(origin[1] + j * cell)
        if not (x0 <= x <= x1 and y0 <= y <= y1):
            continue
        raised_in += 1
        if any(zs[k] > height + SCULPT_RAISE_MIN_M and zs[k + 1] - zs[k] >= SCULPT_CAVE_GAP_M
               for k in range(1, len(zs) - 1, 2)):
            caves_in += 1
    if raised_in == 0 or caves_in > SCULPT_MERGE_MAX_CAVE_FRACTION * raised_in:
        return None, set()
    merged = list(heights)
    for index, top in raised.items():
        merged[index] = top
    return merged, set(raised)
