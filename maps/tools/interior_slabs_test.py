#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/interior_slabs.py, from its docstrings, on synthetic BSPs written through
interior_bytes_testlib."""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import interior_slabs as s
import interior_solid
from interior_bytes_testlib import dif_bytes

EMPTY, SOLID = -1, -2
TOL2 = 2.0 * s.SLAB_DEPTH_TOL_M


def _unit(n):
    length = math.sqrt(sum(c * c for c in n))
    return tuple(c / length for c in n)


def plane_through(normal, point):
    """(nx, ny, nz, d) with the unit normal pointing out of the solid, through `point`."""
    n = _unit(normal)
    return n + (-sum(a * b for a, b in zip(n, point)),)


def box_planes(low, high):
    planes = []
    for axis in range(3):
        for sign, value in ((-1.0, low), (1.0, high)):
            normal = [0.0, 0.0, 0.0]
            normal[axis] = sign
            planes.append(plane_through(normal, value))
    return planes


def chain(convexes, inside, outside, start=0):
    """Nodes for a union of convexes (outward planes): in front of any plane of one convex goes on
    to the next, behind all of one convex's planes is `inside`; past the last convex, `outside`.
    Node indices start at `start`."""
    nodes, starts = [], []
    for planes in convexes:
        starts.append(start + len(nodes))
        nodes.extend(list(p) for p in planes)
    for c, planes in enumerate(convexes):
        nxt = starts[c + 1] if c + 1 < len(convexes) else outside
        for i in range(len(planes)):
            back = starts[c] + i + 1 if i + 1 < len(planes) else inside
            nodes[starts[c] - start + i] += [nxt, back]
    return nodes


def make_bsp(low, high, nodes):
    return interior_solid.dif_bsp(dif_bytes(low, high, [tuple(n) for n in nodes]))


def union_bsp(low, high, convexes):
    return make_bsp(low, high, chain(convexes, SOLID, EMPTY))


def carved_bsp(outer, holes):
    """The solid box `outer` with the empty axis-aligned boxes `holes` cut out of it."""
    hole_planes = [box_planes(*h) for h in holes]
    n_holes = sum(len(p) for p in hole_planes)
    nodes = chain(hole_planes, EMPTY, n_holes)
    nodes += chain([box_planes(*outer)], SOLID, EMPTY, start=n_holes)
    return make_bsp(outer[0], outer[1], nodes)


def convex_bsp(planes, low, high):
    return union_bsp(low, high, [planes])


def shell_pool(sh, keep=lambda c: True):
    """Every shell-solid cell index whose centre passes `keep`."""
    g = sh.shell
    return frozenset(i for i, v in enumerate(g.cells) if v and keep(cell_centre(g, i)))


def cell_centre(grid, index):
    nx, ny = grid.dims[0], grid.dims[1]
    i, j, k = index % nx, (index // nx) % ny, index // (nx * ny)
    return tuple(grid.origin_m[a] + (c + 0.5) * grid.cell_m for a, c in enumerate((i, j, k)))


def cell_of(grid, p):
    i, j, k = (math.floor((p[a] - grid.origin_m[a]) / grid.cell_m) for a in range(3))
    return (k * grid.dims[1] + j) * grid.dims[0] + i


def rot(slab):
    """Rz(yaw)·Ry(pitch)·Rx(roll) as rows."""
    y, p, r = (math.radians(a) for a in (slab.yaw_deg, slab.pitch_deg, slab.roll_deg))
    cy, sy, cp, sp, cr, sr = math.cos(y), math.sin(y), math.cos(p), math.sin(p), math.cos(r), math.sin(r)
    return ((cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr),
            (sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr),
            (-sp, cp * sr, cp * cr))


def axis(slab, k):
    m = rot(slab)
    return (m[0][k], m[1][k], m[2][k])


def corners(slab):
    """The slab's eight corners in the local frame (bottom face first)."""
    hx, hy, hz = slab.half
    nx_, px, ny_, py = slab.top_inset if slab.kind == "tapered" else (0.0, 0.0, 0.0, 0.0)
    local = [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, hy, -hz), (-hx, hy, -hz),
             (-hx + nx_, -hy + ny_, hz), (hx - px, -hy + ny_, hz), (hx - px, hy - py, hz),
             (-hx + nx_, hy - py, hz)]
    m = rot(slab)
    return [tuple(slab.centre[r] + sum(m[r][c] * q[c] for c in range(3)) for r in range(3))
            for q in local]


def bounds(slab):
    cs = corners(slab)
    return (tuple(min(c[a] for c in cs) for a in range(3)), tuple(max(c[a] for c in cs) for a in range(3)))


def angle_deg(a, b):
    dot = sum(x * y for x, y in zip(_unit(a), _unit(b)))
    return math.degrees(math.acos(max(-1.0, min(1.0, dot))))


def held(slabs, p):
    return any(s.slab_holds(x, p) for x in slabs)


def slabs_of(b, keep=lambda c: True, keep_open=frozenset()):
    sh = interior_solid.interior_shell(b)
    return s.pool_slabs(sh, shell_pool(sh, keep), keep_open)


def box_bsp(low, high):
    return union_bsp(low, high, [box_planes(low, high)])


def yawed_wall_bsp(yaw_deg, half):
    c, sn = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 0.0, 1.0), (0.0, 0.0, 2.0 * half[2]))]
    for (ux, uy), h in (((c, sn), half[0]), ((-sn, c), half[1])):
        for sign in (-1.0, 1.0):
            planes.append(plane_through((sign * ux, sign * uy, 0.0), (sign * ux * h, sign * uy * h, 0.0)))
    ex = abs(c) * half[0] + abs(sn) * half[1]
    ey = abs(sn) * half[0] + abs(c) * half[1]
    return convex_bsp(planes, (-ex, -ey, 0.0), (ex, ey, 2.0 * half[2]))


# A gable: the triangle base x in [-3, 3] at z = 0, apex z = 3 at x = 0, extruded y in [0, 5].
GABLE_W, GABLE_H, GABLE_L = 3.0, 3.0, 5.0


def gable_bsp():
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, -1.0, 0.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 1.0, 0.0), (0.0, GABLE_L, 0.0)),
              plane_through((GABLE_H, 0.0, GABLE_W), (GABLE_W, 0.0, 0.0)),
              plane_through((-GABLE_H, 0.0, GABLE_W), (-GABLE_W, 0.0, 0.0))]
    return convex_bsp(planes, (-GABLE_W, 0.0, 0.0), (GABLE_W, GABLE_L, GABLE_H))


INCLINE_DEG = 20.0
INCLINE_CENTRE = (0.0, 3.0, 3.0)


def incline_normal():
    a = math.radians(INCLINE_DEG)
    return (math.sin(a), 0.0, math.cos(a))


def inclined_slab_bsp():
    """A slab 0.5 m thick, 6 m along its slope and 6 m wide, its normal 20 degrees off vertical."""
    a = math.radians(INCLINE_DEG)
    n = incline_normal()
    e = (math.cos(a), 0.0, -math.sin(a))
    c = INCLINE_CENTRE
    planes = [plane_through(n, tuple(c[k] + 0.25 * n[k] for k in range(3))),
              plane_through(tuple(-v for v in n), tuple(c[k] - 0.25 * n[k] for k in range(3))),
              plane_through(e, tuple(c[k] + 3.0 * e[k] for k in range(3))),
              plane_through(tuple(-v for v in e), tuple(c[k] - 3.0 * e[k] for k in range(3))),
              plane_through((0.0, -1.0, 0.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 1.0, 0.0), (0.0, 6.0, 0.0))]
    pts = [tuple(c[k] + su * 3.0 * e[k] + sn * 0.25 * n[k] for k in range(3))
           for su in (-1, 1) for sn in (-1, 1)]
    low = (min(p[0] for p in pts), 0.0, min(p[2] for p in pts))
    high = (max(p[0] for p in pts), 6.0, max(p[2] for p in pts))
    return convex_bsp(planes, low, high)


# A gable prism: a rectangle x in [-2.5, 2.5], z in [0, 3] under a triangle up to an apex at
# z = 5.5, extruded y in [0, 5]; its pentagon faces lie in y = 0 and y = 5.
PENT_W, PENT_WALL, PENT_APEX, PENT_L = 2.5, 3.0, 5.5, 5.0


def pentagon_prism_bsp():
    rise = PENT_APEX - PENT_WALL
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, -1.0, 0.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 1.0, 0.0), (0.0, PENT_L, 0.0)),
              plane_through((-1.0, 0.0, 0.0), (-PENT_W, 0.0, 0.0)),
              plane_through((1.0, 0.0, 0.0), (PENT_W, 0.0, 0.0)),
              plane_through((rise, 0.0, PENT_W), (PENT_W, 0.0, PENT_WALL)),
              plane_through((-rise, 0.0, PENT_W), (-PENT_W, 0.0, PENT_WALL))]
    return convex_bsp(planes, (-PENT_W, 0.0, 0.0), (PENT_W, PENT_L, PENT_APEX))


def pentagon_roof_z(x):
    return PENT_APEX - abs(x) * (PENT_APEX - PENT_WALL) / PENT_W


# A wall 0.5 m thick (y in [0, 0.5]) whose face is the convex pentagon (x, z) (0, 0), (5, 0),
# (5, 3), (2, 5), (0, 4): not a rectangle, no frame-parallel pair as a trapezoid; vertex levels
# z = 0, 3, 4, 5.
WALL_PENT = ((0.0, 0.0), (5.0, 0.0), (5.0, 3.0), (2.0, 5.0), (0.0, 4.0))
WALL_PENT_LEVELS = 4


def wall_pentagon_bsp():
    planes = [plane_through((0.0, -1.0, 0.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 1.0, 0.0), (0.0, 0.5, 0.0))]
    for (ax, az), (bx, bz) in zip(WALL_PENT, WALL_PENT[1:] + WALL_PENT[:1]):
        # counter-clockwise in (x, z): the outward normal is (dz, -dx)
        planes.append(plane_through((bz - az, 0.0, -(bx - ax)), (ax, 0.0, az)))
    return convex_bsp(planes, (0.0, 0.0, 0.0), (5.0, 0.5, 5.0))


def y_normal_slabs(slabs, y_face, depth_max):
    """The slabs whose local frame contains the world y axis, lying behind the face y = y_face
    (towards +y) within depth_max of it."""
    tol = 1e-6
    out = []
    for x in slabs:
        if not any(abs(abs(axis(x, k)[1]) - 1.0) < 1e-6 for k in range(3)):
            continue
        lo, hi = bounds(x)
        if abs(lo[1] - y_face) <= TOL2 and hi[1] <= y_face + depth_max + tol:
            out.append(x)
    return out


class SlabHoldsTest(unittest.TestCase):

    BOX = s.Slab("box", (1.0, 2.0, 3.0), (1.0, 2.0, 0.5), 0.0, 0.0, 0.0)

    def test_box_face_is_inside_within_eps_and_outside_beyond(self):
        cx, cy, cz = self.BOX.centre
        for k, h in enumerate(self.BOX.half):
            for sign in (-1.0, 1.0):
                def at(offset):
                    p = [cx, cy, cz]
                    p[k] += sign * (h + offset)
                    return tuple(p)
                self.assertTrue(s.slab_holds(self.BOX, at(0.0)))
                self.assertTrue(s.slab_holds(self.BOX, at(-1e-6)))
                self.assertTrue(s.slab_holds(self.BOX, at(0.5e-6)))
                self.assertFalse(s.slab_holds(self.BOX, at(2e-6)))
                self.assertFalse(s.slab_holds(self.BOX, at(1.0)))

    def test_eps_widens_the_faces(self):
        p = (self.BOX.centre[0] + self.BOX.half[0] + 0.01, self.BOX.centre[1], self.BOX.centre[2])
        self.assertFalse(s.slab_holds(self.BOX, p))
        self.assertTrue(s.slab_holds(self.BOX, p, eps=0.02))

    def test_box_axes_follow_the_yaw(self):
        # Yaw 90: local x along world +y, local y along world -x.
        slab = s.Slab("box", (0.0, 0.0, 0.0), (1.0, 2.0, 0.5), 90.0, 0.0, 0.0)
        self.assertTrue(s.slab_holds(slab, (1.9, 0.0, 0.0)))
        self.assertFalse(s.slab_holds(slab, (0.0, 1.5, 0.0)))
        self.assertTrue(s.slab_holds(slab, (0.0, 0.9, 0.0)))

    def test_tapered_side_narrows_linearly_with_height(self):
        # Bottom +-2 along x at z = -1, top +-1 at z = +1: +-1.5 at mid-height.
        slab = s.Slab("tapered", (0.0, 0.0, 0.0), (2.0, 1.0, 1.0), 0.0, 0.0, 0.0, (1.0, 1.0, 0.0, 0.0))
        for sign in (-1.0, 1.0):
            self.assertTrue(s.slab_holds(slab, (sign * (1.5 - 1e-3), 0.0, 0.0)))
            self.assertFalse(s.slab_holds(slab, (sign * (1.5 + 1e-3), 0.0, 0.0)))
        # The untapered y sides keep the bottom extent.
        self.assertTrue(s.slab_holds(slab, (0.0, 1.0 - 1e-3, 0.9)))
        self.assertFalse(s.slab_holds(slab, (0.0, 0.0, 1.0 + 1e-3)))


class PoolSlabsShapesTest(unittest.TestCase):

    def test_box_gives_one_box_slab_equal_to_it(self):
        low, high = (0.0, 0.0, 0.0), (2.0, 1.5, 2.5)
        slabs = slabs_of(box_bsp(low, high))
        self.assertEqual(len(slabs), 1, slabs)
        self.assertEqual(slabs[0].kind, "box")
        lo, hi = bounds(slabs[0])
        for a in range(3):
            self.assertAlmostEqual(lo[a], low[a], delta=TOL2)
            self.assertAlmostEqual(hi[a], high[a], delta=TOL2)

    def test_thin_wall_gives_one_untilted_box_of_its_thickness(self):
        slabs = slabs_of(box_bsp((0.0, 0.0, 0.0), (0.5, 5.0, 4.0)))
        self.assertEqual(len(slabs), 1, slabs)
        w = slabs[0]
        self.assertEqual(w.kind, "box")
        self.assertEqual((w.pitch_deg, w.roll_deg), (0.0, 0.0))
        self.assertAlmostEqual(2.0 * min(w.half), 0.5, delta=TOL2)

    def test_yawed_wall_gives_one_box_along_its_yaw(self):
        slabs = slabs_of(yawed_wall_bsp(30.0, (2.5, 0.25, 2.0)))
        self.assertEqual(len(slabs), 1, slabs)
        w = slabs[0]
        self.assertEqual(w.kind, "box")
        horizontal = [(w.half[k], axis(w, k)) for k in range(3) if abs(axis(w, k)[2]) < 1e-6]
        _, long_axis = max(horizontal)
        azimuth = math.degrees(math.atan2(long_axis[1], long_axis[0])) % 180.0
        self.assertAlmostEqual(azimuth, 30.0, delta=1e-3)

    def test_gable_gives_a_tapered_slab_matching_its_triangle(self):
        slabs = slabs_of(gable_bsp())
        tol = s.SLAB_TAPER_MIN_M

        def matches(slab):
            cs = corners(slab)
            xs, zs = [c[0] for c in cs], [c[2] for c in cs]
            inside = all(c[2] >= -tol and c[2] <= GABLE_H - abs(c[0]) * GABLE_H / GABLE_W + 2.0 * tol
                         for c in cs)
            return (inside and abs(min(xs) + GABLE_W) <= tol and abs(max(xs) - GABLE_W) <= tol
                    and abs(min(zs)) <= tol and abs(max(zs) - GABLE_H) <= tol)

        tapered = [x for x in slabs if x.kind == "tapered"]
        self.assertTrue(any(matches(x) for x in tapered), tapered)

    def test_inclined_slab_gives_a_box_whose_local_z_is_its_normal(self):
        slabs = slabs_of(inclined_slab_bsp())
        boxes = [x for x in slabs if x.kind == "box"]
        self.assertTrue(any(angle_deg(axis(x, 2), incline_normal()) <= 1.0 for x in boxes), slabs)


    def test_gable_pentagon_gives_one_box_and_one_tapered_slab_covering_it(self):
        slabs = slabs_of(pentagon_prism_bsp())
        face = y_normal_slabs(slabs, 0.0, s.SLAB_DEPTH_CAP_M)
        self.assertEqual(sorted(x.kind for x in face), ["box", "tapered"], slabs)
        tol = s.SLAB_TAPER_MIN_M
        steps = 20
        for i in range(steps + 1):
            px = -PENT_W + tol + (2.0 * (PENT_W - tol)) * i / steps
            for j in range(steps + 1):
                pz = tol + (pentagon_roof_z(px) - 2.0 * tol) * j / steps
                self.assertTrue(held(face, (px, 0.01, pz)), (px, pz, face))
        for x in face:
            for c in corners(x):
                self.assertGreaterEqual(c[1], -TOL2)
                self.assertLessEqual(c[2], pentagon_roof_z(c[0]) + tol)
                self.assertLessEqual(abs(c[0]), PENT_W + tol)

    def test_wall_pentagon_gives_at_most_one_untilted_slab_per_level_gap(self):
        slabs = slabs_of(wall_pentagon_bsp())
        face = y_normal_slabs(slabs, 0.0, 0.5)
        self.assertTrue(face, slabs)
        self.assertLessEqual(len(face), WALL_PENT_LEVELS - 1, face)
        for x in face:
            self.assertEqual(x.pitch_deg, 0.0, x)


class PoolSlabsTest(unittest.TestCase):

    def test_empty_pool_gives_nothing(self):
        sh = interior_solid.interior_shell(box_bsp((0.0, 0.0, 0.0), (4.0, 4.0, 3.0)))
        self.assertEqual(s.pool_slabs(sh, frozenset()), [])

    def test_box_outside_the_pool_gives_nothing(self):
        # Only cells beyond x = 100 are pooled: none of the box's.
        self.assertEqual(slabs_of(box_bsp((0.0, 0.0, 0.0), (4.0, 4.0, 3.0)), keep=lambda c: c[0] > 100.0),
                         [])

    def test_only_the_pooled_box_gets_slabs(self):
        a, b = ((0.0, 0.0, 0.0), (3.0, 3.0, 3.0)), ((8.0, 0.0, 0.0), (11.0, 3.0, 3.0))
        bsp = union_bsp(a[0], b[1], [box_planes(*a), box_planes(*b)])
        slabs = slabs_of(bsp, keep=lambda c: c[0] > 5.5)
        self.assertTrue(slabs)
        cap = s.SLAB_DEPTH_CAP_M
        for x in slabs:
            for k in range(3):
                self.assertTrue(b[0][k] - cap <= x.centre[k] <= b[1][k] + cap, x)
            self.assertGreater(x.centre[0], a[1][0], x)

    def test_closed_cavity_gets_no_inner_slab_and_every_outer_face_is_covered(self):
        outer, room = ((0.0, 0.0, 0.0), (5.0, 5.0, 5.0)), ((0.5, 0.5, 0.5), (4.5, 4.5, 4.5))
        slabs = slabs_of(carved_bsp(outer, [room]))
        for x in slabs:
            self.assertFalse(all(room[0][k] < x.centre[k] < room[1][k] for k in range(3)), x)
        lo, hi = outer
        for k in range(3):
            for face, inward in ((lo[k], 0.02), (hi[k], -0.02)):
                for u in (1.25, 2.5, 3.75):
                    for v in (1.25, 2.5, 3.75):
                        p = [0.0, 0.0, 0.0]
                        p[k] = face + inward
                        p[(k + 1) % 3], p[(k + 2) % 3] = u, v
                        self.assertTrue(held(slabs, tuple(p)), (k, face, p))

    def test_floor_top_off_the_lattice_gets_a_slab_at_its_top(self):
        top = 1.74
        slabs = slabs_of(box_bsp((0.0, 0.0, 0.0), (6.0, 6.0, top)))
        tops = [bounds(x)[1][2] for x in slabs if (x.pitch_deg, x.roll_deg) == (0.0, 0.0)]
        self.assertTrue(any(abs(t - top) <= TOL2 for t in tops), slabs)

    def test_room_behind_a_door_narrower_than_the_opening_is_covered(self):
        # Walls and floor 1 m thick; the door is 2 m wide and 2.5 m high through the -x wall.
        self.assertLess(2.0, interior_solid.SHELL_OPENING_M)
        outer, room = ((0.0, 0.0, 0.0), (10.0, 10.0, 6.0)), ((1.0, 1.0, 1.0), (9.0, 9.0, 5.0))
        door = ((0.0, 4.0, 1.0), (1.0, 6.0, 3.5))
        slabs = slabs_of(carved_bsp(outer, [room, door]))
        behind = 0.02
        samples = [(x, y, 1.0 - behind) for x in (2.0, 5.0, 8.0) for y in (2.0, 5.0, 8.0)]
        for z in (2.0, 4.0):
            for t in (2.0, 8.0):
                samples += [(9.0 + behind, t, z), (t, 1.0 - behind, z), (t, 9.0 + behind, z),
                            (1.0 - behind, t, z)]
        for p in samples:
            self.assertTrue(held(slabs, p), p)

    def test_keep_open_cells_are_never_held(self):
        b = box_bsp((0.0, 0.0, 0.0), (6.0, 6.0, 4.0))
        sh = interior_solid.interior_shell(b)
        g = sh.shell
        keep_open = frozenset(cell_of(g, (6.5 + i, 2.5 + j, 0.5 + k))
                              for i in (0, 1) for j in (0, 1) for k in (0, 1))
        for c in keep_open:
            self.assertEqual(g.cells[c], 0)
        slabs = s.pool_slabs(sh, shell_pool(sh), keep_open)
        self.assertTrue(slabs)
        for c in keep_open:
            self.assertFalse(held(slabs, cell_centre(g, c)), cell_centre(g, c))

    def test_equal_input_gives_equal_output(self):
        b = gable_bsp()
        self.assertEqual(repr(slabs_of(b)), repr(slabs_of(b)))


if __name__ == "__main__":
    unittest.main()
