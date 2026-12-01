# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Slopes of classic Tribes interiors: the faces of an interior's solid BSP cells, the wedges that
fit its visible, axis-aligned slopes (facing up at most WEDGE_MAX_SLOPE_DEG steep, facing down at
most WEDGE_MAX_DOWN_SLOPE_DEG steep), and the shell boxes cut around those wedges, in the
interior's local frame (metres, unscaled). A wedge keeps the solid above a slope it stands on (no
shell-solid lattice point on the slope's air side inside its column) and a wedge partly covered by
a box is cut around the box's footprint instead of removed. Stdlib only; every function is
pure."""
import math
from dataclasses import dataclass

from interior_solid import (SOLID_LEAF, TIGHTEN_STEP_M, _lattice_range, axis_planes, holds_solid,
                            interior_shape, interior_shell, main_group, merged_boxes, point_solid,
                            shell_solid, tighten_box)

WEDGE_MAX_SLOPE_DEG = 89.0
WEDGE_MAX_DOWN_SLOPE_DEG = 89.0
WEDGE_AXIS_TOL_DEG = 0.1
WEDGE_FLAT_NZ = 1.0 - 1e-4
FACE_SAMPLE_STEP_M = 1.0
FACE_SAMPLE_CAP = 24
VISIBLE_PUSH_M = 0.01
WEDGE_VISIBLE_MIN = 0.5
WEDGE_RASTER_M = 0.5
WEDGE_SNAP_M = 0.5
WEDGE_LATTICE_M = 0.5
WEDGE_SLOPE_SKIP_M = 0.05
WEDGE_SOLID_MIN = 0.95
WEDGE_MIN_AREA_M2 = 2.0
WEDGE_MIN_RISE_M = 0.5
WEDGE_MIN_SIDE_M = 0.1

_CLIP_EPS = 1e-9
_MIN_FACE_AREA_M2 = 1e-9
_RANGE_EPS = 1e-6
WEDGE_CONTACT_EPS_M = 1e-4


@dataclass(frozen=True)
class LeafFace:
    """\\brief One face of a solid BSP leaf cell: `points` (>= 3 local 3-tuples, a convex polygon,
    counter-clockwise seen from outside the cell), `normal` (outward unit normal, Newell), `d`
    (= -dot(normal, points[0]))."""
    points: tuple
    normal: tuple
    d: float


def _sub(a, b):
    """\\brief a - b for 3-vectors."""
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def _dot(a, b):
    """\\brief The dot product of two 3-vectors."""
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _cross(a, b):
    """\\brief The cross product a x b of two 3-vectors."""
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _newell(points):
    """\\brief The Newell vector of a polygon: its normal times twice its area."""
    nx = ny = nz = 0.0
    for index, p in enumerate(points):
        q = points[(index + 1) % len(points)]
        nx += (p[1] - q[1]) * (p[2] + q[2])
        ny += (p[2] - q[2]) * (p[0] + q[0])
        nz += (p[0] - q[0]) * (p[1] + q[1])
    return (nx, ny, nz)


def _ordered(points, normal):
    """\\brief `points` (distinct, coplanar, convex position) sorted counter-clockwise about
    `normal`, starting from the smallest angle."""
    count = len(points)
    centre = tuple(sum(p[axis] for p in points) / count for axis in range(3))
    helper = (1.0, 0.0, 0.0) if abs(normal[0]) < 0.9 else (0.0, 1.0, 0.0)
    u = _cross(normal, helper)
    v = _cross(normal, u)
    return sorted(points, key=lambda p: math.atan2(_dot(_sub(p, centre), v),
                                                   _dot(_sub(p, centre), u)))


def _clip_polygon(points, normal, d, sign):
    """\\brief (kept polygon, points on the plane) of `points` clipped to
    sign*(normal.p + d) >= 0."""
    dist = [sign * (_dot(normal, p) + d) for p in points]
    kept = []
    on_plane = []
    for index, p in enumerate(points):
        q = points[(index + 1) % len(points)]
        dp, dq = dist[index], dist[(index + 1) % len(points)]
        if dp >= -_CLIP_EPS:
            kept.append(p)
            if dp <= _CLIP_EPS:
                on_plane.append(p)
        if (dp > _CLIP_EPS and dq < -_CLIP_EPS) or (dp < -_CLIP_EPS and dq > _CLIP_EPS):
            t = dp / (dp - dq)
            cut = tuple(p[axis] + t * (q[axis] - p[axis]) for axis in range(3))
            kept.append(cut)
            on_plane.append(cut)
    return kept, on_plane


def _unique(points):
    """\\brief `points` without repeats (within 1e-9 per axis), first occurrence kept."""
    result = []
    for p in points:
        if all(max(abs(p[axis] - q[axis]) for axis in range(3)) > _CLIP_EPS for q in result):
            result.append(p)
    return result


def _clip_cell(faces, normal, d, sign):
    """\\brief A convex cell (list of point lists, each counter-clockwise from outside) clipped to
    the half-space sign*(normal.p + d) >= 0, the cap appended last; [] when nothing remains. No cap
    is added when a kept face already lies in the plane."""
    result = []
    cap = []
    on_face = False
    for points in faces:
        kept, on_plane = _clip_polygon(points, normal, d, sign)
        cap.extend(on_plane)
        kept = _unique(kept)
        if len(kept) >= 3:
            result.append(kept)
            if all(abs(_dot(normal, p) + d) <= _CLIP_EPS for p in kept):
                on_face = True
    cap = _unique(cap)
    if len(cap) >= 3 and not on_face:
        outward = (-sign * normal[0], -sign * normal[1], -sign * normal[2])
        result.append(_ordered(cap, outward))
    return result if len(result) >= 4 else []


def _box_faces(low, high):
    """\\brief The six faces of the box [low, high], in the order -x, +x, -y, +y, -z, +z, each
    counter-clockwise from outside."""
    faces = []
    for axis in range(3):
        for side in (0, 1):
            normal = [0.0, 0.0, 0.0]
            normal[axis] = 1.0 if side else -1.0
            u, v = (axis + 1) % 3, (axis + 2) % 3
            points = []
            for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)):
                p = [0.0, 0.0, 0.0]
                p[axis] = high[axis] if side else low[axis]
                p[u] = high[u] if a else low[u]
                p[v] = high[v] if b else low[v]
                points.append(tuple(p))
            faces.append(_ordered(points, tuple(normal)))
    return faces


def leaf_faces(bsp):
    """\\brief The faces of every solid leaf cell of `bsp`.
    \\detail A cell is the box [low, high] clipped by the half-space of each node on the path to a
    solid leaf (front side n.p + d >= 0 for a front child, back side otherwise), as a convex
    polyhedron. Every face of every cell is returned, faces with area < 1e-9 m^2 omitted, in a
    deterministic order: leaves by a depth-first descent that visits the back child before the
    front child, each leaf's faces in clip order (the surviving box faces in the order -x, +x, -y,
    +y, -z, +z, then each node's cap in path order). A box BSP gives its six faces, with normals
    +-x, +-y, +-z and a total area of the box surface. Faces between two solid cells are included
    (they are not visible; slope_wedges' visibility test removes them). A cell clipped to
    nothing gives no faces."""
    result = []
    stack = [(0, _box_faces(bsp.low, bsp.high))]
    while stack:
        node, faces = stack.pop()
        if node < 0:
            if node != SOLID_LEAF:
                continue
            for points in faces:
                newell = _newell(points)
                length = math.sqrt(_dot(newell, newell))
                if length / 2.0 < _MIN_FACE_AREA_M2:
                    continue
                normal = (newell[0] / length, newell[1] / length, newell[2] / length)
                result.append(LeafFace(tuple(points), normal, -_dot(normal, points[0])))
            continue
        nx, ny, nz, d, front, back = bsp.nodes[node]
        normal = (nx, ny, nz)
        front_cell = _clip_cell(faces, normal, d, 1.0)
        back_cell = _clip_cell(faces, normal, d, -1.0)
        if front_cell:
            stack.append((front, front_cell))
        if back_cell:
            stack.append((back, back_cell))
    return result


def face_samples(face):
    """\\brief (point, weight) samples covering `face`.
    \\detail Each fan triangle (p0, pi, pi+1) is split into k*k equal sub-triangles, k =
    min(FACE_SAMPLE_CAP, max(1, ceil(longest edge / FACE_SAMPLE_STEP_M))); one sample at each
    sub-triangle's centroid, weight its area. The weights sum to the face's area."""
    samples = []
    p0 = face.points[0]
    for index in range(1, len(face.points) - 1):
        pa, pb = face.points[index], face.points[index + 1]
        ea, eb = _sub(pa, p0), _sub(pb, p0)
        cross = _cross(ea, eb)
        area = math.sqrt(_dot(cross, cross)) / 2.0
        longest = max(math.dist(p0, pa), math.dist(pa, pb), math.dist(pb, p0))
        k = min(FACE_SAMPLE_CAP, max(1, math.ceil(longest / FACE_SAMPLE_STEP_M)))
        weight = area / (k * k)
        for i in range(k):
            for j in range(k - i):
                spots = [((3 * i + 1) / (3 * k), (3 * j + 1) / (3 * k))]
                if i + j < k - 1:
                    spots.append(((3 * i + 2) / (3 * k), (3 * j + 2) / (3 * k)))
                for u, v in spots:
                    samples.append((tuple(p0[a] + u * ea[a] + v * eb[a] for a in range(3)),
                                    weight))
    return samples


@dataclass(frozen=True)
class SlopeWedge:
    """\\brief A slope wedge in an interior's local frame, metres.
    \\detail `axis` 0: the slope rises along local x; 1: along local y. `rises_positive`: z of the
    sloped face grows toward +axis. Footprint a0 < a1 along `axis`, b0 < b1 along the other
    horizontal axis; z_lo < z_hi. The sloped plane runs through (a_low_end, z_lo) and
    (a_high_end, z_hi). `down` (default False): the face looks down and the solid is the
    footprint's points between the sloped plane and z_hi; upward, between z_lo and the plane. Its
    column is footprint x [z_lo, z_hi], for both facings."""
    axis: int
    rises_positive: bool
    a0: float
    a1: float
    b0: float
    b1: float
    z_lo: float
    z_hi: float
    down: bool = False


def wedge_column(wedge):
    """\\brief The column of a SlopeWedge as a local box ((x0, y0, z0), (x1, y1, z1)): the footprint
    (a along `axis`, b along the other horizontal axis) times [z_lo, z_hi]."""
    if wedge.axis == 0:
        return ((wedge.a0, wedge.b0, wedge.z_lo), (wedge.a1, wedge.b1, wedge.z_hi))
    return ((wedge.b0, wedge.a0, wedge.z_lo), (wedge.b1, wedge.a1, wedge.z_hi))


def _nearest(values, x, tolerance):
    """\\brief The value of `values` nearest to x within `tolerance`, ties to the lower one; None
    when there is none."""
    best = None
    for value in values:
        distance = abs(value - x)
        if distance <= tolerance and (best is None or (distance, value) < best):
            best = (distance, value)
    return None if best is None else best[1]


def _in_convex(polygon, x, y):
    """\\brief Whether (x, y) lies in the convex 2D polygon, edges inclusive (1e-9)."""
    sign = 0
    for index, (px, py) in enumerate(polygon):
        qx, qy = polygon[(index + 1) % len(polygon)]
        cross = (qx - px) * (y - py) - (qy - py) * (x - px)
        if cross > _CLIP_EPS:
            if sign < 0:
                return False
            sign = 1
        elif cross < -_CLIP_EPS:
            if sign > 0:
                return False
            sign = -1
    return True


def _column_overlap(a, b):
    """\\brief Whether boxes a and b overlap by more than 1e-6 on every axis."""
    return all(min(a[1][axis], b[1][axis]) - max(a[0][axis], b[0][axis]) > _RANGE_EPS
               for axis in range(3))


def _lattice(lo, hi, step):
    """\\brief max(1, ceil((hi - lo) / step)) points at lo + (k + 0.5) * (hi - lo) / n."""
    n = max(1, math.ceil((hi - lo) / step))
    return [lo + (k + 0.5) * (hi - lo) / n for k in range(n)]


def _open_air(sh, p):
    """\\brief Whether local point p is air the outer shell's flood reached: not point_solid, and
    its 1 m cell is outside the grid or has shell bit 0, or the cell is raw solid (it holds the
    surface p sits on) and one of its six neighbour cells is outside the grid or has shell bit 0.
    Air in a cell the shell filled (shell 1, raw 0), and air in a raw solid cell with no reached
    neighbour, is not open air."""
    if point_solid(sh.bsp, p):
        return False
    nx_, ny_, nz_ = sh.raw.dims

    def reached(i, j, k):
        if not (0 <= i < nx_ and 0 <= j < ny_ and 0 <= k < nz_):
            return True
        return sh.shell.cells[(k * ny_ + j) * nx_ + i] == 0

    i, j, k = (math.floor(p[axis] - sh.raw.origin_m[axis]) for axis in range(3))
    if reached(i, j, k):
        return True
    if sh.raw.cells[(k * ny_ + j) * nx_ + i] != 1:
        return False
    return any(reached(i + di, j + dj, k + dk) for di, dj, dk in
               ((-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0), (0, 0, -1), (0, 0, 1)))


def _lattice_fits(sh, g, plane, column):
    """\\brief W8's lattice test of a candidate column against the sloped plane (n_g, n_z, d). The
    "in" side is the solid side: below the plane for n_z > 0, above it for n_z < 0."""
    n_g, n_z, d = plane
    inside = solid_inside = outside = empty_outside = 0
    axes = [_lattice(column[0][axis], column[1][axis], WEDGE_LATTICE_M) for axis in range(3)]
    for x in axes[0]:
        for y in axes[1]:
            surface = -(d + n_g * (x, y)[g]) / n_z
            for z in axes[2]:
                if abs(z - surface) < WEDGE_SLOPE_SKIP_M:
                    continue
                below = z < surface
                if below if n_z > 0 else not below:
                    inside += 1
                    solid_inside += shell_solid(sh, (x, y, z))
                else:
                    outside += 1
                    empty_outside += _open_air(sh, (x, y, z))
    return (inside > 0 and solid_inside >= WEDGE_SOLID_MIN * inside
            and (outside == 0 or empty_outside >= WEDGE_SOLID_MIN * outside))


def _air_side_solid(sh, plane, g, column, down):
    """\\brief Whether a tightening-lattice point (sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M,
    indices from _lattice_range over the column's bounds) inside `column` lies on the air side
    of the plane (above an upward wedge's, below a downward one's) by more than
    WEDGE_SLOPE_SKIP_M and is shell_solid."""
    n_g, n_z, d = plane
    origin = sh.raw.origin_m
    ranges = [_lattice_range(column[0][a] - origin[a], column[1][a] - origin[a])
              for a in range(3)]
    for i in range(*ranges[0]):
        x = origin[0] + (i + 0.5) * TIGHTEN_STEP_M
        for j in range(*ranges[1]):
            y = origin[1] + (j + 0.5) * TIGHTEN_STEP_M
            surface = -(d + n_g * (x, y)[g]) / n_z
            for k in range(*ranges[2]):
                z = origin[2] + (k + 0.5) * TIGHTEN_STEP_M
                if down:
                    air = z < surface - WEDGE_SLOPE_SKIP_M
                else:
                    air = z > surface + WEDGE_SLOPE_SKIP_M
                if air and shell_solid(sh, (x, y, z)):
                    return True
    return False


def _wedge_plane(wedge):
    """\\brief A plane (n_g, n_z, d) through the wedge's sloped face, as _lattice_fits and
    _air_side_solid take it: n_z = 1 for an upward wedge, -1 for a downward one (not unit
    length)."""
    k = (wedge.z_hi - wedge.z_lo) / (wedge.a1 - wedge.a0)
    if not wedge.rises_positive:
        k = -k
    z_a0 = wedge.z_lo if wedge.rises_positive else wedge.z_hi
    if wedge.down:
        return (k, -1.0, z_a0 - k * wedge.a0)
    return (-k, 1.0, -(z_a0 - k * wedge.a0))


# ISSUE 26-11-22-06 flared wall corners show a comb of wedge teeth
def slope_wedges(sh):
    """\\brief The wedges on the visible, axis-aligned slopes of the shell, facing up at most
    WEDGE_MAX_SLOPE_DEG steep or facing down at most WEDGE_MAX_DOWN_SLOPE_DEG steep, in
    acceptance order. Columns of different wedges never overlap.
    \\detail
    W1 Faces: leaf_faces(sh.bsp) with cos(WEDGE_MAX_SLOPE_DEG) - 1e-9 <= n_z < WEDGE_FLAT_NZ
       (upward) or cos(WEDGE_MAX_DOWN_SLOPE_DEG) - 1e-9 <= -n_z < WEDGE_FLAT_NZ (downward) and
       the horizontal direction within WEDGE_AXIS_TOL_DEG of an axis: g = 0 when
       atan2(|n_y|, |n_x|) <= 0.1 degrees, g = 1 when >= 89.9 degrees; h = 1 - g. The key
       carries the sign of n_z.
    W2 Visibility: a sample s of face_samples is visible iff s + VISIBLE_PUSH_M * n is open air:
       not point_solid, and its 1 m cell is outside the grid or has shell bit 0 (air the outer
       shell's flood reached), or that cell is raw solid (it holds the surface) and one of its six
       neighbour cells is outside the grid or has shell bit 0. Air in a cell the shell filled, or
       in a raw solid cell with no reached neighbour, is not open, so a slope under a sealed roof
       or inside a sealed room is hidden. A face
       takes part iff its visible weight >= WEDGE_VISIBLE_MIN of its total.
    W3 Planes: key (g, round(n_g, 3), round(n_z, 3), round(d, 2)); a key's plane (n_g, n_z, d)
       is that of its first W1 face in leaf_faces order, taking part or not. On a key's plane,
       z(p_g) = -(d + n_g*p_g)/n_z (n_h is taken as 0).
    W4 Raster: per key, the cells (i, j) of WEDGE_RASTER_M in (p_g, p_h) (cell i spans
       [i, i + 1) * WEDGE_RASTER_M) whose centre lies in a taking-part face's (p_g, p_h)
       projection (edges inclusive); a face covering no centre marks the cell holding the mean of
       its projected points.
    W5 Rectangles: per key, cells visited in ascending (j, i); at an unclaimed cell, extend +i over
       unclaimed marked cells, then +j while the whole i-row is unclaimed and marked; claim it. The
       rectangle is its cell bounds [i0, i1) x [j0, j1) times WEDGE_RASTER_M.
    W6 Snap, each g end p: z = z(p); among the axis-aligned horizontal BSP plane coordinates c
       within WEDGE_SNAP_M of z whose p_g on the key's plane at z = c lies within WEDGE_SNAP_M of
       p, the nearest to z gives p its p_g; without one, p becomes the nearest axis plane
       coordinate on axis g within WEDGE_SNAP_M, if any. Each h end goes to the nearest axis plane
       coordinate on axis h within WEDGE_SNAP_M, if any. Nearest is by distance, ties to the lower
       coordinate. The axis plane coordinates here are rounded to 1e-6 m. Then each pair of ends
       is put in ascending order.
    W7 Order: candidates by descending (a1 - a0)*(b1 - b0), then key, then a0, then b0.
    W8 Accept, per candidate, with a LIFO stack of rectangles starting with the candidate:
       - reject when a side < WEDGE_MIN_SIDE_M, the area < WEDGE_MIN_AREA_M2, or the rise
         |z(a1) - z(a0)| < WEDGE_MIN_RISE_M;
       - reject when its column overlaps an accepted column by more than 1e-6 on every axis;
       - lattice test: per axis n = max(1, ceil(extent / WEDGE_LATTICE_M)) points at
         (k + 0.5) * extent / n over the column; a point within WEDGE_SLOPE_SKIP_M of z(p_g) is
         skipped; for n_z > 0 below the plane is "in" and above is "out", for n_z < 0 the
         reverse. Accept iff in > 0 and at least WEDGE_SOLID_MIN of the in-points are shell_solid
         and at least WEDGE_SOLID_MIN of the out-points are open air as in W2 (or there are no
         out-points), and (rule A) no point of the tightening lattice (sh.raw.origin_m +
         (n + 0.5) * TIGHTEN_STEP_M) inside the column on the air side of the plane by more than
         WEDGE_SLOPE_SKIP_M (above an upward plane, below a downward one) is shell_solid;
       - otherwise (lattice test or rule A failed) split: when rise >= 2 * WEDGE_MIN_RISE_M and
         a1 - a0 >= 1 m, into halves along g; else when b1 - b0 >= 2 m, into halves along h;
         else reject. The half at the lower coordinates is tried first.
    A wedge's z_lo and z_hi are z at its two g ends; rises_positive iff n_g < 0 for an upward
    face and n_g > 0 for a downward one; down iff n_z < 0.
    A slope steeper than 89 degrees, a slope more than 0.1 degrees off an axis, a hidden slope
    and the covered part of a slope (interior_shapes) give no wedge. Thickness is judged only by
    the lattice test, per rectangle tried (the candidate or a split piece): its in-points span
    its own column from its own z_lo up to the slope, so a piece is accepted when the solid under
    its slope reaches down to that piece's z_lo over its footprint. A slab over air passes when
    its vertical thickness covers the rise of a piece the splits reach (rise >= 0.5 m, length >=
    0.5 m): a 0.5 m slab at 30 degrees (vertical thickness 0.577 m) over air gives wedges on 1 m pieces (rise
    0.577 m), and over solid ground it gives one wedge over the whole slope."""
    min_nz = math.cos(math.radians(WEDGE_MAX_SLOPE_DEG)) - 1e-9
    min_down_nz = math.cos(math.radians(WEDGE_MAX_DOWN_SLOPE_DEG)) - 1e-9
    planes_by_key = {}
    faces_by_key = {}
    for face in leaf_faces(sh.bsp):
        nx, ny, nz = face.normal
        if not (min_nz <= nz < WEDGE_FLAT_NZ or min_down_nz <= -nz < WEDGE_FLAT_NZ):
            continue
        heading = math.degrees(math.atan2(abs(ny), abs(nx)))
        if heading <= WEDGE_AXIS_TOL_DEG:
            g = 0
        elif heading >= 90.0 - WEDGE_AXIS_TOL_DEG:
            g = 1
        else:
            continue
        n_g = face.normal[g]
        key = (g, round(n_g, 3), round(nz, 3), round(face.d, 2))
        planes_by_key.setdefault(key, (n_g, nz, face.d))
        samples = face_samples(face)
        total = sum(weight for _, weight in samples)
        visible = sum(weight for p, weight in samples
                      if _open_air(sh, tuple(p[a] + VISIBLE_PUSH_M * face.normal[a]
                                             for a in range(3))))
        if visible < WEDGE_VISIBLE_MIN * total:
            continue
        faces_by_key.setdefault(key, []).append(face)

    plane_coords = [sorted({round(value, 6) for value in values})
                   for values in axis_planes(sh.bsp)]
    candidates = []
    for key in sorted(faces_by_key):
        g = key[0]
        h = 1 - g
        n_g, n_z, d = planes_by_key[key]
        marked = set()
        for face in faces_by_key[key]:
            polygon = [(p[g], p[h]) for p in face.points]
            us = [p[0] for p in polygon]
            vs = [p[1] for p in polygon]
            covered = False
            for i in range(math.floor(min(us) / WEDGE_RASTER_M),
                           math.floor(max(us) / WEDGE_RASTER_M) + 1):
                for j in range(math.floor(min(vs) / WEDGE_RASTER_M),
                               math.floor(max(vs) / WEDGE_RASTER_M) + 1):
                    if _in_convex(polygon, (i + 0.5) * WEDGE_RASTER_M, (j + 0.5) * WEDGE_RASTER_M):
                        marked.add((i, j))
                        covered = True
            if not covered:
                marked.add((math.floor(sum(us) / len(us) / WEDGE_RASTER_M),
                            math.floor(sum(vs) / len(vs) / WEDGE_RASTER_M)))
        claimed = set()
        for i, j in sorted(marked, key=lambda cell: (cell[1], cell[0])):
            if (i, j) in claimed:
                continue
            i1 = i + 1
            while (i1, j) in marked and (i1, j) not in claimed:
                i1 += 1
            j1 = j + 1
            while all((ii, j1) in marked and (ii, j1) not in claimed for ii in range(i, i1)):
                j1 += 1
            for ii in range(i, i1):
                for jj in range(j, j1):
                    claimed.add((ii, jj))

            def surface(p_g):
                return -(d + n_g * p_g) / n_z

            ends_g = []
            for p in (i * WEDGE_RASTER_M, i1 * WEDGE_RASTER_M):
                z = surface(p)
                c = _nearest(plane_coords[2], z, WEDGE_SNAP_M)
                meet = None if c is None else -(d + n_z * c) / n_g
                if meet is not None and abs(meet - p) <= WEDGE_SNAP_M:
                    p = meet
                else:
                    snapped = _nearest(plane_coords[g], p, WEDGE_SNAP_M)
                    p = p if snapped is None else snapped
                ends_g.append(p)
            ends_h = []
            for p in (j * WEDGE_RASTER_M, j1 * WEDGE_RASTER_M):
                snapped = _nearest(plane_coords[h], p, WEDGE_SNAP_M)
                ends_h.append(p if snapped is None else snapped)
            a0, a1 = sorted(ends_g)
            b0, b1 = sorted(ends_h)
            candidates.append((key, a0, a1, b0, b1))
    candidates.sort(key=lambda c: (-(c[2] - c[1]) * (c[4] - c[3]), c[0], c[1], c[3]))

    accepted = []
    columns = []
    for key, a0, a1, b0, b1 in candidates:
        g = key[0]
        n_g, n_z, d = planes_by_key[key]
        stack = [(a0, a1, b0, b1)]
        while stack:
            r0, r1, s0, s1 = stack.pop()
            z0 = -(d + n_g * r0) / n_z
            z1 = -(d + n_g * r1) / n_z
            rise = abs(z1 - z0)
            if (r1 - r0 < WEDGE_MIN_SIDE_M or s1 - s0 < WEDGE_MIN_SIDE_M
                    or (r1 - r0) * (s1 - s0) < WEDGE_MIN_AREA_M2 or rise < WEDGE_MIN_RISE_M):
                continue
            wedge = SlopeWedge(g, n_g < 0 if n_z > 0 else n_g > 0, r0, r1, s0, s1,
                               min(z0, z1), max(z0, z1), n_z < 0)
            column = wedge_column(wedge)
            if any(_column_overlap(column, other) for other in columns):
                continue
            if (_lattice_fits(sh, g, (n_g, n_z, d), column)
                    and not _air_side_solid(sh, (n_g, n_z, d), g, column, n_z < 0)):
                accepted.append(wedge)
                columns.append(column)
            elif rise >= 2 * WEDGE_MIN_RISE_M and r1 - r0 >= 1.0:
                mid = (r0 + r1) / 2.0
                stack.append((mid, r1, s0, s1))
                stack.append((r0, mid, s0, s1))
            elif s1 - s0 >= 2.0:
                mid = (s0 + s1) / 2.0
                stack.append((r0, r1, mid, s1))
                stack.append((r0, r1, s0, mid))
    return accepted


def _overlaps(a, b):
    """\\brief Whether boxes a and b overlap with positive extent on every axis."""
    return all(min(a[1][axis], b[1][axis]) > max(a[0][axis], b[0][axis]) for axis in range(3))


def _cut(box, column):
    """\\brief The pieces of `box` outside `column`: per axis x, y, z in turn, a piece below the
    column and a piece above it; the overlap is discarded."""
    pieces = []
    lo, hi = list(box[0]), list(box[1])
    for axis in range(3):
        if lo[axis] < column[0][axis]:
            piece_hi = list(hi)
            piece_hi[axis] = column[0][axis]
            pieces.append((tuple(lo), tuple(piece_hi)))
            lo[axis] = column[0][axis]
        if hi[axis] > column[1][axis]:
            piece_lo = list(lo)
            piece_lo[axis] = column[1][axis]
            pieces.append((tuple(piece_lo), tuple(hi)))
            hi[axis] = column[1][axis]
    return pieces


def _remerge(boxes):
    """\\brief Step 3 of cut_boxes: boxes joined along x, y, z passes until a pass changes nothing,
    sorted by (x0, y0, z0, x1, y1, z1). A joined box spans the intersection of the two boxes'
    ranges on the other two axes, so it never reaches past either."""
    boxes = [(tuple(b[0]), tuple(b[1])) for b in boxes]
    changed = True
    while changed:
        changed = False
        for axis in range(3):
            others = [a for a in range(3) if a != axis]
            groups = {}
            for box in boxes:
                key = tuple(round(box[side][a] / _RANGE_EPS) for a in others for side in (0, 1))
                groups.setdefault(key, []).append(box)
            joined = []
            for key in sorted(groups):
                chain = sorted(groups[key], key=lambda b: (b[0][axis], b[1][axis]))
                current = chain[0]
                for box in chain[1:]:
                    if abs(box[0][axis] - current[1][axis]) <= _RANGE_EPS:
                        lo = [max(current[0][a], box[0][a]) for a in range(3)]
                        hi = [min(current[1][a], box[1][a]) for a in range(3)]
                        lo[axis] = current[0][axis]
                        hi[axis] = box[1][axis]
                        current = (tuple(lo), tuple(hi))
                        changed = True
                    else:
                        joined.append(current)
                        current = box
                joined.append(current)
            boxes = joined
    return sorted(boxes, key=lambda b: b[0] + b[1])


def _contact_faces(box, others):
    """\\brief The faces (axis, side 0 = low, 1 = high) of `box` that lie on a face of a box of
    `others` with positive contact area (more than 1e-6 overlap on both other axes), the two
    faces within WEDGE_CONTACT_EPS_M of each other."""
    faces = set()
    for other in others:
        if other is box:
            continue
        for axis in range(3):
            rest = [a for a in range(3) if a != axis]
            if not all(min(box[1][a], other[1][a]) - max(box[0][a], other[0][a]) > _RANGE_EPS
                       for a in rest):
                continue
            if abs(box[0][axis] - other[1][axis]) <= WEDGE_CONTACT_EPS_M:
                faces.add((axis, 0))
            if abs(box[1][axis] - other[0][axis]) <= WEDGE_CONTACT_EPS_M:
                faces.add((axis, 1))
    return faces


def cut_boxes(sh, boxes, wedges):
    """\\brief `boxes` (merged_boxes output) with every wedge column cut out, emptied pieces
    dropped, pieces merged back, tightened and clipped to [low, high].
    \\pre wedges as slope_wedges(sh) returns (columns pairwise non-overlapping).
    \\detail
    1 Cut: each box against each column in wedge order; an overlapping box (positive overlap on
      every axis) splits, per axis x, y, z in turn, off a piece below the column and a piece above
      it, and the overlap is discarded. Boxes no column touches stay whole.
    2 Drop: a piece of a cut box stays iff holds_solid(sh, piece, columns): a point of the
      tightening lattice in it is shell_solid and strictly inside no column. A piece is dropped
      only when tightening would drop it, so the drop loses no solid lattice point.
    3 Re-merge: passes over the axes x, y, z until a full pass changes nothing; per axis, boxes
      with equal ranges (to 1e-6) on the other two axes join where one's high end meets the next
      one's low end (to 1e-6); the joined box keeps the intersection of their ranges on the other
      two axes. The result is sorted by (x0, y0, z0, x1, y1, z1).
    4 Tighten: tighten_box with the columns as `excluded` (a point strictly inside a column is
      not solid), snaps = the columns' face coordinates per axis, and kept_faces = the box's faces
      that lie on a face (within WEDGE_CONTACT_EPS_M 1e-4 m, which absorbs float32 plane
      coordinates) of another re-merged box or of a column with positive contact area, so
      no slit opens between two boxes or between a box and a wedge column; None results are
      dropped. Each box is then clipped to [low, high]; a box left empty is dropped. Boxes are
      returned in the step 3 order.
    No returned box overlaps a column's interior or another returned box; every solid lattice
    point (holds_solid's lattice) outside all columns that lies in an input box lies in a returned
    box."""
    columns = [wedge_column(w) for w in wedges]
    pieces = []
    for box in boxes:
        parts = [(tuple(box[0]), tuple(box[1]))]
        cut = False
        for column in columns:
            next_parts = []
            for part in parts:
                if _overlaps(part, column):
                    next_parts.extend(_cut(part, column))
                    cut = True
                else:
                    next_parts.append(part)
            parts = next_parts
        if cut:
            parts = [part for part in parts if holds_solid(sh, part, columns)]
        pieces.extend(parts)
    merged = _remerge(pieces)
    snaps = tuple(sorted({column[side][axis] for column in columns for side in (0, 1)})
                  for axis in range(3))
    low, high = sh.bsp.low, sh.bsp.high
    result = []
    for box in merged:
        kept = _contact_faces(box, merged) | _contact_faces(box, columns)
        tight = tighten_box(sh, box, columns, snaps, kept)
        if tight is None:
            continue
        lo = tuple(max(tight[0][a], low[a]) for a in range(3))
        hi = tuple(min(tight[1][a], high[a]) for a in range(3))
        if any(lo[a] >= hi[a] for a in range(3)):
            continue
        result.append((lo, hi))
    return result


def _covered(wedge, boxes):
    """\\brief Whether a box lies over the wedge's slope inside its column or just beyond its
    flat face: some box overlaps the footprint by more than 1e-6 on both horizontal axes and,
    for an upward wedge, has its bottom below z_hi + TIGHTEN_STEP_M and its top above z_lo; for a
    downward wedge, has its top above z_lo - TIGHTEN_STEP_M and its bottom below z_hi."""
    column = wedge_column(wedge)
    for box in boxes:
        if not all(min(box[1][a], column[1][a]) - max(box[0][a], column[0][a]) > _RANGE_EPS
                   for a in range(2)):
            continue
        if wedge.down:
            if box[1][2] > column[0][2] - TIGHTEN_STEP_M and box[0][2] < column[1][2]:
                return True
        elif box[0][2] < column[1][2] + TIGHTEN_STEP_M and box[1][2] > column[0][2]:
            return True
    return False


def _first_cover(wedge, boxes):
    """\\brief The first box of `boxes` that _covered finds over the wedge, or None."""
    for box in boxes:
        if _covered(wedge, [box]):
            return box
    return None


def _uncovered_parts(sh, wedge, box):
    """\\brief The parts of `wedge` outside `box`'s footprint that pass W8's size checks, its
    lattice test and rule A, in the order: low h band, high h band, then in the middle h band
    the low g part and the high g part."""
    g, h = wedge.axis, 1 - wedge.axis
    ba0, ba1 = box[0][g], box[1][g]
    bb0, bb1 = box[0][h], box[1][h]
    m0, m1 = max(wedge.b0, bb0), min(wedge.b1, bb1)
    rects = []
    if bb0 > wedge.b0:
        rects.append((wedge.a0, wedge.a1, wedge.b0, m0))
    if bb1 < wedge.b1:
        rects.append((wedge.a0, wedge.a1, m1, wedge.b1))
    if ba0 > wedge.a0:
        rects.append((wedge.a0, min(ba0, wedge.a1), m0, m1))
    if ba1 < wedge.a1:
        rects.append((max(ba1, wedge.a0), wedge.a1, m0, m1))
    plane = _wedge_plane(wedge)
    n_g, n_z, d = plane
    parts = []
    for r0, r1, s0, s1 in rects:
        z0 = -(d + n_g * r0) / n_z
        z1 = -(d + n_g * r1) / n_z
        if (r1 - r0 < WEDGE_MIN_SIDE_M or s1 - s0 < WEDGE_MIN_SIDE_M
                or (r1 - r0) * (s1 - s0) < WEDGE_MIN_AREA_M2 or abs(z1 - z0) < WEDGE_MIN_RISE_M):
            continue
        part = SlopeWedge(g, wedge.rises_positive, r0, r1, s0, s1, min(z0, z1), max(z0, z1),
                          wedge.down)
        column = wedge_column(part)
        if not _lattice_fits(sh, g, plane, column):
            continue
        if _air_side_solid(sh, plane, g, column, wedge.down):
            continue
        parts.append(part)
    return parts


def interior_shapes(bsp):
    """\\brief (boxes, wedges, dropped) of an interior, with sh = interior_shell(bsp).
    \\pre as interior_shape.
    \\detail wedges = slope_wedges(sh) after the covered rule. Without a wedge the result is
    interior_shape(bsp) with an empty wedge list, so an interior without slopes keeps its box
    output exactly.
    Otherwise the boxes of cut_boxes(sh, merged_boxes(sh), wedges) and the wedges form one
    connectivity set: a wedge takes part as its column (wedge_column), boxes and columns connect
    by face or edge contact within WEDGE_CONTACT_EPS_M 1e-4 m (corner contact not counting; a
    column snapped to a float32 plane sits about 1e-6 m off the 2 m grid), and only the connected
    group with the largest volume (a wedge counted by its column's volume) is kept, ties to the
    group holding the earliest member (boxes before wedges). A wedge touching the main group is
    kept with it. Before that, a covered wedge is cut: a wedge is covered when a box of cut_boxes
    overlaps its footprint (more than 1e-6 on both horizontal axes) and, upward, the box's bottom
    is below z_hi + TIGHTEN_STEP_M and its top above z_lo, or, downward, the box's top is above
    z_lo - TIGHTEN_STEP_M and its bottom below z_hi. A covered wedge is replaced, in place, by its
    parts outside the first covering box's footprint (low and high bands across the slope at full
    length, then the low and high parts along the slope in the middle band), each kept only when
    it passes W8's size minima, its lattice test and the air-side rule; cut_boxes then runs again,
    until no wedge is covered (every replacement is strictly smaller, so it ends); when no wedge
    is left the boxes are interior_shape's. So no returned box overlaps a wedge column, and no
    wedge leaves an empty slot between its slope and a box resting on its column. No
    shell-solid tightening-lattice point inside a returned wedge's column lies on its air side
    beyond WEDGE_SLOPE_SKIP_M. `dropped` counts the boxes and wedges of every other group. Boxes
    keep cut_boxes' order and wedges slope_wedges' order (a cut wedge's parts take its place)."""
    sh = interior_shell(bsp)
    wedges = slope_wedges(sh)
    if not wedges:
        boxes, dropped = interior_shape(bsp)
        return boxes, [], dropped
    merged = merged_boxes(sh)
    while True:
        boxes = cut_boxes(sh, merged, wedges)
        remaining = []
        changed = False
        for w in wedges:
            cover = _first_cover(w, boxes)
            if cover is None:
                remaining.append(w)
                continue
            changed = True
            remaining.extend(_uncovered_parts(sh, w, cover))
        if not changed:
            break
        wedges = remaining
        if not wedges:
            boxes, dropped = interior_shape(bsp)
            return boxes, [], dropped
    members = list(boxes) + [wedge_column(w) for w in wedges]
    kept, dropped = main_group(members, WEDGE_CONTACT_EPS_M)
    kept_ids = {id(member) for member in kept}
    return ([box for box in boxes if id(box) in kept_ids],
            [w for w, column in zip(wedges, members[len(boxes):]) if id(column) in kept_ids],
            dropped)
