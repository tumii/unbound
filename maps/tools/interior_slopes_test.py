#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/interior_slopes.py, from its docstrings, on synthetic InteriorBsp solids:
boxes topped by one plane."""
import itertools
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import interior_slopes as sl
import interior_solid as s
from interior_bytes_testlib import box_bsp_nodes

TOL = 1e-6


def union_bsp(low, high, parts):
    """An InteriorBsp of a union of convex parts, each a list of outward planes (nx, ny, nz, d):
    a part's planes chain by their back child to a solid leaf, every front falls through to the
    next part (empty after the last)."""
    nodes = []
    start = 0
    for index, planes in enumerate(parts):
        nxt = start + len(planes) if index + 1 < len(parts) else s.EMPTY_LEAF
        for i, plane in enumerate(planes):
            back = start + i + 1 if i + 1 < len(planes) else s.SOLID_LEAF
            nodes.append(tuple(plane) + (nxt, back))
        start += len(planes)
    return s.InteriorBsp(tuple(low), tuple(high), tuple(nodes), s.DIF_FRONT_EPS)


def box_planes(low, high, skip=()):
    return [n[:4] for i, n in enumerate(box_bsp_nodes(low, high)) if i not in skip]


def slope_plane(slope_deg, heading_deg, point, down=False):
    """The plane through `point` rising at slope_deg toward the horizontal heading, normal up
    (or down when `down`)."""
    t, h = math.radians(slope_deg), math.radians(heading_deg)
    n = (-math.sin(t) * math.cos(h), -math.sin(t) * math.sin(h), math.cos(t))
    if down:
        n = tuple(-v for v in n)
    return n + (-sum(a * b for a, b in zip(n, point)),)


def ramp_bsp(length=8.0, width=4.0, slope_deg=30.0, heading_deg=0.0, z_low=1.0, origin=(0.0, 0.0)):
    """A block [origin, origin + (length, width)] x [0, top] whose top is a ramp rising at
    slope_deg toward heading_deg, z_low at the low edge's middle; heading 0 rises along +x over
    the length, heading -90 rises along -y over the width."""
    x0, y0 = origin
    cx, cy = x0 + length / 2.0, y0 + width / 2.0
    run = length if abs(math.cos(math.radians(heading_deg))) > 0.5 else width
    h = math.radians(heading_deg)
    low_point = (cx - math.cos(h) * run / 2.0, cy - math.sin(h) * run / 2.0, z_low)
    top = math.ceil(z_low + run * math.tan(math.radians(slope_deg)) + 3.0)
    low, high = (x0, y0, 0.0), (x0 + length, y0 + width, top)
    return low, high, box_planes(low, high) + [slope_plane(slope_deg, heading_deg, low_point)]


def ramp(**kw):
    low, high, planes = ramp_bsp(**kw)
    return union_bsp(low, high, [planes])


def wedges_of(bsp):
    return sl.slope_wedges(s.interior_shell(bsp))


def surface_z(planes_plane, axis, a):
    nx, ny, nz, d = planes_plane
    return -(d + (nx, ny)[axis] * a) / nz


def overlap_interior(a, b):
    return all(min(a[1][k], b[1][k]) - max(a[0][k], b[0][k]) > TOL for k in range(3))


def underside_bsp(length=8.0, width=4.0, slope_deg=30.0, z_low=1.0, top=10.0):
    """A block [0, length] x [0, width] x [0, top] whose bottom is a slope rising along +x at
    slope_deg from z_low at x = 0, open air below; returns (bsp, underside plane)."""
    low, high = (0.0, 0.0, 0.0), (length, width, top)
    under = slope_plane(slope_deg, 0.0, (0.0, width / 2.0, z_low), down=True)
    return union_bsp(low, high, [box_planes(low, high) + [under]]), under


def ramp_with_cube():
    """The default ramp with a 1 m cube standing on its slope at the high end, sunk 0.5 m into
    it and rising well above the slope; returns (bsp, cube bounds)."""
    low, high, planes = ramp_bsp()
    z = surface_z(planes[-1], 0, 7.0)
    cube = ((7.0, 1.5, z - 0.5), (8.0, 2.5, z + 1.0))
    top = (high[0], high[1], max(high[2], cube[1][2]))
    return union_bsp(low, top, [planes, box_planes(*cube)]), cube


def wedge_plane_z(w, a):
    """The sloped face's height at coordinate a along the wedge's axis."""
    a_low, a_high = (w.a0, w.a1) if w.rises_positive else (w.a1, w.a0)
    return w.z_lo + (w.z_hi - w.z_lo) * (a - a_low) / (a_high - a_low)


def strictly_inside(p, box):
    return all(box[0][k] + TOL < p[k] < box[1][k] - TOL for k in range(3))


def air_side_solid_points(sh, wedges):
    """The shell-solid tightening-lattice points (sh.raw.origin_m + (n + 0.5) * TIGHTEN_STEP_M)
    inside a wedge's column on its air side beyond WEDGE_SLOPE_SKIP_M."""
    bad = []
    for w in wedges:
        column = sl.wedge_column(w)
        for p in lattice_points(sh, column):
            if not strictly_inside(p, column):
                continue
            gap = p[2] - wedge_plane_z(w, p[w.axis])
            air = gap < -sl.WEDGE_SLOPE_SKIP_M if w.down else gap > sl.WEDGE_SLOPE_SKIP_M
            if air and s.shell_solid(sh, p):
                bad.append((w, p))
    return bad


def footprints_overlap(a, b):
    return all(min(a[1][k], b[1][k]) - max(a[0][k], b[0][k]) > TOL for k in range(2))


def in_any(p, boxes):
    return any(all(b[0][k] - TOL <= p[k] <= b[1][k] + TOL for k in range(3)) for b in boxes)


def half_lid_ramp():
    """The default ramp with a 1 m box over its y < 2 half, its bottom at the slope's high edge;
    returns (bsp, ramp planes, box)."""
    low, high, planes = ramp_bsp()
    z_hi = surface_z(planes[-1], 0, high[0])
    lid = ((0.0, 0.0, z_hi), (high[0], 2.0, z_hi + 1.0))
    top = (high[0], high[1], max(high[2], lid[1][2]))
    return union_bsp(low, top, [planes, box_planes(*lid)]), planes, lid


def ramp_and_underside():
    """The default ramp beside (y in [4, 8]) a block with a 30 degree underside over open air."""
    low, high, planes = ramp_bsp()
    b_low, b_high = (0.0, 4.0, 0.0), (8.0, 8.0, 10.0)
    under = slope_plane(30.0, 0.0, (0.0, 6.0, 1.0), down=True)
    top = (8.0, 8.0, max(high[2], b_high[2]))
    return union_bsp(low, top, [planes, box_planes(b_low, b_high) + [under]])


class LeafFacesTest(unittest.TestCase):

    def test_box_gives_six_axis_faces_with_its_surface_area(self):
        low, high = (-1.0, 0.5, 0.0), (2.0, 2.5, 4.0)
        faces = sl.leaf_faces(union_bsp(low, high, [box_planes(low, high)]))
        self.assertEqual(len(faces), 6)
        normals = sorted(tuple(round(v, 9) for v in f.normal) for f in faces)
        self.assertEqual(normals, sorted(
            tuple(float(sign) if k == axis else 0.0 for k in range(3))
            for axis in range(3) for sign in (-1, 1)))
        e = [high[k] - low[k] for k in range(3)]
        area = sum(sum(w for _, w in sl.face_samples(f)) for f in faces)
        self.assertAlmostEqual(area, 2 * (e[0] * e[1] + e[1] * e[2] + e[0] * e[2]), places=9)

    def test_sloped_cut_gives_a_face_on_the_plane_and_outward_normals(self):
        low, high, planes = ramp_bsp()
        bsp = union_bsp(low, high, [planes])
        faces = sl.leaf_faces(bsp)
        slope = planes[-1]
        self.assertTrue(any(all(abs(f.normal[k] - slope[k]) < 1e-9 for k in range(3))
                            for f in faces))
        for f in faces:
            self.assertAlmostEqual(math.sqrt(sum(v * v for v in f.normal)), 1.0, places=9)
            for p in f.points:
                self.assertAlmostEqual(sum(f.normal[k] * p[k] for k in range(3)) + f.d, 0.0,
                                       places=9)
            centre = [sum(p[k] for p in f.points) / len(f.points) for k in range(3)]
            inner = [centre[k] - 0.01 * f.normal[k] for k in range(3)]
            outer = [centre[k] + 0.01 * f.normal[k] for k in range(3)]
            self.assertTrue(s.point_solid(bsp, inner), f)
            self.assertFalse(s.point_solid(bsp, outer), f)


class FaceSamplesTest(unittest.TestCase):

    def _triangle(self, size):
        pts = ((0.0, 0.0, 0.0), (size, 0.0, 0.0), (0.0, size, 0.0))
        return sl.LeafFace(pts, (0.0, 0.0, 1.0), 0.0)

    def test_weights_sum_to_the_area(self):
        for size in (0.5, 3.7, 30.0):
            samples = sl.face_samples(self._triangle(size))
            self.assertAlmostEqual(sum(w for _, w in samples), size * size / 2.0, places=9)

    def test_small_triangle_gives_one_sample(self):
        self.assertEqual(len(sl.face_samples(self._triangle(0.5))), 1)

    def test_large_triangle_is_capped(self):
        samples = sl.face_samples(self._triangle(30.0))
        self.assertLessEqual(len(samples), sl.FACE_SAMPLE_CAP ** 2)
        self.assertGreater(len(samples), 1)

    def test_samples_lie_on_the_face(self):
        quad = sl.LeafFace(((0.0, 0.0, 2.0), (4.0, 0.0, 2.0), (4.0, 3.0, 2.0), (0.0, 3.0, 2.0)),
                           (0.0, 0.0, 1.0), -2.0)
        samples = sl.face_samples(quad)
        self.assertAlmostEqual(sum(w for _, w in samples), 12.0, places=9)
        for p, _ in samples:
            self.assertTrue(0.0 <= p[0] <= 4.0 and 0.0 <= p[1] <= 3.0 and p[2] == 2.0, p)


class WalkableWedgesTest(unittest.TestCase):

    def test_thirty_degree_ramp_along_plus_x(self):
        low, high, planes = ramp_bsp()
        wedges = wedges_of(union_bsp(low, high, [planes]))
        self.assertEqual(len(wedges), 1, wedges)
        w, = wedges
        self.assertEqual(w.axis, 0)
        self.assertTrue(w.rises_positive)
        for got, want in ((w.a0, low[0]), (w.a1, high[0]), (w.b0, low[1]), (w.b1, high[1])):
            self.assertAlmostEqual(got, want, delta=TOL)
        self.assertAlmostEqual(w.z_lo, surface_z(planes[-1], 0, w.a0), delta=TOL)
        self.assertAlmostEqual(w.z_hi, surface_z(planes[-1], 0, w.a1), delta=TOL)

    def test_ramp_rising_along_minus_y(self):
        low, high, planes = ramp_bsp(length=4.0, width=8.0, heading_deg=-90.0)
        wedges = wedges_of(union_bsp(low, high, [planes]))
        self.assertEqual(len(wedges), 1, wedges)
        w, = wedges
        self.assertEqual(w.axis, 1)
        self.assertFalse(w.rises_positive)
        self.assertAlmostEqual(w.z_hi, surface_z(planes[-1], 1, w.a0), delta=TOL)
        self.assertAlmostEqual(w.z_lo, surface_z(planes[-1], 1, w.a1), delta=TOL)

    def test_thirty_degree_ramp_faces_up(self):
        w, = wedges_of(ramp())
        self.assertFalse(w.down)

    def test_fifty_degree_ramp_gives_a_wedge(self):
        wedges = wedges_of(ramp(length=6.0, slope_deg=50.0))
        self.assertTrue(wedges)
        self.assertTrue(all(not w.down for w in wedges))

    def test_ramp_just_under_the_steepness_bound_gives_a_wedge(self):
        # Plan footprint 1 m x 4 m, at least the minimum area.
        self.assertGreaterEqual(1.0 * 4.0, sl.WEDGE_MIN_AREA_M2)
        wedges = wedges_of(ramp(length=1.0, width=4.0, slope_deg=sl.WEDGE_MAX_SLOPE_DEG - 1.0))
        self.assertTrue(wedges)

    def test_face_beyond_the_steepness_bound_gives_none(self):
        steep = (sl.WEDGE_MAX_SLOPE_DEG + 90.0) / 2.0
        self.assertEqual(wedges_of(ramp(length=1.0, width=4.0, slope_deg=steep)), [])

    def test_axis_tolerance(self):
        tol = sl.WEDGE_AXIS_TOL_DEG
        self.assertEqual(wedges_of(ramp(heading_deg=2.0 * tol)), [])
        self.assertEqual(len(wedges_of(ramp(heading_deg=0.5 * tol))), 1)

    def test_sloped_underside_gives_one_downward_wedge(self):
        bsp, under = underside_bsp()
        wedges = wedges_of(bsp)
        self.assertEqual(len(wedges), 1, wedges)
        w, = wedges
        self.assertTrue(w.down)

    def test_downward_wedge_follows_the_underside(self):
        bsp, under = underside_bsp()
        w, = wedges_of(bsp)
        self.assertEqual(w.axis, 0)
        # The underside rises toward +x.
        self.assertTrue(w.rises_positive)
        self.assertAlmostEqual(w.z_lo, surface_z(under, 0, w.a0), delta=TOL)
        self.assertAlmostEqual(w.z_hi, surface_z(under, 0, w.a1), delta=TOL)
        self.assertEqual(sl.wedge_column(w), ((w.a0, w.b0, w.z_lo), (w.a1, w.b1, w.z_hi)))

    def test_underside_beyond_the_steepness_bound_gives_none(self):
        steep = (sl.WEDGE_MAX_DOWN_SLOPE_DEG + 90.0) / 2.0
        bsp, _ = underside_bsp(length=1.0, slope_deg=steep, top=40.0)
        self.assertEqual(wedges_of(bsp), [])

    def test_sealed_underside_gives_none(self):
        bsp, under = underside_bsp()
        low, high = (0.0, 0.0, 0.0), (8.0, 4.0, 10.0)
        o_low, o_high = (-1.0, -1.0, -1.0), (9.0, 5.0, 10.0)
        walls = [box_planes((-1.0, -1.0, -1.0), (0.0, 5.0, 10.0)),
                 box_planes((8.0, -1.0, -1.0), (9.0, 5.0, 10.0)),
                 box_planes((0.0, -1.0, -1.0), (8.0, 0.0, 10.0)),
                 box_planes((0.0, 4.0, -1.0), (8.0, 5.0, 10.0)),
                 box_planes((0.0, 0.0, -1.0), (8.0, 4.0, 0.0))]
        sealed = union_bsp(o_low, o_high, [box_planes(low, high) + [under]] + walls)
        self.assertEqual(wedges_of(sealed), [])

    def test_solid_on_the_slope_leaves_the_air_side_of_every_column_empty(self):
        bsp, cube = ramp_with_cube()
        sh = s.interior_shell(bsp)
        wedges = sl.slope_wedges(sh)
        self.assertTrue(wedges)
        self.assertEqual(air_side_solid_points(sh, wedges), [])

    def test_thin_ramp_slab_over_open_air_gives_none(self):
        # Vertically half the minimum rise thick: no column of a large enough rise is mostly solid
        # below the plane.
        low, high = (0.0, 0.0, 0.0), (8.0, 4.0, 10.0)
        top = slope_plane(30.0, 0.0, (0.0, 2.0, 3.0))
        bottom = slope_plane(30.0, 0.0, (0.0, 2.0, 3.0 - 0.5 * sl.WEDGE_MIN_RISE_M),
                             down=True)
        bsp = union_bsp(low, high, [box_planes(low, high) + [top, bottom]])
        self.assertEqual([w for w in wedges_of(bsp) if not w.down], [])

    def test_ramp_under_a_closed_roof_gives_none(self):
        low, high, planes = ramp_bsp()
        # Outer box over the ramp: walls and a 1 m roof; the space over the ramp is closed.
        walls = []
        o_low, o_high = (low[0] - 1.0, low[1] - 1.0, 0.0), (high[0] + 1.0, high[1] + 1.0, high[2] + 1.0)
        for a, b in (((o_low[0], o_low[1], 0.0), (low[0], o_high[1], o_high[2])),
                     ((high[0], o_low[1], 0.0), (o_high[0], o_high[1], o_high[2])),
                     ((low[0], o_low[1], 0.0), (high[0], low[1], o_high[2])),
                     ((low[0], high[1], 0.0), (high[0], o_high[1], o_high[2])),
                     ((low[0], low[1], high[2]), (high[0], high[1], o_high[2]))):
            walls.append(box_planes(a, b))
        bsp = union_bsp(o_low, o_high, [planes] + walls)
        self.assertEqual(wedges_of(bsp), [])

    def test_ramp_covered_by_solid_gives_none(self):
        # The slope face lies between two solid cells: the ramp and a block filling the space over
        # it.
        low, high, planes = ramp_bsp()
        cover = box_planes(low, high)[:5] + [(0.0, 0.0, 1.0, -(high[2] + 1.0))]
        cover_slope = list(planes[-1])
        cover_slope = tuple(-v for v in cover_slope)
        bsp = union_bsp(low, (high[0], high[1], high[2] + 1.0),
                        [planes, cover + [cover_slope]])
        self.assertEqual(wedges_of(bsp), [])

    def _slab(self, z0, ground):
        """A 0.5 m slab at 30 degrees rising along +x from z0, optionally on solid ground that
        fills everything under it."""
        low, high = (0.0, 0.0, 0.0), (8.0, 4.0, 10.0)
        top = slope_plane(30.0, 0.0, (0.0, 2.0, z0))
        bottom = slope_plane(30.0, 0.0, (0.0, 2.0, z0 - 0.5 / math.cos(math.radians(30.0))),
                             down=True)
        parts = [box_planes(low, high) + [top, bottom]]
        if ground:
            parts.append(box_planes(low, high) + [tuple(-v for v in bottom)])
        return union_bsp(low, high, parts)

    def _upward(self, bsp):
        # A slab over air also offers its underside; these tests judge the upward face.
        return [w for w in wedges_of(bsp) if not w.down]

    def test_half_metre_slab_over_solid_ground_is_accepted(self):
        self.assertTrue(self._upward(self._slab(1.0, ground=True)))

    def test_half_metre_slab_over_air_gives_wedges_on_metre_pieces_only(self):
        wedges = self._upward(self._slab(3.0, ground=False))
        self.assertTrue(wedges)
        for w in wedges:
            self.assertLessEqual(w.a1 - w.a0, 1.0 + TOL, w)

    def test_half_metre_slab_over_ground_gives_one_wedge(self):
        self.assertEqual(len(self._upward(self._slab(1.0, ground=True))), 1)

    def test_main_group_contact_eps(self):
        a = ((0.0, 0.0, 0.0), (1.0, 1.0, 1.0))
        b = ((1.0 + 1.01e-6, 0.0, 0.0), (2.0, 1.0, 1.0))
        kept, dropped = s.main_group([a, b], 1e-4)
        self.assertEqual((len(kept), dropped), (2, 0))
        kept, dropped = s.main_group([a, b])
        self.assertEqual((len(kept), dropped), (1, 1))
        self.assertLess(s.CONTACT_EPS_M, 1.01e-6)
        self.assertGreater(sl.WEDGE_CONTACT_EPS_M, 1.01e-6)

    def test_open_ramp_is_visible_and_a_sealed_one_is_not(self):
        # The open-air rule: the push above an open ramp reaches air (or a raw cell with an open
        # neighbour); over a sealed cavity it reaches only shell-filled cells.
        self.assertTrue(wedges_of(ramp()))
        low, high, planes = ramp_bsp()
        o_low, o_high = (-1.0, -1.0, 0.0), (high[0] + 1.0, high[1] + 1.0, high[2] + 1.0)
        walls = [box_planes((o_low[0], o_low[1], 0.0), (0.0, o_high[1], o_high[2])),
                 box_planes((high[0], o_low[1], 0.0), o_high),
                 box_planes((0.0, o_low[1], 0.0), (high[0], 0.0, o_high[2])),
                 box_planes((0.0, high[1], 0.0), (high[0], o_high[1], o_high[2])),
                 box_planes((0.0, 0.0, high[2]), (high[0], high[1], o_high[2]))]
        self.assertEqual(wedges_of(union_bsp(o_low, o_high, [planes] + walls)), [])

    def test_minimum_area(self):
        area = sl.WEDGE_MIN_AREA_M2
        small = 0.95 * area
        large = 1.05 * area
        # Width 1 m; the rise of either ramp is above the minimum.
        self.assertGreater(small * math.tan(math.radians(30.0)), sl.WEDGE_MIN_RISE_M)
        self.assertEqual(wedges_of(ramp(length=small, width=1.0)), [])
        self.assertEqual(len(wedges_of(ramp(length=large, width=1.0))), 1)

    def test_two_ramps_side_by_side_give_non_overlapping_columns(self):
        la, ha, pa = ramp_bsp(slope_deg=30.0)
        lb, hb, pb = ramp_bsp(slope_deg=20.0, origin=(0.0, 4.0))
        low = tuple(min(la[k], lb[k]) for k in range(3))
        high = tuple(max(ha[k], hb[k]) for k in range(3))
        wedges = wedges_of(union_bsp(low, high, [pa, pb]))
        self.assertGreaterEqual(len(wedges), 2, wedges)
        columns = [sl.wedge_column(w) for w in wedges]
        for a, b in itertools.combinations(columns, 2):
            self.assertFalse(overlap_interior(a, b), (a, b))

    def test_wedge_column_is_footprint_times_z_range(self):
        w = sl.SlopeWedge(1, True, 1.0, 2.0, 3.0, 5.0, 0.5, 1.5)
        self.assertEqual(sl.wedge_column(w), ((3.0, 1.0, 0.5), (5.0, 2.0, 1.5)))
        w = sl.SlopeWedge(0, False, 1.0, 2.0, 3.0, 5.0, 0.5, 1.5)
        self.assertEqual(sl.wedge_column(w), ((1.0, 3.0, 0.5), (2.0, 5.0, 1.5)))


def lattice_points(sh, box):
    step = s.TIGHTEN_STEP_M
    origin = sh.raw.origin_m
    axes = []
    for k in range(3):
        n0 = math.ceil((box[0][k] - origin[k]) / step - 0.5)
        n1 = math.floor((box[1][k] - origin[k]) / step - 0.5)
        axes.append([origin[k] + (n + 0.5) * step for n in range(n0, n1 + 1)])
    return itertools.product(*axes)


class CutBoxesTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        low, high, planes = ramp_bsp()
        cls.sh = s.interior_shell(union_bsp(low, high, [planes]))
        cls.merged = s.merged_boxes(cls.sh)
        cls.wedges = sl.slope_wedges(cls.sh)
        cls.boxes = sl.cut_boxes(cls.sh, cls.merged, cls.wedges)
        cls.columns = [sl.wedge_column(w) for w in cls.wedges]

    def test_no_box_overlaps_a_wedge_column(self):
        self.assertTrue(self.wedges)
        for box in self.boxes:
            for column in self.columns:
                self.assertFalse(overlap_interior(box, column), (box, column))

    def test_boxes_do_not_overlap_each_other(self):
        for a, b in itertools.combinations(self.boxes, 2):
            self.assertFalse(overlap_interior(a, b), (a, b))

    def test_every_solid_lattice_point_outside_the_columns_is_kept(self):
        def strictly(p, box):
            return all(box[0][k] + TOL < p[k] < box[1][k] - TOL for k in range(3))

        def within(p, box):
            return all(box[0][k] - TOL <= p[k] <= box[1][k] + TOL for k in range(3))
        checked = 0
        for m in self.merged:
            for p in lattice_points(self.sh, m):
                if not s.shell_solid(self.sh, p) or any(strictly(p, c) for c in self.columns):
                    continue
                checked += 1
                self.assertTrue(any(within(p, b) for b in self.boxes), p)
        self.assertGreater(checked, 0)

    def test_re_merge_leaves_no_joinable_pair(self):
        for a, b in itertools.combinations(self.boxes, 2):
            for k in range(3):
                rest = [j for j in range(3) if j != k]
                same = all(abs(a[0][j] - b[0][j]) <= TOL and abs(a[1][j] - b[1][j]) <= TOL
                           for j in rest)
                touch = abs(a[1][k] - b[0][k]) <= TOL or abs(b[1][k] - a[0][k]) <= TOL
                self.assertFalse(same and touch, (a, b))

    def test_boxes_lie_within_the_bounds(self):
        for lo, hi in self.boxes:
            for k in range(3):
                self.assertLess(lo[k], hi[k])
                self.assertGreaterEqual(lo[k], self.sh.bsp.low[k] - TOL)
                self.assertLessEqual(hi[k], self.sh.bsp.high[k] + TOL)

    def test_no_wedges_leaves_the_merge_to_tightening(self):
        # With no column, nothing is cut: every solid lattice point of the merge stays covered.
        boxes = sl.cut_boxes(self.sh, self.merged, [])
        self.assertTrue(boxes)
        for a, b in itertools.combinations(boxes, 2):
            self.assertFalse(overlap_interior(a, b), (a, b))


# The slot and void cases below are built for the 6 m shell opening the legacy shapes were
# specified against; at a smaller opening their gaps are open air and stay empty.
LEGACY_OPENING_M = 6


def legacy_shapes(bsp):
    """sl.interior_shapes(bsp) with its shell and box fallback at LEGACY_OPENING_M."""
    shell, shape = sl.interior_shell, sl.interior_shape
    sl.interior_shell = lambda b: s.interior_shell(b, LEGACY_OPENING_M)
    sl.interior_shape = lambda b: s.interior_shape(b, s.SHELL_CELL_M, LEGACY_OPENING_M)
    try:
        return sl.interior_shapes(bsp)
    finally:
        sl.interior_shell, sl.interior_shape = shell, shape


class InteriorShapesTest(unittest.TestCase):

    def test_without_slopes_equals_interior_shape(self):
        low, high = (-1.3, -0.7, 0.1), (2.6, 1.9, 3.3)
        box = union_bsp(low, high, [box_planes(low, high)])
        boxes, dropped = s.interior_shape(box)
        self.assertEqual(sl.interior_shapes(box), (boxes, [], dropped))
        self.assertEqual(s.interior_boxes(box), boxes)

    def test_box_over_half_a_ramp_keeps_a_wedge_on_the_other_half(self):
        bsp, planes, lid = half_lid_ramp()
        boxes, wedges, _ = sl.interior_shapes(bsp)
        self.assertTrue(any(not footprints_overlap(sl.wedge_column(w), lid) for w in wedges))
        # A wedge the box rests on (bottom within TIGHTEN_STEP_M of its z_hi) is covered: it
        # keeps no footprint under the box.
        for w in wedges:
            if lid[0][2] < w.z_hi + s.TIGHTEN_STEP_M:
                self.assertFalse(footprints_overlap(sl.wedge_column(w), lid), w)

    def test_box_over_half_a_ramp_leaves_no_slot_under_it(self):
        bsp, planes, lid = half_lid_ramp()
        boxes, _, _ = legacy_shapes(bsp)
        z_hi = lid[0][2]
        for x in (1.0, 3.0, 5.0, 7.0):
            for y in (0.5, 1.5):
                for frac in (0.25, 0.5, 0.75):
                    z_s = surface_z(planes[-1], 0, x)
                    p = (x, y, z_s + frac * (z_hi - z_s))
                    self.assertTrue(in_any(p, boxes), p)

    def test_box_under_part_of_an_underside_leaves_no_wedge_over_it(self):
        under_bsp, under = underside_bsp()
        z_lo = surface_z(under, 0, 0.0)
        floor = ((0.0, 0.0, z_lo - 1.0), (8.0, 2.0, z_lo))
        parts = [box_planes((0.0, 0.0, 0.0), (8.0, 4.0, 10.0)) + [under], box_planes(*floor)]
        bsp = union_bsp((0.0, 0.0, z_lo - 1.0), (8.0, 4.0, 10.0), parts)
        _, wedges, _ = legacy_shapes(bsp)
        for w in wedges:
            if w.down:
                self.assertFalse(footprints_overlap(sl.wedge_column(w), floor), w)

    def test_ramp_under_a_flush_box_gives_no_wedge_and_no_void(self):
        # A box over the whole footprint whose bottom sits at the slope's high edge.
        low, high, planes = ramp_bsp()
        z_hi = surface_z(planes[-1], 0, high[0])
        lid = (0.0, 0.0, z_hi), (high[0], high[1], z_hi + 1.0)
        bsp = union_bsp(low, lid[1], [planes, box_planes(*lid)])
        boxes, wedges, _ = legacy_shapes(bsp)
        self.assertEqual(wedges, [])
        # Over the slope, under the box: every point lies in a returned box.
        for x in (1.0, 4.0, 7.0):
            z = surface_z(planes[-1], 0, x) + 0.3
            if z >= z_hi:
                continue
            p = (x, 2.0, z)
            self.assertTrue(any(all(b[0][k] - TOL <= p[k] <= b[1][k] + TOL for k in range(3))
                                for b in boxes), p)

    def test_ramp_and_underside_shapes_keep_the_invariants(self):
        bsp = ramp_and_underside()
        boxes, wedges, _ = sl.interior_shapes(bsp)
        self.assertTrue(any(w.down for w in wedges) and any(not w.down for w in wedges), wedges)
        columns = [sl.wedge_column(w) for w in wedges]
        for box in boxes:
            for column in columns:
                self.assertFalse(overlap_interior(box, column), (box, column))
        for a, b in itertools.combinations(boxes, 2):
            self.assertFalse(overlap_interior(a, b), (a, b))
        for a, b in itertools.combinations(columns, 2):
            self.assertFalse(overlap_interior(a, b), (a, b))
        sh = s.interior_shell(bsp)
        self.assertEqual(air_side_solid_points(sh, wedges), [])
        checked = 0
        for p in lattice_points(sh, (bsp.low, bsp.high)):
            if not s.shell_solid(sh, p) or any(strictly_inside(p, c) for c in columns):
                continue
            checked += 1
            self.assertTrue(in_any(p, boxes), p)
        self.assertGreater(checked, 0)

    def test_ramp_keeps_its_wedge_and_boxes_clear_of_it(self):
        bsp = ramp()
        boxes, wedges, dropped = sl.interior_shapes(bsp)
        self.assertEqual(wedges, wedges_of(bsp))
        self.assertTrue(boxes)
        self.assertEqual(dropped, 0)
        for box in boxes:
            for w in wedges:
                self.assertFalse(overlap_interior(box, sl.wedge_column(w)))


if __name__ == "__main__":
    unittest.main()
