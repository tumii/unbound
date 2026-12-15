#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/mesh_fit.py, from its docstrings, on synthetic triangle meshes."""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import interior_fit
import mesh_fit as mf
import mesh_solid

BOX_LO, BOX_HI = (15.3, 17.3, 26.3), (25.3, 23.3, 30.3)
SLAB_LO, SLAB_HI = (15.3, 20.1, 26.3), (25.3, 20.5, 30.3)


def box_tris(lo, hi, yaw_deg=0.0, pivot=None):
    """The 12 outward triangles of the box lo..hi, turned yaw_deg about z through pivot (default:
    the box centre)."""
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    px, py = pivot if pivot is not None else ((x0 + x1) / 2.0, (y0 + y1) / 2.0)
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))

    def v(x, y, z):
        dx, dy = x - px, y - py
        return (px + c * dx - s * dy, py + s * dx + c * dy, z)

    p = [v(x, y, z) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
    quads = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
    tris = []
    for a, b, cc, d in quads:
        tris += [(p[a], p[b], p[cc]), (p[a], p[cc], p[d])]
    return tris


def quad_tris(x0, x1, y0, y1, z):
    """An open horizontal square sheet at height z."""
    a, b, c, d = (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)
    return [(a, b, c), (a, c, d)]


def prism_tris(centre, radius, height, sides):
    """A closed vertical prism with `sides` faces, base at centre z."""
    cx, cy, cz = centre
    ring = [(cx + radius * math.cos(2 * math.pi * k / sides),
             cy + radius * math.sin(2 * math.pi * k / sides)) for k in range(sides)]
    bot, top = (cx, cy, cz), (cx, cy, cz + height)
    tris = []
    for k in range(sides):
        (ax, ay), (bx, by) = ring[k], ring[(k + 1) % sides]
        a0, b0, a1, b1 = (ax, ay, cz), (bx, by, cz), (ax, ay, cz + height), (bx, by, cz + height)
        tris += [(a0, b0, b1), (a0, b1, a1), (bot, b0, a0), (top, a1, b1)]
    return tris


def room_tris():
    """A 12 x 12 x 6 m room at the origin: 1 m floor, roof and walls, as adjoining closed boxes,
    with one 2 m wide, 3 m high doorway in the x = 0 wall."""
    boxes = [((0, 0, 0), (12, 12, 1)), ((0, 0, 5), (12, 12, 6)),
             ((0, 0, 1), (12, 1, 5)), ((0, 11, 1), (12, 12, 5)),
             ((11, 1, 1), (12, 11, 5)),
             ((0, 1, 1), (1, 5, 5)), ((0, 7, 1), (1, 11, 5)), ((0, 5, 4), (1, 7, 5))]
    tris = []
    for lo, hi in boxes:
        tris += box_tris(tuple(map(float, lo)), tuple(map(float, hi)))
    return tris


def cell_box(i, j, k):
    return {(a, b, c) for a in i for b in j for c in k}


def piece_holds(piece, p, tol=1e-6):
    """Whether point p lies strictly inside the documented solid of a FitPiece."""
    cx, cy, cz = piece.centre
    yaw = math.radians(piece.yaw_deg)
    dx, dy = p[0] - cx, p[1] - cy
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    hu, hv, hz = piece.half
    t = (p[2] - (cz - hz)) / (2.0 * hz)
    if not tol < t * 2.0 * hz < 2.0 * hz - tol:
        return False
    if piece.kind == "frustum":
        r = piece.bottom_radius + t * (piece.top_radius - piece.bottom_radius)
        return math.hypot(dx, dy) < r - tol
    if piece.kind == "tapered":
        nu, pu, nv, pv = piece.top_inset
        return (-hu + t * nu + tol < u < hu - t * pu - tol
                and -hv + t * nv + tol < v < hv - t * pv - tol)
    inside = -hu + tol < u < hu - tol and -hv + tol < v < hv - tol
    if piece.kind == "wedge":
        return inside and t < (u + hu) / (2.0 * hu)
    return inside


class MeshComponentsTest(unittest.TestCase):

    def test_closed_box_is_one_closed_component(self):
        box = box_tris(BOX_LO, BOX_HI)
        self.assertEqual(mf.mesh_components(box), ([box], []))

    def test_open_quad_is_one_open_component(self):
        quad = quad_tris(0.0, 1.0, 0.0, 1.0, 0.0)
        self.assertEqual(mf.mesh_components(quad), ([], [quad]))

    def test_disjoint_boxes_are_two_closed_components_in_input_order(self):
        a = box_tris((0.0, 0.0, 0.0), (2.0, 2.0, 2.0))
        b = box_tris((5.0, 0.0, 0.0), (7.0, 2.0, 2.0))
        self.assertEqual(mf.mesh_components(a + b), ([a, b], []))
        self.assertEqual(mf.mesh_components(b + a), ([b, a], []))

    def test_box_missing_a_triangle_is_open(self):
        box = box_tris(BOX_LO, BOX_HI)[1:]
        self.assertEqual(mf.mesh_components(box), ([], [box]))

    def test_points_within_half_a_millimetre_weld(self):
        offsets = (0.0004, -0.0004, 0.0003, -0.0002)
        box = box_tris((1.0, 2.0, 3.0), (4.0, 6.0, 5.0))
        jittered = [tuple(tuple(c + offsets[(t + q + a) % 4] for a, c in enumerate(pt))
                          for q, pt in enumerate(tri)) for t, tri in enumerate(box)]
        closed, open_ = mf.mesh_components(jittered)
        self.assertEqual(open_, [])
        self.assertEqual(closed, [jittered])

    def test_boxes_sharing_only_a_vertex_are_two_components(self):
        a = box_tris((0.0, 0.0, 0.0), (2.0, 2.0, 2.0))
        b = box_tris((2.0, 2.0, 2.0), (4.0, 4.0, 4.0))
        closed, open_ = mf.mesh_components(a + b)
        self.assertEqual(open_, [])
        self.assertEqual(closed, [a, b])

    def test_empty_input(self):
        self.assertEqual(mf.mesh_components([]), ([], []))


class ParityCellsTest(unittest.TestCase):

    def test_box_off_the_lattice(self):
        self.assertEqual(mf.parity_cells(box_tris(BOX_LO, BOX_HI)),
                         cell_box(range(15, 25), range(17, 23), range(26, 30)))

    def test_box_on_the_lattice(self):
        self.assertEqual(mf.parity_cells(box_tris((15.0, 17.0, 28.0), (25.0, 23.0, 32.0))),
                         cell_box(range(15, 25), range(17, 23), range(28, 32)))

    def test_thin_slab_gives_no_cell(self):
        self.assertEqual(set(mf.parity_cells(box_tris(SLAB_LO, SLAB_HI))), set())

    def test_yawed_box_cells_have_their_centre_inside(self):
        lo, hi = (0.3, 0.3, 0.3), (10.3, 6.3, 4.3)
        cells = mf.parity_cells(box_tris(lo, hi, yaw_deg=45.0))
        self.assertTrue(cells)
        cx, cy = 5.3, 3.3
        c = s = math.sqrt(0.5)
        for i, j, k in cells:
            dx, dy = i + 0.5 - cx, j + 0.5 - cy
            u, v = c * dx + s * dy, -s * dx + c * dy
            with self.subTest(cell=(i, j, k)):
                self.assertLessEqual(abs(u), 5.0)
                self.assertLessEqual(abs(v), 3.0)
                self.assertTrue(lo[2] <= k + 0.5 <= hi[2])


class SegCellsTest(unittest.TestCase):

    def test_slab_gives_its_one_cell_layer(self):
        self.assertEqual(mf.seg_cells(box_tris(SLAB_LO, SLAB_HI)),
                         cell_box(range(15, 25), [20], range(26, 30)))

    def test_parity_cells_are_seg_cells(self):
        for tris in (box_tris(BOX_LO, BOX_HI), box_tris(BOX_LO, BOX_HI, yaw_deg=30.0),
                     prism_tris((0.4, 0.2, 0.3), 4.0, 8.0, 24)):
            with self.subTest():
                self.assertLessEqual(set(mf.parity_cells(tris)), set(mf.seg_cells(tris)))

    def test_box_adds_at_most_one_layer_beyond_each_face(self):
        box = box_tris(BOX_LO, BOX_HI)
        seg = set(mf.seg_cells(box))
        self.assertLessEqual(set(mf.parity_cells(box)), seg)
        self.assertLessEqual(seg, cell_box(range(14, 26), range(16, 24), range(25, 31)))


class MeshCellsTest(unittest.TestCase):

    def test_closed_box_gives_its_parity_cells(self):
        box = box_tris(BOX_LO, BOX_HI)
        self.assertEqual(set(mf.mesh_cells(box)), set(mf.parity_cells(box)))

    def test_open_quad_gives_its_surface_cells(self):
        quad = quad_tris(0.3, 6.3, 0.3, 4.3, 2.4)
        self.assertEqual(set(mf.mesh_cells(quad)), set(mesh_solid.surface_cells(quad)))

    def test_two_open_sheets_give_both_layers_and_nothing_between(self):
        low = quad_tris(0.3, 6.3, 0.3, 4.3, 2.4)
        high = quad_tris(0.3, 6.3, 0.3, 4.3, 11.4)
        cells = set(mf.mesh_cells(low + high))
        self.assertEqual(cells, set(mesh_solid.surface_cells(low)) | set(mesh_solid.surface_cells(high)))
        self.assertFalse(any(3 <= k <= 10 for _i, _j, k in cells))

    def test_thin_wall_on_a_box_keeps_cells_in_its_centre_column(self):
        base = box_tris((0.0, 0.0, 0.0), (10.0, 10.0, 4.0))
        wall = box_tris((4.8, 0.0, 4.0), (5.2, 10.0, 10.0))
        cells = set(mf.mesh_cells(base + wall))
        self.assertTrue(any((5, 5, k) in cells for k in range(4, 10)), sorted(cells))

    def test_slab_alone_gives_its_seg_cells(self):
        slab = box_tris(SLAB_LO, SLAB_HI)
        self.assertEqual(set(mf.mesh_cells(slab)), set(mf.seg_cells(slab)))


class FitWorldTest(unittest.TestCase):

    def one_box(self, tris):
        pieces = mf.fit_world([tris], [])
        self.assertEqual(len(pieces), 1, pieces)
        p = pieces[0]
        self.assertEqual(p.kind, "box")
        for got, want in zip(sorted(p.half), (2.0, 3.0, 5.0)):
            self.assertAlmostEqual(got, want, delta=0.25, msg=p)
        return p

    def test_empty_groups_give_no_piece(self):
        self.assertEqual(mf.fit_world([], []), [])

    def test_box_on_the_lattice_gives_one_box(self):
        self.one_box(box_tris((15.0, 17.0, 28.0), (25.0, 23.0, 32.0)))

    def test_box_off_the_lattice_gives_one_box(self):
        self.one_box(box_tris(BOX_LO, BOX_HI))

    def test_box_at_45_degrees_gives_one_box_in_its_yaw(self):
        p = self.one_box(box_tris(BOX_LO, BOX_HI, yaw_deg=45.0))
        self.assertAlmostEqual(p.yaw_deg % 90.0, 45.0, delta=0.5)

    def assert_yawed_wall(self, yaw, thickness):
        cx, cy, cz = 100.3, 200.7, 50.4
        lo = (cx - 10.0, cy - thickness / 2.0, cz - 3.0)
        hi = (cx + 10.0, cy + thickness / 2.0, cz + 3.0)
        pieces = mf.fit_world([box_tris(lo, hi, yaw_deg=yaw)], [])
        self.assertEqual(len(pieces), 1, pieces)
        p = pieces[0]
        self.assertEqual(p.kind, "box")
        d = (p.yaw_deg - yaw) % 90.0
        self.assertLessEqual(min(d, 90.0 - d), 0.5, p)
        horizontal = sorted(p.half[:2])
        for got, want in zip(horizontal + [p.half[2]], sorted((10.0, thickness / 2.0)) + [3.0]):
            self.assertAlmostEqual(got, want, delta=0.5, msg=p)

    def test_wall_turned_30_degrees_two_metres_thick_gives_one_box_in_its_yaw(self):
        self.assert_yawed_wall(30.0, 2.0)

    def test_wall_turned_15_degrees_four_metres_thick_gives_one_box_in_its_yaw(self):
        self.assert_yawed_wall(15.0, 4.0)

    def test_wall_turned_60_degrees_three_metres_thick_gives_one_box_in_its_yaw(self):
        self.assert_yawed_wall(60.0, 3.0)

    def test_thin_slab_gives_one_thin_piece(self):
        pieces = mf.fit_world([box_tris(SLAB_LO, SLAB_HI)], [])
        self.assertEqual(len(pieces), 1, pieces)
        self.assertLessEqual(min(pieces[0].half), 0.7)

    def test_two_open_sheets_give_two_thin_pieces(self):
        sheets = quad_tris(0.3, 10.3, 0.3, 8.3, 2.4) + quad_tris(0.3, 10.3, 0.3, 8.3, 11.4)
        pieces = mf.fit_world([sheets], [])
        self.assertEqual(len(pieces), 2, pieces)
        for p in pieces:
            self.assertLessEqual(min(p.half), 0.7, p)

    def test_box_straddling_a_tile_core_edge_gives_one_piece(self):
        anchor = box_tris((0.0, 60.0, 0.0), (4.0, 64.0, 4.0))   # X0 = 0
        edge = mf.TILE_CORE_M
        lo, hi = (edge - 4.7, 0.3, 0.3), (edge + 5.3, 6.3, 4.3)  # across x = X0 + TILE_CORE_M
        pieces = mf.fit_world([anchor, box_tris(lo, hi)], [])
        inside = [p for p in pieces
                  if all(lo[a] <= p.centre[a] <= hi[a] for a in range(3))]
        self.assertEqual(len(inside), 1, pieces)
        self.assertEqual(len(pieces), 2, pieces)

    def test_round_prism_gives_one_frustum(self):
        pieces = mf.fit_world([prism_tris((0.4, 0.2, 0.3), 4.0, 8.0, 24)], [])
        self.assertEqual(len(pieces), 1, pieces)
        self.assertEqual(pieces[0].kind, "frustum")

    def test_open_box_keeps_a_room_with_a_doorway_open(self):
        centre = (6.0, 6.0, 3.0)
        pieces = mf.fit_world([room_tris()], [], open_boxes=[((-1.0, -1.0, -1.0), (13.0, 13.0, 7.0))],
                              open_cell=lambda _c: True)
        self.assertTrue(pieces)
        self.assertFalse(any(piece_holds(p, centre) for p in pieces), pieces)

    def test_far_shell_fills_a_room_with_a_small_doorway(self):
        pieces = mf.fit_world([room_tris()], [], open_boxes=())
        self.assertTrue(any(piece_holds(p, (6.0, 6.0, 3.0)) for p in pieces), pieces)

    def test_repeated_calls_give_equal_output(self):
        groups = [box_tris(BOX_LO, BOX_HI, yaw_deg=30.0), room_tris()]
        self.assertEqual(mf.fit_world(groups, []), mf.fit_world(groups, []))


def tapered(centre, yaw, inset=(1.0, 2.0, 3.0, 4.0)):
    return interior_fit.FitPiece("tapered", centre, (5.0, 6.0, 2.0), yaw, top_inset=inset)


class ImagePieceTest(unittest.TestCase):
    O = (10.0, -4.0)

    def assert_piece(self, got, want):
        self.assertEqual(got.kind, want.kind)
        for name in ("centre", "half", "top_inset"):
            for g, w in zip(getattr(got, name), getattr(want, name)):
                self.assertAlmostEqual(g, w, places=9, msg=name)
        for name in ("yaw_deg", "bottom_radius", "top_radius"):
            self.assertAlmostEqual(getattr(got, name), getattr(want, name), places=9, msg=name)

    def test_point_turns_the_yaw_half_a_turn_and_reflects_the_centre(self):
        self.assert_piece(mf.image_piece(tapered((13.0, 1.0, 7.0), 30.0), "point", self.O),
                          tapered((7.0, -9.0, 7.0), -150.0))
        self.assert_piece(mf.image_piece(tapered((13.0, 1.0, 7.0), 180.0), "point", self.O),
                          tapered((7.0, -9.0, 7.0), 0.0))

    def test_mirror_x(self):
        self.assert_piece(mf.image_piece(tapered((13.0, 1.0, 7.0), 30.0), "mirror_x", self.O),
                          tapered((7.0, 1.0, 7.0), 150.0, (1.0, 2.0, 4.0, 3.0)))

    def test_mirror_y(self):
        self.assert_piece(mf.image_piece(tapered((13.0, 1.0, 7.0), 30.0), "mirror_y", self.O),
                          tapered((13.0, -9.0, 7.0), -30.0, (1.0, 2.0, 4.0, 3.0)))

    def test_frustum_keeps_yaw_zero_and_its_radii(self):
        f = interior_fit.FitPiece("frustum", (13.0, 1.0, 7.0), (4.0, 4.0, 3.0), 0.0,
                                  bottom_radius=4.0, top_radius=2.5)
        for mode in ("point", "mirror_x", "mirror_y"):
            with self.subTest(mode=mode):
                g = mf.image_piece(f, mode, self.O)
                self.assertEqual(g.kind, "frustum")
                self.assertAlmostEqual(g.yaw_deg, 0.0)
                self.assertAlmostEqual(g.bottom_radius, 4.0)
                self.assertAlmostEqual(g.top_radius, 2.5)

    def test_twice_is_the_identity(self):
        p = tapered((13.0, 1.0, 7.0), 37.5)
        for mode in ("point", "mirror_x", "mirror_y"):
            with self.subTest(mode=mode):
                self.assert_piece(mf.image_piece(mf.image_piece(p, mode, self.O), mode, self.O), p)

    def test_unknown_mode_raises(self):
        with self.assertRaises(ValueError):
            mf.image_piece(tapered((0.0, 0.0, 0.0), 0.0), "rotate", self.O)


if __name__ == "__main__":
    unittest.main()
