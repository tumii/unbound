#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/ta_ride.py from its docstrings: section pairing, floor profile runs,
corner bends, the ride network of a synthetic L (a half pipe meeting a line of mirrored half
sections at a corner) and the manifest structures and carves of its arcs and bend.

No Tribes data is needed.
"""
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import mesh_solid
import ta_ride as r

R = r.TROUGH_RADIUS_M
CHORD = 20.0
THETA = math.asin(CHORD / (2 * R))
AXIS_Z = 20.0 + math.sqrt(R * R - (CHORD / 2) ** 2)   # rim at z 20


def trough_triangles(p0, d, a0, a1, phi0, phi1, axis_z=AXIS_Z, segs=16, rings=None):
    """Triangles of the ride circle's surface between phi0 and phi1 (0 straight down, positive
    towards v = (-d_y, d_x)), along p0 + a d for a in [a0, a1], our frame."""
    v = (-d[1], d[0])
    rings = rings or max(2, int(round(a1 - a0)) + 1)

    def pt(a, phi):
        b = R * math.sin(phi)
        return (p0[0] + a * d[0] + b * v[0], p0[1] + a * d[1] + b * v[1],
                axis_z - R * math.cos(phi))

    tris = []
    for i in range(rings - 1):
        aa, ab = a0 + (a1 - a0) * i / (rings - 1), a0 + (a1 - a0) * (i + 1) / (rings - 1)
        for k in range(segs):
            pa, pb = phi0 + (phi1 - phi0) * k / segs, phi0 + (phi1 - phi0) * (k + 1) / segs
            tris.append((pt(aa, pa), pt(aa, pb), pt(ab, pb)))
            tris.append((pt(aa, pa), pt(ab, pb), pt(ab, pa)))
    return tris


def half_section(origin, yaw, mirrored, length=10.0):
    """A RideSection of one half of the trough, length metres along its axis from its origin;
    the mirrored one holds the other half."""
    d = (math.cos(yaw), math.sin(yaw))
    phi0, phi1 = (-THETA, 0.0) if mirrored else (0.0, THETA)
    tris = trough_triangles(origin[:2], d, 0.0, length, phi0, phi1, segs=32)
    return r.RideSection(yaw_rad=yaw, origin=origin, mirrored=mirrored, triangles=tris)


def unit(deg):
    return (math.cos(math.radians(deg)), math.sin(math.radians(deg)))


class SectionPairsTest(unittest.TestCase):

    def test_mirrored_parallel_halves_at_one_origin_pair(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False)
        b = half_section((0.0, 0.0, 9.0), 0.0, True)
        pairs, dropped = r.section_pairs([a, b])
        self.assertEqual(len(pairs), 1)
        self.assertEqual(dropped, [])
        yaw, origin, tris = pairs[0]
        self.assertEqual(yaw, a.yaw_rad)
        self.assertEqual(tuple(origin), tuple(a.origin))
        self.assertEqual(list(tris), list(a.triangles) + list(b.triangles))

    def test_two_unmirrored_halves_do_not_pair(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False)
        b = half_section((0.0, 0.0, 9.0), 0.0, False)
        pairs, dropped = r.section_pairs([a, b])
        self.assertEqual(pairs, [])
        self.assertEqual(dropped, [0, 1])

    def test_origins_six_centimetres_apart_do_not_pair(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False)
        b = half_section((0.0, 0.06, 9.0), 0.0, True)
        self.assertEqual(r.section_pairs([a, b])[0], [])

    def test_axes_one_degree_apart_do_not_pair(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False)
        b = half_section((0.0, 0.0, 9.0), math.radians(1.0), True)
        self.assertEqual(r.section_pairs([a, b])[0], [])

    def test_opposite_axes_are_parallel(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False)
        b = half_section((0.0, 0.0, 9.0), math.pi, True)
        self.assertEqual(len(r.section_pairs([a, b])[0]), 1)

    def test_long_section_is_dropped_even_with_a_partner(self):
        a = half_section((0.0, 0.0, 9.0), 0.0, False, length=20.0)
        b = half_section((0.0, 0.0, 9.0), 0.0, True)
        pairs, dropped = r.section_pairs([a, b])
        self.assertEqual(pairs, [])
        self.assertEqual(dropped, [0, 1])

    def test_pairs_follow_the_input_order_and_dropped_ascend(self):
        p = half_section((50.0, 0.0, 9.0), 0.0, False)
        q = half_section((0.0, 0.0, 9.0), 0.0, False)
        lone = half_section((0.0, 80.0, 9.0), 0.0, True)
        q2 = half_section((0.0, 0.0, 9.0), 0.0, True)
        p2 = half_section((50.0, 0.0, 9.0), 0.0, True)
        pairs, dropped = r.section_pairs([p, q, lone, q2, p2])
        self.assertEqual([tuple(o) for _, o, _ in pairs], [tuple(p.origin), tuple(q.origin)])
        self.assertEqual(dropped, [2])


def profile(fn, a0, a1, step=0.5):
    n = int(round((a1 - a0) / step))
    return [(a0 + i * step, fn(a0 + i * step)) for i in range(n + 1)]


class ProfileSegmentsTest(unittest.TestCase):

    def assert_chained(self, runs):
        for (_, a1, _, f1), (b0, _, g0, _) in zip(runs, runs[1:]):
            self.assertAlmostEqual(a1, b0, places=9)
            self.assertAlmostEqual(f1, g0, places=9)

    def test_straight_profile_is_one_run(self):
        runs = r.profile_segments(profile(lambda a: 3.0 + 0.03 * a, 0.25, 19.75), 0.0, 20.0)
        self.assertEqual(len(runs), 1)
        a0, a1, f0, f1 = runs[0]
        self.assertAlmostEqual(f0, 3.0, places=6)
        self.assertAlmostEqual(f1, 3.6, places=6)

    def test_level_then_rising_gives_two_runs_meeting_near_the_break(self):
        brk = 12.0
        runs = r.profile_segments(
            profile(lambda a: 5.0 + 0.0625 * max(0.0, a - brk), 0.25, 39.75), 0.0, 40.0)
        self.assertEqual(len(runs), 2)
        self.assert_chained(runs)
        self.assertLessEqual(abs(runs[0][1] - brk), 3.0)

    def test_runs_are_in_increasing_a(self):
        runs = r.profile_segments(
            profile(lambda a: 5.0 + 0.0625 * max(0.0, a - 12.0), 0.25, 39.75), 0.0, 40.0)
        for a0, a1, _, _ in runs:
            self.assertLess(a0, a1)
        self.assertEqual([x[0] for x in runs], sorted(x[0] for x in runs))

    def steep_flat_steep(self, rise):
        def f(a):
            if a <= 10.0:
                return 0.5 * a
            if a <= 30.0:
                return 5.0 + rise * (a - 10.0) / 20.0
            return 5.0 + rise + 0.5 * (a - 30.0)
        return r.profile_segments(profile(f, 0.0, 40.0), 0.0, 40.0)

    def test_run_rising_four_centimetres_is_level_at_its_mean(self):
        runs = self.steep_flat_steep(0.04)
        self.assertEqual(len(runs), 3)
        _, _, f0, f1 = runs[1]
        self.assertAlmostEqual(f0, f1, places=9)
        self.assertAlmostEqual(f0, 5.02, places=6)
        self.assert_chained(runs)
        self.assertAlmostEqual(runs[0][3], f0, places=9)
        self.assertAlmostEqual(runs[2][2], f0, places=9)

    def test_run_rising_six_centimetres_is_not_snapped(self):
        runs = self.steep_flat_steep(0.06)
        self.assertEqual(len(runs), 3)
        _, _, f0, f1 = runs[1]
        self.assertGreater(f1 - f0, r.LEVEL_SNAP_M)

    def test_first_and_last_runs_reach_s0_and_s1(self):
        runs = r.profile_segments(
            profile(lambda a: 5.0 + 0.0625 * max(0.0, a - 12.0), 1.0, 38.0), -2.0, 41.0)
        self.assertAlmostEqual(runs[0][0], -2.0, places=9)
        self.assertAlmostEqual(runs[-1][1], 41.0, places=9)
        # extended along the run's own slope: its line still passes the last sample
        a0, a1, f0, f1 = runs[-1]
        at_last = f0 + (f1 - f0) * (38.0 - a0) / (a1 - a0)
        self.assertAlmostEqual(at_last, 5.0 + 0.0625 * 26.0, delta=r.PROFILE_TOL_M)


def end(point, o, floor=7.0, slope=0.0):
    return (point, o, floor, slope)


class CornerBendTest(unittest.TestCase):
    P = (3.0, -4.0)
    D = 20.48

    def ends(self, d1=D, d2=D, f1=7.0, f2=7.0, s1=0.0, o2_deg=90.0):
        o1 = (1.0, 0.0)
        o2 = unit(o2_deg)
        p1 = (self.P[0] - d1 * o1[0], self.P[1] - d1 * o1[1])
        p2 = (self.P[0] - d2 * o2[0], self.P[1] - d2 * o2[1])
        return end(p1, o1, f1, s1), end(p2, o2, f2)

    def bend_end(self, bend, deg):
        u = unit(bend.yaw_deg + deg)
        return (bend.centre[0] + bend.bend_radius * u[0], bend.centre[1] + bend.bend_radius * u[1])

    def test_perpendicular_ends_at_equal_distance_give_the_quarter_bend(self):
        e1, e2 = self.ends()
        bend = r.corner_bend(e1, e2)
        self.assertIsNotNone(bend)
        self.assertAlmostEqual(bend.bend_radius, self.D, places=9)
        o1, o2 = e1[1], e2[1]
        self.assertAlmostEqual(bend.centre[0], self.P[0] - self.D * (o1[0] + o2[0]), places=9)
        self.assertAlmostEqual(bend.centre[1], self.P[1] - self.D * (o1[1] + o2[1]), places=9)
        self.assertAlmostEqual(bend.floor, 7.0, places=9)
        first, second = self.bend_end(bend, 0.0), self.bend_end(bend, 90.0)
        self.assertEqual({tuple(round(c, 9) for c in first), tuple(round(c, 9) for c in second)},
                         {tuple(round(c, 9) for c in e1[0]), tuple(round(c, 9) for c in e2[0])})
        # phi = 90 lies counter-clockwise of phi = 0 about the centre
        a = (first[0] - bend.centre[0], first[1] - bend.centre[1])
        b = (second[0] - bend.centre[0], second[1] - bend.centre[1])
        self.assertGreater(a[0] * b[1] - a[1] * b[0], 0.0)

    def test_argument_order_gives_the_same_bend(self):
        e1, e2 = self.ends()
        b1, b2 = r.corner_bend(e1, e2), r.corner_bend(e2, e1)
        self.assertAlmostEqual(b1.centre[0], b2.centre[0], places=9)
        self.assertAlmostEqual(b1.centre[1], b2.centre[1], places=9)
        self.assertAlmostEqual(math.cos(math.radians(b1.yaw_deg - b2.yaw_deg)), 1.0, places=9)

    def test_unequal_floors_meet_at_their_mean(self):
        e1, e2 = self.ends(f1=7.0, f2=7.04)
        self.assertAlmostEqual(r.corner_bend(e1, e2).floor, 7.02, places=9)

    def test_distances_sixty_centimetres_apart_give_none(self):
        self.assertIsNone(r.corner_bend(*self.ends(d2=self.D + 0.6)))

    def test_floors_six_centimetres_apart_give_none(self):
        self.assertIsNone(r.corner_bend(*self.ends(f2=7.06)))

    def test_slope_beyond_the_corner_limit_gives_none(self):
        self.assertIsNone(r.corner_bend(*self.ends(s1=0.08)))

    def test_lines_eighty_nine_degrees_apart_give_none(self):
        self.assertIsNone(r.corner_bend(*self.ends(o2_deg=89.0)))

    def test_intersection_behind_an_end_gives_none(self):
        e1, e2 = self.ends()
        behind = end(e1[0], (-1.0, 0.0))
        self.assertIsNone(r.corner_bend(behind, e2))


# --- the synthetic L: a half pipe along x meets a line of section pairs along y -----------------
# Half pipe: axis y = 0, x in [-100, -20]. Sections: axis x = 0, y in [20, 100], 10 m each. The
# lines cross at (0, 0), 20 m ahead of both open ends.

HP_X = (-100.0, -20.0)
SEC_Y = (20.0, 100.0)
CORNER = 20.0


def l_inputs():
    hp = trough_triangles((0.0, 0.0), (1.0, 0.0), HP_X[0], HP_X[1], -THETA, THETA, segs=64,
                          rings=17)
    fit = mesh_solid.fit_trough(hp, R)
    sections = []
    y = SEC_Y[0]
    while y < SEC_Y[1] - 1e-9:
        for mirrored in (False, True):
            sections.append(half_section((0.0, y, AXIS_Z - R), math.pi / 2, mirrored))
        y += 10.0
    pairs, dropped = r.section_pairs(sections)
    assert dropped == [], dropped
    return pairs, [(hp, fit)]


def sampled_floor_offset():
    """Axis height minus the ride surface PROFILE_OFFSET_M off the axis."""
    return math.sqrt(R * R - r.PROFILE_OFFSET_M ** 2)


class RideNetworkLTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.pairs, cls.pipe_fits = l_inputs()
        cls.net = r.ride_network(cls.pairs, cls.pipe_fits)

    def test_two_lines_pairs_first_pointing_plus_y_then_plus_x(self):
        lines = self.net.lines
        self.assertEqual(len(lines), 2)
        (d0, p0), (d1, p1) = lines
        self.assertAlmostEqual(d0[0], 0.0, places=6)
        self.assertAlmostEqual(d0[1], 1.0, places=6)
        self.assertAlmostEqual(p0[0], 0.0, places=6)
        self.assertAlmostEqual(d1[0], 1.0, places=6)
        self.assertAlmostEqual(d1[1], 0.0, places=6)
        self.assertAlmostEqual(p1[1], 0.0, places=6)

    def test_one_level_arc_per_line_spanning_its_members(self):
        arcs = self.net.arcs
        self.assertEqual(len(arcs), 2)
        ya, xa = arcs
        for a in arcs:
            self.assertAlmostEqual(a.start[2], a.end[2], places=6)
        self.assertAlmostEqual(ya.start[1], SEC_Y[0], places=3)
        self.assertAlmostEqual(ya.end[1], SEC_Y[1], places=3)
        self.assertAlmostEqual(xa.start[0], HP_X[0], places=3)
        self.assertAlmostEqual(xa.end[0], HP_X[1], places=3)
        # both lines carry one floor: the same profile
        self.assertAlmostEqual(ya.start[2], xa.start[2], delta=0.01)

    def test_delta_is_the_axis_height_over_the_sampled_floor(self):
        self.assertAlmostEqual(self.net.delta, sampled_floor_offset(), delta=0.01)
        self.assertAlmostEqual(self.net.arcs[1].start[2] + self.net.delta, AXIS_Z, delta=0.01)

    def test_chord_is_the_half_pipe_fit_chord(self):
        self.assertAlmostEqual(self.net.chord, self.pipe_fits[0][1]["chord"], places=6)

    def test_one_bend_joins_the_two_open_ends(self):
        self.assertEqual(len(self.net.bends), 1)
        bend = self.net.bends[0]
        self.assertAlmostEqual(bend.bend_radius, CORNER, places=3)
        self.assertAlmostEqual(bend.centre[0], -CORNER, places=3)
        self.assertAlmostEqual(bend.centre[1], CORNER, places=3)
        self.assertAlmostEqual(bend.floor, self.net.arcs[0].start[2], delta=0.01)

    def test_cut_z_lies_the_documented_depth_below_the_floor(self):
        depth = (self.net.delta - r.TROUGH_RADIUS_M - mesh_solid.TROUGH_THICKNESS_M
                 - mesh_solid.TROUGH_CUT_MARGIN_M)
        for arc in self.net.arcs:
            mx, my = (arc.start[0] + arc.end[0]) / 2, (arc.start[1] + arc.end[1]) / 2
            self.assertAlmostEqual(self.net.cut_z(mx, my), arc.start[2] + depth, places=6)
        # beyond the half pipe line's arcs: the nearest arc end's floor
        self.assertAlmostEqual(self.net.cut_z(-150.0, 1.0), self.net.arcs[1].start[2] + depth,
                               places=6)

    def test_pairs_without_half_pipes_raise(self):
        with self.assertRaises(ValueError):
            r.ride_network(self.pairs, [])

    def test_empty_inputs_give_an_empty_network(self):
        net = r.ride_network([], [])
        self.assertEqual(net.arcs, [])
        self.assertEqual(net.bends, [])
        self.assertEqual(net.delta, 0)
        self.assertEqual(net.chord, 0)

    def test_deterministic(self):
        again = r.ride_network(*l_inputs())
        self.assertEqual(again.arcs, self.net.arcs)
        self.assertEqual(again.bends, self.net.bends)
        self.assertEqual(again.delta, self.net.delta)


FRAME = (5.0, -7.0, 3.0)


def arc_end_points(s):
    """The two end axis points (mm) of a manifest arc."""
    c, half = s["center_mm"], s["length_mm"] / 2
    u = unit(s["yaw_deg"] + 90.0)
    return [(c[0] + k * half * u[0], c[1] + k * half * u[1], c[2] + k * s["slope"] * half)
            for k in (-1.0, 1.0)]


def bend_end_points(s):
    c, rb = s["center_mm"], s["bend_radius_mm"]
    return [(c[0] + rb * unit(s["yaw_deg"] + deg)[0], c[1] + rb * unit(s["yaw_deg"] + deg)[1],
             c[2]) for deg in (0.0, 90.0)]


class StructuresTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.net = r.ride_network(*l_inputs())
        cls.thick = 2.5

    def arc(self, i):
        return r.arc_structure(self.net.arcs[i], self.net.delta, self.net.chord, self.thick, FRAME)

    def bend(self):
        return r.bend_structure(self.net.bends[0], self.net.delta, self.net.chord, self.thick,
                                FRAME)

    def test_arc_structure_keys_and_values(self):
        a = self.net.arcs[1]
        s = self.arc(1)
        sweep = round(2 * math.degrees(math.asin(self.net.chord / 22.0)), 3)
        self.assertEqual(s["kind"], "arc")
        mid_z = (a.start[2] + a.end[2]) / 2 + self.net.delta
        for got, want in zip(s["center_mm"], ((a.start[0] + a.end[0]) / 2 - FRAME[0],
                                              (a.start[1] + a.end[1]) / 2 - FRAME[1],
                                              mid_z + FRAME[2])):
            self.assertAlmostEqual(got, want * 1000.0, delta=1e-3)
        direction = math.degrees(math.atan2(a.end[1] - a.start[1], a.end[0] - a.start[0]))
        self.assertAlmostEqual(math.cos(math.radians(s["yaw_deg"] - (direction - 90.0))), 1.0,
                               places=9)
        self.assertAlmostEqual(s["length_mm"], math.dist(a.start[:2], a.end[:2]) * 1000.0,
                               delta=1e-3)
        self.assertEqual(s["radius_mm"], 11000.0)
        self.assertAlmostEqual(s["sweep_deg"], sweep, places=6)
        self.assertAlmostEqual(s["sweep_start_deg"], -s["sweep_deg"] / 2, places=6)
        self.assertIs(s["concave"], True)
        self.assertAlmostEqual(s["thickness_mm"], self.thick * 1000.0, places=6)
        self.assertEqual(s["slope"], 0.0)
        self.assertIs(s["ground_relative"], False)

    def test_arc_fit_matches_the_arc(self):
        a = self.net.arcs[0]
        fit = r.arc_fit(a, self.net.delta, self.net.chord)
        self.assertAlmostEqual(fit["center"][2], (a.start[2] + a.end[2]) / 2 + self.net.delta,
                               places=9)
        self.assertAlmostEqual(fit["length"], math.dist(a.start[:2], a.end[:2]), places=9)
        self.assertAlmostEqual(fit["yaw_rad"], math.pi / 2, places=6)
        self.assertEqual(fit["chord"], self.net.chord)
        self.assertAlmostEqual(fit["slope"], 0.0, places=9)

    def test_sloped_arc_structure_carries_its_slope(self):
        arc = r.RideArc(start=(0.0, 0.0, 10.0), end=(40.0, 0.0, 12.5))
        s = r.arc_structure(arc, 11.0, CHORD, 1.0, (0.0, 0.0, 0.0))
        self.assertAlmostEqual(s["slope"], 0.0625, places=6)
        lo, hi = arc_end_points(s)
        self.assertAlmostEqual(lo[2], (10.0 + 11.0) * 1000.0, delta=1e-2)
        self.assertAlmostEqual(hi[2], (12.5 + 11.0) * 1000.0, delta=1e-2)

    def test_bend_structure_keys_and_values(self):
        b = self.net.bends[0]
        s = self.bend()
        self.assertEqual(s["kind"], "bend")
        for got, want in zip(s["center_mm"], (b.centre[0] - FRAME[0], b.centre[1] - FRAME[1],
                                              b.floor + self.net.delta + FRAME[2])):
            self.assertAlmostEqual(got, want * 1000.0, delta=1e-3)
        self.assertEqual(s["radius_mm"], 11000.0)
        self.assertEqual(s["sweep_deg"], self.arc(0)["sweep_deg"])
        self.assertAlmostEqual(s["sweep_start_deg"], -s["sweep_deg"] / 2, places=6)
        self.assertIs(s["concave"], True)
        self.assertAlmostEqual(s["thickness_mm"], self.thick * 1000.0, places=6)
        self.assertAlmostEqual(s["bend_radius_mm"], b.bend_radius * 1000.0, delta=1e-3)
        self.assertEqual(s["bend_deg"], 90.0)
        self.assertIs(s["ground_relative"], False)
        self.assertAlmostEqual(math.cos(math.radians(s["yaw_deg"] - b.yaw_deg)), 1.0, places=9)

    def test_bend_ends_meet_the_joined_arc_ends(self):
        arc_ends = arc_end_points(self.arc(0)) + arc_end_points(self.arc(1))
        for e in bend_end_points(self.bend()):
            near = [p for p in arc_ends if math.dist(p, e) <= 1.0]
            self.assertEqual(len(near), 1, (e, arc_ends))


def convex_ccw(points):
    n = len(points)
    for i in range(n):
        a, b, c = points[i], points[(i + 1) % n], points[(i + 2) % n]
        if (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]) <= 0.0:
            return False
    return True


def inside(points, p, eps=1e-6):
    n = len(points)
    for i in range(n):
        a, b = points[i], points[(i + 1) % n]
        if (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) < -eps:
            return False
    return True


class BendCarvesTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        cls.bend = r.RideBend(centre=(12.0, -30.0), bend_radius=20.48, yaw_deg=90.0, floor=40.0)
        cls.delta, cls.chord = 10.9, CHORD
        cls.carves = r.bend_carves(cls.bend, cls.delta, cls.chord, FRAME, 99000.0)

    def test_one_convex_ccw_void_z_span_polygon_per_sector(self):
        self.assertEqual(len(self.carves), r.BEND_SECTORS)
        z_min = (self.bend.floor + self.delta - r.TROUGH_RADIUS_M - r.CARVE_MARGIN_M
                 + FRAME[2]) * 1000.0
        for c in self.carves:
            self.assertEqual(c["shape"], "polygon")
            self.assertEqual(c["sign"], "void")
            self.assertEqual(c["extent"], "z_span")
            self.assertEqual(c["base_layer"], 0)
            self.assertAlmostEqual(c["z_min_mm"], z_min, delta=1e-3)
            self.assertEqual(c["z_max_mm"], 99000.0)
            self.assertTrue(convex_ccw(c["points_mm"]), c["points_mm"])

    def test_sectors_cover_the_grown_annulus_over_the_quarter_in_increasing_phi(self):
        w = self.chord / 2 + r.CARVE_GROW_M
        cx = (self.bend.centre[0] - FRAME[0]) * 1000.0
        cy = (self.bend.centre[1] - FRAME[1]) * 1000.0
        for i in range(31):
            phi = 90.0 * i / 30
            for j in range(11):
                rad = (self.bend.bend_radius - w + 2 * w * j / 10) * 1000.0
                u = unit(self.bend.yaw_deg + phi)
                p = (cx + rad * u[0], cy + rad * u[1])
                hits = [k for k, c in enumerate(self.carves) if inside(c["points_mm"], p, 1e-3)]
                self.assertTrue(hits, (phi, rad))
                # sector index follows phi
                sector = min(int(phi / (90.0 / r.BEND_SECTORS)), r.BEND_SECTORS - 1)
                self.assertIn(sector, hits)

    def r_in_out(self):
        w = self.chord / 2
        return (self.bend.bend_radius - w - r.CARVE_GROW_M,
                self.bend.bend_radius + w + r.CARVE_GROW_M)

    def point_mm(self, rad, phi):
        u = unit(self.bend.yaw_deg + phi)
        return ((self.bend.centre[0] + rad * u[0] - FRAME[0]) * 1000.0,
                (self.bend.centre[1] + rad * u[1] - FRAME[1]) * 1000.0)

    def test_neighbouring_sectors_overlap_across_each_internal_edge(self):
        r_in, r_out = self.r_in_out()
        step = 90.0 / r.BEND_SECTORS
        half = math.degrees(r.CARVE_GROW_M / r_in) / 2
        for k in range(1, r.BEND_SECTORS):
            for phi in (k * step - half, k * step, k * step + half):
                for rad in (r_in + 0.1, (r_in + r_out) / 2, r_out - 0.1):
                    p = self.point_mm(rad, phi)
                    for c in (self.carves[k - 1], self.carves[k]):
                        self.assertTrue(inside(c["points_mm"], p, -1e-3), (k, phi, rad))

    def test_neighbouring_sectors_share_no_edge(self):
        for a, b in zip(self.carves, self.carves[1:]):
            edges_a = {tuple(map(tuple, (a["points_mm"][i], a["points_mm"][(i + 1) % 4])))
                       for i in range(4)}
            for i in range(4):
                e = (tuple(b["points_mm"][i]), tuple(b["points_mm"][(i + 1) % 4]))
                self.assertNotIn(e, edges_a)
                self.assertNotIn(e[::-1], edges_a)

    def test_outer_edges_lie_on_the_end_planes(self):
        r_in, r_out = self.r_in_out()
        first, last = self.carves[0]["points_mm"], self.carves[-1]["points_mm"]
        p = self.point_mm(r_in, 0.0)
        self.assertIn([round(v, 3) for v in p], [[round(v, 3) for v in q] for q in first])
        p = self.point_mm(r_in, 90.0)
        self.assertIn([round(v, 3) for v in p], [[round(v, 3) for v in q] for q in last])
        self.assertFalse(any(inside(c["points_mm"], self.point_mm((r_in + r_out) / 2, -0.5))
                             for c in self.carves))
        self.assertFalse(any(inside(c["points_mm"], self.point_mm((r_in + r_out) / 2, 90.5))
                             for c in self.carves))

    def test_straight_outer_edge_stays_outside_the_grown_outer_circle(self):
        _, r_out = self.r_in_out()
        for i in range(41):
            phi = 90.0 * i / 40
            hit = [inside(c["points_mm"], self.point_mm(r_out - 1e-3, phi), 1e-3)
                   for c in self.carves]
            self.assertTrue(any(hit), phi)

    def bend_with_r_in(self, r_in):
        radius = r_in + self.chord / 2 + r.CARVE_GROW_M
        return r.RideBend(centre=(12.0, -30.0), bend_radius=radius, yaw_deg=90.0, floor=40.0)

    def least_r_in(self):
        return r.CARVE_GROW_M / math.radians(90.0 / r.BEND_SECTORS)

    def test_r_in_just_above_the_overlap_bound_gives_the_sectors(self):
        carves = r.bend_carves(self.bend_with_r_in(self.least_r_in() * 1.01), self.delta,
                               self.chord, FRAME, 99000.0)
        self.assertEqual(len(carves), r.BEND_SECTORS)
        for c in carves:
            self.assertTrue(convex_ccw(c["points_mm"]), c["points_mm"])

    def test_r_in_just_below_the_overlap_bound_raises(self):
        with self.assertRaises(ValueError):
            r.bend_carves(self.bend_with_r_in(self.least_r_in() * 0.99), self.delta, self.chord,
                          FRAME, 99000.0)


if __name__ == "__main__":
    unittest.main()
