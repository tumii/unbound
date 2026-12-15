# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Facet slabs of classic Tribes interiors: the exposed faces of an interior's solid BSP cells
that bound a pool of shell cells, each laid as a box or tapered box lying behind the exact face
(floors, walls, ramps and roofs as flat slabs instead of voxel steps), in the interior's local
frame (metres, unscaled). Stdlib only; every function is pure."""
import math
from dataclasses import dataclass

from interior_slopes import _clip_polygon, _cross, _dot, _unique, leaf_faces
from interior_solid import outer_shell, point_solid

SLAB_MIN_AREA_M2 = 0.25
SLAB_EXPOSE_EPS_M = 0.05
SLAB_DEPTH_STEP_M = 0.1
SLAB_DEPTH_CAP_M = 3.0
SLAB_DEPTH_TOL_M = 0.001
SLAB_DEPTH_MIN_M = 0.05
SLAB_RECT_FILL = 0.95
SLAB_PARALLEL_SIN = 1e-3
SLAB_TAPER_MIN_M = 0.1
SLAB_STRIP_M = 0.5
SLAB_MERGE_TOL_M = 0.01
SLAB_DEDUPE_PULL_M = 0.02

_HORIZONTAL_MIN = 1e-3
_POINT_MERGE_M = 1e-4
_EDGE_MIN_M = 1e-6
_AREA_TIE_M2 = 1e-9
_LEVEL_EPS_M = 1e-3
_STRIP_AREA_MIN_M2 = 1e-4
_DEPTH_SAMPLES = ((0.5, 0.5), (0.1, 0.1), (0.9, 0.1), (0.9, 0.9), (0.1, 0.9))
_DEDUPE_REACH = 0.8
_MERGE_NORMAL_TOL = 1e-3
_MERGE_AXIS_TOL = 1e-3
_AXIS_TIE = 1e-9
_HASH_M = 2.0


@dataclass(frozen=True)
class Slab:
    """\\brief One facet slab in an interior's local frame (metres, unscaled), in FitPiece's
    attribute names.
    \\detail kind "box" | "tapered". centre (3), half (3: half extents along the slab's local x,
    y, z), yaw_deg in (-180, 180], pitch_deg in (-90, 90), roll_deg in (-180, 180]: the local
    axes are the columns of Rz(yaw)·Ry(pitch)·Rx(roll). box: centre +- half. tapered: half is the
    bottom face's (local -z); top_inset (neg_x, pos_x, neg_y, pos_y) shrinks it to the top face
    (negative = wider), side faces planar; along the face's span axis every top extent and every
    bottom extent is >= SLAB_TAPER_MIN_M, along the face normal both are the slab depth (>=
    SLAB_DEPTH_MIN_M, insets 0 on those two sides)."""
    kind: str
    centre: tuple
    half: tuple
    yaw_deg: float
    pitch_deg: float
    roll_deg: float
    top_inset: tuple = (0.0, 0.0, 0.0, 0.0)


class _Raw:
    """\\brief A slab in its face frame: kind, span axis s, taper axis t, outward normal n, plane
    offset w (n.p on the face), t range [lo, hi], s span s_lo at t = lo and s_hi at t = hi (equal
    for a box), depth behind the plane, and whether it came from the strip fallback."""

    def __init__(self, kind, s, t, n, w, lo, hi, s_lo, s_hi, depth, strip):
        """\\brief Stores the fields as given."""
        self.kind, self.s, self.t, self.n, self.w = kind, s, t, n, w
        self.lo, self.hi, self.s_lo, self.s_hi = lo, hi, s_lo, s_hi
        self.depth, self.strip = depth, strip

    def holds(self, p, eps=1e-6):
        """\\brief Whether p lies in the slab's solid, its faces widened by eps."""
        dn = self.w - _dot(p, self.n)
        if dn < -eps or dn > self.depth + eps:
            return False
        tt = _dot(p, self.t)
        if tt < self.lo - eps or tt > self.hi + eps:
            return False
        f = 0.0 if self.hi - self.lo < 1e-12 else (tt - self.lo) / (self.hi - self.lo)
        left = self.s_lo[0] + f * (self.s_hi[0] - self.s_lo[0])
        right = self.s_lo[1] + f * (self.s_hi[1] - self.s_lo[1])
        ss = _dot(p, self.s)
        return left - eps <= ss <= right + eps

    def point(self, fs, ft, depth):
        """\\brief The point at fraction fs across the span and ft along t, `depth` behind the
        plane."""
        tt = self.lo + ft * (self.hi - self.lo)
        left = self.s_lo[0] + ft * (self.s_hi[0] - self.s_lo[0])
        right = self.s_lo[1] + ft * (self.s_hi[1] - self.s_lo[1])
        ss = left + fs * (right - left)
        dd = self.w - depth
        return tuple(self.n[k] * dd + self.t[k] * tt + self.s[k] * ss for k in range(3))

    def bounds(self):
        """\\brief ((x0, y0, z0), (x1, y1, z1)): the axis-aligned bounds of the slab's corners."""
        corners = [self.point(fs, ft, d) for fs in (0.0, 1.0) for ft in (0.0, 1.0)
                   for d in (0.0, self.depth)]
        return (tuple(min(c[k] for c in corners) for k in range(3)),
                tuple(max(c[k] for c in corners) for k in range(3)))


class _Hash:
    """\\brief Slabs bucketed by the _HASH_M cells their bounds touch, for point queries."""

    def __init__(self):
        """\\brief An empty hash."""
        self.slabs = []
        self.buckets = {}

    def add(self, raw):
        """\\brief Adds `raw` to every bucket its bounds touch."""
        self.slabs.append(raw)
        lo, hi = raw.bounds()
        index = len(self.slabs) - 1
        for i in range(math.floor(lo[0] / _HASH_M), math.floor(hi[0] / _HASH_M) + 1):
            for j in range(math.floor(lo[1] / _HASH_M), math.floor(hi[1] / _HASH_M) + 1):
                for k in range(math.floor(lo[2] / _HASH_M), math.floor(hi[2] / _HASH_M) + 1):
                    self.buckets.setdefault((i, j, k), []).append(index)

    def covered(self, p):
        """\\brief Whether some added slab holds p."""
        key = tuple(math.floor(p[k] / _HASH_M) for k in range(3))
        return any(self.slabs[i].holds(p) for i in self.buckets.get(key, ()))


def _cell_index(grid, p):
    """\\brief The index of the 1 m cell of `grid` holding local point p, None outside the grid."""
    nx_, ny_, nz_ = grid.dims
    i, j, k = (math.floor(p[axis] - grid.origin_m[axis]) for axis in range(3))
    if not (0 <= i < nx_ and 0 <= j < ny_ and 0 <= k < nz_):
        return None
    return (k * ny_ + j) * nx_ + i


def _cell_centre(grid, c):
    """\\brief The local centre of 1 m cell c of `grid`."""
    nx_, ny_, _ = grid.dims
    i, j, k = c % nx_, (c // nx_) % ny_, c // (nx_ * ny_)
    return (grid.origin_m[0] + i + 0.5, grid.origin_m[1] + j + 0.5, grid.origin_m[2] + k + 0.5)


def _add(a, b, scale):
    """\\brief a + scale * b for 3-vectors."""
    return (a[0] + scale * b[0], a[1] + scale * b[1], a[2] + scale * b[2])


def _area(points):
    """\\brief The area of a planar 3D polygon (half its Newell vector's length)."""
    nx = ny = nz = 0.0
    for index, p in enumerate(points):
        q = points[(index + 1) % len(points)]
        nx += (p[1] - q[1]) * (p[2] + q[2])
        ny += (p[2] - q[2]) * (p[0] + q[0])
        nz += (p[0] - q[0]) * (p[1] + q[1])
    return math.sqrt(nx * nx + ny * ny + nz * nz) / 2.0


def _frame(n, points):
    """\\brief (e1, e2) of a face with outward normal n: e1 horizontal along the face when the
    normal has a horizontal part over _HORIZONTAL_MIN, else the horizontal direction at an edge
    angle (mod 90 degrees) whose bounding rectangle is smallest (ties: smallest angle); e2 =
    n x e1."""
    h = math.hypot(n[0], n[1])
    if h > _HORIZONTAL_MIN:
        e1 = (-n[1] / h, n[0] / h, 0.0)
    else:
        angles = set()
        for index, a in enumerate(points):
            b = points[(index + 1) % len(points)]
            dx, dy = b[0] - a[0], b[1] - a[1]
            if math.hypot(dx, dy) >= _EDGE_MIN_M:
                angles.add(math.atan2(dy, dx) % (math.pi / 2.0))
        best = None
        for angle in sorted(angles):
            c, s = math.cos(angle), math.sin(angle)
            us = [p[0] * c + p[1] * s for p in points]
            vs = [-p[0] * s + p[1] * c for p in points]
            area = (max(us) - min(us)) * (max(vs) - min(vs))
            if best is None or area < best[0] - _AREA_TIE_M2:
                best = (area, (c, s, 0.0))
        e1 = best[1] if best else (1.0, 0.0, 0.0)
    return e1, _cross(n, e1)


def _simplified(q):
    """\\brief The 2D polygon q with consecutive points closer than _POINT_MERGE_M merged and
    collinear vertices (cross <= SLAB_PARALLEL_SIN times the edge lengths) removed."""
    pts = []
    for p in q:
        if not pts or math.hypot(p[0] - pts[-1][0], p[1] - pts[-1][1]) > _POINT_MERGE_M:
            pts.append(p)
    if len(pts) > 1 and math.hypot(pts[0][0] - pts[-1][0],
                                   pts[0][1] - pts[-1][1]) <= _POINT_MERGE_M:
        pts.pop()
    changed = True
    while changed and len(pts) > 3:
        changed = False
        for i in range(len(pts)):
            a, b, c = pts[i - 1], pts[i], pts[(i + 1) % len(pts)]
            ab = math.hypot(b[0] - a[0], b[1] - a[1])
            bc = math.hypot(c[0] - b[0], c[1] - b[1])
            cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
            if ab < _POINT_MERGE_M or bc < _POINT_MERGE_M or abs(cr) <= SLAB_PARALLEL_SIN * ab * bc:
                del pts[i]
                changed = True
                break
    return pts


def _trapezoid(q):
    """\\brief (k, lo, hi, span_lo, span_hi) of 2D polygon q (u, v), or None.
    \\detail k is the taper axis (1 = v, checked first, then 0 = u); the polygon is a triangle
    with exactly one edge parallel to the other axis j, or a quadrilateral with exactly two such
    edges at different k levels. lo < hi are the k levels of the two ends, span_lo and span_hi
    their (min, max) along j (an apex end has a zero span)."""
    m = len(q)
    if m not in (3, 4):
        return None
    for k in (1, 0):
        j = 1 - k
        flat = []
        for i in range(m):
            a, b = q[i], q[(i + 1) % m]
            length = math.hypot(b[0] - a[0], b[1] - a[1])
            if length > _POINT_MERGE_M and abs(b[k] - a[k]) <= SLAB_PARALLEL_SIN * length:
                flat.append(((a[k] + b[k]) / 2.0, tuple(sorted((a[j], b[j])))))
        if m == 4 and len(flat) == 2 and abs(flat[0][0] - flat[1][0]) > _LEVEL_EPS_M:
            (l0, s0), (l1, s1) = sorted(flat)
            return k, l0, l1, s0, s1
        if m == 3 and len(flat) == 1:
            level, span = flat[0]
            apex = [p for p in q if abs(p[k] - level) > _LEVEL_EPS_M]
            if len(apex) != 1:
                continue
            ap = apex[0]
            if ap[k] > level:
                return k, level, ap[k], span, (ap[j], ap[j])
            return k, ap[k], level, (ap[j], ap[j]), span
    return None


def _widened(span):
    """\\brief span (a, b) widened about its midpoint to at least SLAB_TAPER_MIN_M."""
    a, b = span
    if b - a >= SLAB_TAPER_MIN_M:
        return span
    mid = (a + b) / 2.0
    return (mid - SLAB_TAPER_MIN_M / 2.0, mid + SLAB_TAPER_MIN_M / 2.0)


def _strips(points, e1, e2):
    """\\brief The face polygon `points` cut into ceil(L / SLAB_STRIP_M) equal strips along its
    longer frame axis (L its extent there), each as (u0, u1, v0, v1): the bounding rectangle of
    the clipped polygon in (e1, e2); strips of negligible area are left out."""
    us = [_dot(p, e1) for p in points]
    vs = [_dot(p, e2) for p in points]
    along_u = (max(us) - min(us)) >= (max(vs) - min(vs))
    axis = e1 if along_u else e2
    lo, hi = (min(us), max(us)) if along_u else (min(vs), max(vs))
    count = max(1, int(math.ceil((hi - lo) / SLAB_STRIP_M - 1e-9)))
    result = []
    for i in range(count):
        a = lo + (hi - lo) * i / count
        b = lo + (hi - lo) * (i + 1) / count
        part, _on = _clip_polygon(list(points), axis, -a, 1.0)
        part = _unique(part)
        if len(part) < 3:
            continue
        part, _on = _clip_polygon(part, axis, -b, -1.0)
        part = _unique(part)
        if len(part) < 3 or _area(part) <= _STRIP_AREA_MIN_M2:
            continue
        pu = [_dot(p, e1) for p in part]
        pv = [_dot(p, e2) for p in part]
        result.append((min(pu), max(pu), min(pv), max(pv)))
    return result


def _solid_run(bsp, s, n):
    """\\brief The depth of the solid behind sample s along -n: SLAB_DEPTH_STEP_M march to
    SLAB_DEPTH_CAP_M, the last step bisected to SLAB_DEPTH_TOL_M; None when s - SLAB_EXPOSE_EPS_M n
    is not solid."""
    if not point_solid(bsp, _add(s, n, -SLAB_EXPOSE_EPS_M)):
        return None
    steps = int(round(SLAB_DEPTH_CAP_M / SLAB_DEPTH_STEP_M))
    last = SLAB_EXPOSE_EPS_M
    for i in range(1, steps + 1):
        t = i * SLAB_DEPTH_STEP_M
        if not point_solid(bsp, _add(s, n, -t)):
            lo, hi = last, t
            while hi - lo > SLAB_DEPTH_TOL_M:
                mid = (lo + hi) / 2.0
                if point_solid(bsp, _add(s, n, -mid)):
                    lo = mid
                else:
                    hi = mid
            return lo
        last = t
    return SLAB_DEPTH_CAP_M


def _depth(bsp, probe):
    """\\brief The slab depth of `probe` (a _Raw): the least solid run behind the outline's centre
    and its four 10 %/90 % points, at least SLAB_DEPTH_MIN_M (also when none is solid behind)."""
    runs = [_solid_run(bsp, probe.point(fs, ft, 0.0), probe.n) for fs, ft in _DEPTH_SAMPLES]
    runs = [r for r in runs if r is not None]
    return max(SLAB_DEPTH_MIN_M, min(runs) if runs else SLAB_DEPTH_MIN_M)


def _built(bsp, kind, k, lo, hi, s_lo, s_hi, e1, e2, n, w, strip):
    """\\brief The _Raw of one slab with taper axis index k (1: t = e2, s = e1; 0: t = e1, s = e2)
    and its depth measured."""
    t_axis, s_axis = (e2, e1) if k == 1 else (e1, e2)
    probe = _Raw(kind, s_axis, t_axis, n, w, lo, hi, s_lo, s_hi, 1.0, strip)
    probe.depth = _depth(bsp, probe)
    return probe


class _KeepOpen:
    """\\brief The centres of the keep_open cells, bucketed by 1 m cell, for slab queries."""

    def __init__(self, grid, cells):
        """\\brief Buckets the centres of `cells` (indices into `grid`)."""
        self.centres = {}
        for c in cells:
            p = _cell_centre(grid, c)
            self.centres[tuple(math.floor(p[k]) for k in range(3))] = p

    def hit(self, raw):
        """\\brief Whether `raw` holds the centre of some keep_open cell."""
        if not self.centres:
            return False
        lo, hi = raw.bounds()
        for i in range(math.floor(lo[0]), math.floor(hi[0]) + 1):
            for j in range(math.floor(lo[1]), math.floor(hi[1]) + 1):
                for k in range(math.floor(lo[2]), math.floor(hi[2]) + 1):
                    p = self.centres.get((i, j, k))
                    if p is not None and raw.holds(p):
                        return True
        return False


def _close(a, b, tol):
    """\\brief Whether 3-vectors a and b agree per component within tol."""
    return all(abs(a[k] - b[k]) <= tol for k in range(3))


def _mergeable(a, b):
    """\\brief Whether rectangles a and b (u0, u1, v0, v1, ...) share one axis span (both ends
    within SLAB_MERGE_TOL_M) and touch on the other."""
    tol = SLAB_MERGE_TOL_M
    same_u = abs(a[0] - b[0]) < tol and abs(a[1] - b[1]) < tol
    same_v = abs(a[2] - b[2]) < tol and abs(a[3] - b[3]) < tol
    touch_v = abs(a[3] - b[2]) < tol or abs(b[3] - a[2]) < tol
    touch_u = abs(a[1] - b[0]) < tol or abs(b[1] - a[0]) < tol
    return (same_u and touch_v) or (same_v and touch_u)


# ISSUE 26-12-15-04 unmerged slabs are re-emitted in the group's first frame
def _merged(slabs, keep):
    """\\brief `slabs` (_Raw, in emission order) with coplanar box slabs merged.
    \\detail Box slabs whose normals agree to _MERGE_NORMAL_TOL per component, plane offsets to
    SLAB_MERGE_TOL_M and span axes s to _MERGE_AXIS_TOL form one group (the first member's frame);
    within a group two rectangles sharing one axis span and touching on the other merge (the
    smaller depth), first pair in index order, repeated until none merges; a merge whose result
    would hold a keep_open centre is skipped. A merged box takes its first member's place; tapered
    slabs never merge."""
    groups = []
    for index, raw in enumerate(slabs):
        if raw.kind != "box":
            continue
        for group in groups:
            ref = slabs[group[0][5]]
            if (_close(ref.n, raw.n, _MERGE_NORMAL_TOL) and abs(ref.w - raw.w) <= SLAB_MERGE_TOL_M
                    and _close(ref.s, raw.s, _MERGE_AXIS_TOL)):
                group.append([raw.s_lo[0], raw.s_lo[1], raw.lo, raw.hi, raw.depth, index])
                break
        else:
            groups.append([[raw.s_lo[0], raw.s_lo[1], raw.lo, raw.hi, raw.depth, index]])
    replaced = {}
    for rects in groups:
        ref = slabs[rects[0][5]]
        changed = True
        while changed:
            changed = False
            for i in range(len(rects)):
                for j in range(i + 1, len(rects)):
                    a, b = rects[i], rects[j]
                    if not _mergeable(a, b):
                        continue
                    union = [min(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), max(a[3], b[3]),
                             min(a[4], b[4]), min(a[5], b[5])]
                    candidate = _Raw("box", ref.s, ref.t, ref.n, ref.w, union[2], union[3],
                                     (union[0], union[1]), (union[0], union[1]), union[4], False)
                    if keep.hit(candidate):
                        continue
                    rects[i] = union
                    del rects[j]
                    changed = True
                    break
                if changed:
                    break
        for u0, u1, v0, v1, depth, first in rects:
            replaced[first] = _Raw("box", ref.s, ref.t, ref.n, ref.w, v0, v1, (u0, u1), (u0, u1),
                                   depth, False)
    result = []
    for index, raw in enumerate(slabs):
        if raw.kind != "box":
            result.append(raw)
        elif index in replaced:
            result.append(replaced[index])
    return result


def _normalised_deg(value):
    """\\brief An angle in degrees mapped to (-180, 180]."""
    value = math.fmod(value, 360.0)
    if value <= -180.0:
        value += 360.0
    elif value > 180.0:
        value -= 360.0
    return value


def _neg(v):
    """\\brief -v for a 3-vector."""
    return (-v[0], -v[1], -v[2])


def _pick(candidates, largest):
    """\\brief The index of the (axis, ...) candidate with the largest (or smallest) |z|
    component, ties (within _AXIS_TIE) to the earliest."""
    best = 0
    for index in range(1, len(candidates)):
        a = abs(candidates[index][0][2])
        b = abs(candidates[best][0][2])
        if (a > b + _AXIS_TIE) if largest else (a < b - _AXIS_TIE):
            best = index
    return best


def _slab(raw):
    """\\brief The Slab of `raw` (step 9 of pool_slabs: the piece frame and its angles)."""
    depth_mid = raw.w - raw.depth / 2.0
    t_mid = (raw.lo + raw.hi) / 2.0
    s_mid = (raw.s_lo[0] + raw.s_lo[1]) / 2.0
    centre = tuple(raw.n[k] * depth_mid + raw.t[k] * t_mid + raw.s[k] * s_mid for k in range(3))
    span = (raw.s_lo[1] - raw.s_lo[0]) / 2.0
    inset = (0.0, 0.0, 0.0, 0.0)
    if raw.kind == "box":
        axes = [(raw.n, raw.depth / 2.0), (raw.t, (raw.hi - raw.lo) / 2.0), (raw.s, span)]
        zi = _pick(axes, True)
        z_axis, hz = axes[zi]
        if z_axis[2] < 0.0:
            z_axis = _neg(z_axis)
        rest = [i for i in (2, 1, 0) if i != zi]
        xi = rest[_pick([axes[i] for i in rest], False)]
        x_axis, hx = axes[xi]
        hy = axes[3 - zi - xi][1]
    else:
        z_axis, hz = raw.t, (raw.hi - raw.lo) / 2.0
        rest = [(raw.s, span), (raw.n, raw.depth / 2.0)]
        xi = _pick(rest, False)
        x_axis, hx = rest[xi]
        hy = rest[1 - xi][1]
    y_axis = _cross(z_axis, x_axis)
    if raw.kind == "tapered":
        neg = raw.s_hi[0] - raw.s_lo[0]
        pos = raw.s_lo[1] - raw.s_hi[1]
        if xi == 0:
            inset = (neg, pos, 0.0, 0.0)
        elif _dot(y_axis, raw.s) > 0.0:
            inset = (0.0, 0.0, neg, pos)
        else:
            inset = (0.0, 0.0, pos, neg)
    yaw = math.degrees(math.atan2(x_axis[1], x_axis[0]))
    pitch = math.degrees(math.asin(max(-1.0, min(1.0, -x_axis[2]))))
    roll = math.degrees(math.atan2(y_axis[2], z_axis[2]))
    return Slab(raw.kind, centre, (hx, hy, hz), _normalised_deg(yaw), pitch,
                _normalised_deg(roll), inset)


def _axes(slab):
    """\\brief The local x, y, z axes of `slab`: the columns of Rz(yaw)·Ry(pitch)·Rx(roll)."""
    cy, sy = math.cos(math.radians(slab.yaw_deg)), math.sin(math.radians(slab.yaw_deg))
    cp, sp = math.cos(math.radians(slab.pitch_deg)), math.sin(math.radians(slab.pitch_deg))
    cr, sr = math.cos(math.radians(slab.roll_deg)), math.sin(math.radians(slab.roll_deg))
    return ((cy * cp, sy * cp, -sp),
            (cy * sp * sr - sy * cr, sy * sp * sr + cy * cr, cp * sr),
            (cy * sp * cr + sy * sr, sy * sp * cr - cy * sr, cp * cr))


def slab_holds(slab, point, eps=1e-6):
    """\\brief Whether `point` (local x, y, z metres) lies in the slab's solid, its faces widened
    by eps.
    \\detail box: |offset . axis_i| <= half_i + eps on all three local axes. tapered: local z
    within +- (half z + eps), and on each of x and y between the side faces interpolated linearly
    from the bottom extents at -half z to the top extents (insets applied) at +half z, +- eps."""
    offset = tuple(point[k] - slab.centre[k] for k in range(3))
    lx, ly, lz = (_dot(offset, axis) for axis in _axes(slab))
    hx, hy, hz = slab.half
    if abs(lz) > hz + eps:
        return False
    if slab.kind != "tapered":
        return abs(lx) <= hx + eps and abs(ly) <= hy + eps
    f = (lz + hz) / (2.0 * hz) if hz > 0.0 else 0.0
    n_x, p_x, n_y, p_y = slab.top_inset
    return (-hx + f * n_x - eps <= lx <= hx - f * p_x + eps
            and -hy + f * n_y - eps <= ly <= hy - f * p_y + eps)


def _face_pieces(face, q, area, e1, e2):
    """\\brief (kind, k, lo, hi, span_lo, span_hi, strip) tuples of step 5 for one face: one box
    over the frame rectangle, one tapered slab, or the trapezoid slices of _slices."""
    us = [p[0] for p in q]
    vs = [p[1] for p in q]
    rect = (max(us) - min(us)) * (max(vs) - min(vs))
    if rect <= 0.0:
        return []
    if area >= SLAB_RECT_FILL * rect:
        span = (min(us), max(us))
        return [("box", 1, min(vs), max(vs), span, span, False)]
    trap = _trapezoid(q)
    if trap is not None:
        k, lo, hi, s0, s1 = trap
        return [("tapered", k, lo, hi, _widened(s0), _widened(s1), False)]
    return _slices(q)


def _slices(q):
    """\\brief The convex face polygon q, points (u, v) in the frame, cut at each of its distinct
    vertex v levels into trapezoid slices, as _face_pieces tuples in increasing v.
    \\detail Between two consecutive levels a < b with b - a > _EDGE_MIN_M, the two polygon edges
    crossing the band bound the slice (the one with the smaller u at the band's middle is the left
    one). A slice whose spans at a and at b agree within _AXIS_TIE is a box (k = 1, strip False);
    any other is a tapered slab (k = 1, taper axis e2, each end widened to SLAB_TAPER_MIN_M)."""
    levels = sorted({p[1] for p in q})
    edges = [(q[i], q[(i + 1) % len(q)]) for i in range(len(q))]
    edges = [(p, r) for p, r in edges if p[1] != r[1]]

    def u_at(edge, t):
        p, r = edge
        return p[0] + (t - p[1]) * (r[0] - p[0]) / (r[1] - p[1])

    result = []
    for a, b in zip(levels, levels[1:]):
        if b - a <= _EDGE_MIN_M:
            continue
        mid = (a + b) / 2.0
        crossing = [e for e in edges if min(e[0][1], e[1][1]) <= a and max(e[0][1], e[1][1]) >= b]
        if len(crossing) < 2:
            continue
        crossing.sort(key=lambda e: u_at(e, mid))
        left, right = crossing[0], crossing[-1]
        span_a = (u_at(left, a), u_at(right, a))
        span_b = (u_at(left, b), u_at(right, b))
        if abs(span_a[0] - span_b[0]) <= _AXIS_TIE and abs(span_a[1] - span_b[1]) <= _AXIS_TIE:
            result.append(("box", 1, a, b, span_a, span_a, False))
        else:
            result.append(("tapered", 1, a, b, _widened(span_a), _widened(span_b), False))
    return result


def _strip_pieces(face, e1, e2):
    """\\brief The step 5 strip fallback of `face` as _face_pieces tuples."""
    return [("box", 1, v0, v1, (u0, u1), (u0, u1), True)
            for u0, u1, v0, v1 in _strips(face.points, e1, e2)]


# ISSUE 26-12-15-01 Scarabrae warehouse slab tabs on wall faces and a tilted plank on the inner step
# ISSUE 26-12-15-02 strips read as teeth and hatching on curved rims and ramps
def pool_slabs(sh, pool, keep_open=frozenset()):
    """\\brief The facet slabs covering the exposed surface of the pooled cells of shell `sh`.
    \\pre sh is an InteriorShell whose bsp has real solid leaves (interior_solid.dig_bsp or
    dif_bsp; a plane list such as mesh_fit's is undefined); pool and keep_open are 1 m cell
    indices into sh.shell (pool: shell-solid cells; keep_open: empty cells as
    interior_fit.flag_space_cells gives).
    \\detail Open air: a point that is not point_solid and whose 1 m cell lies outside the grid
    or is empty in outer_shell(sh.raw, 1) (reached from outside by a 1 m cube, so rooms behind
    doors narrower than the shell opening count, closed cavities do not). A leaf face
    (interior_slopes.leaf_faces) with outward normal n and centroid (vertex mean) c is exposed
    when the points c + (SLAB_EXPOSE_EPS_M + i SLAB_DEPTH_STEP_M) n, i = 0, 1, ... up to
    SLAB_DEPTH_CAP_M, pass only through non-solid points of raw-solid (partly solid) 1 m cells
    before the first one that is open air; a solid point, a raw-empty cell that is not open air
    or the end of the march first means not exposed (so a face off the 1 m lattice counts as
    its neighbouring cell does). The face's sample points are c and the points 80 % of the way
    from c to each vertex. An exposed face of area >= SLAB_MIN_AREA_M2 with some sample point p
    whose p - SLAB_EXPOSE_EPS_M n lies in a pool cell gives a slab lying behind its plane (a
    thin face the 1 m sampling misses at its centroid still counts by its other samples); faces
    are taken in descending area, ties in leaf_faces order. Its frame: e1 horizontal along the face
    (for a face whose normal has no horizontal part, the horizontal edge direction mod 90 degrees
    with the smallest bounding rectangle, ties to the smallest angle), e2 = n x e1. A face whose
    sample points, each SLAB_DEDUPE_PULL_M behind the face, all lie in earlier slabs gives none (the
    far side of a wall thinner than the cap). Otherwise: a box over its frame rectangle when it
    fills >= SLAB_RECT_FILL of it; one tapered slab when it is a triangle with one, or a
    quadrilateral with two, edges parallel to one frame axis (taper axis the other, e2 checked
    first; an apex end widened to SLAB_TAPER_MIN_M); else the face cut at each of its
    vertex levels along e2 into slices; each slice is one box (equal spans at both ends) or one
    tapered slab (taper axis e2, spans along e1, an end narrower than SLAB_TAPER_MIN_M widened to
    it) whose outline is the face between the two levels. Depth = the least solid run behind the
    outline's centre and its four 10 %/90 % points (SLAB_DEPTH_STEP_M march, last step bisected to
    SLAB_DEPTH_TOL_M), capped at SLAB_DEPTH_CAP_M, at least SLAB_DEPTH_MIN_M (also when no sample is
    solid behind). A box or tapered slab holding the centre of a keep_open cell is replaced by the
    face's strips (SLAB_STRIP_M strips along its longer frame axis), and a strip still holding one is
    dropped. Coplanar box slabs (normals to 1e-3, plane offsets to SLAB_MERGE_TOL_M, same e1) merge while two share one axis span within
    SLAB_MERGE_TOL_M and touch on the other (the smaller depth; never into a slab holding a
    keep_open centre); tapered slabs never merge. Piece frame: a box's local z is the one of (n, e2,
    e1) with the largest |world z| component (ties in that order) turned up, local x the remaining
    one with the smaller |world z| component (ties e1 first), y = z x x; a tapered slab's local z is
    its taper axis, pointing from the end at the lower taper coordinate to the end at the higher
    one, local x whichever of span axis and n has the smaller |world z| component (ties the span
    axis), its bottom face the lower end and top_inset the higher end's span (0 on the two sides
    along n).
    Output: slabs in face order, a face's slices in increasing e2 (strips in strip order), a
    merged box in its first member's place.
    Properties: no slab holds the centre of a keep_open cell; every slab's solid lies behind its
    face's plane (local -n side) and within SLAB_DEPTH_CAP_M of it; an empty pool gives [];
    deterministic for equal input. Floor, ceiling and vertical-wall box slabs have pitch_deg ==
    roll_deg == 0.
    Shapes (BSPs as interior_bytes_testlib writes them, every cell of the solid in `pool`): a
    solid axis-aligned box with every extent in [1 m, 2.9 m] gives exactly one box slab equal
    to the box within 2 SLAB_DEPTH_TOL_M per face; a vertical wall 0.5 m thick, >= 4 m long and
    high, gives exactly one box slab with pitch_deg == roll_deg == 0 whose thickness is within
    2 SLAB_DEPTH_TOL_M of 0.5 m; the same wall yawed 30 degrees gives one box slab whose long
    horizontal axis is at 30 degrees (mod 180); a solid triangular prism (a gable: vertical
    triangle of base >= 4 m extruded >= 4 m) gives at least one tapered slab whose outline
    matches the triangle within SLAB_TAPER_MIN_M; a solid gable prism (a vertical pentagon face: a
    rectangle of width W >= 4 m and height >= 3 m under a triangle of apex height >= 2 m, extruded
    >= 4 m) gives, among the slabs whose local frame contains the pentagon's normal, exactly one
    box (the rectangle) and one tapered slab (the triangle) lying behind the pentagon face,
    together covering it within SLAB_TAPER_MIN_M; a slab 0.5 m thick inclined 20 degrees gives a
    box slab whose local z is the slab normal within 1 degree (its cut ends may add others)."""
    pool = set(pool)
    if not pool:
        return []
    bsp = sh.bsp
    grid = sh.shell
    reach = outer_shell(sh.raw, 1)
    keep = _KeepOpen(grid, keep_open)

    def exposed(c, n):
        """\\brief Whether the face with centroid c and outward normal n is exposed: the march
        from c along n through non-solid points of raw-solid cells reaches open air within
        SLAB_DEPTH_CAP_M."""
        steps = int(round(SLAB_DEPTH_CAP_M / SLAB_DEPTH_STEP_M))
        for i in range(steps + 1):
            q = _add(c, n, SLAB_EXPOSE_EPS_M + i * SLAB_DEPTH_STEP_M)
            if point_solid(bsp, q):
                return False
            cell = _cell_index(reach, q)
            if cell is None or reach.cells[cell] == 0:
                return True
            if not sh.raw.cells[cell]:
                return False
        return False

    faces = []
    for order, face in enumerate(leaf_faces(bsp)):
        area = _area(face.points)
        if area < SLAB_MIN_AREA_M2:
            continue
        n = face.normal
        count = len(face.points)
        c = tuple(sum(p[k] for p in face.points) / count for k in range(3))
        if not exposed(c, n):
            continue
        samples = [c] + [_add(c, (p[0] - c[0], p[1] - c[1], p[2] - c[2]), _DEDUPE_REACH)
                         for p in face.points]
        if all(_cell_index(grid, _add(p, n, -SLAB_EXPOSE_EPS_M)) not in pool for p in samples):
            continue
        faces.append((-area, order, face, samples))
    faces.sort(key=lambda item: (item[0], item[1]))

    emitted = _Hash()
    for neg_area, _order, face, samples in faces:
        n = face.normal
        if all(emitted.covered(_add(p, n, -SLAB_DEDUPE_PULL_M)) for p in samples):
            continue
        e1, e2 = _frame(n, face.points)
        w = _dot(n, face.points[0])
        q = _simplified([(_dot(p, e1), _dot(p, e2)) for p in face.points])
        pieces = _face_pieces(face, q, -neg_area, e1, e2)
        built = [_built(bsp, kind, k, lo, hi, s_lo, s_hi, e1, e2, n, w, strip)
                 for kind, k, lo, hi, s_lo, s_hi, strip in pieces]
        if any(keep.hit(raw) for raw in built if not raw.strip):
            built = [_built(bsp, kind, k, lo, hi, s_lo, s_hi, e1, e2, n, w, strip)
                     for kind, k, lo, hi, s_lo, s_hi, strip in _strip_pieces(face, e1, e2)]
        for raw in built:
            if not keep.hit(raw):
                emitted.add(raw)
    return [_slab(raw) for raw in _merged(emitted.slabs, keep)]
