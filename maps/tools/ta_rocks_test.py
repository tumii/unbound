#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/ta_rocks.py, from its docstrings."""
import math
import random
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import ta_rocks as r

EPS = 1e-9


# --- meshes (importer frame: metres, y up) --------------------------------------------------

def box_mesh(lo, hi):
    """(positions, indices) of a closed axis-aligned box, 12 outward triangles."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    positions = []
    for x in (x0, x1):
        for y in (y0, y1):
            for z in (z0, z1):
                positions += [x, y, z]
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    indices = []
    for a, b, c, d in quads:
        indices += [a, b, c, a, c, d]
    return positions, indices


def joined(*meshes):
    positions, indices = [], []
    for p, i in meshes:
        base = len(positions) // 3
        positions += p
        indices += [k + base for k in i]
    return positions, indices


def slab(x0, x1, y0, y1, z0, z1):
    """The 12 triangles of a closed box in our frame (x, y horizontal, z up)."""
    p, idx = box_mesh((x0, y0, z0), (x1, y1, z1))
    pts = [tuple(p[3 * k:3 * k + 3]) for k in range(len(p) // 3)]
    return [(pts[idx[t]], pts[idx[t + 1]], pts[idx[t + 2]]) for t in range(0, len(idx), 3)]


# --- matrices ---------------------------------------------------------------------------------

def matmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def det(a):
    return (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
            - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
            + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))


def rotation(yaw_deg, pitch_deg, roll_deg):
    return [list(row) for row in cp._rotation(math.radians(yaw_deg), math.radians(pitch_deg),
                                              math.radians(roll_deg))]


def diag(s):
    return [[s[0], 0.0, 0.0], [0.0, s[1], 0.0], [0.0, 0.0, s[2]]]


def instance_matrix(linear_ours, t_importer=(0.0, 0.0, 0.0)):
    """The 12-float importer matrix whose linear part is `linear_ours` in our frame."""
    cols = []
    for k in range(3):
        e = [0.0, 0.0, 0.0]
        e[k] = 1.0
        ours = r.importer_to_ours(tuple(e))
        mapped = [sum(linear_ours[i][j] * ours[j] for j in range(3)) for i in range(3)]
        cols.append(r.ours_to_importer(tuple(mapped)))
    rows = []
    for i in range(3):
        rows += [cols[0][i], cols[1][i], cols[2][i], t_importer[i]]
    return rows


def world(m, q):
    """Our-frame world point of local point q (our frame) under importer matrix m."""
    p = r.ours_to_importer(tuple(q))
    out = [sum(m[4 * i + j] * p[j] for j in range(3)) + m[4 * i + 3] for i in range(3)]
    return r.importer_to_ours(tuple(out))


def engine_contains(structure, p_mm):
    """structureContainsPoint for a tilted box: local coordinates through _rotation's transpose."""
    rot = cp._rotation(math.radians(structure.get("yaw_deg", 0.0)),
                       math.radians(structure.get("pitch_deg", 0.0)),
                       math.radians(structure.get("roll_deg", 0.0)))
    d = [p_mm[i] - structure["center_mm"][i] for i in range(3)]
    local = [sum(rot[i][k] * d[i] for i in range(3)) for k in range(3)]
    return all(abs(local[k]) <= structure["half_mm"][k] for k in range(3))


def identity_m():
    return [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0]


def untilted(lo, hi):
    """An axis-aligned world box (lo, hi) as placed_boxes returns it."""
    centre = tuple((a + b) / 2 for a, b in zip(lo, hi))
    half = tuple((b - a) / 2 for a, b in zip(lo, hi))
    return r.placed_boxes([(centre, half)], identity_m())[0]


class FrameTest(unittest.TestCase):

    def test_importer_to_ours_and_back_round_trip(self):
        p = (1.5, -2.0, 3.25)
        self.assertEqual(r.importer_to_ours(p), (1.5, -3.25, -2.0))
        self.assertEqual(tuple(r.ours_to_importer(r.importer_to_ours(p))), p)


class AssetCoverTest(unittest.TestCase):

    def assert_inside(self, box, lo, hi, tol):
        centre, half = box
        for k in range(3):
            self.assertGreaterEqual(centre[k] - half[k], lo[k] - tol, box)
            self.assertLessEqual(centre[k] + half[k], hi[k] + tol, box)

    def test_closed_box_gives_one_box_of_its_cell_rounded_interior(self):
        # Importer 10 (x) x 4 (y up) x 6 (z): ours 10 x 6 x 4.
        positions, indices = box_mesh((0.0, 0.0, 0.0), (10.0, 4.0, 6.0))
        cover = r.asset_cover(positions, indices, 1.0)
        self.assertEqual(len(cover), 1, cover)
        cell = 10.0 / r.ROCK_CELLS_PER_EXTENT
        centre, half = cover[0]
        for k, extent in enumerate((10.0, 6.0, 4.0)):
            n = 2 * half[k] / cell
            self.assertAlmostEqual(n, round(n), delta=1e-6, msg=cover)
            # Cells are taken by their centres, so the union may overhang each face by < cell / 2.
            self.assertLess(2 * half[k], extent + cell)
            self.assertGreater(2 * half[k], extent - 2 * cell)
        self.assert_inside(cover[0], (0.0, -6.0, 0.0), (10.0, 0.0, 4.0), cell / 2)

    def l_mesh(self):
        # Plan view (importer x, z): a 10 x 4 bar along x and a 4 x 6 bar along z on its west end.
        return joined(box_mesh((0.0, 0.0, 0.0), (10.0, 4.0, 4.0)),
                      box_mesh((0.0, 0.0, 4.0), (4.0, 4.0, 10.0)))

    def in_notch(self, x, y):   # our frame: importer z = -y
        return 4.0 < x < 10.0 and -10.0 < y < -4.0

    def test_l_shape_gives_several_boxes_inside_the_l_covering_most_cells(self):
        cover = r.asset_cover(*self.l_mesh(), 1.0)
        cell = 10.0 / r.ROCK_CELLS_PER_EXTENT
        self.assertGreaterEqual(len(cover), 2, cover)
        for box in cover:
            self.assert_inside(box, (0.0, -10.0, 0.0), (10.0, 0.0, 4.0), cell / 2)
            self.assertFalse(self.in_notch(box[0][0], box[0][1]), box)
        cells = covered = 0
        n = round(10.0 / cell)
        for i in range(n):
            for j in range(n):
                for k in range(round(4.0 / cell)):
                    x, y, z = (i + 0.5) * cell, -10.0 + (j + 0.5) * cell, (k + 0.5) * cell
                    if self.in_notch(x, y):
                        continue
                    cells += 1
                    covered += any(all(abs(p - c) < h for p, c, h in zip((x, y, z), *box))
                                   for box in cover)
        self.assertGreaterEqual(covered, r.ROCK_COVER_FRACTION * cells)

    def test_boxes_do_not_repeat(self):
        cover = r.asset_cover(*self.l_mesh(), 1.0)
        self.assertEqual(len(cover), len({(tuple(c), tuple(h)) for c, h in cover}))

    def test_large_scale_caps_the_cell_at_the_world_cell(self):
        # 100 m long, s_max 10: the cell is ROCK_MAX_CELL_M / 10, not 100 / ROCK_CELLS_PER_EXTENT.
        positions, indices = box_mesh((0.0, 0.0, 0.0), (100.0, 0.8, 0.8))
        cover = r.asset_cover(positions, indices, 10.0)
        cell = r.ROCK_MAX_CELL_M / 10.0
        self.assertLess(cell, 100.0 / r.ROCK_CELLS_PER_EXTENT)
        self.assertTrue(cover)
        for _c, half in cover:
            for h in half:
                n = 2 * h / cell
                self.assertAlmostEqual(n, round(n), delta=1e-6, msg=cover)
        self.assertGreater(max(2 * h[0] for _c, h in cover), 100.0 - 2 * cell)

    def test_open_mesh_gives_boxes_from_its_surface_cells(self):
        positions = [0.0, 1.0, 0.0, 10.0, 1.0, 0.0, 10.0, 1.0, 10.0, 0.0, 1.0, 10.0]
        cover = r.asset_cover(positions, [0, 1, 2, 0, 2, 3], 1.0)
        self.assertTrue(cover)

    def cube_cover_volume(self, cover):
        return sum(8.0 * h[0] * h[1] * h[2] for _c, h in cover)

    def test_open_cube_gives_a_cover_of_most_of_its_volume_holding_its_centre(self):
        positions, indices = box_mesh((0.0, 0.0, 0.0), (10.0, 10.0, 10.0))
        cover = r.asset_cover(positions, indices[6:], 1.0)   # x = 0 face removed: open
        self.assertTrue(cover)
        self.assertGreaterEqual(self.cube_cover_volume(cover), 0.85 * 1000.0, cover)
        centre = r.importer_to_ours((5.0, 5.0, 5.0))
        self.assertTrue(any(all(abs(centre[k] - c[k]) <= h[k] + EPS for k in range(3))
                            for c, h in cover), cover)

    def test_closed_cube_with_an_open_sheet_inside_keeps_most_of_its_volume(self):
        cube = box_mesh((0.0, 0.0, 0.0), (10.0, 10.0, 10.0))
        # Open horizontal sheet (importer y up) at 52 % of the height over the low-x half.
        sheet = ([0.0, 5.2, 0.0, 5.0, 5.2, 0.0, 5.0, 5.2, 10.0, 0.0, 5.2, 10.0],
                 [0, 1, 2, 0, 2, 3])
        cover = r.asset_cover(*joined(cube, sheet), 1.0)
        self.assertGreaterEqual(self.cube_cover_volume(cover), 0.85 * 1000.0, cover)

    def test_open_sheet_beside_a_closed_cube_still_fills_the_cube(self):
        # The column fill runs over the whole asset, closed components included.
        cube = box_mesh((0.0, 0.0, 0.0), (10.0, 10.0, 10.0))
        sheet = ([12.0, 5.0, 0.0, 14.0, 5.0, 0.0, 14.0, 5.0, 2.0, 12.0, 5.0, 2.0],
                 [0, 1, 2, 0, 2, 3])
        cover = r.asset_cover(*joined(cube, sheet), 1.0)
        in_cube = [(c, h) for c, h in cover if c[0] < 11.0]   # sheet boxes centre at x >= 12
        self.assertGreaterEqual(self.cube_cover_volume(in_cube), 0.85 * 1000.0, cover)

    def test_is_deterministic(self):
        self.assertEqual(r.asset_cover(*self.l_mesh(), 1.0), r.asset_cover(*self.l_mesh(), 1.0))


class InstanceFrameTest(unittest.TestCase):

    def assert_matrix_near(self, a, b, tol=1e-9):
        for i in range(3):
            for j in range(3):
                self.assertAlmostEqual(a[i][j], b[i][j], delta=tol, msg=(a, b))

    def test_identity(self):
        scales, angles, mirrored = r.instance_frame(identity_m())
        for got in scales:
            self.assertAlmostEqual(got, 1.0, delta=EPS)
        for got in angles:
            self.assertAlmostEqual(got, 0.0, delta=EPS)
        self.assertFalse(mirrored)

    def test_pure_yaw_about_our_z(self):
        _s, (yaw, pitch, roll), mirrored = r.instance_frame(instance_matrix(rotation(30, 0, 0)))
        self.assertAlmostEqual(yaw, 30.0, delta=1e-9)
        self.assertAlmostEqual(pitch, 0.0, delta=1e-9)
        self.assertAlmostEqual(roll, 0.0, delta=1e-9)
        self.assertFalse(mirrored)

    def test_pitch_ninety_is_the_gimbal_case_with_zero_roll(self):
        rot = rotation(20, 90, 0)
        _s, (yaw, pitch, roll), _mir = r.instance_frame(instance_matrix(rot))
        self.assertAlmostEqual(pitch, 90.0, delta=1e-9)
        self.assertEqual(roll, 0.0)
        self.assert_matrix_near(rotation(yaw, pitch, roll), rot)

    def test_scales_come_in_our_axes_order(self):
        m = [2.0, 0.0, 0.0, 0.0, 0.0, 3.0, 0.0, 0.0, 0.0, 0.0, 4.0, 0.0]
        scales, _a, _mir = r.instance_frame(m)
        for got, want in zip(scales, (2.0, 4.0, 3.0)):
            self.assertAlmostEqual(got, want, delta=EPS)

    def test_random_frames_reproduce_the_linear_part(self):
        rng = random.Random(7)
        for _ in range(50):
            rot = rotation(rng.uniform(-180, 180), rng.uniform(-89, 89), rng.uniform(-180, 180))
            s = [rng.uniform(0.5, 3.0) for _ in range(3)]
            scales, angles, mirrored = r.instance_frame(instance_matrix(matmul(rot, diag(s))))
            self.assertFalse(mirrored)
            for got, want in zip(scales, s):
                self.assertAlmostEqual(got, want, delta=1e-9)
            self.assert_matrix_near(rotation(*angles), rot)

    def test_negative_determinant_is_mirrored_with_a_proper_rotation(self):
        rot = rotation(40, 10, -25)
        linear = matmul(rot, diag((-1.5, 2.0, 0.5)))
        scales, angles, mirrored = r.instance_frame(instance_matrix(linear))
        self.assertTrue(mirrored)
        proper = rotation(*angles)
        self.assertAlmostEqual(det(proper), 1.0, delta=1e-9)
        # R with its first column negated, times diag(scales), is the linear part again.
        back = matmul([[-row[0], row[1], row[2]] for row in proper], diag(scales))
        self.assert_matrix_near(back, linear)


class PlaceCoverTest(unittest.TestCase):

    COVER = [((0.5, -1.0, 2.0), (1.0, 2.0, 0.75)), ((-2.0, 0.0, 0.0), (0.5, 0.5, 3.0))]

    @staticmethod
    def to_mm(p):
        return [p[0] * 1000.0 + 7.0, p[1] * 1000.0 - 3.0, p[2] * 1000.0 + 4000.0]

    def matrices(self):
        rng = random.Random(11)
        out = []
        for _ in range(12):
            rot = rotation(rng.uniform(-180, 180), rng.uniform(-80, 80), rng.uniform(-180, 180))
            s = [rng.uniform(0.6, 2.5) for _ in range(3)]
            t = tuple(rng.uniform(-50, 50) for _ in range(3))
            out.append(instance_matrix(matmul(rot, diag(s)), t))
        rot = rotation(-70, 25, 130)
        out.append(instance_matrix(matmul(rot, diag((-1.2, 0.8, 1.7))), (3.0, 1.0, -4.0)))
        return out

    def test_engine_contains_points_inside_and_not_outside_each_axis(self):
        for m in self.matrices():
            placed = r.place_cover(self.COVER, m, self.to_mm)
            self.assertEqual(len(placed), len(self.COVER))
            for s, (centre, half) in zip(placed, self.COVER):
                def at(q):
                    return self.to_mm(world(m, [c + d for c, d in zip(centre, q)]))
                with self.subTest(m=m, s=s):
                    self.assertTrue(engine_contains(s, at([0.999 * h for h in half])))
                    self.assertTrue(engine_contains(s, at([-0.999 * h for h in half])))
                    for k in range(3):
                        for sign in (-1.0, 1.0):
                            q = [0.0, 0.0, 0.0]
                            q[k] = sign * 0.999 * half[k]
                            self.assertTrue(engine_contains(s, at(q)), (k, sign))
                            q[k] = sign * 1.001 * half[k]
                            self.assertFalse(engine_contains(s, at(q)), (k, sign))

    def test_writes_rounded_ground_fixed_boxes(self):
        for m in self.matrices():
            for s in r.place_cover(self.COVER, m, self.to_mm):
                self.assertEqual(s["kind"], "box")
                self.assertIs(s["ground_relative"], False)
                for v in s["center_mm"] + s["half_mm"] + [s.get(k, 0.0) for k in
                                                          ("yaw_deg", "pitch_deg", "roll_deg")]:
                    self.assertEqual(round(v, 3), v, s)

    def test_writes_exactly_the_placed_boxes(self):
        for m in self.matrices():
            placed = r.placed_boxes(self.COVER, m)
            written = r.place_cover(self.COVER, m, self.to_mm)
            scales, _a, _mir = r.instance_frame(m)
            for (centre, _axes, half), s, (local_c, local_h) in zip(placed, written, self.COVER):
                for got, want in zip(centre, world(m, local_c)):
                    self.assertAlmostEqual(got, want, delta=1e-9)
                for got, sk, hk in zip(half, scales, local_h):
                    self.assertAlmostEqual(got, sk * hk, delta=1e-9)
                for got, want in zip(s["center_mm"], self.to_mm(centre)):
                    self.assertAlmostEqual(got, want, delta=5e-4)
                for got, want in zip(s["half_mm"], half):
                    self.assertAlmostEqual(got, want * 1000.0, delta=5e-4)

    def test_untilted_instance_leaves_out_pitch_and_roll(self):
        m = instance_matrix(rotation(30, 0, 0), (1.0, 2.0, 3.0))
        for s in r.place_cover(self.COVER, m, self.to_mm):
            self.assertNotIn("pitch_deg", s)
            self.assertNotIn("roll_deg", s)


class ColumnTopTest(unittest.TestCase):

    def test_untilted_box_gives_its_top_over_its_footprint_and_none_outside(self):
        boxes = [untilted((2.0, 2.0, 1.0), (4.0, 6.0, 5.0))]
        self.assertAlmostEqual(r.column_top(boxes, 3.0, 4.0), 5.0, delta=EPS)
        self.assertIsNone(r.column_top(boxes, 5.0, 4.0))
        self.assertIsNone(r.column_top(boxes, 3.0, 7.0))

    def test_line_on_a_face_is_inclusive(self):
        boxes = [untilted((2.0, 2.0, 1.0), (4.0, 6.0, 5.0))]
        self.assertAlmostEqual(r.column_top(boxes, 4.0, 4.0), 5.0, delta=EPS)
        self.assertAlmostEqual(r.column_top(boxes, 2.0, 2.0), 5.0, delta=EPS)

    def test_highest_of_several_boxes_wins(self):
        boxes = [untilted((0.0, 0.0, 0.0), (4.0, 4.0, 2.0)), untilted((1.0, 1.0, 5.0), (2.0, 2.0, 7.0))]
        self.assertAlmostEqual(r.column_top(boxes, 1.5, 1.5), 7.0, delta=EPS)
        self.assertAlmostEqual(r.column_top(boxes, 3.0, 3.0), 2.0, delta=EPS)

    def test_rolled_box_gives_the_top_of_its_rotated_extent(self):
        # Rolled 90 degrees about x: local y points up, local z horizontal (along -y).
        m = instance_matrix(rotation(0, 0, 90), r.ours_to_importer((10.0, 20.0, 5.0)))
        boxes = r.placed_boxes([((0.0, 0.0, 0.0), (1.0, 2.0, 3.0))], m)
        self.assertAlmostEqual(r.column_top(boxes, 10.0, 20.0), 7.0, delta=1e-9)
        self.assertAlmostEqual(r.column_top(boxes, 10.5, 22.5), 7.0, delta=1e-9)
        self.assertIsNone(r.column_top(boxes, 10.0, 23.5))
        self.assertIsNone(r.column_top(boxes, 11.5, 20.0))


class ColumnSpanTest(unittest.TestCase):

    def test_untilted_box_gives_its_bottom_and_top(self):
        box = untilted((2.0, 2.0, 1.0), (4.0, 6.0, 5.0))
        z0, z1 = r.column_span(box, 3.0, 4.0)
        self.assertAlmostEqual(z0, 1.0, delta=EPS)
        self.assertAlmostEqual(z1, 5.0, delta=EPS)

    def test_line_outside_misses_and_a_face_is_inclusive(self):
        box = untilted((2.0, 2.0, 1.0), (4.0, 6.0, 5.0))
        self.assertIsNone(r.column_span(box, 4.5, 4.0))
        self.assertIsNotNone(r.column_span(box, 4.0, 6.0))

    def test_rolled_box_gives_its_rotated_extent(self):
        m = instance_matrix(rotation(0, 0, 90), r.ours_to_importer((10.0, 20.0, 5.0)))
        box = r.placed_boxes([((0.0, 0.0, 0.0), (1.0, 2.0, 3.0))], m)[0]
        z0, z1 = r.column_span(box, 10.5, 22.5)
        self.assertAlmostEqual(z0, 3.0, delta=1e-9)
        self.assertAlmostEqual(z1, 7.0, delta=1e-9)
        self.assertIsNone(r.column_span(box, 10.0, 23.5))

    def test_pitched_box_spans_the_slant_through_it(self):
        m = instance_matrix(rotation(0, 45, 0))
        box = r.placed_boxes([((0.0, 0.0, 0.0), (1.0, 1.0, 1.0))], m)[0]
        z0, z1 = r.column_span(box, 0.0, 0.0)
        self.assertAlmostEqual(z1, math.sqrt(2.0), delta=1e-9)
        self.assertAlmostEqual(z0, -math.sqrt(2.0), delta=1e-9)

    def test_column_top_is_the_largest_span_top(self):
        boxes = [untilted((0.0, 0.0, 0.0), (4.0, 4.0, 2.0)), untilted((1.0, 1.0, 5.0), (2.0, 2.0, 7.0))]
        self.assertEqual(r.column_top(boxes, 1.5, 1.5),
                         max(r.column_span(b, 1.5, 1.5)[1] for b in boxes))


class ContactColumnsTest(unittest.TestCase):

    def test_rock_cells_up_to_the_rest_gap_under_the_bottom_count(self):
        reach = math.floor(1 + r.ROCK_REST_GAP_M)
        bottoms = {(d, 0): 10 for d in range(-1, reach + 2)}
        cells = {(d, 0, 10 - d) for d in range(-1, reach + 2)}
        got = r.contact_columns(bottoms, cells)
        self.assertEqual(set(got), {(d, 0) for d in range(0, reach + 1)})
        for d in range(0, reach + 1):
            self.assertEqual(got[(d, 0)], (10, 10 - d))

    def test_rock_cell_above_the_bottom_never_counts(self):
        self.assertEqual(r.contact_columns({(0, 0): 10}, {(0, 0, 11), (0, 0, 15)}), {})

    def test_iz_r_is_the_highest_qualifying_cell(self):
        got = r.contact_columns({(0, 0): 10}, {(0, 0, 8), (0, 0, 9), (0, 0, 11), (1, 0, 10)})
        self.assertEqual(got, {(0, 0): (10, 9)})


class SupportBoxesTest(unittest.TestCase):

    def contacts(self, cols, bottom=10, iz_r=7):
        return {c: (bottom, iz_r) for c in cols}

    RECT = [(i, j) for i in range(4) for j in range(2)]

    def test_rock_top_within_tolerance_needs_no_support(self):
        top = 10 - (r.SUPPORT_TOLERANCE_M - 0.1)
        rock = [untilted((0.0, 0.0, 0.0), (4.0, 2.0, top))]
        self.assertEqual(r.support_boxes(rock, self.contacts(self.RECT)), [])

    def expected_rect(self, z0, z1):
        return [((0, 0, z0), (4, 2, z1))]

    def assert_boxes(self, got, want):
        self.assertEqual(len(got), len(want), got)
        for (lo, hi), (wlo, whi) in zip(got, want):
            for a, b in zip(list(lo) + list(hi), list(wlo) + list(whi)):
                self.assertAlmostEqual(a, b, delta=EPS, msg=got)

    def test_rock_top_beyond_tolerance_gets_one_block_per_rectangle(self):
        top = 10 - (r.SUPPORT_TOLERANCE_M + 0.1)
        rock = [untilted((0.0, 0.0, 0.0), (4.0, 2.0, top))]
        contacts = self.contacts(self.RECT)
        contacts[(1, 1)] = (11, 7)   # a higher bottom: the block top is the least one
        self.assert_boxes(r.support_boxes(rock, contacts), self.expected_rect(7, 10))

    def test_bottom_is_one_metre_under_the_top_when_the_rock_cell_is_higher(self):
        contacts = self.contacts(self.RECT, bottom=10, iz_r=10)
        self.assert_boxes(r.support_boxes([], contacts), self.expected_rect(9, 10))

    def test_no_rock_box_gives_the_same_blocks(self):
        top = 10 - (r.SUPPORT_TOLERANCE_M + 0.1)
        rock = [untilted((0.0, 0.0, 0.0), (4.0, 2.0, top))]
        contacts = self.contacts(self.RECT)
        self.assertEqual(r.support_boxes([], contacts), r.support_boxes(rock, contacts))

    def test_l_of_needing_columns_gives_two_rectangles_that_close_every_gap(self):
        cols = [(i, j) for i in range(3) for j in range(3)]
        contacts = self.contacts(cols)
        rock = [untilted((1.0, 1.0, 0.0), (3.0, 3.0, 10.0))]   # carries the 2 x 2 corner
        got = r.support_boxes(rock, contacts)
        self.assertEqual(len(got), 2, got)
        covered = []
        for lo, hi in got:
            self.assertAlmostEqual(hi[2], 10.0, delta=EPS)
            covered += [(i, j) for i in range(round(lo[0]), round(hi[0]))
                        for j in range(round(lo[1]), round(hi[1]))]
        self.assertEqual(sorted(covered), sorted({(0, 0), (1, 0), (2, 0), (0, 1), (0, 2)}))
        after = rock + [untilted(lo, hi) for lo, hi in got]
        for (ix, iy), (bottom, _iz) in contacts.items():
            top = r.column_top(after, ix + 0.5, iy + 0.5)
            self.assertIsNotNone(top, (ix, iy))
            self.assertGreaterEqual(top, bottom - r.SUPPORT_TOLERANCE_M)

    def test_no_contacts_give_no_blocks(self):
        self.assertEqual(r.support_boxes([], {}), [])


class SculptMergeTest(unittest.TestCase):
    """Grid 10 x 10, cell 1, origin (0, 0): node (i, j) at our (i, -j); terrain flat at 0."""

    RES = 10
    BOUNDS = (0.0, 9.0, -9.0, 0.0)

    def heights(self):
        return [0.0] * (self.RES * self.RES)

    def nodes(self, i0, i1, j0, j1):
        return {j * self.RES + i for i in range(i0, i1 + 1) for j in range(j0, j1 + 1)}

    def plate(self, i0, i1, j0, j1, z0, z1):
        """A closed slab over nodes i0..i1, j0..j1 (edges half a cell off the nodes)."""
        return slab(i0 - 0.5, i1 + 0.5, -(j1 + 0.5), -(j0 - 0.5), z0, z1)

    def merge(self, triangles, bounds=None):
        return r.sculpt_merge(self.heights(), self.RES, self.RES, (0.0, 0.0), 1.0,
                              bounds or self.BOUNDS, triangles)

    def test_plate_over_the_terrain_raises_exactly_its_nodes_to_its_top(self):
        h = self.heights()
        merged, raised = r.sculpt_merge(h, self.RES, self.RES, (0.0, 0.0), 1.0, self.BOUNDS,
                                        self.plate(2, 5, 3, 6, -1.0, 3.0))
        want = self.nodes(2, 5, 3, 6)
        self.assertEqual(raised, want)
        for k, z in enumerate(merged):
            self.assertAlmostEqual(z, 3.0 if k in want else 0.0, delta=1e-9, msg=k)
        self.assertEqual(h, self.heights())

    def test_plate_less_than_the_raise_margin_over_the_terrain_merges_nothing(self):
        merged, raised = self.merge(self.plate(2, 5, 3, 6, -1.0, r.SCULPT_RAISE_MIN_M - 0.1))
        self.assertIsNone(merged)
        self.assertEqual(raised, set())

    def caves(self, nodes):
        """Slabs giving each node a gap of SCULPT_CAVE_GAP_M + 0.5 under a higher layer."""
        gap = r.SCULPT_CAVE_GAP_M + 0.5
        tris = []
        for k in nodes:
            i, j = k % self.RES, k // self.RES
            tris += self.plate(i, i, j, j, 3.0 + gap, 4.0 + gap)
        return tris

    def gate_case(self, n_caves):
        base = self.plate(0, 9, 0, 4, 2.0, 3.0)   # 50 raised nodes inside the bounds
        return base + self.caves(sorted(self.nodes(0, 9, 0, 4))[:n_caves])

    def test_caves_on_more_than_the_allowed_fraction_merge_nothing(self):
        allowed = math.floor(r.SCULPT_MERGE_MAX_CAVE_FRACTION * 50 + 1e-9)
        merged, raised = self.merge(self.gate_case(allowed + 1))
        self.assertIsNone(merged)
        self.assertEqual(raised, set())

    def test_caves_at_exactly_the_allowed_fraction_merge(self):
        allowed = math.floor(r.SCULPT_MERGE_MAX_CAVE_FRACTION * 50 + 1e-9)
        self.assertGreaterEqual(allowed, 1)
        merged, raised = self.merge(self.gate_case(allowed))
        self.assertIsNotNone(merged)
        self.assertEqual(raised, self.nodes(0, 9, 0, 4))

    def test_nodes_outside_the_bounds_are_raised_but_do_not_count_in_the_gate(self):
        bounds = (0.0, 9.0, -4.0, 0.0)   # rows j 0..4 inside, 5..9 outside
        outside = self.nodes(0, 9, 5, 9)
        tris = self.plate(0, 9, 0, 9, 2.0, 3.0) + self.caves(outside)
        merged, raised = self.merge(tris, bounds)
        self.assertIsNotNone(merged)
        self.assertEqual(raised, self.nodes(0, 9, 0, 9))
        for k in outside:
            self.assertGreater(merged[k], 3.0)

    def test_only_outside_nodes_raised_merges_nothing(self):
        merged, raised = self.merge(self.plate(0, 9, 5, 9, 2.0, 3.0), (0.0, 9.0, -4.0, 0.0))
        self.assertIsNone(merged)
        self.assertEqual(raised, set())


if __name__ == "__main__":
    unittest.main()
