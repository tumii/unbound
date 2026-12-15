#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/interior_fit.py, from its docstrings, on synthetic BSPs written through
interior_bytes_testlib."""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import interior_fit as f
import interior_slabs
import interior_solid
from interior_bytes_testlib import dif_bytes

EMPTY, SOLID = -1, -2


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


def union_nodes(convexes, inside=SOLID, outside=EMPTY):
    """BSP nodes of the union of convex solids (each a list of outward planes): a point in front
    of any plane of one convex goes on to the next convex, behind all of them it is `inside`."""
    nodes = []
    starts = []
    for planes in convexes:
        starts.append(len(nodes))
        nodes.extend(list(p) for p in planes)
    for c, planes in enumerate(convexes):
        nxt = starts[c + 1] if c + 1 < len(convexes) else outside
        for i in range(len(planes)):
            index = starts[c] + i
            back = index + 1 if i + 1 < len(planes) else inside
            nodes[index] += [nxt, back]
    return nodes


def bsp(low, high, nodes):
    return interior_solid.dif_bsp(dif_bytes(low, high, [tuple(n) for n in nodes]))


def shell(b):
    return interior_solid.interior_shell(b)


def box_bsp(low, high):
    return bsp(low, high, union_nodes([box_planes(low, high)]))


def pyramid_bsp(half=6.0, height=8.0):
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0))]
    for ex, ey in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        planes.append(plane_through((height * ex, height * ey, half), (half * ex, half * ey, 0.0)))
    return bsp((-half, -half, 0.0), (half, half, height), union_nodes([planes]))


def inverted_pyramid_bsp(bottom=2.0, top=6.0, height=8.0):
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 0.0, 1.0), (0.0, 0.0, height))]
    for ex, ey in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        planes.append(plane_through((height * ex, height * ey, -(top - bottom)),
                                    (bottom * ex, bottom * ey, 0.0)))
    return bsp((-top, -top, 0.0), (top, top, height), union_nodes([planes]))


# Two pillars and a lintel: the opening is x in (-4, 4), z in (0, 10), through y.
ARCH_PARTS = [((-8.0, -3.0, 0.0), (-4.0, 3.0, 13.0)), ((4.0, -3.0, 0.0), (8.0, 3.0, 13.0)),
              ((-4.0, -3.0, 10.0), (4.0, 3.0, 13.0))]
ARCH_MIDDLE = (0.0, 0.0, 5.0)


def arch_bsp():
    return bsp((-8.0, -3.0, 0.0), (8.0, 3.0, 13.0), union_nodes([box_planes(*p) for p in ARCH_PARTS]))


def yawed_box_bsp(yaw_deg, half):
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, -half[2])),
              plane_through((0.0, 0.0, 1.0), (0.0, 0.0, half[2]))]
    for (ux, uy), h in (((c, s), half[0]), ((-s, c), half[1])):
        for sign in (-1.0, 1.0):
            planes.append(plane_through((sign * ux, sign * uy, 0.0), (sign * ux * h, sign * uy * h, 0.0)))
    ex = abs(c) * half[0] + abs(s) * half[1]
    ey = abs(s) * half[0] + abs(c) * half[1]
    return bsp((-ex, -ey, -half[2]), (ex, ey, half[2]), union_nodes([planes]))


def cylinder_bsp(radius=6.0, height=6.0, sides=24):
    planes = [plane_through((0.0, 0.0, -1.0), (0.0, 0.0, 0.0)),
              plane_through((0.0, 0.0, 1.0), (0.0, 0.0, height))]
    for i in range(sides):
        a = 2.0 * math.pi * i / sides
        planes.append(plane_through((math.cos(a), math.sin(a), 0.0),
                                    (radius * math.cos(a), radius * math.sin(a), 0.0)))
    return bsp((-radius, -radius, 0.0), (radius, radius, height), union_nodes([planes]))


def hollow_bsp(outer, room):
    """A solid box `outer` with the closed empty box `room` inside it."""
    room_planes = box_planes(*room)
    outer_start = len(room_planes)
    nodes = []
    for i, p in enumerate(room_planes):
        back = i + 1 if i + 1 < len(room_planes) else EMPTY
        nodes.append(list(p) + [outer_start, back])
    for i, p in enumerate(box_planes(*outer)):
        back = outer_start + i + 1 if i + 1 < 6 else SOLID
        nodes.append(list(p) + [EMPTY, back])
    return bsp(outer[0], outer[1], nodes)


def cell_index(grid, i, j, k):
    return (k * grid.dims[1] + j) * grid.dims[0] + i


def cell_centre(grid, index):
    nx, ny = grid.dims[0], grid.dims[1]
    i, j, k = index % nx, (index // nx) % ny, index // (nx * ny)
    return tuple(grid.origin_m[a] + (c + 0.5) * grid.cell_m for a, c in enumerate((i, j, k)))


def cell_of(grid, p):
    return cell_index(grid, *(math.floor(p[a] - grid.origin_m[a]) for a in range(3)))


def piece_holds(piece, p, tol=1e-6):
    """Whether point p lies strictly inside the documented solid of a FitPiece."""
    cx, cy, cz = piece.centre
    yaw = math.radians(piece.yaw_deg)
    dx, dy = p[0] - cx, p[1] - cy
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    hu, hv, hz = piece.half
    t = (p[2] - (cz - hz)) / (2.0 * hz)  # 0 at the bottom, 1 at the top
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


class OpenFlagSpaceTest(unittest.TestCase):

    ROOM = ((-1.0, -1.0, 1.0), (2.0, 2.0, 4.0))   # a closed 3 x 3 x 3 m room
    OUTER = ((-4.0, -4.0, 0.0), (5.0, 5.0, 7.0))
    FLOOR_POINT = (0.5, 0.5, 1.0)

    @classmethod
    def setUpClass(cls):
        cls.sh = shell(hollow_bsp(cls.OUTER, cls.ROOM))

    def room_cells(self, grid, room):
        lo, hi = room
        return {cell_index(grid, i - grid.origin_m[0], j - grid.origin_m[1], k - grid.origin_m[2])
                for i in range(int(lo[0]), int(hi[0])) for j in range(int(lo[1]), int(hi[1]))
                for k in range(int(lo[2]), int(hi[2]))}

    def test_no_points_return_the_same_shell(self):
        self.assertIs(f.open_flag_space(self.sh, ()), self.sh)
        self.assertEqual(f.flag_space_cells(self.sh, ()), set())

    def test_closed_room_holding_the_point_is_opened(self):
        room = self.room_cells(self.sh.shell, self.ROOM)
        self.assertEqual(len(room), 27)
        for c in room:  # precondition of the case: the closed room is filled in the shell
            self.assertEqual(self.sh.raw.cells[c], 0)
            self.assertEqual(self.sh.shell.cells[c], 1)
        opened = f.open_flag_space(self.sh, [self.FLOOR_POINT])
        self.assertEqual({c for c in room if opened.shell.cells[c] == 0}, room)
        changed = {c for c in range(len(opened.shell.cells))
                   if opened.shell.cells[c] != self.sh.shell.cells[c]}
        self.assertEqual(changed, room)
        self.assertEqual(f.flag_space_cells(self.sh, [self.FLOOR_POINT]), room)

    def test_raw_solid_cells_never_change(self):
        opened = f.open_flag_space(self.sh, [self.FLOOR_POINT])
        self.assertIs(opened.raw, self.sh.raw)
        self.assertIs(opened.bsp, self.sh.bsp)
        for c, solid in enumerate(self.sh.raw.cells):
            if solid:
                self.assertEqual(opened.shell.cells[c], 1)

    def test_raw_solid_seed_opens_nothing(self):
        in_wall = (0.5, 0.5, 4.5)   # the seed (z + 1 m) lies in the roof slab
        self.assertEqual(self.sh.raw.cells[cell_of(self.sh.raw, (0.5, 0.5, 5.5))], 1)
        self.assertEqual(f.flag_space_cells(self.sh, [in_wall]), set())
        self.assertEqual(f.open_flag_space(self.sh, [in_wall]).shell.cells, self.sh.shell.cells)

    def test_cells_beyond_the_radius_and_height_stay_filled(self):
        room = ((-1.0, -1.0, 1.0), (14.0, 2.0, 18.0))
        sh = shell(hollow_bsp(((-3.0, -3.0, 0.0), (16.0, 4.0, 20.0)), room))
        p = (0.5, 0.5, 1.0)
        cells = f.flag_space_cells(sh, [p])
        opened = f.open_flag_space(sh, [p])
        self.assertTrue(cells)
        beyond = 0
        for c in self.room_cells(sh.shell, room):
            x, y, z = cell_centre(sh.shell, c)
            within = (math.hypot(x - p[0], y - p[1]) <= f.FLAG_OPEN_RADIUS_M
                      and p[2] - 0.5 <= z <= p[2] + f.FLAG_OPEN_HEIGHT_M)
            self.assertEqual(c in cells, within, (x, y, z))
            self.assertEqual(opened.shell.cells[c], 0 if within else 1, (x, y, z))
            beyond += not within
        self.assertGreater(beyond, 0)


class FitPiecesTest(unittest.TestCase):

    def assertNear(self, got, want, delta):
        for g, w in zip(got, want):
            self.assertAlmostEqual(g, w, delta=delta, msg=(got, want))

    def test_axis_box_gives_one_box_equal_to_its_bounds(self):
        low, high = (-3.0, -2.0, 0.0), (5.0, 4.0, 3.0)
        pieces, dropped = f.fit_pieces(shell(box_bsp(low, high)))
        self.assertEqual(dropped, 0)
        self.assertEqual(len(pieces), 1, pieces)
        p = pieces[0]
        self.assertEqual(p.kind, "box")
        self.assertEqual(p.yaw_deg, 0.0)
        self.assertNear(p.centre, [(a + b) / 2.0 for a, b in zip(low, high)], 1e-5)
        self.assertNear(p.half, [(b - a) / 2.0 for a, b in zip(low, high)], 1e-5)

    def test_pyramid_gives_one_tapered_piece(self):
        pieces, _ = f.fit_pieces(shell(pyramid_bsp()))
        self.assertEqual([p.kind for p in pieces], ["tapered"], pieces)
        p = pieces[0]
        nu, pu, nv, pv = p.top_inset
        self.assertGreater(min(nu, pu, nv, pv), 0.0)  # a pyramid narrows upward
        self.assertGreaterEqual(2.0 * p.half[0] - nu - pu, f.TAPER_MIN_TOP_M - 1e-9)
        self.assertGreaterEqual(2.0 * p.half[1] - nv - pv, f.TAPER_MIN_TOP_M - 1e-9)

    def test_inverted_pyramid_gives_a_tapered_piece_with_negative_insets(self):
        pieces, _ = f.fit_pieces(shell(inverted_pyramid_bsp()))
        self.assertEqual([p.kind for p in pieces], ["tapered"], pieces)
        self.assertLess(max(pieces[0].top_inset), 0.0)
        self.assertTrue(all(h > 0.0 for h in pieces[0].half))

    def test_arch_opening_stays_open(self):
        pieces, _ = f.fit_pieces(shell(arch_bsp()))
        self.assertTrue(pieces)
        for p in pieces:
            self.assertFalse(piece_holds(p, ARCH_MIDDLE), p)
            for z in (1.0, 5.0, 9.0):
                self.assertFalse(piece_holds(p, (0.0, 0.0, z)), p)

    def test_no_piece_covers_a_keep_open_cell(self):
        sh = shell(arch_bsp())
        keep = f.flag_space_cells(sh, [(0.0, 0.0, 0.0)])
        self.assertTrue(keep)
        pieces, _ = f.fit_pieces(sh, keep_open=frozenset(keep))
        for c in keep:
            centre = cell_centre(sh.shell, c)
            for p in pieces:
                self.assertFalse(piece_holds(p, centre), (p, centre))

    def test_without_round_no_frustum(self):
        sh = shell(cylinder_bsp())
        pieces, _ = f.fit_pieces(sh, allow_round=False)
        self.assertTrue(pieces)
        self.assertNotIn("frustum", [p.kind for p in pieces])

    def test_yawed_box_gives_one_box_in_its_yaw(self):
        half = (5.0, 3.0, 2.0)
        pieces, _ = f.fit_pieces(shell(yawed_box_bsp(45.0, half)))
        self.assertEqual([p.kind for p in pieces], ["box"], pieces)
        p = pieces[0]
        self.assertAlmostEqual(p.yaw_deg % 90.0, 45.0, delta=1e-6)
        self.assertNear(sorted(p.half[:2]), sorted(half[:2]), f.SNAP_MAX_M)
        self.assertAlmostEqual(p.half[2], half[2], delta=f.SNAP_MAX_M)
        self.assertNear(p.centre, (0.0, 0.0, 0.0), f.SNAP_MAX_M)

    def test_yaw_is_in_the_documented_range(self):
        for b in (yawed_box_bsp(30.0, (4.0, 3.0, 2.0)), arch_bsp(), pyramid_bsp()):
            for p in f.fit_pieces(shell(b))[0]:
                self.assertTrue(-180.0 < p.yaw_deg <= 180.0, p)

    def test_same_input_gives_equal_output(self):
        for b in (arch_bsp(), pyramid_bsp(), cylinder_bsp()):
            sh = shell(b)
            self.assertEqual(repr(f.fit_pieces(sh)), repr(f.fit_pieces(sh)))



class KeepAllGroupsTest(unittest.TestCase):

    A = ((0.0, 0.0, 0.0), (4.0, 4.0, 4.0))
    B = ((8.0, 0.0, 0.0), (12.0, 4.0, 4.0))   # 4 m from A

    def two_boxes(self):
        nodes = union_nodes([box_planes(*self.A), box_planes(*self.B)])
        # Opening 0: the gap between the boxes stays empty, so they are two groups.
        return interior_solid.interior_shell(bsp(self.A[0], self.B[1], nodes), 0)

    def test_detached_group_is_dropped_by_default(self):
        _pieces, dropped = f.fit_pieces(self.two_boxes())
        self.assertGreaterEqual(dropped, 1)

    def test_keep_all_groups_keeps_both_boxes(self):
        pieces, dropped = f.fit_pieces(self.two_boxes(), keep_all_groups=True)
        self.assertEqual(dropped, 0)
        for lo, hi in (self.A, self.B):
            centre = tuple((a + b) / 2.0 for a, b in zip(lo, hi))
            with self.subTest(box=(lo, hi)):
                self.assertTrue(any(piece_holds(p, centre) for p in pieces), pieces)

    def test_single_box_gives_the_same_pieces_either_way(self):
        sh = shell(box_bsp(*self.A))
        self.assertEqual(f.fit_pieces(sh), f.fit_pieces(sh, keep_all_groups=True))


class FitPiecesShapePromisesTest(unittest.TestCase):
    """The shape promises of fit_pieces' docstring, one case per promised shape."""

    W = 6.0

    def test_square_pyramid_gives_one_tapered_piece_at_each_promised_height(self):
        for rise in (1.0, 1.5, 2.0):
            with self.subTest(rise=rise):
                pieces, _ = f.fit_pieces(shell(pyramid_bsp(self.W, rise * self.W)))
                self.assertEqual([p.kind for p in pieces], ["tapered"], pieces)
                p = pieces[0]
                nu, pu, nv, pv = p.top_inset
                self.assertGreaterEqual(2.0 * p.half[0] - nu - pu, f.TAPER_MIN_TOP_M - 1e-9)
                self.assertGreaterEqual(2.0 * p.half[1] - nv - pv, f.TAPER_MIN_TOP_M - 1e-9)

    def test_inverted_square_pyramid_gives_one_overhanging_tapered_piece(self):
        for rise in (1.0, 1.5, 2.0):
            with self.subTest(rise=rise):
                pieces, _ = f.fit_pieces(shell(inverted_pyramid_bsp(0.0, self.W, rise * self.W)))
                self.assertEqual([p.kind for p in pieces], ["tapered"], pieces)
                self.assertLess(max(pieces[0].top_inset), 0.0)

    def test_cylinder_gives_one_frustum_with_round_allowed(self):
        pieces, _ = f.fit_pieces(shell(cylinder_bsp(radius=6.0, height=6.0, sides=32)),
                                 allow_round=True)
        self.assertEqual([p.kind for p in pieces], ["frustum"], pieces)

    def test_cylinder_gives_no_frustum_without_round(self):
        pieces, _ = f.fit_pieces(shell(cylinder_bsp(radius=6.0, height=6.0, sides=32)),
                                 allow_round=False)
        self.assertTrue(pieces)
        self.assertNotIn("frustum", [p.kind for p in pieces])

    def test_region_failing_the_round_gate_with_little_round_surface_gives_no_frustum(self):
        # About 7 cells per layer (under ROUND_LAYER_MIN_CELLS) and under ROUND_MIN_CELLS in all;
        # its round surface 2 pi r h stays under ROUND_MIN_SURFACE_M2, so step 1 is not kept.
        radius, height = 1.5, 2.0
        self.assertLess(2.0 * math.pi * radius * height, f.ROUND_MIN_SURFACE_M2)
        pieces, _ = f.fit_pieces(shell(cylinder_bsp(radius=radius, height=height, sides=32)))
        self.assertNotIn("frustum", [p.kind for p in pieces])

    def test_long_narrow_region_failing_the_round_gate_gives_no_frustum(self):
        # 20 x 4 m: its farthest cell lies far beyond 1.25 r + 0.75 m of its layer's disc.
        pieces, _ = f.fit_pieces(shell(box_bsp((-10.0, -2.0, 0.0), (10.0, 2.0, 4.0))))
        self.assertTrue(pieces)
        self.assertNotIn("frustum", [p.kind for p in pieces])


class FlagSpaceAfterSnappingTest(unittest.TestCase):
    """No piece holds a keep_open cell centre, also after the face moves (step 5), but for the
    documented TAPER_MIN_TOP_M widening of tapered pieces and frustum bottoms."""

    def check(self, b, point):
        sh = shell(b)
        keep = f.flag_space_cells(sh, [point])
        self.assertTrue(keep)
        pieces, _ = f.fit_pieces(sh, keep_open=frozenset(keep))
        self.assertTrue(pieces)
        for c in keep:
            centre = cell_centre(sh.shell, c)
            for p in pieces:
                tol = f.TAPER_MIN_TOP_M / 2.0 if p.kind in ("tapered", "frustum") else 1e-6
                self.assertFalse(piece_holds(p, centre, tol), (p, centre))

    def test_beside_a_pyramid(self):
        self.check(pyramid_bsp(6.0, 9.0), (6.5, 0.5, 0.0))

    def test_beside_a_yawed_box(self):
        self.check(yawed_box_bsp(30.0, (5.0, 3.0, 2.0)), (6.5, 0.5, -2.0))

    def test_beside_a_cylinder(self):
        self.check(cylinder_bsp(radius=6.0, height=6.0, sides=32), (6.5, 0.5, 0.0))

    def test_extracted_frustum_keeps_out_of_flag_space_beside_a_faceted_rim(self):
        # The flag stands at a facet's midpoint, where the cylinder's circle bulges past the
        # flat facet into cells that are empty and kept open.
        for sides in (12, 32):
            with self.subTest(sides=sides):
                a = math.pi / sides
                r = 6.0 * math.cos(a) + 1.0
                b = cylinder_bsp(radius=6.0, height=6.0, sides=sides)
                sh = shell(b)
                point = (r * math.cos(a), r * math.sin(a), 0.0)
                keep = f.flag_space_cells(sh, [point])
                self.assertTrue(keep)
                self.assertTrue(any(not sh.raw.cells[c] for c in keep))
                pieces, _ = f.fit_pieces(sh, keep_open=frozenset(keep))
                for c in keep:
                    centre = cell_centre(sh.shell, c)
                    for p in pieces:
                        if p.kind == "frustum":
                            self.assertFalse(piece_holds(p, centre), (p, centre))
                self.check(b, point)

    def test_under_an_overhanging_top(self):
        self.check(inverted_pyramid_bsp(0.0, 6.0, 9.0), (5.5, 0.5, 0.0))

class FitPieceDefaultsTest(unittest.TestCase):

    def test_pitch_and_roll_default_to_zero(self):
        piece = f.FitPiece("box", (0.0, 0.0, 0.0), (1.0, 1.0, 1.0), 0.0)
        self.assertEqual((piece.pitch_deg, piece.roll_deg), (0.0, 0.0))


def as_slab(piece):
    """The FitPiece's solid as an interior_slabs.Slab (same frame and inset order)."""
    return interior_slabs.Slab(piece.kind, piece.centre, piece.half, piece.yaw_deg,
                               piece.pitch_deg, piece.roll_deg, piece.top_inset)


class SlabPoolTest(unittest.TestCase):

    # Two walls 0.5 m thick meeting in an L, 6 m long and 4 m high.
    WALLS = [((0.0, 0.0, 0.0), (6.0, 0.5, 4.0)), ((0.0, 0.0, 0.0), (0.5, 6.0, 4.0))]

    def l_walls(self):
        return bsp((0.0, 0.0, 0.0), (6.0, 6.0, 4.0), union_nodes([box_planes(*w) for w in self.WALLS]))

    def test_without_slab_pool_the_default_output_is_kept(self):
        for b in (box_bsp((-3.0, -2.0, 0.0), (5.0, 4.0, 3.0)), arch_bsp(), self.l_walls()):
            sh = shell(b)
            self.assertEqual(repr(f.fit_pieces(sh, True, frozenset(), slab_pool=False)),
                             repr(f.fit_pieces(sh)))

    def test_slab_pool_tilts_only_boxes_and_keeps_open_cells_free(self):
        sh = shell(self.l_walls())
        g = sh.shell
        keep_open = frozenset(cell_of(g, (1.5 + i, 1.5 + j, 0.5 + k))
                              for i in range(2) for j in range(2) for k in range(2))
        for c in keep_open:
            self.assertEqual(g.cells[c], 0)
        pieces, _ = f.fit_pieces(sh, True, keep_open, slab_pool=True)
        self.assertTrue(pieces)
        for p in pieces:
            if p.kind != "frustum" and (p.pitch_deg or p.roll_deg):
                self.assertIn(p.kind, ("box", "tapered"), p)
            if p.kind in ("box", "tapered"):
                for c in keep_open:
                    self.assertFalse(interior_slabs.slab_holds(as_slab(p), cell_centre(g, c), eps=-1e-6),
                                     (p, cell_centre(g, c)))


def carved_bsp(outer, holes):
    """The solid box `outer` with the empty axis-aligned boxes `holes` cut out of it."""
    nodes = []
    hole_planes = [box_planes(*h) for h in holes]
    n_holes = sum(len(p) for p in hole_planes)
    for h, planes in enumerate(hole_planes):
        start = len(nodes)
        nxt = start + len(planes) if h + 1 < len(hole_planes) else n_holes
        for i, p in enumerate(planes):
            nodes.append(list(p) + [nxt, start + i + 1 if i + 1 < len(planes) else EMPTY])
    for i, p in enumerate(box_planes(*outer)):
        nodes.append(list(p) + [EMPTY, n_holes + i + 1 if i + 1 < 6 else SOLID])
    return bsp(outer[0], outer[1], nodes)


class SealedFlagsTest(unittest.TestCase):

    OUTER = ((0.0, 0.0, 0.0), (8.0, 8.0, 6.0))
    ROOM = ((0.5, 0.5, 0.5), (7.5, 7.5, 5.5))
    # 4 m wide through the -x wall.
    DOOR = ((0.0, 2.0, 0.5), (0.5, 6.0, 5.0))
    ON_FLOOR = (4.0, 4.0, 0.5)
    # Inside the -x wall, off the door.
    IN_WALL = (0.25, 1.0, 2.0)

    def test_point_in_a_closed_room_is_sealed(self):
        self.assertEqual(f.sealed_flags(carved_bsp(self.OUTER, [self.ROOM]), [self.ON_FLOOR]), [0])

    def test_the_same_room_with_a_wide_door_is_not_sealed(self):
        self.assertEqual(f.sealed_flags(carved_bsp(self.OUTER, [self.ROOM, self.DOOR]), [self.ON_FLOOR]),
                         [])

    def test_point_above_the_bsp_is_not_sealed(self):
        b = carved_bsp(self.OUTER, [self.ROOM])
        self.assertEqual(f.sealed_flags(b, [(4.0, 4.0, b.high[2] + 1.0)]), [])

    def test_point_inside_solid_is_sealed(self):
        b = box_bsp((0.0, 0.0, 0.0), (6.0, 6.0, 6.0))
        self.assertEqual(f.sealed_flags(b, [(3.0, 3.0, 2.0)]), [0])

    def test_indices_ascend_over_several_points(self):
        b = carved_bsp(self.OUTER, [self.ROOM])
        points = [self.ON_FLOOR, (4.0, 4.0, b.high[2] + 1.0), self.IN_WALL, (100.0, 0.0, 0.0)]
        self.assertEqual(f.sealed_flags(b, points), [0, 2])

    def test_no_points_give_none(self):
        self.assertEqual(f.sealed_flags(carved_bsp(self.OUTER, [self.ROOM]), ()), [])


class ClassicShapesTest(unittest.TestCase):

    def test_with_flag_points_always_fit(self):
        for b in (box_bsp((-3.0, -2.0, 0.0), (5.0, 4.0, 3.0)), arch_bsp()):
            result = f.classic_shapes(b, flag_points=[(0.0, 0.0, 0.0)])
            self.assertEqual(result[0], "fit")
            self.assertEqual(len(result), 3)

    def test_without_flags_always_the_slab_fit(self):
        for b in (box_bsp((-3.0, -2.0, 0.0), (5.0, 4.0, 3.0)), arch_bsp(), pyramid_bsp(),
                  cylinder_bsp()):
            result = f.classic_shapes(b)
            pieces, dropped = f.fit_pieces(interior_solid.interior_shell(b), True, frozenset(),
                                           slab_pool=True)
            self.assertEqual(len(result), 3)
            self.assertEqual(result[0], "fit")
            self.assertEqual(repr(result[1:]), repr((pieces, dropped)))

    def test_flag_space_cells_are_never_covered(self):
        b = arch_bsp()
        point = (0.0, 0.0, 0.0)
        sh = f.open_flag_space(interior_solid.interior_shell(b), [point])
        cells = f.flag_space_cells(sh, [point])
        kind, pieces, _ = f.classic_shapes(b, flag_points=[point])
        self.assertEqual(kind, "fit")
        for c in cells:
            for p in pieces:
                self.assertFalse(piece_holds(p, cell_centre(sh.shell, c)), p)



class RasterJudgeTest(unittest.TestCase):

    def two_boxes(self):
        return KeepAllGroupsTest().two_boxes()

    def test_default_is_raster_judge_off(self):
        for name, sh, kw in (("arch", shell(arch_bsp()), {}),
                             ("two boxes", self.two_boxes(), {"keep_all_groups": True})):
            with self.subTest(fixture=name):
                default = f.fit_pieces(sh, **kw)
                self.assertGreaterEqual(len(default[0]), 2, default)
                self.assertEqual(repr(f.fit_pieces(sh, raster_judge=False, **kw)), repr(default))

    def test_axis_aligned_region_gives_equal_pieces_with_and_without_raster_judge(self):
        for name, sh, kw in (("box", shell(box_bsp((-3.0, -2.0, 0.0), (5.0, 4.0, 3.0))), {}),
                             ("two boxes", self.two_boxes(), {"keep_all_groups": True})):
            with self.subTest(fixture=name):
                self.assertEqual(repr(f.fit_pieces(sh, raster_judge=True, **kw)),
                                 repr(f.fit_pieces(sh, raster_judge=False, **kw)))

if __name__ == "__main__":
    unittest.main()
