# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Solids from triangle meshes: surface voxels, the tiled outer shell merged into axis-aligned
boxes, and the fits of a horizontal cylinder and of a straight circular trough to a triangle
cluster. Pure stdlib; used by ta_to_source.py. All lengths are metres in this engine's frame
(x, y horizontal, z up)."""
import collections
import math

from interior_solid import MERGE_ORDERS, VOXEL_PAD_CELLS, VoxelGrid, coarsen, merge_boxes, outer_shell

SURFACE_SAMPLE_M = 0.4
TILE_M = 256
TILE_OVERLAP_M = 24
SHELL_OPENING_M = 6
MERGE_CELL_M = 2
TROUGH_CUT_MARGIN_M = 0.5
TROUGH_THICKNESS_M = 1.0


def surface_cells(triangles, sample_m=SURFACE_SAMPLE_M):
    """\\brief The set of 1 m cells (ix, iy, iz), ints, touched by barycentric samples of the
    triangles.
    \\pre triangles: iterable of three (x, y, z) float points, metres; sample_m > 0.
    \\detail Per triangle (a, b, c): k = max(1, ceil(longest edge / sample_m)); for every i, j >= 0
    with i + j <= k the point (1 - i/k - j/k)·a + (i/k)·b + (j/k)·c is sampled, and its cell is
    (floor(x), floor(y), floor(z)). Every vertex and every edge sample is therefore included. A
    degenerate triangle (all points equal) gives the one cell of that point. Empty input gives an
    empty set. Pure."""
    cells = set()
    for a, b, c in triangles:
        longest = max(math.dist(a, b), math.dist(b, c), math.dist(c, a))
        k = max(1, int(math.ceil(longest / sample_m)))
        for i in range(k + 1):
            u = i / k
            for j in range(k + 1 - i):
                v = j / k
                w = 1.0 - u - v
                cells.add((math.floor(w * a[0] + u * b[0] + v * c[0]),
                           math.floor(w * a[1] + u * b[1] + v * c[1]),
                           math.floor(w * a[2] + u * b[2] + v * c[2])))
    return cells


def _best_merge(shell, cell_m):
    """\\brief merge_boxes of coarsen(shell, cell_m) in the order of MERGE_ORDERS with the fewest
    boxes, ties to the earliest."""
    coarse = coarsen(shell, cell_m)
    best = None
    for order in MERGE_ORDERS:
        merged = merge_boxes(coarse, order)
        if best is None or len(merged) < len(best):
            best = merged
    return best


def tiled_shell_boxes(cells, bounds, tile_m=TILE_M, overlap_m=TILE_OVERLAP_M,
                      opening_m=SHELL_OPENING_M, cell_m=MERGE_CELL_M):
    """\\brief Axis-aligned boxes ((x0, y0, z0), (x1, y1, z1)), metres, that cover the outer shell
    of the solid cells inside `bounds`, tile by tile.
    \\pre cells: set of int (ix, iy, iz); bounds = (bx0, bx1, by0, by1) with bx0 < bx1, by0 < by1;
    tile_m, overlap_m, cell_m positive ints with cell_m dividing tile_m and overlap_m +
    VOXEL_PAD_CELLS; 0 <= opening_m <= VOXEL_PAD_CELLS. A violation is undefined.
    \\detail Cells with bx0 <= ix < bx1 and by0 <= iy < by1 are kept; others are ignored. Tile
    (tx, ty) has core [X + tx·tile_m, X + (tx + 1)·tile_m) x [Y + ty·tile_m, ...) with
    X = floor(bx0), Y = floor(by0); a tile exists iff its core holds a kept cell. Its grid holds
    the kept cells within the core grown by overlap_m on each side in x and y, padded by
    VOXEL_PAD_CELLS on every side in x and y; in z it runs from the global z lattice line
    Z - VOXEL_PAD_CELLS + n·cell_m (Z = the lowest iz of all kept cells, n the largest integer
    putting the line at least VOXEL_PAD_CELLS under the tile's lowest iz) to VOXEL_PAD_CELLS above
    the tile's highest iz, so every tile shares one z lattice; interior_solid.outer_shell(grid,
    opening_m) fills what a cube of opening_m cells cannot reach; coarsen(shell, cell_m) is merged
    with merge_boxes in each order of MERGE_ORDERS and the order with the fewest boxes wins (ties
    to the earliest). Each merged box whose x/y extent meets the core with positive area is
    clipped to the core in x and y (z unchanged) and returned; others are dropped. Consequences
    the tests may rely on: boxes of different tiles never overlap; boxes of one tile never
    overlap; every kept cell lies in some box; every box face lies on the cell_m lattice of its
    tile in x and y (origin X - overlap_m - VOXEL_PAD_CELLS etc., so core edges are lattice
    lines) and on the one global z lattice (origin Z - VOXEL_PAD_CELLS, step cell_m); a closed
    hollow room whose openings are all narrower than opening_m is returned filled. Output order:
    tiles in increasing (tx, ty), boxes in merge order. Pure."""
    bx0, bx1, by0, by1 = bounds
    x_start, y_start = math.floor(bx0), math.floor(by0)
    kept = [c for c in cells if bx0 <= c[0] < bx1 and by0 <= c[1] < by1]
    by_tile = collections.defaultdict(list)
    for c in kept:
        by_tile[((c[0] - x_start) // tile_m, (c[1] - y_start) // tile_m)].append(c)
    side = tile_m + 2 * (overlap_m + VOXEL_PAD_CELLS)
    z_lattice = min((c[2] for c in kept), default=0) - VOXEL_PAD_CELLS
    boxes = []
    for tx, ty in sorted(by_tile):
        core_x0, core_y0 = x_start + tx * tile_m, y_start + ty * tile_m
        core_x1, core_y1 = core_x0 + tile_m, core_y0 + tile_m
        points = []
        for nx in (tx - 1, tx, tx + 1):
            for ny in (ty - 1, ty, ty + 1):
                for c in by_tile.get((nx, ny), ()):
                    if (core_x0 - overlap_m <= c[0] < core_x1 + overlap_m
                            and core_y0 - overlap_m <= c[1] < core_y1 + overlap_m):
                        points.append(c)
        z0 = min(c[2] for c in points)
        z1 = max(c[2] for c in points)
        origin_z = z_lattice + (z0 - VOXEL_PAD_CELLS - z_lattice) // cell_m * cell_m
        origin = (core_x0 - overlap_m - VOXEL_PAD_CELLS, core_y0 - overlap_m - VOXEL_PAD_CELLS,
                  origin_z)
        dims = (side, side, z1 + 1 + VOXEL_PAD_CELLS - origin_z)
        grid = bytearray(dims[0] * dims[1] * dims[2])
        for x, y, z in points:
            grid[((z - origin[2]) * dims[1] + (y - origin[1])) * dims[0] + (x - origin[0])] = 1
        shell = outer_shell(VoxelGrid(origin, dims, 1, grid), opening_m)
        for i0, i1, j0, j1, k0, k1 in _best_merge(shell, cell_m):
            x0 = max(origin[0] + i0 * cell_m, core_x0)
            x1 = min(origin[0] + i1 * cell_m, core_x1)
            y0 = max(origin[1] + j0 * cell_m, core_y0)
            y1 = min(origin[1] + j1 * cell_m, core_y1)
            if x1 > x0 and y1 > y0:
                boxes.append(((x0, y0, origin[2] + k0 * cell_m), (x1, y1, origin[2] + k1 * cell_m)))
    return boxes


def _axis_frame(triangles):
    """\\brief (unique vertices, yaw_rad, u, v, a values, b values) of the principal horizontal
    axis of the triangles' unique vertices, as fit_cylinder describes."""
    points = list({p for t in triangles for p in t})
    n = len(points)
    mx = sum(p[0] for p in points) / n
    my = sum(p[1] for p in points) / n
    sxx = sum((p[0] - mx) ** 2 for p in points)
    syy = sum((p[1] - my) ** 2 for p in points)
    sxy = sum((p[0] - mx) * (p[1] - my) for p in points)
    yaw = 0.5 * math.atan2(2.0 * sxy, sxx - syy)
    if yaw <= -math.pi / 2.0:
        yaw += math.pi
    u = (math.cos(yaw), math.sin(yaw))
    v = (-u[1], u[0])
    a = [p[0] * u[0] + p[1] * u[1] for p in points]
    b = [p[0] * v[0] + p[1] * v[1] for p in points]
    return points, yaw, u, v, a, b


def fit_cylinder(triangles):
    """\\brief The horizontal cylinder of a triangle cluster: dict center (x, y, z), yaw_rad,
    length, radius, metres and radians.
    \\pre at least one triangle with at least two distinct (x, y) among its unique vertices.
    \\detail Over the unique vertices: yaw_rad = 0.5·atan2(2·Sxy, Sxx - Syy) of their (x, y)
    covariance, in (-pi/2, pi/2]; u = (cos yaw, sin yaw), v = (-sin yaw, cos yaw); a = p·u,
    b = p·v. length = max a - min a, W = max b - min b, H = max z - min z, radius = (W + H) / 4;
    center = mid(a)·u + mid(b)·v in x/y and mid(z) in z, where mid is the midpoint of the range.
    Pure."""
    points, yaw, u, v, a, b = _axis_frame(triangles)
    z = [p[2] for p in points]
    am, bm = (max(a) + min(a)) / 2.0, (max(b) + min(b)) / 2.0
    return {
        "center": (am * u[0] + bm * v[0], am * u[1] + bm * v[1], (max(z) + min(z)) / 2.0),
        "yaw_rad": yaw,
        "length": max(a) - min(a),
        "radius": ((max(b) - min(b)) + (max(z) - min(z))) / 4.0,
    }


def fit_trough(triangles, radius_m):
    """\\brief A straight, possibly sloped trough as the lower segment of a circle of radius_m
    whose chord is the trough's rim: dict center (x, y, z), yaw_rad, length, slope, chord,
    sweep_deg and a function cut_z(x, y).
    \\pre at least one triangle with at least two distinct (x, y); radius_m > 0.
    \\throws ValueError when the chord (below) exceeds 2 * radius_m.
    \\detail Over the unique vertices: yaw_rad, u, v, a, b as in fit_cylinder; slope = the
    least-squares slope of z over a (0 when all a are equal); ma = mean of a;
    z' = z - slope * (a - ma). chord = max b - min b, b0 = mid(b), rim = max z'.
    h = sqrt(radius_m^2 - (chord/2)^2); the axis lies at z' = rim + h; floor = rim + h - radius_m;
    sweep_deg = 2 * degrees(asin(chord / (2 * radius_m))). length = max a - min a; am = mid(a);
    center = am·u + b0·v in x/y and z = rim + h + slope * (am - ma), the axis height at
    mid-length. cut_z(x, y) = floor - TROUGH_THICKNESS_M (1.0) - TROUGH_CUT_MARGIN_M (0.5) +
    slope * ((x, y)·u - ma): a point below it lies under the trough's 1 m thick shell with half a
    metre to spare. For chord 20.64 m and radius 11 m: h = 3.81 m, sweep 139.5 deg; for chord
    21.12 m: h = 3.08 m, sweep 147.5 deg. Pure."""
    points, yaw, u, v, a, b = _axis_frame(triangles)
    z = [p[2] for p in points]
    n = len(points)
    ma = sum(a) / n
    mz = sum(z) / n
    var = sum((x - ma) ** 2 for x in a)
    slope = sum((a[i] - ma) * (z[i] - mz) for i in range(n)) / var if var else 0.0
    zp = [z[i] - slope * (a[i] - ma) for i in range(n)]
    chord = max(b) - min(b)
    if chord > 2.0 * radius_m:
        raise ValueError("trough chord {:.2f} m exceeds the diameter {:.2f} m".format(
            chord, 2.0 * radius_m))
    b0 = (max(b) + min(b)) / 2.0
    rim = max(zp)
    h = math.sqrt(radius_m * radius_m - (chord / 2.0) ** 2)
    floor = rim + h - radius_m
    am = (max(a) + min(a)) / 2.0

    def cut_z(x, y):
        return (floor - TROUGH_THICKNESS_M - TROUGH_CUT_MARGIN_M
                + slope * (x * u[0] + y * u[1] - ma))

    return {
        "center": (am * u[0] + b0 * v[0], am * u[1] + b0 * v[1], rim + h + slope * (am - ma)),
        "yaw_rad": yaw,
        "length": max(a) - min(a),
        "slope": slope,
        "chord": chord,
        "sweep_deg": 2.0 * math.degrees(math.asin(chord / (2.0 * radius_m))),
        "cut_z": cut_z,
    }
