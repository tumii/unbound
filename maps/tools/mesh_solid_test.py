#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/mesh_solid.py from its docstrings: surface voxels, the tiled outer shell
boxes, and the cylinder and trough fits.
"""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import mesh_solid as m
from interior_solid import VOXEL_PAD_CELLS


def box_triangles(lo, hi):
    """The 12 triangles of the closed axis-aligned box lo..hi."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    p = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    tris = []
    for a, b, c, d in quads:
        tris.append((p[a], p[b], p[c]))
        tris.append((p[a], p[c], p[d]))
    return tris


def contains(box, point):
    (x0, y0, z0), (x1, y1, z1) = box
    x, y, z = point
    return x0 <= x <= x1 and y0 <= y <= y1 and z0 <= z <= z1


def cell_in(box, cell):
    return contains(box, (cell[0] + 0.5, cell[1] + 0.5, cell[2] + 0.5))


def overlap(a, b):
    return all(min(a[1][i], b[1][i]) - max(a[0][i], b[0][i]) > 1e-9 for i in range(3))


def yaw_diff_deg(yaw_rad, expected_deg):
    d = (math.degrees(yaw_rad) - expected_deg) % 180.0
    return min(d, 180.0 - d)


class SurfaceCellsTest(unittest.TestCase):

    def test_single_triangle_holds_vertices_and_edge_midpoints(self):
        a, b, c = (0.3, 0.2, 0.1), (7.6, 1.1, 2.4), (2.2, 5.9, -3.3)
        cells = m.surface_cells([(a, b, c)])
        for p in (a, b, c):
            self.assertIn(tuple(math.floor(v) for v in p), cells)
        for p, q in ((a, b), (b, c), (c, a)):
            mid = tuple(math.floor((u + v) / 2) for u, v in zip(p, q))
            self.assertIn(mid, cells)

    def test_degenerate_triangle_gives_one_cell(self):
        p = (3.5, -2.5, 7.25)
        self.assertEqual(m.surface_cells([(p, p, p)]), {(3, -3, 7)})

    def test_empty_input_gives_empty_set(self):
        self.assertEqual(m.surface_cells([]), set())

    def test_smaller_sample_never_returns_fewer_cells(self):
        tris = [((0.1, 0.2, 0.3), (9.7, 3.3, 1.1), (4.4, 8.8, 6.2))]
        coarse = m.surface_cells(tris, sample_m=2.0)
        fine = m.surface_cells(tris, sample_m=0.25)
        self.assertGreaterEqual(len(fine), len(coarse))

    def test_plane_on_cell_boundary_takes_the_upper_index(self):
        tri = ((5.0, 0.2, 0.3), (5.0, 6.1, 1.4), (5.0, 2.5, 7.7))
        self.assertEqual({c[0] for c in m.surface_cells([tri])}, {5})
        tri = ((4.999, 0.2, 0.3), (4.999, 6.1, 1.4), (4.999, 2.5, 7.7))
        self.assertEqual({c[0] for c in m.surface_cells([tri])}, {4})


def room_cells(x0, y0, size_xy, height, door_width, door_height):
    """A hollow room of 1-cell walls, floor and ceiling, a door in the x = x0 wall."""
    cells = set()
    x1, y1 = x0 + size_xy - 1, y0 + size_xy - 1
    door_y0 = y0 + (size_xy - door_width) // 2
    for ix in range(x0, x1 + 1):
        for iy in range(y0, y1 + 1):
            for iz in range(0, height):
                shell = ix in (x0, x1) or iy in (y0, y1) or iz in (0, height - 1)
                door = ix == x0 and door_y0 <= iy < door_y0 + door_width and 1 <= iz <= door_height
                if shell and not door:
                    cells.add((ix, iy, iz))
    return cells


class TiledShellBoxesTest(unittest.TestCase):
    BOUNDS = (0, 200, 0, 200)

    def assert_disjoint(self, boxes):
        for i, a in enumerate(boxes):
            for b in boxes[i + 1:]:
                self.assertFalse(overlap(a, b), (a, b))

    def test_closed_box_is_covered_without_overlap_and_hull_rounds_to_the_lattice(self):
        cells = m.surface_cells(box_triangles((11.0, 13.0, 0.0), (24.0, 22.0, 7.0)))
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS)
        self.assertTrue(boxes)
        for cell in cells:
            self.assertTrue(any(cell_in(b, cell) for b in boxes), cell)
        self.assert_disjoint(boxes)
        for axis in range(3):
            lo = min(c[axis] for c in cells)
            hi = max(c[axis] for c in cells) + 1
            self.assertEqual(min(b[0][axis] for b in boxes), 2 * math.floor(lo / 2), axis)
            self.assertEqual(max(b[1][axis] for b in boxes), 2 * math.ceil(hi / 2), axis)

    def test_hull_z_rounds_out_on_the_lattice_of_the_lowest_cell(self):
        cells = m.surface_cells(box_triangles((11.5, 13.5, 3.5), (24.5, 22.5, 9.5)))
        z_lo = min(c[2] for c in cells)
        z_hi = max(c[2] for c in cells) + 1
        self.assertEqual(z_lo % 2, 1)
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS)
        self.assertEqual(min(b[0][2] for b in boxes), z_lo)
        self.assertEqual(max(b[1][2] for b in boxes), z_lo + 2 * math.ceil((z_hi - z_lo) / 2))

    def test_tiles_with_different_lowest_cells_share_one_z_lattice(self):
        tile = 64
        cells = {(ix, iy, iz) for ix in range(40, 64) for iy in range(10, 12) for iz in range(3, 9)}
        cells |= {(ix, iy, iz) for ix in range(64, 90) for iy in range(10, 12)
                  for iz in range(6, 11)}
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS, tile_m=tile)
        lattice_origin = 3 - VOXEL_PAD_CELLS
        self.assertTrue(any(b[1][0] <= tile for b in boxes))
        self.assertTrue(any(b[0][0] >= tile for b in boxes))
        for b in boxes:
            self.assertTrue(b[1][0] <= tile or b[0][0] >= tile, b)
            for z in (b[0][2], b[1][2]):
                self.assertEqual((z - lattice_origin) % 2, 0, b)
        self.assert_disjoint(boxes)
        for cell in cells:
            self.assertTrue(any(cell_in(b, cell) for b in boxes), cell)

    def test_room_with_narrow_door_comes_back_filled(self):
        cells = room_cells(20, 20, 20, 10, door_width=4, door_height=4)
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS)
        self.assertTrue(any(contains(b, (30.0, 30.0, 5.0)) for b in boxes))

    def test_room_with_wide_door_stays_hollow(self):
        cells = room_cells(20, 20, 20, 10, door_width=10, door_height=8)
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS)
        self.assertTrue(boxes)
        self.assertFalse(any(contains(b, (30.0, 30.0, 5.0)) for b in boxes))

    def test_wall_across_a_tile_edge_splits_at_the_core_edge(self):
        tile = 64
        cells = {(ix, iy, iz) for ix in range(40, 90) for iy in range(10, 12) for iz in range(0, 5)}
        boxes = m.tiled_shell_boxes(cells, self.BOUNDS, tile_m=tile)
        self.assertTrue(any(b[1][0] <= tile for b in boxes))
        self.assertTrue(any(b[0][0] >= tile for b in boxes))
        for b in boxes:
            self.assertTrue(b[1][0] <= tile or b[0][0] >= tile, b)
        self.assert_disjoint(boxes)
        for cell in cells:
            self.assertTrue(any(cell_in(b, cell) for b in boxes), cell)

    def test_cells_outside_the_bounds_are_in_no_box(self):
        inside = {(ix, iy, iz) for ix in range(10, 16) for iy in range(10, 16) for iz in range(0, 4)}
        outside = {(ix, iy, iz) for ix in range(240, 246) for iy in range(10, 16)
                   for iz in range(0, 4)}
        below = {(ix, iy, iz) for ix in range(10, 16) for iy in range(-30, -24) for iz in range(0, 4)}
        boxes = m.tiled_shell_boxes(inside | outside | below, self.BOUNDS)
        self.assertTrue(boxes)
        for cell in outside | below:
            self.assertFalse(any(cell_in(b, cell) for b in boxes), cell)

    def test_empty_cells_give_no_boxes(self):
        self.assertEqual(list(m.tiled_shell_boxes(set(), self.BOUNDS)), [])


def cylinder_triangles(center, yaw_deg, length, radius, segments=72):
    yaw = math.radians(yaw_deg)
    u = (math.cos(yaw), math.sin(yaw))
    v = (-math.sin(yaw), math.cos(yaw))

    def point(a, phi):
        b, z = radius * math.cos(phi), radius * math.sin(phi)
        return (center[0] + a * u[0] + b * v[0], center[1] + a * u[1] + b * v[1], center[2] + z)

    tris = []
    half = length / 2
    for k in range(segments):
        p0, p1 = 2 * math.pi * k / segments, 2 * math.pi * (k + 1) / segments
        a0, a1, b0, b1 = point(-half, p0), point(-half, p1), point(half, p0), point(half, p1)
        tris += [(a0, a1, b1), (a0, b1, b0)]
        tris.append((point(-half, 0.0), a0, a1))
        tris.append((point(half, 0.0), b0, b1))
    return tris


def trough_triangles(center, yaw_deg, length, radius, chord, slope, segments=24, rings=11):
    """Lower circle segment of `radius` with rim chord `chord`; the rim at center[2] at a = 0."""
    yaw = math.radians(yaw_deg)
    u = (math.cos(yaw), math.sin(yaw))
    v = (-math.sin(yaw), math.cos(yaw))
    theta = math.asin(chord / (2 * radius))
    axis = center[2] + math.sqrt(radius * radius - (chord / 2) ** 2)

    def point(a, phi):
        b, z = radius * math.sin(phi), axis - radius * math.cos(phi) + slope * a
        return (center[0] + a * u[0] + b * v[0], center[1] + a * u[1] + b * v[1], z)

    tris = []
    for r in range(rings - 1):
        a0 = -length / 2 + length * r / (rings - 1)
        a1 = -length / 2 + length * (r + 1) / (rings - 1)
        for k in range(segments):
            p0 = -theta + 2 * theta * k / segments
            p1 = -theta + 2 * theta * (k + 1) / segments
            tris += [(point(a0, p0), point(a0, p1), point(a1, p1)),
                     (point(a0, p0), point(a1, p1), point(a1, p0))]
    return tris


class FitCylinderTest(unittest.TestCase):

    def test_sampled_cylinder_along_yaw_30(self):
        fit = m.fit_cylinder(cylinder_triangles((40.0, -25.0, 30.0), 30.0, 100.0, 10.0))
        self.assertLess(yaw_diff_deg(fit["yaw_rad"], 30.0), 0.5)
        self.assertAlmostEqual(fit["length"], 100.0, delta=1.0)
        self.assertAlmostEqual(fit["radius"], 10.0, delta=1.0)
        for got, want in zip(fit["center"], (40.0, -25.0, 30.0)):
            self.assertAlmostEqual(got, want, delta=1.0)

    def test_axis_aligned_box_cluster(self):
        fit = m.fit_cylinder(box_triangles((0.0, 0.0, 0.0), (60.0, 20.0, 10.0)))
        self.assertLess(yaw_diff_deg(fit["yaw_rad"], 0.0), 1e-6)
        self.assertAlmostEqual(fit["length"], 60.0, delta=1e-6)
        self.assertAlmostEqual(fit["radius"], (20.0 + 10.0) / 4, delta=1e-6)


class FitTroughTest(unittest.TestCase):
    RADIUS = 11.0
    CHORD = 20.0

    def check(self, yaw_deg, slope):
        rim = 30.0
        center = (12.0, -7.0, rim)
        fit = m.fit_trough(trough_triangles(center, yaw_deg, 100.0, self.RADIUS, self.CHORD, slope),
                           self.RADIUS)
        self.assertLess(yaw_diff_deg(fit["yaw_rad"], yaw_deg), 0.5)
        self.assertAlmostEqual(fit["length"], 100.0, delta=0.5)
        self.assertAlmostEqual(abs(fit["slope"]), slope, delta=0.002)
        self.assertAlmostEqual(fit["chord"], self.CHORD, delta=0.5)
        self.assertAlmostEqual(fit["sweep_deg"], 2 * math.degrees(math.asin(10.0 / 11.0)),
                               delta=0.5)
        self.assertAlmostEqual(fit["center"][0], center[0], delta=0.5)
        self.assertAlmostEqual(fit["center"][1], center[1], delta=0.5)
        self.assertAlmostEqual(fit["center"][2], rim + math.sqrt(121.0 - 100.0), delta=0.5)
        return fit

    def test_level_trough_along_x(self):
        self.check(0.0, 0.0)

    def test_level_trough_along_y(self):
        self.check(90.0, 0.0)

    def test_sloped_trough_along_x(self):
        self.check(0.0, 0.0625)

    def test_sloped_trough_along_y(self):
        self.check(90.0, 0.0625)

    def test_cut_z_lies_between_floor_and_three_metres_below(self):
        fit = self.check(0.0, 0.0625)
        x, y = 12.0 + 20.0, -7.0
        floor = 30.0 + math.sqrt(21.0) - 11.0 + 0.0625 * 20.0
        self.assertLess(floor - 3.0, fit["cut_z"](x, y))
        self.assertGreaterEqual(floor, fit["cut_z"](x, y))

    def test_chord_wider_than_the_diameter_raises(self):
        with self.assertRaises(ValueError):
            m.fit_trough(box_triangles((0.0, -11.5, 0.0), (100.0, 11.5, 5.0)), 11.0)


if __name__ == "__main__":
    unittest.main()
