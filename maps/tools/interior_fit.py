"""Top-down primitive fit of classic Tribes interiors: the outer shell of an interior (with the
empty space around its flags kept open) as a few big pieces (axis or yawed boxes, tapered boxes
for pyramids and inverted pyramids, frustums for round shapes, wedges) in the interior's
dominant wall yaws, with the detail no piece fits pooled into tightened 2 m boxes, in the
interior's local frame (metres, unscaled). Stdlib only; every function is pure."""
import bisect
import math
from dataclasses import dataclass

import interior_slopes
import interior_solid

FIT_IOU_MIN = 0.90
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
EXPOSURE_STEP_M = 0.5
FLAG_OPEN_RADIUS_M = 8.0
FLAG_OPEN_HEIGHT_M = 12.0
FLAG_SEED_RISE_M = 1.0
FLAG_OPEN_BELOW_M = 0.5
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
    yaw_deg. A box from the pool has yaw_deg 0."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)
    bottom_radius: float = 0.0
    top_radius: float = 0.0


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


def _fit_candidates(pts, yaw_deg, allow_round):
    """\\brief [(iou, kind, shape)] of one region's 1 m cell centres in the frame of `yaw_deg`.
    \\detail Hits are counted on the 8 sub-sample points (offsets SUBSAMPLE_OFFSETS_M per axis,
    weight 1/8) of every cell for regions of <= SUBSAMPLE_MAX_CELLS cells, else on the centres;
    IoU = hits / (cells + volume - hits). Shapes (frame metres): box ("prism", yaw, sides, z0,
    z1) around the cell bounds; tapered ("prism", ...) with each side the least-squares line over
    the 1 m z layers of the layer's extreme centre plus half a cell; frustum ("frustum", cx, cy,
    rb, rt, z0, z1) when the region passes the round gate (only with allow_round); wedge
    ("wedge", yaw, axis, rising, u0, u1, v0, v1, z0, z1) rising along u or v either way. A
    prism's sides are (a, b) lines s(z) = a + b z for u low, u high, v low, v high."""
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
    out.append((n / vbox, "box",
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
            frustum = _frustum_candidate(pts, probe, w, lay, ks, zc, z0, z1)
            if frustum is not None:
                out.append(frustum)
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


def _frustum_candidate(pts, probe, w, lay, ks, zc, z0, z1):
    """\\brief (iou, "frustum", shape) of a region, or None when it fails the round gate.
    \\detail Gate: >= ROUND_MIN_CELLS cells, layers of >= ROUND_LAYER_MIN_CELLS cells at least
    max(2, layers // 2), and in each such layer the farthest cell centre from the region's
    centroid (x, y) <= ROUND_RADIUS_FACTOR r + ROUND_RADIUS_SLACK_M with r = sqrt(cells / pi).
    The radius is the least-squares line over the layers' r, clamped at 0 at z0 and z1."""
    n = len(pts)
    cx = sum(p[0] for p in pts) / n
    cy = sum(p[1] for p in pts) / n
    dist_by = {}
    for x, y, z in pts:
        k = math.floor(z)
        dist_by[k] = max(dist_by.get(k, 0.0), math.hypot(x - cx, y - cy))
    big_layers = sum(1 for k in ks if lay[k][4] >= ROUND_LAYER_MIN_CELLS)
    if n < ROUND_MIN_CELLS or big_layers < max(2, len(ks) // 2):
        return None
    radii = []
    for k in ks:
        r = math.sqrt(lay[k][4] / math.pi)
        radii.append(r)
        if (lay[k][4] >= ROUND_LAYER_MIN_CELLS
                and dist_by[k] > ROUND_RADIUS_FACTOR * r + ROUND_RADIUS_SLACK_M):
            return None
    a, b = _linfit(zc, radii)
    rb, rt = max(0.0, a + b * z0), max(0.0, a + b * z1)
    vf = math.pi * (z1 - z0) / 3.0 * (rb * rb + rb * rt + rt * rt)
    if vf <= 0:
        return None
    hits = w * sum(1 for x, y, z in probe if z0 <= z <= z1
                   and math.hypot(x - cx, y - cy) <= a + b * z)
    return hits / (n + vf - hits), "frustum", ("frustum", cx, cy, rb, rt, z0, z1)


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


def _choose_cut(pts, yaw_deg):
    """\\brief (axis 0 u / 1 v / 2 z, cut coordinate) in the frame of `yaw_deg`, None when the
    region is one 1 m slab on every axis.
    \\detail Per axis (z, u, v in that order) the region's 1 m slabs and their extents on the
    other two axes; the cut is the slab boundary with the largest drop in the summed piecewise
    linear-fit SSE of the four extent profiles (largest extent-profile break); without a gain
    above 1e-6 the boundary with the largest jump in slab cell count."""
    fp = _frame(pts, yaw_deg)
    best = None
    fallback = None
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
        for c in range(1, len(ts)):
            cost = sum(_range_sse(p, 0, c) + _range_sse(p, c, len(ts)) for p in pres)
            gain = total - cost
            if best is None or gain > best[0] + _CUT_GAIN_EPS:
                best = (gain, axis, float(ts[c]))
            jump = abs(slabs[ts[c]][4] - slabs[ts[c - 1]][4])
            if fallback is None or jump > fallback[0]:
                fallback = (jump, axis, float(ts[c]))
    if best is not None and best[0] > _CUT_GAIN_MIN:
        return best[1], best[2]
    if fallback is not None:
        return fallback[1], fallback[2]
    return None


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


def _snap_prism(shape, planes, grid):
    """\\brief A prism shape with its exposed faces snapped (sides first, then bottom and top),
    each face kept where it is when no plane qualifies or when the snapped prism would lose its
    top face, its bottom face or its height.
    \\detail Only a face with no shell-solid cell just beyond it (_face_exposed) snaps, so a face
    on a region cut keeps its contact with the neighbouring piece. A face snaps to the plane
    nearest to its expected surface: the face moved inward by _side_bias (sides, horizontally)
    or SNAP_BIAS_M (bottom and top)."""
    _kind, yaw, sides, z0, z1 = shape
    exposed = [_face_exposed(grid, _prism_face(shape, face), normal) for face, normal in
               enumerate(_prism_normals(shape))]
    sides = list(sides)
    bias = _side_bias(yaw)
    for e in range(4):
        if not exposed[e]:
            continue
        a, b = sides[e]
        length = math.sqrt(1.0 + b * b)
        sign = 1.0 if e in (1, 3) else -1.0
        nu, nv = (sign, 0.0) if e < 2 else (0.0, sign)
        normal = _frame_normal(yaw, nu / length, nv / length, -sign * b / length)
        offset = (sign * a - bias) / length
        snapped = planes.snap(normal, offset)
        if snapped is None:
            continue
        trial = list(sides)
        trial[e] = (sign * snapped * length, b)
        if _prism_valid(trial, z0, z1):
            sides = trial
    z0, z1 = _snap_heights(z0, z1, planes, lambda nz0, nz1: _prism_valid(sides, nz0, nz1),
                           exposed[4:])
    return ("prism", yaw, tuple(sides), z0, z1)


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
    """\\brief ((x0, y0, z0), (x1, y1, z1)): the local axis-aligned bounds of a FitPiece."""
    cx, cy, cz = piece.centre
    hx, hy, hz = piece.half
    if piece.kind == "frustum":
        return (cx - hx, cy - hy, cz - hz), (cx + hx, cy + hy, cz + hz)
    n_u, p_u, n_v, p_v = piece.top_inset
    corners = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    corners += [(-hx + n_u, -hy + n_v), (hx - p_u, -hy + n_v), (hx - p_u, hy - p_v),
                (-hx + n_u, hy - p_v)]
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


def fit_pieces(sh, allow_round=True, keep_open=frozenset()):
    """\\brief (pieces, dropped): the fitted pieces of shell `sh` (an InteriorShell) and the number
    of detached pieces dropped.
    \\pre keep_open: 1 m cell indices into sh.shell of empty cells (shell 0), as
    flag_space_cells gives.
    \\detail Top-down per 6-connected region of shell cells (regions in the order of their
    smallest cell index, a LIFO stack of regions): the candidates over the frame yaws (0, then up
    to two dominant wall yaws of the BSP's vertical node planes, mod 90 rounded to 0.5 degrees and
    at least 2 degrees apart) are box, tapered (each side a least-squares line over the 1 m
    layers), frustum (unless allow_round is False; only for regions passing the round gate below)
    and wedge (rising along u or v, either way); IoU = hits / (cells + volume -
    hits), hits sub-sampled at 8 points per cell for regions of <= 4096 cells. The candidate with
    the highest IoU that reaches FIT_IOU_MIN and is not blocked is accepted. A candidate is
    blocked when the centre of a keep_open cell lies in it, or by the passage rule: the empty
    shell cells with centre inside it form a 6-connected component touching both the lowest and
    the highest 1 m layer of its covered cells along its frame's u axis, or along its v axis.
    Otherwise the region is split at choose_cut's cut (largest extent-profile break, in the
    frame of the best box candidate's yaw) and each half's components are pushed; a region under
    SPLIT_MIN_M3 cells, at SPLIT_MAX_DEPTH splits deep or without a cut goes to the pool. The
    pool is coarsened to 2 m (1 m in the 2 m cells that hold a keep_open cell), merged
    best-of-six and each box tightened against the shell (tighten_box, faces shared with another
    pool box kept) and clipped to the BSP bounds. The planar faces of accepted boxes, tapered
    boxes and wedges, and the bottom and top of frustums, snap to BSP node planes: each face
    moves to the plane nearest to its expected surface whose normal is within SNAP_ANGLE_DEG of
    its own and whose offset is within SNAP_MAX_M of that surface. The expected surface is the
    fitted face moved inward by the voxelisation's outward bias: SNAP_BIAS_M for a bottom or top,
    0.5 (|cos yaw| + |sin yaw|) - SNAP_BIAS_M horizontally for a side; a wedge's sloped face is
    its own expected surface and moves parallel, its toe and high edge following. A snap that
    would leave a face without extent is skipped; frustum radii are not snapped (they follow the
    snapped heights along the radius line). A tapered piece's top and bottom extents are widened
    about their mid-lines to at least TAPER_MIN_TOP_M, a frustum's bottom radius to at least
    TAPER_MIN_TOP_M. A snapped shape that would hold the centre of a keep_open cell is replaced by
    its unsnapped shape. Last, only the largest-volume group of pieces whose axis-aligned bounds
    touch (WEDGE_CONTACT_EPS_M) is kept; the others are counted in `dropped`. Output: accepted pieces
    in acceptance order, then pool boxes (2 m, then 1 m, each in merge order).
    Round gate: a region gets a frustum candidate only when it has >= ROUND_MIN_CELLS (50) cells,
    its 1 m z layers of >= ROUND_LAYER_MIN_CELLS (8) cells number at least max(2, layers // 2),
    and in each such layer the farthest cell centre from the region's centroid (x, y) lies within
    ROUND_RADIUS_FACTOR (1.25) r + ROUND_RADIUS_SLACK_M (0.75 m), r = sqrt(layer cells / pi);
    its radius is the least-squares line over the layers' r (clamped at 0) about the centroid.
    Properties: every shell cell lies in a region that was accepted (its piece reaching
    FIT_IOU_MIN against the region before snapping, so about 1 - IoU of the region's cells may
    lie outside it), in a pool box, in the up-to-half-a-cell margin a pool box tightens away, or
    in a dropped group; no accepted piece covers a through-passage of empty cells (passage rule);
    no accepted piece holds the centre of a keep_open cell, except by the TAPER_MIN_TOP_M
    widening of a tapered top or bottom (at most TAPER_MIN_TOP_M / 2 per side) or a frustum's
    bottom radius; deterministic for equal input. Shapes (BSPs as interior_bytes_testlib writes
    them): a single solid axis-aligned box with every extent >= 2 m gives exactly one "box"
    piece equal to its bounds (yaw 0); the same box turned 45 degrees about z gives exactly one
    "box" piece with yaw_deg 45 (mod 90) and half extents within SNAP_MAX_M of the box's; a
    solid pyramid (four planes sloping in from a square base of side >= 8 m to an apex above its
    centre) gives exactly one "tapered" piece, every top extent >= TAPER_MIN_TOP_M; the same
    pyramid inverted (apex down, square top) gives exactly one "tapered" piece with negative
    insets (an overhanging top); a solid vertical cylinder (>= 32 faces) of radius >= 4 m and
    height >= 3 m gives exactly one "frustum" piece when allow_round is True.
    """
    grid = sh.shell
    ids = [c for c in range(len(grid.cells)) if grid.cells[c]]
    yaws = _yaw_candidates(sh.bsp)
    planes = _Planes(sh.bsp)
    accepted = []
    pool = []
    stack = [(comp, 0) for comp in _components(grid, ids)]
    while stack:
        region, depth = stack.pop()
        pts = [_centre(grid, c) for c in region]
        n = len(pts)
        cands = []
        for index, yaw in enumerate(yaws):
            cands.extend(_fit_candidates(pts, yaw, allow_round and index == 0))
        order = sorted(range(len(cands)), key=lambda i: (-cands[i][0], i))
        chosen = None
        for i in order:
            if cands[i][0] < FIT_IOU_MIN:
                break
            if not _blocked(grid, cands[i][2], keep_open):
                chosen = cands[i]
                break
        if chosen is not None:
            shape = chosen[2]
            if shape[0] == "prism":
                shape = _snap_prism(shape, planes, grid)
            elif shape[0] == "wedge":
                shape = _snap_wedge(shape, planes, grid)
            else:
                shape = _snap_frustum(shape, planes, grid)
            if _holds_any(grid, shape, keep_open):
                shape = chosen[2]
            accepted.append(_piece(chosen[1], shape))
            continue
        if n < SPLIT_MIN_M3 or depth >= SPLIT_MAX_DEPTH:
            pool.extend(region)
            continue
        box_best = max((c for c in cands if c[1] == "box"), key=lambda c: c[0])
        yaw = box_best[2][1]
        cut = _choose_cut(pts, yaw)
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
    pieces = accepted + (_pool_pieces(sh, pool, keep_open) if pool else [])
    return _main_pieces(pieces)


def classic_shapes(bsp, flag_points=(), allow_round=True):
    """\\brief ("fit", pieces, dropped) or ("legacy", boxes, wedges, dropped) for one interior file.
    \\detail sh = open_flag_space(interior_shell(bsp), flag_points). Fitted = fit_pieces(sh,
    allow_round, flag_space_cells(sh, flag_points)), so no accepted piece covers the centre of a
    cell of the flags' open space and the pool there is merged at 1 m. When flag_points is
    non-empty the result is always "fit". Otherwise legacy =
    interior_slopes.interior_shapes(bsp); "fit" when len(pieces) <= len(legacy boxes) + len(legacy
    wedges), else "legacy" (ties go to the fit). flag_points are local (x, y, z) metres."""
    sh = open_flag_space(interior_solid.interior_shell(bsp), tuple(flag_points))
    keep_open = frozenset(flag_space_cells(sh, tuple(flag_points)))
    pieces, dropped = fit_pieces(sh, allow_round, keep_open)
    if flag_points:
        return "fit", pieces, dropped
    boxes, wedges, legacy_dropped = interior_slopes.interior_shapes(bsp)
    if len(pieces) <= len(boxes) + len(wedges):
        return "fit", pieces, dropped
    return "legacy", boxes, wedges, legacy_dropped
