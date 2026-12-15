# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Top-down primitive fit of classic Tribes interiors: the outer shell of an interior (with the
empty space around its flags kept open) as a few big pieces (axis or yawed boxes, tapered boxes
for pyramids and inverted pyramids, frustums for round shapes, wedges) in the interior's
dominant wall yaws, with the detail no piece fits pooled into tightened 2 m boxes or laid as
facet slabs on the exact faces (interior_slabs), in the interior's local frame (metres,
unscaled). Stdlib only; every function is pure."""
import bisect
import math
from dataclasses import dataclass

import interior_slabs
import interior_slopes
import interior_solid

FIT_IOU_MIN = 0.90
PLANE_IOU_MIN = 0.80
SPLIT_MIN_M3 = 64
SPLIT_MAX_DEPTH = 8
SUBSAMPLE_MAX_CELLS = 4096
SUBSAMPLE_OFFSETS_M = (-0.25, 0.25)
YAW_ROUND_DEG = 0.5
YAW_MIN_SEPARATION_DEG = 2.0
YAW_MAX_COUNT = 3
YAW_WALL_MAX_NZ = 0.01
YAW_WALL_MIN_NXY = 0.99
ROUND_MIN_CELLS = 50
ROUND_LAYER_MIN_CELLS = 8
ROUND_RADIUS_FACTOR = 1.25
ROUND_RADIUS_SLACK_M = 0.75
TAPER_MIN_TOP_M = 0.1
SNAP_ANGLE_DEG = 1.0
SNAP_MAX_M = 0.5
SNAP_BIAS_M = 0.25
SIDE_AZIMUTH_TOL_DEG = 3.0
SIDE_TILT_TOL_DEG = 20.0
SIDE_MIN_HORIZONTAL = 0.2
SIDE_VERTICAL_EPS = 1e-6
ROUND_MIN_TILT_DEG = 30.0
ROUND_AXIS_SKIP_DEG = 0.5
ROUND_TRIPLE_WINDOW = 10
ROUND_TRIPLE_MIN_DEG = 20.0
ROUND_PLANE_TOL_M = 0.1
ROUND_MIN_PLANES = 5
ROUND_MIN_SPAN_DEG = 120.0
ROUND_MIN_RADIUS_M = 1.5
ROUND_FILL_MIN = 0.9
ROUND_MIN_LAYERS = 1
ROUND_RIM_M = 0.75
ROUND_OUTSIDE_M = 1.75
ROUND_OUTSIDE_EMPTY_MIN = 0.5
ROUND_MIN_SURFACE_M2 = 20.0
LOCAL_YAW_SNAP_DEG = 3.0
EXPOSURE_STEP_M = 0.5
FLAG_OPEN_RADIUS_M = 8.0
FLAG_OPEN_HEIGHT_M = 12.0
FLAG_SEED_RISE_M = 1.0
FLAG_OPEN_BELOW_M = 0.5
FLAG_REACH_RISE_M = 0.5
_CUT_GAIN_MIN = 1e-6
_CUT_GAIN_EPS = 1e-9
_VARIANCE_EPS = 1e-12
_PLANE_KEY_DECIMALS = 6
_WEDGE_TURN_DEG = {(0, True): 0.0, (0, False): 180.0, (1, True): 90.0, (1, False): -90.0}


@dataclass(frozen=True)
class FitPiece:
    """\\brief One fitted piece of an interior in its local frame (metres, unscaled).
    \\detail kind "box" | "tapered" | "frustum" | "wedge". centre (3), half (3: half extents
    along the piece frame's u, v, z; a frustum's half is (r_max, r_max, half height)), yaw_deg
    (frame yaw about local z, counter-clockwise, in (-180, 180]; 0 for a frustum). The piece frame's
    u axis is (cos yaw, sin yaw) in local x, y. box: the solid box centre +- half in that frame.
    tapered: half is the bottom face's; top_inset (4: neg_u, pos_u, neg_v, pos_v, metres,
    negative = overhang) shrinks the bottom rectangle to the top one, side faces planar between
    them; every top extent (2 half_u - neg_u - pos_u, likewise v) >= TAPER_MIN_TOP_M and every
    half > 0. frustum: a circular frustum about the vertical axis through centre, bottom_radius
    > 0 at centre z - half z, top_radius >= 0 at centre z + half z. wedge: the bottom rectangle
    with its sloped face rising from the low edge at u = -half u (z = centre z - half z) to the
    high edge along the frame's +u (z = centre z + half z), as a manifest wedge whose yaw is
    yaw_deg. pitch_deg, roll_deg (default 0): the piece frame is Rz(yaw)·Ry(pitch)·Rx(roll) in the
    local frame (u, v, z its columns; with no tilt u = (cos yaw, sin yaw, 0)); non-zero only on
    "box" and "tapered" (facet slabs). A box from the 2 m pool has yaw_deg 0 and no tilt."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)
    bottom_radius: float = 0.0
    top_radius: float = 0.0
    pitch_deg: float = 0.0
    roll_deg: float = 0.0


def _cell_index(grid, p):
    """\\brief The index of the 1 m cell of `grid` holding local point p, None outside the grid."""
    nx_, ny_, nz_ = grid.dims
    i, j, k = (math.floor(p[axis] - grid.origin_m[axis]) for axis in range(3))
    if not (0 <= i < nx_ and 0 <= j < ny_ and 0 <= k < nz_):
        return None
    return (k * ny_ + j) * nx_ + i


def _neighbours(grid, c):
    """\\brief The 6-connected neighbour indices of cell c inside `grid`."""
    nx_, ny_, nz_ = grid.dims
    plane = nx_ * ny_
    i, j, k = c % nx_, (c // nx_) % ny_, c // plane
    result = []
    if i > 0:
        result.append(c - 1)
    if i < nx_ - 1:
        result.append(c + 1)
    if j > 0:
        result.append(c - nx_)
    if j < ny_ - 1:
        result.append(c + nx_)
    if k > 0:
        result.append(c - plane)
    if k < nz_ - 1:
        result.append(c + plane)
    return result


def _centre(grid, c):
    """\\brief The local centre (x, y, z) of 1 m cell c of `grid`."""
    nx_, ny_, _ = grid.dims
    i, j, k = c % nx_, (c // nx_) % ny_, c // (nx_ * ny_)
    return (grid.origin_m[0] + i + 0.5, grid.origin_m[1] + j + 0.5, grid.origin_m[2] + k + 0.5)


def flag_space_cells(sh, points):
    """\\brief The set of 1 m cell indices (into sh.raw and sh.shell) of the empty space around the
    local flag points: the cells open_flag_space sets to 0.
    \\detail For each point p: the seed is the 1 m cell holding (p.x, p.y, p.z + 1.0); when that
    cell is raw-solid, or lies outside the grid, p contributes nothing. Otherwise every cell that
    is raw-empty, whose centre lies within FLAG_OPEN_RADIUS_M horizontally of p and between
    p.z - 0.5 m and p.z + FLAG_OPEN_HEIGHT_M (bounds inclusive), and that is 6-connected to the
    seed through such cells (the connecting path stays inside those limits), belongs to the set.
    points == () gives the empty set. Pure."""
    raw = sh.raw
    result = set()
    for px, py, pz in points:
        seed = _cell_index(raw, (px, py, pz + FLAG_SEED_RISE_M))
        if seed is None or raw.cells[seed]:
            continue

        def allowed(c):
            cx, cy, cz = _centre(raw, c)
            return (not raw.cells[c] and math.hypot(cx - px, cy - py) <= FLAG_OPEN_RADIUS_M
                    and pz - FLAG_OPEN_BELOW_M <= cz <= pz + FLAG_OPEN_HEIGHT_M)

        seen = {seed}
        stack = [seed]
        while stack:
            c = stack.pop()
            result.add(c)
            for n in _neighbours(raw, c):
                if n not in seen and allowed(n):
                    seen.add(n)
                    stack.append(n)
    return result


def open_flag_space(sh, points):
    """\\brief `sh` (an InteriorShell) with the empty space around each local flag point kept
    open.
    \\detail For each point p: the seed is the 1 m cell holding (p.x, p.y, p.z + 1.0); when that
    cell is raw-solid, or lies outside the grid, nothing is opened for p. Otherwise every cell
    that is raw-empty, whose centre lies within FLAG_OPEN_RADIUS_M horizontally of p and between
    p.z - 0.5 m and p.z + FLAG_OPEN_HEIGHT_M (bounds inclusive), and that is 6-connected to the
    seed through such cells (the connecting path stays inside those limits), is set to 0 in the
    shell: the cells of flag_space_cells(sh, points). Raw-solid cells are never changed.
    points == () returns `sh` unchanged (the same object). Pure; otherwise returns a new
    InteriorShell sharing bsp and raw."""
    if not points:
        return sh
    cells = bytearray(sh.shell.cells)
    for c in flag_space_cells(sh, points):
        cells[c] = 0
    shell = interior_solid.VoxelGrid(tuple(sh.shell.origin_m), tuple(sh.shell.dims),
                                     sh.shell.cell_m, cells)
    return interior_solid.InteriorShell(sh.bsp, sh.raw, shell)


def _yaw_candidates(bsp):
    """\\brief The frame yaws (degrees in [0, 90)) of an interior: 0 first, then the wall yaws of
    its vertical node planes (|nz| < YAW_WALL_MAX_NZ, |n_xy| > YAW_WALL_MIN_NXY), each the plane
    normal's angle mod 90 rounded to YAW_ROUND_DEG, most frequent first (ties to the smaller
    angle), each at least YAW_MIN_SEPARATION_DEG (mod 90) from every earlier one, at most
    YAW_MAX_COUNT in all."""
    counts = {}
    for nx, ny, nz, _d, _front, _back in bsp.nodes:
        if abs(nz) < YAW_WALL_MAX_NZ and math.hypot(nx, ny) > YAW_WALL_MIN_NXY:
            angle = (math.degrees(math.atan2(ny, nx)) % 90.0) / YAW_ROUND_DEG
            angle = (round(angle) * YAW_ROUND_DEG) % 90.0
            counts[angle] = counts.get(angle, 0) + 1
    result = [0.0]
    for angle in sorted(counts, key=lambda a: (-counts[a], a)):
        if len(result) == YAW_MAX_COUNT:
            break
        if all(min(abs(angle - r), 90.0 - abs(angle - r)) >= YAW_MIN_SEPARATION_DEG
               for r in result):
            result.append(angle)
    return result


def _plane_azimuths(bsp):
    """\\brief The sorted azimuths (degrees mod 90) of the horizontal parts of the BSP's node
    plane normals whose horizontal part is at least SIDE_MIN_HORIZONTAL long."""
    result = set()
    for nx, ny, nz, _d, _front, _back in bsp.nodes:
        length = math.sqrt(nx * nx + ny * ny + nz * nz)
        if length > 0.0 and math.hypot(nx, ny) >= SIDE_MIN_HORIZONTAL * length:
            result.add(math.degrees(math.atan2(ny, nx)) % 90.0)
    return sorted(result)


def _hull(points):
    """\\brief The convex hull (counter-clockwise, no collinear points) of 2D points."""
    pts = sorted(set(points))
    if len(pts) <= 2:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def _region_yaw(pts, azimuths):
    """\\brief The yaw (degrees in [0, 90)) of the minimum-area rectangle around a region's cell
    centres (x, y), moved to the nearest plane azimuth within LOCAL_YAW_SNAP_DEG (mod 90);
    None for fewer than 3 hull points."""
    hull = _hull([(p[0], p[1]) for p in pts])
    if len(hull) < 3:
        return None
    best = None
    for i in range(len(hull)):
        (x0, y0), (x1, y1) = hull[i], hull[(i + 1) % len(hull)]
        yaw = math.degrees(math.atan2(y1 - y0, x1 - x0)) % 90.0
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        us = [x * c + y * s for x, y in hull]
        vs = [-x * s + y * c for x, y in hull]
        area = (max(us) - min(us)) * (max(vs) - min(vs))
        if best is None or area < best[0] - 1e-9:
            best = (area, yaw)
    yaw = best[1]
    near = [a for a in azimuths
            if min(abs(a - yaw), 90.0 - abs(a - yaw)) <= LOCAL_YAW_SNAP_DEG]
    if near:
        yaw = min(near, key=lambda a: min(abs(a - yaw), 90.0 - abs(a - yaw)))
    return yaw


def _round_axes(bsp):
    """\\brief The cones and cylinders the BSP's node planes outline: [(cx, cy, r0, cot)], radius
    r(z) = r0 - cot * z about the vertical axis through (cx, cy).
    \\detail Planes whose normal is at least ROUND_MIN_TILT_DEG from vertical and whose azimuth is
    at least ROUND_AXIS_SKIP_DEG off the local axes are grouped by that angle (rounded to
    1 degree). A plane with unit normal (sin t cos a, sin t sin a, cos t), taken in either
    orientation, and offset d is tangent to the cone when cx cos a + cy sin a + r0 = d / sin t with
    cot = cos t / sin t. Repeatedly, the exact solutions of triples (each member with the next
    ROUND_TRIPLE_WINDOW in azimuth order, azimuths pairwise at least ROUND_TRIPLE_MIN_DEG apart,
    orientations chosen so the cot signs agree) with the axis inside the BSP's x, y bounds and
    0 < r0 <= the BSP's largest extent are scored by their inliers (residual <=
    ROUND_PLANE_TOL_M in either orientation with that cot sign); the best with >=
    ROUND_MIN_PLANES distinct inlier azimuths spanning (360 less the largest gap) >=
    ROUND_MIN_SPAN_DEG is refit on its inliers (least squares) and kept, and its inliers leave the
    group. Deterministic."""
    groups = {}
    seen = set()
    for nx, ny, nz, d, _front, _back in bsp.nodes:
        length = math.sqrt(nx * nx + ny * ny + nz * nz)
        if length == 0.0:
            continue
        nx, ny, nz, d = nx / length, ny / length, nz / length, -d / length
        horizontal = math.hypot(nx, ny)
        tilt = math.degrees(math.atan2(horizontal, abs(nz)))
        if tilt < ROUND_MIN_TILT_DEG:
            continue
        azimuth = math.degrees(math.atan2(ny, nx)) % 360.0
        if min(azimuth % 90.0, 90.0 - azimuth % 90.0) < ROUND_AXIS_SKIP_DEG:
            continue
        if azimuth >= 180.0:
            nx, ny, nz, d = -nx, -ny, -nz, -d
            azimuth -= 180.0
        member = (math.radians(azimuth), d / horizontal, nz / horizontal)
        key = round(tilt)
        rounded = (key, round(member[0], 5), round(member[1], 4), round(member[2], 5))
        if rounded in seen:
            continue
        seen.add(rounded)
        groups.setdefault(key, []).append(member)
    result = []
    extent = max(bsp.high[a] - bsp.low[a] for a in range(3))
    for key in sorted(groups):
        members = sorted(groups[key])
        while len(members) >= ROUND_MIN_PLANES:
            found = _best_circle(members, bsp, extent)
            if found is None:
                break
            circle, inliers = found
            result.append(circle)
            members = [m for i, m in enumerate(members) if i not in inliers]
    return result


def _oriented(member, flip):
    """\\brief A plane member (azimuth, e, cot) in its stored or opposite orientation."""
    if not flip:
        return member
    return (member[0] + math.pi, -member[1], -member[2])


def _residual(member, circle):
    """\\brief (residual, orientation) of a plane member against (cx, cy, r0, cot): the smaller
    |cx cos a + cy sin a + r0 - e| over the orientations whose cot has the circle's sign."""
    best = None
    for flip in (False, True):
        a, e, cot = _oriented(member, flip)
        if cot * circle[3] < -1e-9:
            continue
        value = abs(math.cos(a) * circle[0] + math.sin(a) * circle[1] + circle[2] - e)
        if best is None or value < best[0]:
            best = (value, flip)
    return best


def _solve3(rows):
    """\\brief (cx, cy, r) solving cos a cx + sin a cy + r = e for three (a, e) rows, None when
    singular."""
    m = [[math.cos(a), math.sin(a), 1.0, e] for a, e in rows]
    return _solve_normal(m)


def _span_deg(azimuths):
    """\\brief 360 degrees less the largest gap between the sorted azimuths (radians)."""
    values = sorted(math.degrees(a) % 360.0 for a in azimuths)
    gaps = [values[i + 1] - values[i] for i in range(len(values) - 1)]
    gaps.append(values[0] + 360.0 - values[-1])
    return 360.0 - max(gaps)


def _best_circle(members, bsp, extent):
    """\\brief ((cx, cy, r0, cot), inlier indices) of the best circle of a plane group (sorted by
    azimuth) as _round_axes describes, or None."""
    best = None
    count = len(members)
    min_sep = math.radians(ROUND_TRIPLE_MIN_DEG)
    window = min(count - 1, ROUND_TRIPLE_WINDOW)

    def apart(a, b):
        diff = abs(a - b) % (2.0 * math.pi)
        return min(diff, 2.0 * math.pi - diff) >= min_sep
    for i in range(count):
        for dj in range(1, window + 1):
            for dk in range(dj + 1, window + 1):
                j, k = (i + dj) % count, (i + dk) % count
                for fj in (False, True):
                    for fk in (False, True):
                        rows = [members[i], _oriented(members[j], fj), _oriented(members[k], fk)]
                        cots = [row[2] for row in rows]
                        if (max(cots) > 1e-9 and min(cots) < -1e-9) or not (
                                apart(rows[0][0], rows[1][0]) and apart(rows[0][0], rows[2][0])
                                and apart(rows[1][0], rows[2][0])):
                            continue
                        sol = _solve3([(row[0], row[1]) for row in rows])
                        if (sol is None or not 0.0 < sol[2] <= extent
                                or not bsp.low[0] <= sol[0] <= bsp.high[0]
                                or not bsp.low[1] <= sol[1] <= bsp.high[1]):
                            continue
                        circle = sol + (sum(cots) / 3.0,)
                        inliers = [m for m in range(count)
                                   if (_residual(members[m], circle) or (math.inf,))[0]
                                   <= ROUND_PLANE_TOL_M]
                        if best is None or len(inliers) > len(best[1]):
                            best = (circle, inliers)
    if best is None:
        return None
    circle, inliers = best
    oriented = [_oriented(members[m], _residual(members[m], circle)[1]) for m in inliers]
    azimuths = {round(row[0] % (2.0 * math.pi), 4) for row in oriented}
    if len(azimuths) < ROUND_MIN_PLANES or _span_deg([row[0] for row in oriented]) < (
            ROUND_MIN_SPAN_DEG):
        return None
    sums = [[0.0] * 4 for _ in range(3)]
    for a, e, _c in oriented:
        row = (math.cos(a), math.sin(a), 1.0)
        for r in range(3):
            for c in range(3):
                sums[r][c] += row[r] * row[c]
            sums[r][3] += row[r] * e
    solved = _solve_normal(sums)
    if solved is None or solved[2] <= 0.0:
        return None
    cot = sum(row[2] for row in oriented) / len(oriented)
    return (solved[0], solved[1], solved[2], cot), set(inliers)


def _solve_normal(m):
    """\\brief The solution of a 3x3 linear system given as an augmented matrix, None when
    singular."""
    m = [list(row) for row in m]
    for col in range(3):
        pivot = max(range(col, 3), key=lambda r: abs(m[r][col]))
        if abs(m[pivot][col]) < 1e-9:
            return None
        m[col], m[pivot] = m[pivot], m[col]
        for r in range(3):
            if r != col:
                f = m[r][col] / m[col][col]
                m[r] = [m[r][i] - f * m[col][i] for i in range(4)]
    return tuple(m[i][3] / m[i][i] for i in range(3))


# ISSUE 26-11-22-10 box corners poke out past an extracted round top
def _extract_round(grid, axes, planes, keep_open, ids):
    """\\brief (frustum shapes, remaining ids, open round surface m2): the solid runs of the cones
    and cylinders of _round_axes taken out of the shell cells `ids` before the top-down fit, and
    the round surface they put in open air (per extracted layer 2 pi r * 1 m * the empty share of
    its outside ring).
    \\detail Per axis (cx, cy, r0, cot) and 1 m z layer k with radius r = r(k + 0.5) >=
    ROUND_MIN_RADIUS_M: the layer passes when at least ROUND_FILL_MIN of the cells with centre
    within r - 0.5 m of the axis are in `ids`, no keep_open cell has its centre within
    r + ROUND_RIM_M of the axis, and at least
    ROUND_OUTSIDE_EMPTY_MIN of the shell cells with centre between r + ROUND_RIM_M and
    r + ROUND_OUTSIDE_M from the axis are empty (the cone's surface is open air). Each run of
    consecutive passing layers (at least ROUND_MIN_LAYERS) becomes a frustum from the run's
    bottom to its top cell boundary with the cone's radii there, heights snapped as
    _snap_frustum does (the unsnapped heights when the snapped frustum would hold a keep_open
    cell centre; the run is dropped when that frustum still would); the cells with centre within
    r(z) + ROUND_RIM_M of the axis in those layers leave `ids` (the rim's partly filled cells go
    with the frustum). So no extracted frustum holds the centre of a keep_open cell."""
    left = set(ids)
    nx_, ny_, nz_ = grid.dims
    ox, oy, oz = grid.origin_m
    shapes = []
    surface = 0.0
    for cx, cy, r0, cot in axes:
        passing = []
        for k in range(nz_):
            z = oz + k + 0.5
            r = r0 - cot * z
            if r < ROUND_MIN_RADIUS_M:
                passing.append(None)
                continue
            inner, filled, blocked = 0, 0, False
            outer, empty = 0, 0
            ring = []
            reach = r + ROUND_OUTSIDE_M + 1.0
            for j in range(max(0, math.floor(cy - reach - oy)),
                           min(ny_, math.ceil(cy + reach - oy))):
                y = oy + j + 0.5
                for i in range(max(0, math.floor(cx - reach - ox)),
                               min(nx_, math.ceil(cx + reach - ox))):
                    x = ox + i + 0.5
                    dist = math.hypot(x - cx, y - cy)
                    c = (k * ny_ + j) * nx_ + i
                    if dist <= r - 0.5:
                        inner += 1
                        filled += c in left
                    if dist <= r + ROUND_RIM_M and c in keep_open:
                        blocked = True
                    if dist <= r + ROUND_RIM_M:
                        ring.append(c)
                    elif dist <= r + ROUND_OUTSIDE_M:
                        outer += 1
                        empty += not grid.cells[c]
            ok = (inner > 0 and not blocked and filled >= ROUND_FILL_MIN * inner
                  and empty >= ROUND_OUTSIDE_EMPTY_MIN * outer)
            passing.append((ring, 2.0 * math.pi * r * empty / outer) if ok else None)
        k = 0
        while k < nz_:
            if passing[k] is None:
                k += 1
                continue
            start = k
            while k < nz_ and passing[k] is not None:
                k += 1
            if k - start < ROUND_MIN_LAYERS:
                continue
            z0, z1 = oz + start, oz + k
            raw = ("frustum", cx, cy, r0 - cot * z0, r0 - cot * z1, z0, z1)
            shape = _snap_frustum(raw, planes, grid)
            if _holds_any(grid, shape, keep_open):
                shape = raw
            if _holds_any(grid, shape, keep_open):
                continue
            shapes.append(shape)
            for layer in range(start, k):
                left.difference_update(passing[layer][0])
                surface += passing[layer][1]
    return shapes, sorted(left), surface


def _components(grid, ids):
    """\\brief The 6-connected components of the cell index list `ids`, each component starting
    from the earliest unvisited id of `ids` (so components come in the order of their first
    member in `ids`)."""
    member = set(ids)
    seen = set()
    result = []
    for start in ids:
        if start in seen:
            continue
        seen.add(start)
        comp, stack = [], [start]
        while stack:
            c = stack.pop()
            comp.append(c)
            for n in _neighbours(grid, c):
                if n in member and n not in seen:
                    seen.add(n)
                    stack.append(n)
        result.append(comp)
    return result


def _linfit(xs, ys):
    """\\brief (a, b) of the least-squares line y = a + b x; b = 0 when the xs do not vary."""
    n = len(xs)
    mx = sum(xs) / n
    my = sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    b = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx if sxx > 0 else 0.0
    return my - b * mx, b


def _frame(pts, yaw_deg):
    """\\brief Local points turned into the frame of yaw `yaw_deg`: (u, v, z) with
    u = x cos + y sin, v = -x sin + y cos."""
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return [(x * c + y * s, -x * s + y * c, z) for x, y, z in pts]


def _to_local(u, v, yaw_deg):
    """\\brief The local (x, y) of frame point (u, v) in the frame of yaw `yaw_deg`."""
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return u * c - v * s, u * s + v * c


def _layers(fp):
    """\\brief Per 1 m z layer (floor of z) of frame points: [u min, u max, v min, v max, count]."""
    by = {}
    for u, v, z in fp:
        k = math.floor(z)
        e = by.get(k)
        if e is None:
            by[k] = [u, u, v, v, 1]
        else:
            e[0] = min(e[0], u)
            e[1] = max(e[1], u)
            e[2] = min(e[2], v)
            e[3] = max(e[3], v)
            e[4] += 1
    return by


def _raster_iou(pts, yaw_deg):
    """\\brief The raster IoU of a region's box in the frame of `yaw_deg`: len(pts) / (C * nz).
    \\pre pts non-empty cell centres on one 1 m lattice (every x congruent to pts[0] x and every
    y to pts[0] y mod 1, z values an integer apart).
    \\detail With (u, v) the frame coordinates (_frame), U = [min u - 1e-6, max u + 1e-6] and V
    likewise, C is the number of lattice points (x, y) of pts' lattice whose frame coordinates
    lie in U x V, and nz = round(max z - min z) + 1. Counted per lattice column x, whose y range
    inside U x V is one interval. At yaw 0 it equals cells / volume of the box around the cell
    bounds."""
    fp = _frame(pts, yaw_deg)
    us, vs, zs = [p[0] for p in fp], [p[1] for p in fp], [p[2] for p in fp]
    u0, u1 = min(us) - 1e-6, max(us) + 1e-6
    v0, v1 = min(vs) - 1e-6, max(vs) + 1e-6
    nz = int(round(max(zs) - min(zs))) + 1
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    xs = [_to_local(u, v, yaw_deg)[0] for u in (u0, u1) for v in (v0, v1)]
    fx = pts[0][0] - math.floor(pts[0][0])
    fy = pts[0][1] - math.floor(pts[0][1])
    count = 0
    for i in range(math.floor(min(xs) - fx), math.ceil(max(xs) - fx) + 1):
        x = i + fx
        lo, hi, ok = -1e18, 1e18, True
        for a, b, c_lo, c_hi in ((s, x * c, u0, u1), (c, -x * s, v0, v1)):
            if abs(a) < 1e-12:
                if not c_lo <= b <= c_hi:
                    ok = False
                    break
                continue
            y1, y2 = sorted(((c_lo - b) / a, (c_hi - b) / a))
            lo, hi = max(lo, y1), min(hi, y2)
        if ok and hi >= lo:
            count += max(0, math.floor(hi - fy) - math.ceil(lo - fy) + 1)
    return len(pts) / float(count * nz)


def _fit_candidates(pts, yaw_deg, allow_round, raster_judge=False):
    """\\brief [(iou, kind, shape)] of one region's 1 m cell centres in the frame of `yaw_deg`.
    \\detail Hits are counted on the 8 sub-sample points (offsets SUBSAMPLE_OFFSETS_M per axis,
    weight 1/8) of every cell for regions of <= SUBSAMPLE_MAX_CELLS cells, else on the centres;
    IoU = hits / (cells + volume - hits). Shapes (frame metres): box ("prism", yaw, sides, z0,
    z1) around the cell bounds; tapered ("prism", ...) with each side the least-squares line over
    the 1 m z layers of the layer's extreme centre plus half a cell; frustum ("frustum", cx, cy,
    rb, rt, z0, z1) when the region passes the round gate (only with allow_round); wedge
    ("wedge", yaw, axis, rising, u0, u1, v0, v1, z0, z1) rising along u or v either way. A
    prism's sides are (a, b) lines s(z) = a + b z for u low, u high, v low, v high. The box's
    IoU is cells / its volume, or _raster_iou(pts, yaw_deg) with raster_judge; the other
    candidates are scored the same either way."""
    n = len(pts)
    if n <= SUBSAMPLE_MAX_CELLS:
        probe = [(x + a, y + b, z + c) for x, y, z in pts for a in SUBSAMPLE_OFFSETS_M
                 for b in SUBSAMPLE_OFFSETS_M for c in SUBSAMPLE_OFFSETS_M]
        w = 1.0 / 8.0
    else:
        probe, w = pts, 1.0
    fp = _frame(pts, yaw_deg)
    fq = _frame(probe, yaw_deg)
    us = [p[0] for p in fp]
    vs = [p[1] for p in fp]
    zs = [p[2] for p in fp]
    u0, u1, v0, v1 = min(us) - 0.5, max(us) + 0.5, min(vs) - 0.5, max(vs) + 0.5
    z0, z1 = min(zs) - 0.5, max(zs) + 0.5
    du, dv, dz = u1 - u0, v1 - v0, z1 - z0
    out = []
    vbox = du * dv * dz
    out.append((_raster_iou(pts, yaw_deg) if raster_judge else n / vbox, "box",
                ("prism", yaw_deg, ((u0, 0.0), (u1, 0.0), (v0, 0.0), (v1, 0.0)), z0, z1)))
    lay = _layers(fp)
    ks = sorted(lay)
    if len(ks) >= 2:
        zc = [k + 0.5 for k in ks]
        lines = [_linfit(zc, [lay[k][e] for k in ks]) for e in range(4)]

        def ext(e, z):
            return lines[e][0] + lines[e][1] * z

        def area(z):
            wu = max(0.0, ext(1, z) - ext(0, z) + 1.0)
            wv = max(0.0, ext(3, z) - ext(2, z) + 1.0)
            return wu * wv
        vt = dz / 6.0 * (area(z0) + 4.0 * area((z0 + z1) / 2.0) + area(z1))
        hits = w * sum(1 for u, v, z in fq if z0 <= z <= z1
                       and ext(0, z) - 0.5 <= u <= ext(1, z) + 0.5
                       and ext(2, z) - 0.5 <= v <= ext(3, z) + 0.5)
        if vt > 0:
            sides = ((lines[0][0] - 0.5, lines[0][1]), (lines[1][0] + 0.5, lines[1][1]),
                     (lines[2][0] - 0.5, lines[2][1]), (lines[3][0] + 0.5, lines[3][1]))
            out.append((hits / (n + vt - hits), "tapered", ("prism", yaw_deg, sides, z0, z1)))
    if allow_round:
        out.extend(_frustum_candidates(pts, probe, w, lay, ks, z0, z1))
    vw = vbox / 2.0
    for axis in (0, 1):
        for rising in (True, False):
            lo, span = (u0, du) if axis == 0 else (v0, dv)
            count = 0
            for q in fq:
                s = (q[axis] - lo) / span if rising else (lo + span - q[axis]) / span
                s = min(1.0, max(0.0, s))
                if q[2] <= z0 + dz * s:
                    count += 1
            hits = w * count
            out.append((hits / (n + vw - hits), "wedge",
                        ("wedge", yaw_deg, axis, rising, u0, u1, v0, v1, z0, z1)))
    return out


def _frustum_candidates(pts, probe, w, lay, ks, z0, z1):
    """\\brief [(iou, "frustum", shape)] of a region: none when it fails the round gate, else a
    cylinder and, with >= 2 layers, a frustum.
    \\detail Gate: >= ROUND_MIN_CELLS cells, layers of >= ROUND_LAYER_MIN_CELLS cells ("big")
    at least max(1, layers // 2), and in each big layer the farthest cell centre from the
    region's centroid (x, y) <= ROUND_RADIUS_FACTOR r + ROUND_RADIUS_SLACK_M with
    r = sqrt(cells / pi). The cylinder's radius is sqrt(mean big-layer cells / pi); the
    frustum's radius is the least-squares line over the layers' r, clamped at 0 at z0 and z1."""
    n = len(pts)
    cx = sum(p[0] for p in pts) / n
    cy = sum(p[1] for p in pts) / n
    dist_by = {}
    for x, y, z in pts:
        k = math.floor(z)
        dist_by[k] = max(dist_by.get(k, 0.0), math.hypot(x - cx, y - cy))
    big = [k for k in ks if lay[k][4] >= ROUND_LAYER_MIN_CELLS]
    if n < ROUND_MIN_CELLS or len(big) < max(1, len(ks) // 2):
        return []
    radii = []
    for k in ks:
        r = math.sqrt(lay[k][4] / math.pi)
        radii.append(r)
        if (lay[k][4] >= ROUND_LAYER_MIN_CELLS
                and dist_by[k] > ROUND_RADIUS_FACTOR * r + ROUND_RADIUS_SLACK_M):
            return []
    lines = [(math.sqrt(sum(lay[k][4] for k in big) / len(big) / math.pi), 0.0)]
    if len(ks) >= 2:
        lines.append(_linfit([k + 0.5 for k in ks], radii))
    out = []
    for a, b in lines:
        rb, rt = max(0.0, a + b * z0), max(0.0, a + b * z1)
        vf = math.pi * (z1 - z0) / 3.0 * (rb * rb + rb * rt + rt * rt)
        if vf <= 0:
            continue
        hits = w * sum(1 for x, y, z in probe if z0 <= z <= z1
                       and math.hypot(x - cx, y - cy) <= a + b * z)
        out.append((hits / (n + vf - hits), "frustum", ("frustum", cx, cy, rb, rt, z0, z1)))
    return out


def _sse_prefix(xs, ys):
    """\\brief Prefix sums (n, sx, sxx, sy, sxy, syy) for O(1) range linear-regression SSE."""
    pre = [(0, 0.0, 0.0, 0.0, 0.0, 0.0)]
    for x, y in zip(xs, ys):
        n, sx, sxx, sy, sxy, syy = pre[-1]
        pre.append((n + 1, sx + x, sxx + x * x, sy + y, sxy + x * y, syy + y * y))
    return pre


def _range_sse(pre, a, b):
    """\\brief The residual sum of squares of the least-squares line over entries [a, b)."""
    n = pre[b][0] - pre[a][0]
    if n < 2:
        return 0.0
    sx = pre[b][1] - pre[a][1]
    sxx = pre[b][2] - pre[a][2]
    sy = pre[b][3] - pre[a][3]
    sxy = pre[b][4] - pre[a][4]
    syy = pre[b][5] - pre[a][5]
    vxx = sxx - sx * sx / n
    vxy = sxy - sx * sy / n
    vyy = syy - sy * sy / n
    if vxx <= _VARIANCE_EPS:
        return max(0.0, vyy)
    return max(0.0, vyy - vxy * vxy / vxx)


def _cut_options(pts, yaw_deg):
    """\\brief The candidate cuts (axis 0 u / 1 v / 2 z, coordinate) of a region in the frame of
    `yaw_deg`, in the order z, u, v: per axis with >= 2 slabs the boundary with the largest drop
    in the summed piecewise linear-fit SSE of the four extent profiles (when above 1e-6) and the
    boundary with the largest jump in slab cell count, duplicates removed."""
    fp = _frame(pts, yaw_deg)
    options = []
    for axis in (2, 0, 1):
        others = [a for a in (0, 1, 2) if a != axis]
        slabs = {}
        for p in fp:
            t = math.floor(p[axis])
            e = slabs.get(t)
            o0, o1 = p[others[0]], p[others[1]]
            if e is None:
                slabs[t] = [o0, o0, o1, o1, 1]
            else:
                e[0] = min(e[0], o0)
                e[1] = max(e[1], o0)
                e[2] = min(e[2], o1)
                e[3] = max(e[3], o1)
                e[4] += 1
        ts = sorted(slabs)
        if len(ts) < 2:
            continue
        xs = [t + 0.5 for t in ts]
        pres = [_sse_prefix(xs, [slabs[t][e] for t in ts]) for e in range(4)]
        total = sum(_range_sse(p, 0, len(ts)) for p in pres)
        best = None
        jump = None
        for c in range(1, len(ts)):
            gain = total - sum(_range_sse(p, 0, c) + _range_sse(p, c, len(ts)) for p in pres)
            if best is None or gain > best[0] + _CUT_GAIN_EPS:
                best = (gain, float(ts[c]))
            step = abs(slabs[ts[c]][4] - slabs[ts[c - 1]][4])
            if jump is None or step > jump[0]:
                jump = (step, float(ts[c]))
        for option in ((axis, best[1]) if best[0] > _CUT_GAIN_MIN else None, (axis, jump[1])):
            if option is not None and option not in options:
                options.append(option)
    return options


def _best_cut(pts, yaw_deg, allow_round, raster_judge=False):
    """\\brief The cut of _cut_options whose halves fit best: the largest sum over both halves of
    cells * best candidate IoU (_fit_candidates in the frame of `yaw_deg`, with raster_judge),
    ties to the earliest; None without an option that leaves cells on both sides."""
    fp = _frame(pts, yaw_deg)
    best = None
    for axis, at in _cut_options(pts, yaw_deg):
        halves = ([p for p, f in zip(pts, fp) if f[axis] < at],
                  [p for p, f in zip(pts, fp) if f[axis] >= at])
        if not halves[0] or not halves[1]:
            continue
        score = sum(len(h) * max(c[0] for c in _fit_candidates(h, yaw_deg, allow_round,
                                                                raster_judge))
                    for h in halves)
        if best is None or score > best[0] + _CUT_GAIN_EPS:
            best = (score, axis, at)
    return None if best is None else (best[1], best[2])


def _frame_point(shape, x, y):
    """\\brief (u, v) of local (x, y) in a shape's frame (a frustum's frame is local x, y)."""
    if shape[0] == "frustum":
        return x, y
    c, s = math.cos(math.radians(shape[1])), math.sin(math.radians(shape[1]))
    return x * c + y * s, -x * s + y * c


def _inside(shape, u, v, z):
    """\\brief Whether frame point (u, v, z) lies in a candidate shape (bounds inclusive)."""
    if shape[0] == "prism":
        _kind, _yaw, sides, z0, z1 = shape
        if not z0 <= z <= z1:
            return False
        return (sides[0][0] + sides[0][1] * z <= u <= sides[1][0] + sides[1][1] * z
                and sides[2][0] + sides[2][1] * z <= v <= sides[3][0] + sides[3][1] * z)
    if shape[0] == "frustum":
        _kind, cx, cy, rb, rt, z0, z1 = shape
        if not z0 <= z <= z1:
            return False
        return math.hypot(u - cx, v - cy) <= rb + (rt - rb) * (z - z0) / (z1 - z0)
    _kind, _yaw, axis, rising, u0, u1, v0, v1, z0, z1 = shape
    if not (u0 <= u <= u1 and v0 <= v <= v1 and z0 <= z <= z1):
        return False
    a, lo, hi = (u, u0, u1) if axis == 0 else (v, v0, v1)
    s = (a - lo) / (hi - lo) if rising else (hi - a) / (hi - lo)
    return z <= z0 + (z1 - z0) * s


def _shape_bounds(shape):
    """\\brief ((x0, y0, z0), (x1, y1, z1)): the local axis-aligned bounds of a candidate shape."""
    if shape[0] == "frustum":
        _kind, cx, cy, rb, rt, z0, z1 = shape
        r = max(rb, rt)
        return (cx - r, cy - r, z0), (cx + r, cy + r, z1)
    if shape[0] == "prism":
        _kind, yaw, sides, z0, z1 = shape
        corners = []
        for z in (z0, z1):
            ext = [a + b * z for a, b in sides]
            corners += [(ext[0], ext[2]), (ext[1], ext[2]), (ext[1], ext[3]), (ext[0], ext[3])]
    else:
        _kind, yaw, _axis, _rising, u0, u1, v0, v1, z0, z1 = shape
        corners = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
    points = [_to_local(u, v, yaw) for u, v in corners]
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return (min(xs), min(ys), z0), (max(xs), max(ys), z1)


def _blocked(grid, shape, keep_open):
    """\\brief Whether a candidate shape may not be accepted: the centre of a cell of `keep_open`
    lies in it, or the empty 1 m shell cells whose centres lie in it form a 6-connected
    component that touches both the lowest and the highest 1 m layer (floor of the frame
    coordinate) of the covered cells along the frame's u axis, or along its v axis (the passage
    rule)."""
    low, high = _shape_bounds(shape)
    nx_, ny_, nz_ = grid.dims
    ranges = []
    for axis, size in zip(range(3), (nx_, ny_, nz_)):
        first = max(0, math.floor(low[axis] - grid.origin_m[axis] - 0.5))
        last = min(size - 1, math.ceil(high[axis] - grid.origin_m[axis] - 0.5))
        if first > last:
            return False
        ranges.append((first, last))
    layers = {}
    empty = []
    lo_u = lo_v = math.inf
    hi_u = hi_v = -math.inf
    for k in range(ranges[2][0], ranges[2][1] + 1):
        z = grid.origin_m[2] + k + 0.5
        for j in range(ranges[1][0], ranges[1][1] + 1):
            y = grid.origin_m[1] + j + 0.5
            row = (k * ny_ + j) * nx_
            for i in range(ranges[0][0], ranges[0][1] + 1):
                x = grid.origin_m[0] + i + 0.5
                u, v = _frame_point(shape, x, y)
                if not _inside(shape, u, v, z):
                    continue
                lu, lv = math.floor(u), math.floor(v)
                lo_u, hi_u = min(lo_u, lu), max(hi_u, lu)
                lo_v, hi_v = min(lo_v, lv), max(hi_v, lv)
                if row + i in keep_open:
                    return True
                if not grid.cells[row + i]:
                    layers[row + i] = (lu, lv)
                    empty.append(row + i)
    for comp in _components(grid, empty):
        us = {layers[c][0] for c in comp}
        vs = {layers[c][1] for c in comp}
        if (lo_u in us and hi_u in us) or (lo_v in vs and hi_v in vs):
            return True
    return False


def _holds_any(grid, shape, cells):
    """\\brief Whether the centre of any cell of `cells` (indices into `grid`) lies in `shape`."""
    for c in cells:
        x, y, z = _centre(grid, c)
        u, v = _frame_point(shape, x, y)
        if _inside(shape, u, v, z):
            return True
    return False


class _Planes:
    """\\brief The BSP's node planes as unit normals with sorted offsets (n·p = offset), grouped by
    normal, for snapping faces."""

    def __init__(self, bsp):
        """\\brief Collects every node plane of `bsp`, normalised, deduplicated."""
        groups = {}
        for nx, ny, nz, d, _front, _back in bsp.nodes:
            length = math.sqrt(nx * nx + ny * ny + nz * nz)
            if length == 0.0:
                continue
            n = (nx / length, ny / length, nz / length)
            key = tuple(round(value, _PLANE_KEY_DECIMALS) for value in n)
            groups.setdefault(key, (n, set()))[1].add(-d / length)
        self.groups = [(n, sorted(offsets)) for n, offsets in groups.values()]
        self.cos_max = math.cos(math.radians(SNAP_ANGLE_DEG))

    def fit_side(self, yaw_deg, side, slope, surface):
        """\\brief The side line (a, b), w = a + b z for the side's frame coordinate w, of the node
        plane that best fits a prism side's surface points, or None.
        \\detail side 0..3: u low, u high, v low, v high in the frame of `yaw_deg`; slope: the
        side's fitted dw/dz; surface: (w, perpendicular frame coordinate, z) points. A plane
        qualifies when its normal (either orientation) has a horizontal part pointing out of the
        side within SIDE_AZIMUTH_TOL_DEG and a slope dw/dz whose angle from vertical is within
        SIDE_TILT_TOL_DEG of the side's, and the RMS horizontal distance from the points to it is
        <= SNAP_MAX_M; of those the lowest RMS wins (ties to the earlier group and offset). The
        plane's line is taken at the points' mean perpendicular coordinate."""
        sign = 1.0 if side in (1, 3) else -1.0
        axis = 0 if side < 2 else 1
        c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
        frame_axes = ((c, s), (-s, c))
        cos_az = math.cos(math.radians(SIDE_AZIMUTH_TOL_DEG))
        perp_mean = sum(p[1] for p in surface) / len(surface)
        target_tilt = math.degrees(math.atan(slope))
        best = None
        for n, offsets in self.groups:
            along = n[0] * frame_axes[axis][0] + n[1] * frame_axes[axis][1]
            perp = n[0] * frame_axes[1 - axis][0] + n[1] * frame_axes[1 - axis][1]
            horizontal = math.hypot(along, perp)
            if horizontal < SIDE_MIN_HORIZONTAL or abs(along) < cos_az * horizontal:
                continue
            flip = sign if along * sign > 0 else -sign
            na, npp, nz = flip * along, flip * perp, flip * n[2]
            b = -nz / na
            if abs(b) < SIDE_VERTICAL_EPS:
                b = 0.0
            if abs(math.degrees(math.atan(b)) - target_tilt) > SIDE_TILT_TOL_DEG:
                continue
            scale = 1.0 / math.sqrt(1.0 + b * b)
            want = sum(na * w + npp * perp_mean + nz * z for w, _p, z in surface) / len(surface)
            signed = [flip * value for value in offsets]
            ordered = sorted(signed)
            at = bisect.bisect_left(ordered, want)
            for index in (at - 1, at):
                if not 0 <= index < len(ordered):
                    continue
                offset = ordered[index]
                a = (offset - npp * perp_mean) / na
                rms = math.sqrt(sum(((a + b * z) - w) ** 2 for w, _p, z in surface)
                                / len(surface)) * scale
                if rms <= SNAP_MAX_M and (best is None or rms < best[0]):
                    best = (rms, (a, b))
        return None if best is None else best[1]

    def snap(self, normal, offset):
        """\\brief The offset of the plane nearest to `offset` among the node planes whose normal
        (either orientation) is within SNAP_ANGLE_DEG of local `normal` and whose offset (in that
        orientation) is within SNAP_MAX_M of `offset`; None when there is none."""
        best = None
        for n, offsets in self.groups:
            dot = n[0] * normal[0] + n[1] * normal[1] + n[2] * normal[2]
            if abs(dot) < self.cos_max:
                continue
            sign = 1.0 if dot > 0 else -1.0
            target = sign * offset
            at = bisect.bisect_left(offsets, target)
            for index in (at - 1, at):
                if 0 <= index < len(offsets):
                    delta = abs(offsets[index] - target)
                    if delta <= SNAP_MAX_M and (best is None or delta < best[0]):
                        best = (delta, sign * offsets[index])
        return None if best is None else best[1]


def _frame_normal(yaw_deg, nu, nv, nz):
    """\\brief The local normal of frame normal (nu, nv, nz) in the frame of `yaw_deg`."""
    x, y = _to_local(nu, nv, yaw_deg)
    return x, y, nz


def _face_exposed(grid, corners, normal):
    """\\brief Whether no shell-solid 1 m cell of `grid` lies just beyond a planar face: the face
    is the quad of local `corners` (4 points in order), sampled on a lattice of at most
    EXPOSURE_STEP_M per edge (edges and corners included), each sample moved EXPOSURE_STEP_M out
    along the unit local `normal`; samples outside the grid count as empty."""
    p0, p1, _p2, p3 = corners
    steps = [max(1, math.ceil(math.dist(p0, q) / EXPOSURE_STEP_M)) for q in (p1, p3)]
    for i in range(steps[0] + 1):
        s = i / steps[0]
        for j in range(steps[1] + 1):
            t = j / steps[1]
            point = [(1 - s) * (1 - t) * corners[0][a] + s * (1 - t) * corners[1][a]
                     + s * t * corners[2][a] + (1 - s) * t * corners[3][a]
                     + EXPOSURE_STEP_M * normal[a] for a in range(3)]
            c = _cell_index(grid, point)
            if c is not None and grid.cells[c]:
                return False
    return True


def _frame_quad(yaw_deg, points):
    """\\brief Frame points (u, v, z) of the frame of `yaw_deg` as local (x, y, z) points."""
    return [_to_local(u, v, yaw_deg) + (z,) for u, v, z in points]


def _side_bias(yaw_deg):
    """\\brief How far (m) a side face fitted around 1 m cell centres in the frame of `yaw_deg`
    lies outside the surface on average: half the cell's extent across the face, 0.5 (|cos yaw| +
    |sin yaw|), less SNAP_BIAS_M (a cell is solid when its sub-sample a quarter cell inside is)."""
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return 0.5 * (abs(c) + abs(s)) - SNAP_BIAS_M


def _prism_face(shape, face):
    """\\brief The local corners of a prism face: 0..3 the sides u low, u high, v low, v high, 4 the
    bottom, 5 the top."""
    _kind, yaw, sides, z0, z1 = shape
    lo = [a + b * z0 for a, b in sides]
    hi = [a + b * z1 for a, b in sides]
    if face >= 4:
        e, z = (lo, z0) if face == 4 else (hi, z1)
        return _frame_quad(yaw, [(e[0], e[2], z), (e[1], e[2], z), (e[1], e[3], z),
                                 (e[0], e[3], z)])
    if face < 2:
        return _frame_quad(yaw, [(lo[face], lo[2], z0), (lo[face], lo[3], z0),
                                 (hi[face], hi[3], z1), (hi[face], hi[2], z1)])
    return _frame_quad(yaw, [(lo[0], lo[face], z0), (lo[1], lo[face], z0),
                             (hi[1], hi[face], z1), (hi[0], hi[face], z1)])


def _snap_prism(shape, planes, grid, pts):
    """\\brief A prism shape with its exposed sides fitted to source planes, then its exposed bottom
    and top snapped, each face kept where it is when no plane qualifies or when the result would
    lose its top face, its bottom face or its height.
    \\detail Only a face with no shell-solid cell just beyond it (_face_exposed) moves, so a face
    on a region cut keeps its contact with the neighbouring piece. A side takes the plane of
    _Planes.fit_side for the region's per-layer surface points on that side (its extreme cell
    centre moved out by half a cell less _side_bias): the plane's offset and slope replace the
    side's, so stacked pieces on one sloped wall share its plane. The bottom and top snap to the
    plane nearest to their expected surface (moved inward by SNAP_BIAS_M)."""
    _kind, yaw, sides, z0, z1 = shape
    exposed = [_face_exposed(grid, _prism_face(shape, face), normal) for face, normal in
               enumerate(_prism_normals(shape))]
    sides = list(sides)
    bias = _side_bias(yaw)
    lay = _layers(_frame(pts, yaw))
    for e in range(4):
        if not exposed[e]:
            continue
        sign = 1.0 if e in (1, 3) else -1.0
        other = 2 if e < 2 else 0
        surface = [(lay[k][e] + sign * (0.5 - bias), (lay[k][other] + lay[k][other + 1]) / 2.0,
                    k + 0.5) for k in sorted(lay)]
        line = planes.fit_side(yaw, e, sides[e][1], surface)
        if line is None:
            continue
        trial = list(sides)
        trial[e] = line
        if _prism_valid(trial, z0, z1):
            sides = trial
    z0, z1 = _snap_heights(z0, z1, planes, lambda nz0, nz1: _prism_valid(sides, nz0, nz1),
                           exposed[4:])
    return ("prism", yaw, tuple(sides), z0, z1)


def _sides_on_planes(shape, planes, grid, pts):
    """\\brief Whether all four sides of a prism shape are exposed (_face_exposed) and each takes a
    source plane by _Planes.fit_side (the plane evidence that lets a prism with IoU in
    [PLANE_IOU_MIN, FIT_IOU_MIN) be accepted)."""
    _kind, yaw, sides, _z0, _z1 = shape
    bias = _side_bias(yaw)
    lay = _layers(_frame(pts, yaw))
    for e, normal in enumerate(_prism_normals(shape)[:4]):
        if not _face_exposed(grid, _prism_face(shape, e), normal):
            return False
        sign = 1.0 if e in (1, 3) else -1.0
        other = 2 if e < 2 else 0
        surface = [(lay[k][e] + sign * (0.5 - bias), (lay[k][other] + lay[k][other + 1]) / 2.0,
                    k + 0.5) for k in sorted(lay)]
        if planes.fit_side(yaw, e, sides[e][1], surface) is None:
            return False
    return True


def _prism_normals(shape):
    """\\brief The outward local unit normals of a prism's faces in _prism_face order."""
    _kind, yaw, sides, _z0, _z1 = shape
    result = []
    for e, (_a, b) in enumerate(sides):
        length = math.sqrt(1.0 + b * b)
        sign = 1.0 if e in (1, 3) else -1.0
        nu, nv = (sign, 0.0) if e < 2 else (0.0, sign)
        result.append(_frame_normal(yaw, nu / length, nv / length, -sign * b / length))
    return result + [(0.0, 0.0, -1.0), (0.0, 0.0, 1.0)]


def _snap_heights(z0, z1, planes, valid, exposed):
    """\\brief (z0, z1) with the bottom, then the top, snapped to the horizontal plane nearest to
    the face moved inward by SNAP_BIAS_M (within SNAP_MAX_M of that); a face whose `exposed`
    entry (bottom, top) is False stays, and a snap is skipped unless the result keeps z0 < z1
    and passes valid(z0, z1)."""
    for normal_z, current, free in ((-1.0, z0, exposed[0]), (1.0, z1, exposed[1])):
        if not free:
            continue
        snapped = planes.snap((0.0, 0.0, normal_z), normal_z * current - SNAP_BIAS_M)
        if snapped is None:
            continue
        nz0, nz1 = (normal_z * snapped, z1) if normal_z < 0 else (z0, normal_z * snapped)
        if nz1 > nz0 and valid(nz0, nz1):
            z0, z1 = nz0, nz1
    return z0, z1


def _snap_frustum(shape, planes, grid):
    """\\brief A frustum shape with its bottom and top snapped as _snap_heights does, each only
    when exposed (_face_exposed over the square around its disc); the radii are not snapped (a
    radius line moves with its height)."""
    _kind, cx, cy, rb, rt, z0, z1 = shape
    exposed = []
    for z, r, normal_z in ((z0, rb, -1.0), (z1, rt, 1.0)):
        r = max(r, EXPOSURE_STEP_M)
        corners = [(cx - r, cy - r, z), (cx + r, cy - r, z), (cx + r, cy + r, z),
                   (cx - r, cy + r, z)]
        exposed.append(_face_exposed(grid, corners, (0.0, 0.0, normal_z)))
    n0, n1 = _snap_heights(z0, z1, planes, lambda a, b: True, exposed)

    def radius(z):
        return max(0.0, rb + (rt - rb) * (z - z0) / (z1 - z0))
    return ("frustum", cx, cy, radius(n0), radius(n1), n0, n1)


def _prism_valid(sides, z0, z1):
    """\\brief Whether a prism's bottom and top rectangles both have positive extents."""
    for z in (z0, z1):
        ext = [a + b * z for a, b in sides]
        if ext[1] <= ext[0] or ext[3] <= ext[2]:
            return False
    return True


def _wedge_box_face(shape, index):
    """\\brief The local corners of the vertical rectangle of a wedge's column at bound `index`
    (0 u low, 1 u high, 2 v low, 3 v high) over [z0, z1]; for a side across the slope this
    covers its triangle."""
    _kind, yaw, _axis, _rising, u0, u1, v0, v1, z0, z1 = shape
    at = (u0, u1, v0, v1)[index]
    if index < 2:
        return _frame_quad(yaw, [(at, v0, z0), (at, v1, z0), (at, v1, z1), (at, v0, z1)])
    return _frame_quad(yaw, [(u0, at, z0), (u1, at, z0), (u1, at, z1), (u0, at, z1)])


def _snap_wedge(shape, planes, grid):
    """\\brief A wedge shape with its exposed faces snapped: bottom, the two sides across the slope
    and the high end, then the sloped face (moved parallel; its toe and its high edge follow),
    each kept where it is when no plane qualifies, when it is not exposed (_face_exposed; a
    vertical face is tested over its whole column rectangle) or when the wedge would lose its
    extent.
    \\detail The bottom and the vertical faces snap to the plane nearest to their expected surface
    as in _snap_prism; the sloped face to the plane nearest to itself."""
    _kind, yaw, axis, rising, u0, u1, v0, v1, z0, z1 = shape
    b = [u0, u1, v0, v1]
    bias = _side_bias(yaw)
    bottom = _frame_quad(yaw, [(u0, v0, z0), (u1, v0, z0), (u1, v1, z0), (u0, v1, z0)])
    snapped = planes.snap((0.0, 0.0, -1.0), -z0 - SNAP_BIAS_M)
    if (snapped is not None and -snapped < z1
            and _face_exposed(grid, bottom, (0.0, 0.0, -1.0))):
        z0 = -snapped
    other = 1 - axis
    faces = [(2 * other, -1.0), (2 * other + 1, 1.0), (2 * axis + 1 if rising else 2 * axis,
                                                      1.0 if rising else -1.0)]
    for index, sign in faces:
        normal_axis = index // 2
        nu, nv = (sign, 0.0) if normal_axis == 0 else (0.0, sign)
        normal = _frame_normal(yaw, nu, nv, 0.0)
        if not _face_exposed(grid, _wedge_box_face(shape, index), normal):
            continue
        value = planes.snap(normal, sign * b[index] - bias)
        if value is None:
            continue
        trial = list(b)
        trial[index] = sign * value
        if trial[2 * normal_axis] < trial[2 * normal_axis + 1]:
            b = trial
    lo, hi = b[2 * axis], b[2 * axis + 1]
    slope = (z1 - z0) / (hi - lo) * (1.0 if rising else -1.0)
    start = lo if rising else hi
    intercept = z0 - slope * start
    length = math.sqrt(1.0 + slope * slope)
    na = -slope / length
    normal = _frame_normal(yaw, na if axis == 0 else 0.0, na if axis == 1 else 0.0, 1.0 / length)
    low_end, high_end = (lo, hi) if rising else (hi, lo)
    o0, o1 = b[2 * other], b[2 * other + 1]
    if axis == 0:
        slope_face = [(low_end, o0, z0), (low_end, o1, z0), (high_end, o1, z1), (high_end, o0, z1)]
    else:
        slope_face = [(o0, low_end, z0), (o1, low_end, z0), (o1, high_end, z1), (o0, high_end, z1)]
    value = planes.snap(normal, intercept / length)
    if value is not None and not _face_exposed(grid, _frame_quad(yaw, slope_face), normal):
        value = None
    if value is not None:
        moved = value * length
        toe = (z0 - moved) / slope
        top = moved + slope * (hi if rising else lo)
        if rising and toe < hi and top > z0:
            b[2 * axis], z1 = toe, top
        elif not rising and toe > lo and top > z0:
            b[2 * axis + 1], z1 = toe, top
    return ("wedge", yaw, axis, rising, b[0], b[1], b[2], b[3], z0, z1)


def _normalised_deg(value):
    """\\brief An angle in degrees mapped to (-180, 180]."""
    value = math.fmod(value, 360.0)
    if value <= -180.0:
        value += 360.0
    elif value > 180.0:
        value -= 360.0
    return value


def _min_extent(lo, hi):
    """\\brief (lo, hi) widened about its mid-line to at least TAPER_MIN_TOP_M."""
    if hi - lo >= TAPER_MIN_TOP_M:
        return lo, hi
    mid = (lo + hi) / 2.0
    return mid - TAPER_MIN_TOP_M / 2.0, mid + TAPER_MIN_TOP_M / 2.0


def _piece(kind, shape):
    """\\brief The FitPiece of an accepted candidate of `kind` with frame shape `shape`."""
    if shape[0] == "frustum":
        _kind, cx, cy, rb, rt, z0, z1 = shape
        rb = max(rb, TAPER_MIN_TOP_M)
        r = max(rb, rt)
        return FitPiece("frustum", (cx, cy, (z0 + z1) / 2.0), (r, r, (z1 - z0) / 2.0), 0.0,
                        bottom_radius=rb, top_radius=rt)
    if shape[0] == "wedge":
        _kind, yaw, axis, rising, u0, u1, v0, v1, z0, z1 = shape
        x, y = _to_local((u0 + u1) / 2.0, (v0 + v1) / 2.0, yaw)
        du, dv = (u1 - u0) / 2.0, (v1 - v0) / 2.0
        half = (du, dv, (z1 - z0) / 2.0) if axis == 0 else (dv, du, (z1 - z0) / 2.0)
        return FitPiece("wedge", (x, y, (z0 + z1) / 2.0), half,
                        _normalised_deg(yaw + _WEDGE_TURN_DEG[(axis, rising)]))
    _kind, yaw, sides, z0, z1 = shape
    bottom = [a + b * z0 for a, b in sides]
    top = [a + b * z1 for a, b in sides]
    for e in (0, 2):
        bottom[e], bottom[e + 1] = _min_extent(bottom[e], bottom[e + 1])
        top[e], top[e + 1] = _min_extent(top[e], top[e + 1])
    x, y = _to_local((bottom[0] + bottom[1]) / 2.0, (bottom[2] + bottom[3]) / 2.0, yaw)
    half = ((bottom[1] - bottom[0]) / 2.0, (bottom[3] - bottom[2]) / 2.0, (z1 - z0) / 2.0)
    centre = (x, y, (z0 + z1) / 2.0)
    yaw = _normalised_deg(yaw)
    if kind == "box":
        return FitPiece("box", centre, half, yaw)
    inset = (top[0] - bottom[0], bottom[1] - top[1], top[2] - bottom[2], bottom[3] - top[3])
    return FitPiece("tapered", centre, half, yaw, top_inset=inset)


def _piece_bounds(piece):
    """\\brief ((x0, y0, z0), (x1, y1, z1)): the local axis-aligned bounds of a FitPiece.
    \\detail A frustum: its centre +- half. Otherwise the bounds of its eight corners (the
    bottom rectangle at -half z, the top one with the insets applied at +half z) in the piece
    frame Rz(yaw)·Ry(pitch)·Rx(roll)."""
    cx, cy, cz = piece.centre
    hx, hy, hz = piece.half
    if piece.kind == "frustum":
        return (cx - hx, cy - hy, cz - hz), (cx + hx, cy + hy, cz + hz)
    n_u, p_u, n_v, p_v = piece.top_inset
    corners = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    corners += [(-hx + n_u, -hy + n_v), (hx - p_u, -hy + n_v), (hx - p_u, hy - p_v),
                (-hx + n_u, hy - p_v)]
    if piece.pitch_deg != 0.0 or piece.roll_deg != 0.0:
        axes = interior_slabs._axes(piece)
        points = [tuple(piece.centre[k] + u * axes[0][k] + v * axes[1][k]
                        + (hz if index >= 4 else -hz) * axes[2][k] for k in range(3))
                  for index, (u, v) in enumerate(corners)]
        return (tuple(min(p[k] for p in points) for k in range(3)),
                tuple(max(p[k] for p in points) for k in range(3)))
    points = [_to_local(u, v, piece.yaw_deg) for u, v in corners]
    xs = [cx + p[0] for p in points]
    ys = [cy + p[1] for p in points]
    return (min(xs), min(ys), cz - hz), (max(xs), max(ys), cz + hz)


def _piece_volume(piece):
    """\\brief The volume (m3) of a FitPiece."""
    hx, hy, hz = piece.half
    if piece.kind == "frustum":
        rb, rt = piece.bottom_radius, piece.top_radius
        return math.pi * 2.0 * hz / 3.0 * (rb * rb + rb * rt + rt * rt)
    if piece.kind == "wedge":
        return 4.0 * hx * hy * hz
    n_u, p_u, n_v, p_v = piece.top_inset
    bottom = (2.0 * hx, 2.0 * hy)
    top = (2.0 * hx - n_u - p_u, 2.0 * hy - n_v - p_v)
    mid = ((bottom[0] + top[0]) / 2.0, (bottom[1] + top[1]) / 2.0)
    return 2.0 * hz / 6.0 * (bottom[0] * bottom[1] + 4.0 * mid[0] * mid[1] + top[0] * top[1])


def _main_pieces(pieces):
    """\\brief (kept, dropped count): the pieces of the connected group (axis-aligned bounds in
    contact within interior_slopes.WEDGE_CONTACT_EPS_M, face or edge contact as
    interior_solid.main_group defines it) with the largest total volume, ties to the group
    holding the earliest piece, in input order."""
    bounds = [_piece_bounds(piece) for piece in pieces]
    group = [-1] * len(pieces)
    groups = []
    for start in range(len(pieces)):
        if group[start] >= 0:
            continue
        group[start] = len(groups)
        members, stack = [], [start]
        while stack:
            current = stack.pop()
            members.append(current)
            for other in range(len(pieces)):
                if group[other] < 0 and interior_solid._boxes_touch(
                        bounds[current], bounds[other], interior_slopes.WEDGE_CONTACT_EPS_M):
                    group[other] = group[start]
                    stack.append(other)
        groups.append(members)
    if not groups:
        return [], 0
    best = max(range(len(groups)),
               key=lambda g: (sum(_piece_volume(pieces[m]) for m in groups[g]), -g))
    kept = [piece for index, piece in enumerate(pieces) if group[index] == best]
    return kept, len(pieces) - len(kept)


def _best_merge(grid):
    """\\brief merge_boxes of `grid` in the order of MERGE_ORDERS with the fewest boxes, ties to the
    earliest."""
    best = None
    for order in interior_solid.MERGE_ORDERS:
        merged = interior_solid.merge_boxes(grid, order)
        if best is None or len(merged) < len(best):
            best = merged
    return best


def _box_face(box, axis, side):
    """\\brief The 4 local corners of face (axis, side 0 low / 1 high) of box (lo, hi)."""
    lo, hi = box
    at = hi[axis] if side else lo[axis]
    a, b = [x for x in range(3) if x != axis]
    corners = []
    for ca, cb in ((lo[a], lo[b]), (hi[a], lo[b]), (hi[a], hi[b]), (lo[a], hi[b])):
        point = [0.0, 0.0, 0.0]
        point[axis], point[a], point[b] = at, ca, cb
        corners.append(tuple(point))
    return corners


def _pool_pieces(sh, pool, keep_open):
    """\\brief The pool's 1 m cells as box pieces.
    \\detail The pool is coarsened to SHELL_CELL_M cells and merged best of MERGE_ORDERS (fewest
    boxes, ties to the earliest order), except that a coarse cell holding a cell of `keep_open`
    is left out and its pool cells are merged at 1 m instead (best of MERGE_ORDERS likewise).
    Each box is tightened with tighten_box, keeping the faces shared with another pool box of
    either size and the faces with a shell-solid cell just beyond them (not _face_exposed: in
    contact with an accepted piece), and clipped to the BSP bounds; a box that tightens to
    nothing or is clipped empty is
    dropped. Order: the coarse boxes, then the 1 m boxes, each in merge order."""
    grid = sh.shell
    nx_, ny_, _ = grid.dims
    factor = interior_solid.SHELL_CELL_M
    cdims = tuple((size + factor - 1) // factor for size in grid.dims)

    def coarse_index(c):
        i, j, k = c % nx_, (c // nx_) % ny_, c // (nx_ * ny_)
        return ((k // factor) * cdims[1] + j // factor) * cdims[0] + i // factor

    held = {coarse_index(c) for c in keep_open}
    mask = bytearray(len(grid.cells))
    fine = bytearray(len(grid.cells))
    for c in pool:
        if coarse_index(c) in held:
            fine[c] = 1
        else:
            mask[c] = 1
    coarse = interior_solid.coarsen(
        interior_solid.VoxelGrid(tuple(grid.origin_m), tuple(grid.dims), 1, mask), factor)
    boxes = [tuple(value * factor for value in cell_box) for cell_box in _best_merge(coarse)]
    if any(fine):
        boxes += _best_merge(
            interior_solid.VoxelGrid(tuple(grid.origin_m), tuple(grid.dims), 1, fine))
    bsp = sh.bsp
    result = []
    for cell_box in boxes:
        box = interior_solid._cell_box(sh, cell_box, 1)
        kept = set(interior_solid._shared_faces(cell_box, boxes))
        for axis in range(3):
            for side in (0, 1):
                normal = [0.0, 0.0, 0.0]
                normal[axis] = 1.0 if side else -1.0
                if not _face_exposed(grid, _box_face(box, axis, side), normal):
                    kept.add((axis, side))
        tight = interior_solid.tighten_box(sh, box, kept_faces=kept)
        if tight is None:
            continue
        lo = tuple(max(tight[0][a], bsp.low[a]) for a in range(3))
        hi = tuple(min(tight[1][a], bsp.high[a]) for a in range(3))
        if any(lo[a] >= hi[a] for a in range(3)):
            continue
        result.append(FitPiece("box", tuple((lo[a] + hi[a]) / 2.0 for a in range(3)),
                               tuple((hi[a] - lo[a]) / 2.0 for a in range(3)), 0.0))
    return result


def fit_pieces(sh, allow_round=True, keep_open=frozenset(), keep_all_groups=False,
               slab_pool=False, raster_judge=False):
    """\\brief (pieces, dropped): the fitted pieces of shell `sh` (an InteriorShell) and the number
    of detached pieces dropped.
    \\pre keep_open: 1 m cell indices into sh.shell of empty cells (shell 0), as
    flag_space_cells gives. With slab_pool, as interior_slabs.pool_slabs (a BSP with real solid
    leaves).
    \\detail The fit reads only the occupancy grid sh.shell, the source planes sh.bsp.nodes (each
    (nx, ny, nz, d, ...), plane n·p + d = 0), the bounds sh.bsp.low / high and, for pool boxes,
    tighten_box(sh) (with slab_pool, the pool's slabs read the BSP's leaves instead). With
    allow_round the fit first runs with the round extraction (step 1) and keeps that result
    when the extracted frustums put at least ROUND_MIN_SURFACE_M2 of round surface in open air
    (stepped round faces replaced, whatever it costs in pieces around them);
    otherwise, and without allow_round, it runs without step 1.
    1. Round extraction: the cones and cylinders the source planes outline (_round_axes) whose
       layers are solid inside and open air just outside (_extract_round) become frustums, and
       their cells leave the fit.
    2. Top-down per 6-connected region of the remaining shell cells (regions in the order of
       their smallest cell index, a LIFO stack): the candidates in the frame yaws (0, up to two
       dominant wall yaws of the vertical source planes, mod 90 rounded to 0.5 degrees and at
       least 2 degrees apart, plus the region's own yaw: its cells' minimum-area rectangle, moved
       to the nearest source-plane azimuth within LOCAL_YAW_SNAP_DEG) are box, tapered (each side
       a least-squares line over the 1 m layers), cylinder and frustum (with allow_round, for
       regions passing the round gate below) and wedge (rising along u or v, either way); IoU =
       hits / (cells + volume - hits), hits sub-sampled at 8 points per cell for regions of
       <= 4096 cells. The candidate with the highest IoU that is not blocked and either reaches
       FIT_IOU_MIN, or reaches PLANE_IOU_MIN as a box or tapered box whose four sides are all
       exposed and each fit a source plane (_sides_on_planes), is accepted. A candidate is
       blocked when the centre of a keep_open cell lies in it, or by the passage rule: the
       empty shell cells with centre inside it form a 6-connected component touching both the
       lowest and the highest 1 m layer of its covered cells along its frame's u axis, or along
       its v axis. With raster_judge, a box candidate's IoU here and in the cut score (step 3)
       is the raster IoU: the region's cell count over the number of cells of the region's 1 m
       lattice whose centres lie in the tight frame-aligned box around the region's centres
       (frame extents grown by 1e-6 m), times its layer count. At yaw 0 both judges give the
       same value, so a region whose best yaw is 0 fits the same either way.
    3. Otherwise the region is cut, in the frame of its best box candidate's yaw, at the option
       of _cut_options (per axis the largest extent-profile break and the largest slab-count
       jump) whose halves fit best (_best_cut), and each half's components are pushed; a region
       under SPLIT_MIN_M3 cells, at SPLIT_MAX_DEPTH cuts deep or without a cut goes to the pool.
    4. Without slab_pool the pool is coarsened to 2 m (1 m in the 2 m cells that hold a
       keep_open cell), merged best-of-six and each box tightened against the shell
       (tighten_box, faces shared with another pool box or touching solid beyond kept) and
       clipped to the BSP bounds. With slab_pool the pool's pieces are
       interior_slabs.pool_slabs(sh, pool, keep_open) as FitPieces in the same order ("box" or
       "tapered", with their yaw, pitch, roll and insets), and step 5 leaves them unmoved.
    5. Faces of accepted pieces (only those with no shell-solid cell just beyond them): a prism
       side takes the source plane that best fits the region's surface points on that side
       (_Planes.fit_side: azimuth within SIDE_AZIMUTH_TOL_DEG, slope within SIDE_TILT_TOL_DEG of
       the fitted one, RMS <= SNAP_MAX_M), offset and slope both, so stacked pieces on one sloped
       wall share its plane and a box may become a tapered box; bottoms and tops, wedge faces and
       frustum heights snap to the plane nearest to their expected surface (the fitted face moved
       inward by SNAP_BIAS_M for a bottom or top, 0.5 (|cos yaw| + |sin yaw|) - SNAP_BIAS_M for a
       vertical side; a wedge's sloped face itself) whose normal is within SNAP_ANGLE_DEG and
       offset within SNAP_MAX_M. A move that would leave a face without extent is skipped;
       frustum radii follow the snapped heights. A tapered piece's top and bottom extents are
       widened about their mid-lines to at least TAPER_MIN_TOP_M, a frustum's bottom radius to at
       least TAPER_MIN_TOP_M. A moved shape that would hold the centre of a keep_open cell is
       replaced by its unmoved shape.
    6. Unless keep_all_groups, only the largest-volume group of pieces whose axis-aligned
       bounds touch (WEDGE_CONTACT_EPS_M) is kept; the others are counted in `dropped`. With
       keep_all_groups every piece is kept and dropped is 0. Output order is the same either
       way: extracted frustums, accepted pieces in acceptance order, then pool boxes (2 m, then
       1 m) or pool slabs. Groups are formed with the slabs' tilted bounds.
    Round gate (step 2): >= ROUND_MIN_CELLS (50) cells, 1 m z layers of >= ROUND_LAYER_MIN_CELLS
    (8) cells numbering at least max(1, layers // 2), and in each such layer the farthest cell
    centre from the region's centroid (x, y) within ROUND_RADIUS_FACTOR (1.25) r +
    ROUND_RADIUS_SLACK_M (0.75 m), r = sqrt(layer cells / pi); the cylinder's radius is
    sqrt(mean big-layer cells / pi), the frustum's the least-squares line over the layers' r.
    Properties: every shell cell lies in an extracted frustum's rim, a region that was accepted
    (its piece reaching FIT_IOU_MIN against the region before the face moves, so about 1 - IoU of
    the region's cells may lie outside it), a pool box, the up-to-half-a-cell margin a pool box
    tightens away, or a dropped group (with slab_pool a pool cell is represented only by the
    slabs on its exposed faces); no accepted piece covers a through-passage of empty cells
    (passage rule); no piece holds the centre of a keep_open cell, except by the TAPER_MIN_TOP_M
    widening of a tapered top or bottom (at most TAPER_MIN_TOP_M / 2 per side) or a frustum's
    bottom radius; deterministic for equal input. Shapes (BSPs as interior_bytes_testlib writes
    them): a single solid axis-aligned box with every extent >= 2 m gives exactly one "box"
    piece equal to its bounds (yaw 0); a solid box with horizontal extents >= 4 m and height
    >= 2 m turned 45 degrees about z gives exactly one "box" piece with yaw_deg 45 (mod 90) and
    half extents within SNAP_MAX_M of the box's; a solid square pyramid (four planes sloping in
    from a base of half-width W, 4 m <= W <= 10 m, to an apex at height W, 1.5 W or 2 W above
    the base centre) gives exactly one "tapered" piece, every top extent >= TAPER_MIN_TOP_M; the
    same pyramid inverted (apex down, square top) gives exactly one "tapered" piece with
    negative insets (an overhanging top); a solid vertical cylinder (>= 32 faces) of radius
    >= 4 m and height >= 3 m gives exactly one "frustum" piece when allow_round is True, and no
    frustum when allow_round is False.
    """
    if allow_round:
        rounded, surface = _fit(sh, allow_round, keep_open, True, keep_all_groups, slab_pool,
                                raster_judge)
        if surface >= ROUND_MIN_SURFACE_M2:
            return rounded
    return _fit(sh, allow_round, keep_open, False, keep_all_groups, slab_pool, raster_judge)[0]


def _fit(sh, allow_round, keep_open, extract, keep_all_groups=False, slab_pool=False,
         raster_judge=False):
    """\\brief ((pieces, dropped), open round surface m2 of step 1): fit_pieces' steps 1 (only
    when `extract`; the surface is 0 otherwise) to 6 (step 6 skipped with keep_all_groups), the
    pool as slabs with slab_pool, box candidates scored by the raster IoU with raster_judge."""
    grid = sh.shell
    ids = [c for c in range(len(grid.cells)) if grid.cells[c]]
    yaws = _yaw_candidates(sh.bsp)
    azimuths = _plane_azimuths(sh.bsp)
    planes = _Planes(sh.bsp)
    accepted = []
    surface = 0.0
    if extract:
        rounds, ids, surface = _extract_round(grid, _round_axes(sh.bsp), planes, keep_open, ids)
        accepted += [_piece("frustum", shape) for shape in rounds]
    pool = []
    stack = [(comp, 0) for comp in _components(grid, ids)]
    while stack:
        region, depth = stack.pop()
        pts = [_centre(grid, c) for c in region]
        n = len(pts)
        cands = []
        region_yaws = list(yaws)
        local = _region_yaw(pts, azimuths)
        if local is not None and all(min(abs(local - r), 90.0 - abs(local - r))
                                     >= YAW_MIN_SEPARATION_DEG for r in region_yaws):
            region_yaws.append(local)
        for index, yaw in enumerate(region_yaws):
            cands.extend(_fit_candidates(pts, yaw, allow_round and index == 0, raster_judge))
        order = sorted(range(len(cands)), key=lambda i: (-cands[i][0], i))
        chosen = None
        for i in order:
            iou, kind, shape = cands[i]
            if iou < PLANE_IOU_MIN:
                break
            if iou < FIT_IOU_MIN and not (
                    shape[0] == "prism" and _sides_on_planes(shape, planes, grid, pts)):
                continue
            if not _blocked(grid, shape, keep_open):
                chosen = cands[i]
                break
        if chosen is not None:
            shape = chosen[2]
            if shape[0] == "prism":
                shape = _snap_prism(shape, planes, grid, pts)
            elif shape[0] == "wedge":
                shape = _snap_wedge(shape, planes, grid)
            else:
                shape = _snap_frustum(shape, planes, grid)
            if _holds_any(grid, shape, keep_open):
                shape = chosen[2]
            kind = chosen[1]
            if kind in ("box", "tapered") and shape[0] == "prism":
                kind = "tapered" if any(b != 0.0 for _a, b in shape[2]) else "box"
            accepted.append(_piece(kind, shape))
            continue
        if n < SPLIT_MIN_M3 or depth >= SPLIT_MAX_DEPTH:
            pool.extend(region)
            continue
        box_best = max((c for c in cands if c[1] == "box"), key=lambda c: c[0])
        yaw = box_best[2][1]
        cut = _best_cut(pts, yaw, allow_round, raster_judge)
        if cut is None:
            pool.extend(region)
            continue
        axis, at = cut
        fp = _frame(pts, yaw)
        left = sorted(c for c, p in zip(region, fp) if p[axis] < at)
        right = sorted(c for c, p in zip(region, fp) if p[axis] >= at)
        if not left or not right:
            pool.extend(region)
            continue
        for half in (left, right):
            for comp in _components(grid, half):
                stack.append((comp, depth + 1))
    if not pool:
        pooled = []
    elif slab_pool:
        pooled = [FitPiece(s.kind, s.centre, s.half, s.yaw_deg, s.top_inset, pitch_deg=s.pitch_deg,
                           roll_deg=s.roll_deg)
                  for s in interior_slabs.pool_slabs(sh, pool, keep_open)]
    else:
        # ISSUE 26-11-22-09 curved walls and off-frame sloped facets stay 2 m pool steps
        pooled = _pool_pieces(sh, pool, keep_open)
    pieces = accepted + pooled
    if keep_all_groups:
        return (pieces, 0), surface
    return _main_pieces(pieces), surface


def sealed_flags(bsp, flag_points):
    """\\brief The indices, ascending, of the flag points sealed inside interior `bsp`.
    \\detail sh = interior_shell(bsp) (opening SHELL_OPENING_M). Point p is sealed when the 1 m
    cell holding (p.x, p.y, p.z + FLAG_REACH_RISE_M) lies in the grid and is 1 in sh.raw or in
    sh.shell. A cell outside the grid is never sealed. flag_points are local (x, y, z) metres;
    () gives []."""
    if not flag_points:
        return []
    sh = interior_solid.interior_shell(bsp)
    result = []
    for index, (px, py, pz) in enumerate(flag_points):
        c = _cell_index(sh.raw, (px, py, pz + FLAG_REACH_RISE_M))
        if c is not None and (sh.raw.cells[c] or sh.shell.cells[c]):
            result.append(index)
    return result


def classic_shapes(bsp, flag_points=(), allow_round=True):
    """\\brief ("fit", pieces, dropped) for one interior file.
    \\detail sh = open_flag_space(interior_shell(bsp), flag_points); pieces, dropped =
    fit_pieces(sh, allow_round, flag_space_cells(sh, flag_points), slab_pool=True), so no piece
    covers the centre of a cell of the flags' open space. Always "fit" (there is no legacy
    alternative). flag_points are local (x, y, z) metres."""
    sh = open_flag_space(interior_solid.interior_shell(bsp), tuple(flag_points))
    keep_open = frozenset(flag_space_cells(sh, tuple(flag_points)))
    pieces, dropped = fit_pieces(sh, allow_round, keep_open, slab_pool=True)
    return "fit", pieces, dropped
