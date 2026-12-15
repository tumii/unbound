# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Triangle meshes to fitted primitives: the 1 m solid of a mesh group (component adapter) and
the world-tiled interior_fit of many groups. Pure stdlib; used by ta_to_source.py. All lengths are
metres in this engine's frame (x, y horizontal, z up)."""
import collections
import concurrent.futures
import math
import multiprocessing
import os

import interior_fit
from interior_solid import VOXEL_PAD_CELLS, InteriorBsp, InteriorShell, VoxelGrid, outer_shell
from mesh_solid import SHELL_OPENING_M, surface_cells

WELD_MM = 1.0
RAY_JITTER_M = (1.3e-4, 2.7e-4)
SEG_EPS_M = 1e-6
TILE_CORE_M = 128
TILE_OVERLAP_M = 24
MAX_TILE_CELLS = 16000000
PLANE_NORMAL_DECIMALS = 4
PLANE_OFFSET_DECIMALS = 3
DEGENERATE_EPS = 1e-12
RAY_AXES = {0: (1, 2, 0), 1: (2, 0, 1), 2: (0, 1, 2)}
NEIGHBOURS26 = tuple((dx, dy, dz) for dx in (-1, 0, 1) for dy in (-1, 0, 1) for dz in (-1, 0, 1)
                     if (dx, dy, dz) != (0, 0, 0))
IMAGE_MODES = ("point", "mirror_x", "mirror_y")

_TILE_JOBS = {}


def _weld(p):
    """\\brief The welded integer key of point p: each axis rounded to WELD_MM millimetres."""
    return (round(p[0] * 1000.0 / WELD_MM), round(p[1] * 1000.0 / WELD_MM),
            round(p[2] * 1000.0 / WELD_MM))


def mesh_components(triangles):
    """\\brief (closed, open): the edge-connected components of the welded mesh as lists of input
    triangles.
    \\pre triangles: iterable of three (x, y, z) float points, metres.
    \\detail Each point welds to (round(x * 1000 / WELD_MM), ...) per axis. Each of a triangle's
    three vertex pairs whose welded points differ adds one use of that undirected edge. Two
    triangles are connected when they use a common edge; vertex contact alone does not connect.
    A component is closed when every edge used by its triangles is used an even number of
    times, otherwise open. A triangle with no edge (all three points weld together) is a closed
    component of its own. Components are listed in the order of their first triangle, and
    triangles within one in input order. Empty input gives ([], []). Pure."""
    tris = list(triangles)
    parent = list(range(len(tris)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    users = collections.defaultdict(list)
    for n, t in enumerate(tris):
        keys = [_weld(p) for p in t]
        for a, b in ((0, 1), (1, 2), (2, 0)):
            if keys[a] != keys[b]:
                users[(min(keys[a], keys[b]), max(keys[a], keys[b]))].append(n)
    for members in users.values():
        root = find(members[0])
        for other in members[1:]:
            r = find(other)
            if r != root:
                parent[r] = root
    odd = {find(members[0]) for members in users.values() if len(members) % 2}
    groups = {}
    for n, t in enumerate(tris):
        groups.setdefault(find(n), []).append(t)
    closed, opened = [], []
    for root, members in groups.items():
        (opened if root in odd else closed).append(members)
    return closed, opened


def _crossings(triangles, axis):
    """\\brief {(ib, ic): sorted crossings along `axis`} of the rays along `axis` at transverse
    (b, c) = (ib + 0.5 + RAY_JITTER_M[0], ic + 0.5 + RAY_JITTER_M[1]), (b, c) as RAY_AXES gives
    them; a triangle holding the ray in its b/c projection (barycentric, inclusive) adds one
    crossing, one with a degenerate projection none."""
    b, c, a = RAY_AXES[axis]
    lines = collections.defaultdict(list)
    for t in triangles:
        b0, b1 = min(p[b] for p in t), max(p[b] for p in t)
        c0, c1 = min(p[c] for p in t), max(p[c] for p in t)
        for i in range(math.ceil(b0 - 0.5 - RAY_JITTER_M[0]),
                       math.floor(b1 - 0.5 - RAY_JITTER_M[0]) + 1):
            for j in range(math.ceil(c0 - 0.5 - RAY_JITTER_M[1]),
                           math.floor(c1 - 0.5 - RAY_JITTER_M[1]) + 1):
                lines[(i, j)].append(t)
    result = {}
    for (i, j), members in lines.items():
        x, y = i + 0.5 + RAY_JITTER_M[0], j + 0.5 + RAY_JITTER_M[1]
        hits = []
        for p, q, r in members:
            d = (q[c] - r[c]) * (p[b] - r[b]) + (r[b] - q[b]) * (p[c] - r[c])
            if abs(d) < DEGENERATE_EPS:
                continue
            l1 = ((q[c] - r[c]) * (x - r[b]) + (r[b] - q[b]) * (y - r[c])) / d
            l2 = ((r[c] - p[c]) * (x - r[b]) + (p[b] - r[b]) * (y - r[c])) / d
            l3 = 1.0 - l1 - l2
            if l1 < 0.0 or l2 < 0.0 or l3 < 0.0:
                continue
            hits.append(l1 * p[a] + l2 * q[a] + l3 * r[a])
        hits.sort()
        result[(i, j)] = hits
    return result


def parity_cells(triangles):
    """\\brief The 1 m cells (i, j, k) whose centre lies inside the closed mesh, by vertical ray
    parity.
    \\pre triangles form closed components (mesh_components); on an open mesh the result is
    undefined.
    \\detail For each column (i, j) a ray along z at (i + 0.5 + RAY_JITTER_M[0],
    j + 0.5 + RAY_JITTER_M[1]) collects the z of every triangle whose x/y projection holds it
    (barycentric, inclusive; triangles with a degenerate projection skipped). The sorted crossings
    pair as (z0, z1), (z2, z3), ...; cell k is inside for ceil(z0 - 0.5) <= k <= floor(z1 - 0.5).
    So an axis-aligned box mesh from (15.3, 17.3, 26.3) to (25.3, 23.3, 30.3) gives exactly
    i in 15..24, j in 17..22, k in 26..29. A part thinner than a cell may give no cell. Pure."""
    cells = set()
    for (i, j), zs in _crossings(triangles, 2).items():
        for m in range(0, len(zs) - 1, 2):
            for k in range(math.ceil(zs[m] - 0.5), math.floor(zs[m + 1] - 0.5) + 1):
                cells.add((i, j, k))
    return cells


def seg_cells(triangles):
    """\\brief The 1 m cells crossed by the closed mesh's solid along at least one of the three
    axis lines through the cell's centre.
    \\pre as parity_cells.
    \\detail For ray axis a the transverse axes (b, c) are (y, z) for x, (z, x) for y and (x, y)
    for z. The rays run along a at (b, c) = (ib + 0.5 + RAY_JITTER_M[0], ic + 0.5 +
    RAY_JITTER_M[1]), and their sorted crossings pair as in parity_cells. A pair (t0, t1) with
    t1 - t0 > SEG_EPS_M adds the cells floor(t0 + SEG_EPS_M) <= k < ceil(t1 - SEG_EPS_M) along a.
    So every parity cell is a seg cell, and a 0.4 m slab from y 20.1 to 20.5 (x 15.3..25.3, z
    26.3..30.3) gives exactly i in 15..24, j = 20, k in 26..29. Pure."""
    cells = set()
    for axis in (0, 1, 2):
        b, c, a = RAY_AXES[axis]
        for (i, j), ts in _crossings(triangles, axis).items():
            for m in range(0, len(ts) - 1, 2):
                t0, t1 = ts[m], ts[m + 1]
                if t1 - t0 <= SEG_EPS_M:
                    continue
                for k in range(math.floor(t0 + SEG_EPS_M), math.ceil(t1 - SEG_EPS_M)):
                    cell = [0, 0, 0]
                    cell[b], cell[c], cell[a] = i, j, k
                    cells.add(tuple(cell))
    return cells


def mesh_cells(triangles):
    """\\brief The 1 m solid of one mesh group, as interior_fit wants it.
    \\pre as mesh_components.
    \\detail With (closed, open) = mesh_components(triangles): P = the union of parity_cells
    over the closed components; E = the union of seg_cells over the closed components and of
    mesh_solid.surface_cells over the open ones. Result: P plus every cell of E that is not in P
    and has no cell of P among its 26 neighbours. So a closed box gives its parity cells only.
    A thin closed part with no parity cell (a 0.4 m wall standing on a box) keeps its seg cells
    away from the box. An open sheet gives its surface cells, and two open sheets give both
    layers and nothing between them. Pure."""
    closed, opened = mesh_components(triangles)
    inside = set()
    extra = set()
    for component in closed:
        inside |= parity_cells(component)
        extra |= seg_cells(component)
    for component in opened:
        extra |= surface_cells(component)
    result = set(inside)
    for c in extra:
        if c in inside:
            continue
        if not any((c[0] + d[0], c[1] + d[1], c[2] + d[2]) in inside for d in NEIGHBOURS26):
            result.add(c)
    return result


def _plane(t):
    """\\brief ((nx, ny, nz), d) of triangle t's plane n·p + d = 0 with |n| = 1, oriented with
    nz > 0 (ties: ny > 0, then nx > 0); None for a degenerate triangle."""
    a, b, c = t
    e1 = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    e2 = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
    n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
         e1[0] * e2[1] - e1[1] * e2[0])
    length = math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])
    if length < DEGENERATE_EPS:
        return None
    nx, ny, nz = n[0] / length, n[1] / length, n[2] / length
    if nz < 0.0 or (nz == 0.0 and (ny < 0.0 or (ny == 0.0 and nx < 0.0))):
        nx, ny, nz = -nx, -ny, -nz
    return (nx, ny, nz), -(nx * a[0] + ny * a[1] + nz * a[2])


def _nodes(planes):
    """\\brief The InteriorBsp nodes (nx, ny, nz, d, -1, -1) of `planes` in order, deduplicated on
    the normal rounded to PLANE_NORMAL_DECIMALS and d to PLANE_OFFSET_DECIMALS; the single node
    (0, 0, 1, 0, -1, -1) when there is none."""
    seen = set()
    nodes = []
    for (nx, ny, nz), d in planes:
        key = (round(nx, PLANE_NORMAL_DECIMALS), round(ny, PLANE_NORMAL_DECIMALS),
               round(nz, PLANE_NORMAL_DECIMALS), round(d, PLANE_OFFSET_DECIMALS))
        if key not in seen:
            seen.add(key)
            nodes.append((nx, ny, nz, d, -1, -1))
    if not nodes:
        nodes.append((0.0, 0.0, 1.0, 0.0, -1, -1))
    return tuple(nodes)


def _fit_tile(key):
    """\\brief The pieces of tile `key` of the job table, those with centre (x, y) in its core
    (fit_world's per-tile rule)."""
    cells, planes, core, flag_points, open_boxes, open_cell = _TILE_JOBS[key]
    xs = [c[0] for c in cells]
    ys = [c[1] for c in cells]
    zs = [c[2] for c in cells]
    low = (min(xs), min(ys), min(zs))
    high = (max(xs) + 1, max(ys) + 1, max(zs) + 1)
    origin = tuple(low[axis] - VOXEL_PAD_CELLS for axis in range(3))
    dims = tuple(high[axis] - low[axis] + 2 * VOXEL_PAD_CELLS for axis in range(3))
    count = dims[0] * dims[1] * dims[2]
    nx_, ny_ = dims[0], dims[1]
    raw = bytearray(count)
    for x, y, z in cells:
        raw[((z - origin[2]) * ny_ + (y - origin[1])) * nx_ + (x - origin[0])] = 1
    raw_grid = VoxelGrid(origin, dims, 1, raw)
    shell = bytearray(outer_shell(raw_grid, SHELL_OPENING_M).cells)
    tight = None
    for lo, hi in open_boxes:
        ranges = [range(max(origin[axis], math.ceil(lo[axis] - 0.5)),
                        min(origin[axis] + dims[axis], math.floor(hi[axis] - 0.5) + 1))
                  for axis in range(3)]
        for k in ranges[2]:
            for j in ranges[1]:
                for i in ranges[0]:
                    if not open_cell((i, j, k)):
                        continue
                    if tight is None:
                        tight = outer_shell(raw_grid, 0).cells
                    index = ((k - origin[2]) * ny_ + (j - origin[1])) * nx_ + (i - origin[0])
                    shell[index] = tight[index]
    bsp = InteriorBsp(low, high, _nodes(planes), 0.0)
    sh = InteriorShell(bsp, raw_grid, VoxelGrid(origin, dims, 1, shell))
    points = tuple(p for p in flag_points if origin[0] <= p[0] < origin[0] + dims[0]
                   and origin[1] <= p[1] < origin[1] + dims[1])
    keep_open = frozenset(interior_fit.flag_space_cells(sh, points))
    opened = interior_fit.open_flag_space(sh, points)
    fit_sh = InteriorShell(bsp, VoxelGrid(origin, dims, 1, bytearray(count)), opened.shell)
    pieces, _dropped = interior_fit.fit_pieces(fit_sh, True, keep_open, keep_all_groups=True,
                                                raster_judge=True)
    x0, y0 = core
    return [p for p in pieces if x0 <= p.centre[0] < x0 + TILE_CORE_M
            and y0 <= p.centre[1] < y0 + TILE_CORE_M]


# ISSUE 26-11-23-04 TA fitted buildings keep stepped faces on some sloped parts
# ISSUE 26-11-23-05 Katabatic TA roof slabs leave a see-through gap
def fit_world(groups, flag_points, open_boxes=(), open_cell=None):
    """\\brief The fitted pieces (interior_fit.FitPiece, metres, the triangles' frame) of the union
    of the groups' mesh_cells, fitted in world tiles.
    \\pre groups: iterable of triangle lists; flag_points: (x, y, z) metres; open_boxes: axis
    boxes ((x0, y0, z0), (x1, y1, z1)); open_cell(cell) -> bool, used only when open_boxes is
    non-empty. A tile grid above MAX_TILE_CELLS raises ValueError.
    \\detail S = union of mesh_cells(g). Empty S gives []. X0, Y0 = the least i and j in S. Tile
    (tx, ty) has core [X0 + 128 tx, X0 + 128 (tx + 1)) x [Y0 + 128 ty, ...) (TILE_CORE_M) and
    exists iff its core holds a cell of S. Its grid holds the cells of S within the core grown
    by TILE_OVERLAP_M in x and y, padded by interior_solid.VOXEL_PAD_CELLS on every side. Per
    tile:
    - shell = outer_shell(raw, mesh_solid.SHELL_OPENING_M), raw the grid's cells of S. Every
      grid cell whose centre lies in some open box (bounds inclusive) and for which
      open_cell(cell) is True takes its value from outer_shell(raw, 0) instead.
    - The planes are those of every non-degenerate triangle t of the groups whose bucket
      (floor(min x of t / 128), floor(min y of t / 128)) has gx in [floor((x0 - 24) / 128) - 1,
      floor((x0 + 152) / 128) + 1], and gy likewise (x0, y0 the core's low corner). They are
      oriented with nz > 0 (ties: ny > 0, then nx > 0), deduplicated on (nx, ny, nz) rounded
      to 4 decimals and d rounded to 3, and written as InteriorBsp nodes (nx, ny, nz, d, -1, -1).
      A tile with no plane gets the single node (0, 0, 1, 0, -1, -1).
    - The bounds are (least cell, greatest cell + 1). keep_open = flag_space_cells and the shell
      = open_flag_space for the flag points inside the grid's x/y extent.
    - The fit runs on InteriorShell(bsp, an all-zero raw grid, that shell) with
      fit_pieces(..., True, keep_open, keep_all_groups=True, raster_judge=True). The all-zero
      raw grid makes shell_solid read the shell for pool boxes.
    - The tile keeps the pieces whose centre (x, y) lies in its core.
    Tiles run in a process pool of min(os.cpu_count(), tile count) workers (fork start method)
    in increasing (tx, ty), and the output follows that order, then fit_pieces' order. It does
    not depend on the worker count. So an axis-aligned 10 x 6 x 4 m box mesh, alone, gives
    exactly one box piece within 0.25 m of its half extents, also when it straddles a core edge;
    turned 45° about z, it gives one box with yaw 45 (mod 90). A solid box mesh 20 m x T x 6 m,
    T in 2..4 m, turned by 15°, 30° or 60° about z, alone, gives exactly one box piece with yaw
    within 0.5° of the turn (mod 90) and half extents within 0.5 m of the true ones (horizontal
    halves compared sorted). No piece holds the centre of a keep_open cell (fit_pieces' rule)."""
    groups = [list(g) for g in groups]
    solid = set()
    for g in groups:
        solid |= mesh_cells(g)
    if not solid:
        return []
    x_start = min(c[0] for c in solid)
    y_start = min(c[1] for c in solid)
    cores = collections.defaultdict(list)
    for c in solid:
        cores[((c[0] - x_start) // TILE_CORE_M, (c[1] - y_start) // TILE_CORE_M)].append(c)
    buckets = collections.defaultdict(list)
    for g in groups:
        for t in g:
            plane = _plane(t)
            if plane is not None:
                buckets[(math.floor(min(p[0] for p in t) / TILE_CORE_M),
                         math.floor(min(p[1] for p in t) / TILE_CORE_M))].append(plane)
    jobs = {}
    for tx, ty in sorted(cores):
        x0, y0 = x_start + TILE_CORE_M * tx, y_start + TILE_CORE_M * ty
        cells = [c for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                 for c in cores.get((tx + dx, ty + dy), ())
                 if x0 - TILE_OVERLAP_M <= c[0] < x0 + TILE_CORE_M + TILE_OVERLAP_M
                 and y0 - TILE_OVERLAP_M <= c[1] < y0 + TILE_CORE_M + TILE_OVERLAP_M]
        size = 1
        for axis in range(3):
            size *= (max(c[axis] for c in cells) - min(c[axis] for c in cells) + 1
                     + 2 * VOXEL_PAD_CELLS)
        if size > MAX_TILE_CELLS:
            raise ValueError("tile ({}, {}) grid of {} cells exceeds {}".format(
                tx, ty, size, MAX_TILE_CELLS))
        gx0 = math.floor((x0 - TILE_OVERLAP_M) / TILE_CORE_M) - 1
        gx1 = math.floor((x0 + TILE_CORE_M + TILE_OVERLAP_M) / TILE_CORE_M) + 1
        gy0 = math.floor((y0 - TILE_OVERLAP_M) / TILE_CORE_M) - 1
        gy1 = math.floor((y0 + TILE_CORE_M + TILE_OVERLAP_M) / TILE_CORE_M) + 1
        planes = [plane for gx in range(gx0, gx1 + 1) for gy in range(gy0, gy1 + 1)
                  for plane in buckets.get((gx, gy), ())]
        jobs[(tx, ty)] = (cells, planes, (x0, y0), tuple(flag_points), tuple(open_boxes),
                          open_cell)
    keys = list(jobs)
    workers = min(os.cpu_count() or 1, len(keys))
    _TILE_JOBS.clear()
    _TILE_JOBS.update(jobs)
    try:
        if workers <= 1:
            results = [_fit_tile(key) for key in keys]
        else:
            context = multiprocessing.get_context("fork")
            # ISSUE 26-12-15-30 TA conversion runs out of memory on three levels
            with concurrent.futures.ProcessPoolExecutor(workers, mp_context=context) as pool:
                results = list(pool.map(_fit_tile, keys))
    finally:
        _TILE_JOBS.clear()
    return [p for tile in results for p in tile]


def image_piece(piece, mode, centre):
    """\\brief piece reflected about centre = (ox, oy) under mode "point", "mirror_x" or
    "mirror_y"; z, half and radii unchanged.
    \\pre mode one of the three names. A violation raises ValueError.
    \\detail point: centre (2 ox - x, 2 oy - y), yaw + 180, top_inset unchanged. mirror_x:
    (2 ox - x, y), yaw 180 - yaw, top_inset (n_u, p_u, p_v, n_v). mirror_y: (x, 2 oy - y),
    yaw -yaw, top_inset (n_u, p_u, p_v, n_v). The yaw is normalised to (-180, 180]. A frustum
    keeps yaw 0 under every mode. image_piece(image_piece(p, m, c), m, c) equals p up to float
    rounding. Pure."""
    if mode not in IMAGE_MODES:
        raise ValueError("unknown image mode {!r}".format(mode))
    x, y, z = piece.centre
    ox, oy = centre
    n_u, p_u, n_v, p_v = piece.top_inset
    if mode == "point":
        moved, yaw, inset = (2.0 * ox - x, 2.0 * oy - y, z), piece.yaw_deg + 180.0, piece.top_inset
    elif mode == "mirror_x":
        moved, yaw, inset = (2.0 * ox - x, y, z), 180.0 - piece.yaw_deg, (n_u, p_u, p_v, n_v)
    else:
        moved, yaw, inset = (x, 2.0 * oy - y, z), -piece.yaw_deg, (n_u, p_u, p_v, n_v)
    yaw = math.fmod(yaw, 360.0)
    if yaw <= -180.0:
        yaw += 360.0
    elif yaw > 180.0:
        yaw -= 360.0
    if piece.kind == "frustum":
        yaw = 0.0
    return interior_fit.FitPiece(piece.kind, moved, piece.half, yaw, inset, piece.bottom_radius,
                                 piece.top_radius)
