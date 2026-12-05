#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/interior_solid.py, from its docstrings.

The T1/T2 game files are not in the repo: decoder cases build their bytes by hand from the
documented layouts, the rest go through interior_bytes_testlib."""
import itertools
import math
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import interior_solid as s
from interior_bytes_testlib import box_bsp_nodes, dif_bytes, dig_bytes


def f32(v):
    return struct.unpack("<f", struct.pack("<f", v))[0]


# --- hand-built minimal files: one node, plane z = 1, front child empty, back child solid ---

LOW = (-2.0, -3.0, 0.0)
HIGH = (2.0, 3.0, 4.0)


def hand_dig(version=7, nn=1, nempty=43, front=-1, back=-44, plane=(0.0, 0.0, 1.0, -1.0),
             size_delta=0, tail=b""):
    body = struct.pack("<iif", version, 0, 1.0) + struct.pack("<6f", *LOW, *HIGH)
    body += struct.pack("<9I", 0, nn, 1, nempty, 0, 0, 0, 0, 1)
    body += struct.pack("<Hhh2x", 0, front, back) * nn
    body += b"\0" * 12 + b"\0" * (nempty * 44)
    body += struct.pack("<4f", *plane) + struct.pack("<iI", 0, 0)
    obj = b"\0" + body + tail  # one byte between the tag and the version (b = t + 12)
    obj = struct.pack("<H", 11) + b"ITRGeometry" + obj
    return b"PERS" + struct.pack("<I", len(obj) + size_delta) + obj


def hand_dif(version=44, preview=0, details=1, interior_version=0, node_plane=0, front=0x8000,
             back=0xC000, nodes=1, normals_count=1):
    data = struct.pack("<IBI", version, preview, details)
    data += struct.pack("<III", interior_version, 0, 0) + struct.pack("<6f", *LOW, *HIGH)
    data += struct.pack("<4f", 0, 0, 0, 1) + struct.pack("<BI", 0, 0)
    data += struct.pack("<I", normals_count) + struct.pack("<3f", 0.0, 0.0, 1.0)
    data += struct.pack("<I", 1) + struct.pack("<hf", 0, -1.0)
    data += struct.pack("<I", 0) * 3  # points, visibility, texgen
    data += struct.pack("<I", nodes) + struct.pack("<HHH", node_plane, front, back) * nodes
    data += struct.pack("<I", 0)
    return data


class DecoderValidTest(unittest.TestCase):

    def _check(self, bsp, eps):
        self.assertEqual(tuple(bsp.low), LOW)
        self.assertEqual(tuple(bsp.high), HIGH)
        self.assertEqual(len(bsp.nodes), 1)
        self.assertEqual(tuple(bsp.nodes[0]), (0.0, 0.0, 1.0, -1.0, s.EMPTY_LEAF, s.SOLID_LEAF))
        self.assertEqual(bsp.front_eps, eps)

    def test_dig_minimal_file(self):
        self._check(s.dig_bsp(hand_dig()), s.DIG_FRONT_EPS)

    def test_dif_minimal_file(self):
        self._check(s.dif_bsp(hand_dif()), s.DIF_FRONT_EPS)

    def test_leaf_codes_are_the_documented_values(self):
        self.assertEqual((s.EMPTY_LEAF, s.SOLID_LEAF), (-1, -2))

    def test_dif_flipped_plane_is_negated(self):
        bsp = s.dif_bsp(hand_dif(node_plane=0x8000))
        self.assertEqual(tuple(bsp.nodes[0][:4]), (0.0, 0.0, -1.0, 1.0))
        self.assertEqual(tuple(bsp.nodes[0][4:]), (s.EMPTY_LEAF, s.SOLID_LEAF))


class DecoderRejectionTest(unittest.TestCase):

    def test_dig_rejections(self):
        cases = {
            "version 6": hand_dig(version=6),
            "end mismatch": hand_dig(size_delta=4, tail=b"\0" * 4),
            "nempty 42": hand_dig(nempty=42),
            "zero nodes": hand_dig(nn=0),
            "child out of range": hand_dig(front=5),
            "truncated": hand_dig()[:-6],
            "no tag": hand_dig().replace(b"ITRGeometry", b"XTRGeometry"),
        }
        for name, data in cases.items():
            with self.subTest(name), self.assertRaises(ValueError):
                s.dig_bsp(data)

    def test_dif_rejections(self):
        cases = {
            "version 43": hand_dif(version=43),
            "preview": hand_dif(preview=1),
            "zero details": hand_dif(details=0),
            "interior version 1": hand_dif(interior_version=1),
            "bit-31 count": hand_dif(normals_count=1 | 0x80000000),
            "zero nodes": hand_dif(nodes=0),
            "child out of range": hand_dif(front=7),
            "plane out of range": hand_dif(node_plane=3),
            "truncated": hand_dif()[:60],
        }
        for name, data in cases.items():
            with self.subTest(name), self.assertRaises(ValueError):
                s.dif_bsp(data)

    def test_baseline_files_decode(self):
        # The rejection cases differ from these in one field only.
        s.dig_bsp(hand_dig())
        s.dif_bsp(hand_dif())


# --- an axis-aligned arch, faces off the 2 m lattice: floor slab, two pillars, lintel ---

ARCH_PARTS = (((-7.3, -2.7, 0.3), (7.3, 2.7, 1.3)),     # floor
              ((-7.3, -2.7, 1.3), (-4.1, 2.7, 9.1)),    # west pillar
              ((4.1, -2.7, 1.3), (7.3, 2.7, 9.1)),      # east pillar
              ((-7.3, -2.7, 9.1), (7.3, 2.7, 12.7)))    # lintel
ARCH_LOW = (-7.3, -2.7, 0.3)
ARCH_HIGH = (7.3, 2.7, 12.7)
# The opening: a tunnel along y, 8.2 m wide and 7.8 m tall. Its part made of whole empty
# SHELL_CELL_M cells, the resolution the merge keeps, spans x -4..4 and z 2..8.
OPENING = ((-4.1, -2.7, 1.3), (4.1, 2.7, 9.1))
OPENING_CELLS = ((-4.0, -2.7, 2.0), (4.0, 2.7, 8.0))


def union_nodes(parts):
    """InteriorBsp nodes of a union of boxes: each box's six faces as a chain whose back ends in
    a solid leaf and whose fronts fall through to the next box (empty after the last)."""
    nodes = []
    for b, (lo, hi) in enumerate(parts):
        base = 6 * b
        nxt = base + 6 if b + 1 < len(parts) else s.EMPTY_LEAF
        for i, (nx, ny, nz, d, _, back) in enumerate(box_bsp_nodes(lo, hi)):
            nodes.append((nx, ny, nz, d, nxt, base + back if back >= 0 else s.SOLID_LEAF)
                         if i < 5 else (nx, ny, nz, d, nxt, s.SOLID_LEAF))
    return tuple(nodes)


def arch_bsp():
    return s.dif_bsp(dif_bytes(ARCH_LOW, ARCH_HIGH, union_nodes(ARCH_PARTS)))


def inside(p, lo, hi, tol=0.0):
    return all(lo[a] - tol <= p[a] <= hi[a] + tol for a in range(3))


def strictly_inside(p, lo, hi, tol=1e-6):
    return all(lo[a] + tol < p[a] < hi[a] - tol for a in range(3))


def frange(lo, hi, step):
    n = int((hi - lo) / step)
    return [lo + i * step for i in range(n + 1)]


class TestlibRoundTripTest(unittest.TestCase):

    def _same(self, bsp, low, high, nodes):
        for got, want in zip(tuple(bsp.low) + tuple(bsp.high), tuple(low) + tuple(high)):
            self.assertEqual(got, f32(want))
        self.assertEqual(len(bsp.nodes), len(nodes))
        for got, want in zip(bsp.nodes, nodes):
            for g, w in zip(got[:4], want[:4]):
                self.assertEqual(g, f32(w))
            self.assertEqual(tuple(got[4:]), tuple(want[4:]))

    def test_dig_round_trip(self):
        for low, high, nodes in ((LOW, HIGH, box_bsp_nodes(LOW, HIGH)),
                                 (ARCH_LOW, ARCH_HIGH, union_nodes(ARCH_PARTS))):
            bsp = s.dig_bsp(dig_bytes(low, high, nodes))
            self._same(bsp, low, high, nodes)
            self.assertEqual(bsp.front_eps, s.DIG_FRONT_EPS)

    def test_dif_round_trip(self):
        for low, high, nodes in ((LOW, HIGH, box_bsp_nodes(LOW, HIGH)),
                                 (ARCH_LOW, ARCH_HIGH, union_nodes(ARCH_PARTS))):
            bsp = s.dif_bsp(dif_bytes(low, high, nodes))
            self._same(bsp, low, high, nodes)
            self.assertEqual(bsp.front_eps, s.DIF_FRONT_EPS)


class PointSolidTest(unittest.TestCase):

    def test_outside_the_bounds_is_false_even_in_a_solid_leaf(self):
        bsp = s.InteriorBsp((0.0, 0.0, 0.0), (4.0, 4.0, 4.0),
                            ((0.0, 0.0, 1.0, -100.0, s.SOLID_LEAF, s.SOLID_LEAF),), s.DIF_FRONT_EPS)
        self.assertTrue(s.point_solid(bsp, (2.0, 2.0, 2.0)))
        self.assertTrue(s.point_solid(bsp, (4.0, 0.0, 4.0)))  # bounds inclusive
        for p in ((-0.01, 2.0, 2.0), (2.0, 4.01, 2.0), (2.0, 2.0, 5.0)):
            self.assertFalse(s.point_solid(bsp, p), p)

    def test_inside_the_leaf_decides(self):
        bsp = s.dif_bsp(hand_dif())  # z < 1 solid, z > 1 empty
        self.assertTrue(s.point_solid(bsp, (0.0, 0.0, 0.5)))
        self.assertFalse(s.point_solid(bsp, (0.0, 0.0, 3.0)))

    def test_t2_point_on_the_plane_goes_front(self):
        bsp = s.InteriorBsp((-4.0,) * 3, (4.0,) * 3,
                            ((0.0, 0.0, 1.0, 0.0, s.EMPTY_LEAF, s.SOLID_LEAF),), s.DIF_FRONT_EPS)
        self.assertLess(s.DIF_FRONT_EPS, 0.0)
        self.assertFalse(s.point_solid(bsp, (0.0, 0.0, 0.0)))
        self.assertTrue(s.point_solid(bsp, (0.0, 0.0, -1e-6)))

    def test_t1_front_rule_uses_its_epsilon(self):
        bsp = s.InteriorBsp((-4.0,) * 3, (4.0,) * 3,
                            ((0.0, 0.0, 1.0, 0.0, s.EMPTY_LEAF, s.SOLID_LEAF),), s.DIG_FRONT_EPS)
        self.assertTrue(s.point_solid(bsp, (0.0, 0.0, 1e-5)))
        self.assertFalse(s.point_solid(bsp, (0.0, 0.0, 2e-5)))


def box_bsp(low, high):
    return s.InteriorBsp(low, high, box_bsp_nodes(low, high), s.DIF_FRONT_EPS)


def cell(grid, i, j, k):
    nx, ny, _ = grid.dims
    return grid.cells[(k * ny + j) * nx + i]


def all_cells(grid):
    nx, ny, nz = grid.dims
    return itertools.product(range(nx), range(ny), range(nz))


class SolidCellsTest(unittest.TestCase):

    def test_origin_and_dims_follow_the_formula(self):
        g = s.solid_cells(box_bsp((-1.5, 0.0, 0.2), (2.3, 3.0, 4.0)))
        p = s.VOXEL_PAD_CELLS
        self.assertEqual(tuple(g.origin_m), (-2 - p, 0 - p, 0 - p))
        self.assertEqual(tuple(g.dims), (3 + 2 + 2 * p, 3 + 2 * p, 4 + 2 * p))
        self.assertEqual(g.cell_m, 1)
        self.assertEqual(len(g.cells), g.dims[0] * g.dims[1] * g.dims[2])

    def test_solid_cells_of_a_box_are_its_unit_cells(self):
        g = s.solid_cells(box_bsp((0.0, 0.0, 0.0), (4.0, 4.0, 4.0)))
        for i, j, k in all_cells(g):
            world = [g.origin_m[a] + (i, j, k)[a] for a in range(3)]
            want = int(all(0 <= w < 4 for w in world))
            self.assertEqual(cell(g, i, j, k), want, (i, j, k))

    def test_thin_slab_between_sample_layers_gives_no_cell(self):
        g = s.solid_cells(box_bsp((0.0, 0.0, 0.3), (4.0, 4.0, 0.6)))
        self.assertEqual(sum(g.cells), 0)

    def test_thin_slab_over_a_sample_layer_gives_cells(self):
        g = s.solid_cells(box_bsp((0.0, 0.0, 0.2), (4.0, 4.0, 0.5)))
        self.assertGreater(sum(g.cells), 0)
        k0 = -g.origin_m[2]  # the cell [0, 1) in z
        for i, j, k in all_cells(g):
            if cell(g, i, j, k):
                self.assertEqual(k, k0)

    def test_padding_is_empty(self):
        g = s.solid_cells(arch_bsp())
        p = s.VOXEL_PAD_CELLS
        for idx in all_cells(g):
            if any(idx[a] < p or idx[a] >= g.dims[a] - p for a in range(3)):
                self.assertEqual(cell(g, *idx), 0, idx)


def grid_of(n, solid):
    cells = bytearray(n * n * n)
    for i, j, k in solid:
        cells[(k * n + j) * n + i] = 1
    return s.VoxelGrid((0, 0, 0), (n, n, n), 1, cells)


def hollow_box(lo=8, hi=21, hole=None):
    solid = set()
    for i, j, k in itertools.product(range(lo, hi + 1), repeat=3):
        if lo in (i, j, k) or hi in (i, j, k):
            solid.add((i, j, k))
    if hole:
        solid -= hole
    return solid


class OuterShellTest(unittest.TestCase):

    N = 30

    def test_closed_hollow_box_fills_at_every_opening(self):
        g = grid_of(self.N, hollow_box())
        for m in range(0, s.VOXEL_PAD_CELLS + 1):
            out = s.outer_shell(g, m)
            for idx in itertools.product(range(9, 21), repeat=3):
                self.assertEqual(cell(out, *idx), 1, (m, idx))

    def test_two_cell_hole_stays_open_below_its_size_and_fills_above(self):
        hole = {(21, j, k) for j in (14, 15) for k in (14, 15)}
        g = grid_of(self.N, hollow_box(hole=hole))
        for m in (0, 1):
            out = s.outer_shell(g, m)
            self.assertEqual(cell(out, 15, 15, 15), 0, m)
            self.assertEqual(cell(out, 21, 14, 14), 0, m)
        out = s.outer_shell(g, 3)
        for idx in itertools.product(range(9, 21), repeat=3):
            self.assertEqual(cell(out, *idx), 1, idx)

    def test_arch_keeps_its_gap(self):
        solid = set()
        for j in range(8, 22):
            for k in range(8, 20):
                for i in (8, 9, 20, 21):
                    solid.add((i, j, k))
            for k in (20, 21):
                for i in range(8, 22):
                    solid.add((i, j, k))
        out = s.outer_shell(grid_of(self.N, solid), 6)
        for i, j, k in itertools.product(range(10, 20), range(8, 22), range(8, 20)):
            self.assertEqual(cell(out, i, j, k), 0, (i, j, k))

    def test_solid_stays_and_input_is_unchanged(self):
        hole = {(21, j, k) for j in (14, 15) for k in (14, 15)}
        g = grid_of(self.N, hollow_box(hole=hole))
        before = (tuple(g.origin_m), tuple(g.dims), g.cell_m, bytes(g.cells))
        for m in (0, 1, 3, 6):
            out = s.outer_shell(g, m)
            self.assertEqual((tuple(out.origin_m), tuple(out.dims), out.cell_m),
                             before[:3])
            for a, b in zip(g.cells, out.cells):
                if a:
                    self.assertEqual(b, 1)
        self.assertEqual((tuple(g.origin_m), tuple(g.dims), g.cell_m, bytes(g.cells)), before)


class CoarsenTest(unittest.TestCase):

    def _grid(self, dims, ones):
        nx, ny, nz = dims
        cells = bytearray(nx * ny * nz)
        for i, j, k in ones:
            cells[(k * ny + j) * nx + i] = 1
        return s.VoxelGrid((-3, 2, 5), dims, 1, cells)

    def test_one_fine_cell_sets_its_coarse_cell_and_dims_round_up(self):
        c = s.coarsen(self._grid((5, 3, 4), [(4, 2, 3)]), 2)
        self.assertEqual(tuple(c.dims), (3, 2, 2))
        self.assertEqual(tuple(c.origin_m), (-3, 2, 5))
        self.assertEqual(c.cell_m, 2)
        for idx in all_cells(c):
            self.assertEqual(cell(c, *idx), int(idx == (2, 1, 1)), idx)

    def test_factor_one_is_equal(self):
        g = self._grid((5, 3, 4), [(0, 0, 0), (4, 2, 3), (2, 1, 1)])
        c = s.coarsen(g, 1)
        self.assertEqual((tuple(c.origin_m), tuple(c.dims), c.cell_m, bytes(c.cells)),
                         (tuple(g.origin_m), tuple(g.dims), g.cell_m, bytes(g.cells)))


def small_grid(dims, ones):
    nx, ny, nz = dims
    cells = bytearray(nx * ny * nz)
    for i, j, k in ones:
        cells[(k * ny + j) * nx + i] = 1
    return s.VoxelGrid((0, 0, 0), dims, 1, cells)


class MergeBoxesTest(unittest.TestCase):

    def _assert_exact_cover(self, g, boxes):
        covered = bytearray(len(g.cells))
        nx, ny, _ = g.dims
        for i0, i1, j0, j1, k0, k1 in boxes:
            self.assertTrue(i0 < i1 and j0 < j1 and k0 < k1)
            for i, j, k in itertools.product(range(i0, i1), range(j0, j1), range(k0, k1)):
                idx = (k * ny + j) * nx + i
                self.assertEqual(g.cells[idx], 1, (i, j, k))
                self.assertEqual(covered[idx], 0, (i, j, k))
                covered[idx] = 1
        self.assertEqual(bytes(covered), bytes(g.cells))

    def test_every_order_covers_exactly_without_overlap(self):
        g = s.coarsen(s.outer_shell(s.solid_cells(arch_bsp()), s.SHELL_OPENING_M), 1)
        shapes = [g, small_grid((4, 3, 2), [(0, 0, 0), (1, 0, 0), (2, 0, 0), (0, 1, 0), (0, 2, 0),
                                            (3, 2, 1), (2, 2, 1), (0, 0, 1)])]
        for grid in shapes:
            for order in s.MERGE_ORDERS:
                with self.subTest(order=order):
                    self._assert_exact_cover(grid, s.merge_boxes(grid, order))

    def test_block_l_and_empty(self):
        block = small_grid((3, 2, 2), list(itertools.product(range(3), range(2), range(2))))
        ell = small_grid((3, 3, 1), [(0, 0, 0), (1, 0, 0), (2, 0, 0), (0, 1, 0), (0, 2, 0)])
        empty = small_grid((3, 3, 3), [])
        for order in s.MERGE_ORDERS:
            self.assertEqual(len(s.merge_boxes(block, order)), 1)
            self.assertEqual(len(s.merge_boxes(ell, order)), 2)
            self.assertEqual(s.merge_boxes(empty, order), [])

    def test_deterministic_and_order_dependent(self):
        # A 2 x 2 x 2 grid missing three cells of its top layer: the i-first order takes the
        # bottom layer whole, the k-first order starts with a column and needs more boxes.
        g = small_grid((2, 2, 2), [(0, 0, 0), (1, 0, 0), (0, 1, 0), (1, 1, 0), (0, 0, 1)])
        for order in s.MERGE_ORDERS:
            self.assertEqual(s.merge_boxes(g, order), s.merge_boxes(g, order))
        self.assertNotEqual(len(s.merge_boxes(g, (0, 1, 2))), len(s.merge_boxes(g, (2, 0, 1))))


class InteriorBoxesTest(unittest.TestCase):

    def test_solid_box_gives_its_bounds(self):
        low, high = (-1.3, -0.7, 0.1), (2.6, 1.9, 3.3)
        bsp = s.dif_bsp(dif_bytes(low, high, box_bsp_nodes(low, high)))
        boxes = s.interior_boxes(bsp)
        self.assertEqual(len(boxes), 1)
        (lo, hi), = boxes
        for g, w in zip(tuple(lo) + tuple(hi), tuple(bsp.low) + tuple(bsp.high)):
            self.assertAlmostEqual(g, w, places=6)

    def test_box_of_half_metre_extents_gives_its_bounds(self):
        low, high = (0.3, 0.3, 0.3), (0.8, 0.8, 0.8)
        bsp = s.dif_bsp(dif_bytes(low, high, box_bsp_nodes(low, high)))
        (lo, hi), = s.interior_boxes(bsp)
        for g, w in zip(tuple(lo) + tuple(hi), tuple(bsp.low) + tuple(bsp.high)):
            self.assertAlmostEqual(g, w, places=6)

    def test_arch_boxes_are_tight_and_keep_the_opening(self):
        bsp = arch_bsp()
        boxes = s.interior_boxes(bsp)
        self.assertTrue(boxes)
        planes = [sorted({lo[a] for lo, _ in ARCH_PARTS} | {hi[a] for _, hi in ARCH_PARTS})
                  for a in range(3)]
        half = s.TIGHTEN_STEP_M / 2.0
        for lo, hi in boxes:
            for a in range(3):
                self.assertLess(lo[a], hi[a])
                self.assertGreaterEqual(lo[a], bsp.low[a] - 1e-6)
                self.assertLessEqual(hi[a], bsp.high[a] + 1e-6)
                for face in (lo[a], hi[a]):
                    near_plane = any(abs(face - f32(p)) <= half + 1e-6 for p in planes[a])
                    # A seam between two boxes of a solid region is no boundary.
                    seam = any(abs(face - o[a]) < 1e-6 for ob in boxes for o in ob if ob != (lo, hi))
                    self.assertTrue(near_plane or seam, (a, face, lo, hi))

        olo, ohi = OPENING_CELLS
        for x in frange(olo[0] + 0.1, ohi[0] - 0.1, 0.5):
            for y in frange(-3.0, 3.0, 0.5):
                for z in frange(olo[2] + 0.1, ohi[2] - 0.1, 0.5):
                    for lo, hi in boxes:
                        self.assertFalse(strictly_inside((x, y, z), lo, hi), ((x, y, z), lo, hi))

        for p in itertools.product(frange(-7.25, 7.25, 0.1), frange(-2.65, 2.65, 0.1),
                                   frange(0.35, 12.65, 0.1)):
            if s.point_solid(bsp, p):
                self.assertTrue(any(inside(p, lo, hi, 1e-6) for lo, hi in boxes), p)

    def test_count_is_at_most_the_best_merge(self):
        bsp = arch_bsp()
        coarse = s.coarsen(s.outer_shell(s.solid_cells(bsp), s.SHELL_OPENING_M), s.SHELL_CELL_M)
        best = min(len(s.merge_boxes(coarse, o)) for o in s.MERGE_ORDERS)
        self.assertLessEqual(len(s.interior_boxes(bsp)), best)


class InteriorShapeTest(unittest.TestCase):

    def test_boxes_match_interior_boxes(self):
        bsp = arch_bsp()
        boxes, dropped = s.interior_shape(bsp, s.SHELL_CELL_M, s.SHELL_OPENING_M)
        self.assertEqual(boxes, s.interior_boxes(bsp))
        self.assertEqual(dropped, 0)

    def test_solid_box_gives_its_bounds_and_drops_nothing(self):
        low, high = (-1.3, -0.7, 0.1), (2.6, 1.9, 3.3)
        bsp = s.dif_bsp(dif_bytes(low, high, box_bsp_nodes(low, high)))
        (box,), dropped = s.interior_shape(bsp, s.SHELL_CELL_M, s.SHELL_OPENING_M)
        self.assertEqual(dropped, 0)
        for g, w in zip(tuple(box[0]) + tuple(box[1]), tuple(bsp.low) + tuple(bsp.high)):
            self.assertAlmostEqual(g, w, places=6)

    def test_detached_smaller_solid_is_dropped_and_counted(self):
        big = ((-10.3, -4.3, 0.3), (-2.3, 4.3, 8.3))
        small = ((6.3, -1.3, 0.3), (9.3, 1.3, 3.3))
        low, high = (-10.3, -4.3, 0.3), (9.3, 4.3, 8.3)
        bsp = s.dif_bsp(dif_bytes(low, high, union_nodes((big, small))))
        boxes, dropped = s.interior_shape(bsp, s.SHELL_CELL_M, s.SHELL_OPENING_M)
        self.assertGreaterEqual(dropped, 1)
        self.assertTrue(boxes)
        for lo, hi in boxes:
            self.assertTrue(inside(lo, *big, 1e-6) and inside(hi, *big, 1e-6), (lo, hi))
        for p in itertools.product(frange(-10.25, -2.35, 0.2), frange(-4.25, 4.25, 0.2),
                                   frange(0.35, 8.25, 0.2)):
            self.assertTrue(any(inside(p, lo, hi, 1e-6) for lo, hi in boxes), p)
        self.assertEqual(boxes, s.interior_boxes(bsp))

    def test_neighbouring_boxes_share_their_seams(self):
        boxes = s.interior_boxes(arch_bsp())
        half = s.TIGHTEN_STEP_M / 2.0
        for (alo, ahi), (blo, bhi) in itertools.permutations(boxes, 2):
            for a in range(3):
                others = [o for o in range(3) if o != a]
                overlap = all(min(ahi[o], bhi[o]) - max(alo[o], blo[o]) > 1e-6 for o in others)
                gap = blo[a] - ahi[a]
                if overlap and -1e-6 < gap <= half:
                    # Face to face within half a step: one shared plane, no slit.
                    self.assertAlmostEqual(gap, 0.0, places=6, msg=((alo, ahi), (blo, bhi), a))

    def test_kept_boxes_form_one_connected_group(self):
        boxes = s.interior_boxes(arch_bsp())
        eps = 1e-6

        def touch(p, q):
            gaps = [max(p[0][a], q[0][a]) - min(p[1][a], q[1][a]) for a in range(3)]
            return all(g <= eps for g in gaps) and sum(g < -eps for g in gaps) >= 1  # face or edge, not corner
        seen, todo = {0}, [0]
        while todo:
            i = todo.pop()
            for j in range(len(boxes)):
                if j not in seen and touch(boxes[i], boxes[j]):
                    seen.add(j)
                    todo.append(j)
        self.assertEqual(len(seen), len(boxes))


# --- outer shell, merge and tightening as public steps ---

def convex_nodes(planes):
    """InteriorBsp nodes of one convex solid: each (nx, ny, nz, d) outward plane in a chain whose
    front is empty and whose back goes on, the last back solid."""
    count = len(planes)
    return tuple(tuple(p) + (s.EMPTY_LEAF, i + 1 if i + 1 < count else s.SOLID_LEAF)
                 for i, p in enumerate(planes))


def hollow_box_bsp():
    """A closed hollow box: six 1 m walls around the cavity [-3, 3]^3."""
    o, i = 4.0, 3.0
    walls = (((-o, -o, -o), (-i, o, o)), ((i, -o, -o), (o, o, o)),
             ((-i, -o, -o), (i, -i, o)), ((-i, i, -o), (i, o, o)),
             ((-i, -i, -o), (i, i, -i)), ((-i, -i, i), (i, i, o)))
    return s.dif_bsp(dif_bytes((-o, -o, -o), (o, o, o), union_nodes(walls)))


def shared_faces(box, others):
    faces = set()
    for other in others:
        if other == box:
            continue
        for a in range(3):
            rest = [b for b in range(3) if b != a]
            if not all(min(box[1][b], other[1][b]) - max(box[0][b], other[0][b]) > 1e-6
                       for b in rest):
                continue
            if abs(box[0][a] - other[1][a]) <= 1e-6:
                faces.add((a, 0))
            if abs(box[1][a] - other[0][a]) <= 1e-6:
                faces.add((a, 1))
    return faces


def tightened_merge(bsp):
    """The documented identity's right side, before the connected-group step."""
    sh = s.interior_shell(bsp)
    merged = s.merged_boxes(sh)
    result = []
    for m in merged:
        t = s.tighten_box(sh, m, kept_faces=tuple(shared_faces(m, merged)))
        if t is None:
            continue
        lo = tuple(max(t[0][a], bsp.low[a]) for a in range(3))
        hi = tuple(min(t[1][a], bsp.high[a]) for a in range(3))
        if all(lo[a] < hi[a] for a in range(3)):
            result.append((lo, hi))
    return result


def slanted_block():
    """[0, 4]^3 whose +x side is a plane turned 10 degrees about z (no axis plane there)."""
    c, sn = math.cos(math.radians(10.0)), math.sin(math.radians(10.0))
    planes = [(-1.0, 0.0, 0.0, 0.0), (c, sn, 0.0, -(c * 3.3 + sn * 2.0)),
              (0.0, -1.0, 0.0, 0.0), (0.0, 1.0, 0.0, -4.0),
              (0.0, 0.0, -1.0, 0.0), (0.0, 0.0, 1.0, -4.0)]
    return s.dif_bsp(dif_bytes((0.0, 0.0, 0.0), (4.0, 4.0, 4.0), convex_nodes(planes)))


class InteriorShellTest(unittest.TestCase):

    def test_inside_of_a_closed_hollow_box_is_shell_solid_but_not_raw_solid(self):
        sh = s.interior_shell(hollow_box_bsp())
        for p in ((0.0, 0.0, 0.0), (1.5, -1.5, 0.5)):
            self.assertFalse(s.point_solid(sh.bsp, p), p)
            self.assertTrue(s.shell_solid(sh, p), p)

    def test_point_in_an_arch_opening_is_neither(self):
        sh = s.interior_shell(arch_bsp())
        p = (0.0, 0.0, 5.0)
        self.assertFalse(s.point_solid(sh.bsp, p))
        self.assertFalse(s.shell_solid(sh, p))

    def test_shell_solid_holds_on_every_raw_solid_point(self):
        bsp = arch_bsp()
        sh = s.interior_shell(bsp)
        for p in itertools.product(frange(-7.2, 7.2, 0.4), frange(-2.6, 2.6, 0.4),
                                   frange(0.4, 12.6, 0.4)):
            if s.point_solid(bsp, p):
                self.assertTrue(s.shell_solid(sh, p), p)

    def test_outside_the_bounds_is_not_shell_solid(self):
        sh = s.interior_shell(hollow_box_bsp())
        self.assertFalse(s.shell_solid(sh, (0.0, 0.0, 4.5)))


class MergedBoxesTightenTest(unittest.TestCase):

    def _same_boxes(self, got, want):
        def key(b):
            return tuple(round(v, 6) for v in tuple(b[0]) + tuple(b[1]))
        self.assertEqual(sorted(map(key, got)), sorted(map(key, want)))

    def test_identity_on_a_box(self):
        low, high = (-1.3, -0.7, 0.1), (2.6, 1.9, 3.3)
        bsp = s.dif_bsp(dif_bytes(low, high, box_bsp_nodes(low, high)))
        self._same_boxes(s.interior_boxes(bsp), tightened_merge(bsp))

    def test_identity_on_an_arch(self):
        bsp = arch_bsp()
        self._same_boxes(s.interior_boxes(bsp), tightened_merge(bsp))

    def test_merged_boxes_do_not_overlap(self):
        boxes = s.merged_boxes(s.interior_shell(arch_bsp()))
        self.assertTrue(boxes)
        for i, a in enumerate(boxes):
            for b in boxes[i + 1:]:
                self.assertFalse(all(min(a[1][k], b[1][k]) > max(a[0][k], b[0][k])
                                     for k in range(3)), (a, b))

    def _face(self, box=((0.0, 0.0, 0.0), (4.0, 4.0, 4.0)), snaps=((), (), ())):
        sh = s.interior_shell(slanted_block())
        return s.tighten_box(sh, box, snaps=snaps)[1][0]

    def test_snap_within_half_a_step_is_taken(self):
        f = self._face()
        target = f + 0.4 * s.TIGHTEN_STEP_M
        self.assertAlmostEqual(self._face(snaps=((target,), (), ())), target, places=9)

    def test_snap_beyond_half_a_step_is_not_taken(self):
        f = self._face()
        self.assertAlmostEqual(self._face(snaps=((f + 0.6 * s.TIGHTEN_STEP_M,), (), ())), f,
                               places=9)

    def test_snap_beyond_the_input_extent_is_never_taken(self):
        f = self._face()
        box = ((0.0, 0.0, 0.0), (f + 0.05 * s.TIGHTEN_STEP_M, 4.0, 4.0))
        self.assertAlmostEqual(self._face(box, ((f + 0.3 * s.TIGHTEN_STEP_M,), (), ())), f,
                               places=9)

    def test_box_without_a_solid_point_gives_none(self):
        sh = s.interior_shell(arch_bsp())
        empty = ((-3.0, -2.0, 3.0), (3.0, 2.0, 7.0))  # inside the opening
        self.assertFalse(s.holds_solid(sh, empty))
        self.assertIsNone(s.tighten_box(sh, empty))

    def test_excluded_box_removes_its_points(self):
        low, high = (0.0, 0.0, 0.0), (4.0, 4.0, 4.0)
        sh = s.interior_shell(s.dif_bsp(dif_bytes(low, high, box_bsp_nodes(low, high))))
        box = ((1.0, 1.0, 1.0), (3.0, 3.0, 3.0))
        self.assertTrue(s.holds_solid(sh, box))
        self.assertFalse(s.holds_solid(sh, box, (((0.5, 0.5, 0.5), (3.5, 3.5, 3.5)),)))
        self.assertIsNone(s.tighten_box(sh, box, (((0.5, 0.5, 0.5), (3.5, 3.5, 3.5)),)))

    def test_kept_face_stays(self):
        bsp = slanted_block()
        sh = s.interior_shell(bsp)
        box = ((0.0, 0.0, 0.0), (4.0, 4.0, 4.0))
        self.assertLess(s.tighten_box(sh, box)[1][0], 4.0)
        self.assertEqual(s.tighten_box(sh, box, kept_faces=((0, 1),))[1][0], 4.0)


if __name__ == "__main__":
    unittest.main()
