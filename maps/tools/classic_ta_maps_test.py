#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Checks over the committed Tribes: Ascend manifests (//maps:classic_ta_manifests): Arx Novena's
aqueduct ride is one chain of concave troughs and quarter-turn bends, level or gently sloped at
the bends with one shell thickness there, clear of building boxes inside the trough, and point
symmetric through the map centre.

Ride arcs are told from ramp arcs by their sweep: a network arc has the bends' sweep (the chord
of the ride network), a ramp arc its own fitted one.
"""
import collections
import json
import math
import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import ta_ride

TROUGH_RADIUS_MM = 11000.0
END_XY_MM = 1.0
END_Z_MM = 50.0
CLEARANCE_MM = 10000.0
STEP_MM = 2000.0


def manifest(name):
    with open(os.path.join("maps", name + "_source", name + ".json")) as f:
        return json.load(f)


def unit(deg):
    return (math.cos(math.radians(deg)), math.sin(math.radians(deg)))


def arc_ends(s):
    """An arc's end axis points (mm): centre -/+ length/2 along local +y, lifted by slope."""
    c, half = s["center_mm"], s["length_mm"] / 2
    u = unit(s["yaw_deg"] + 90.0)
    return [(c[0] + k * half * u[0], c[1] + k * half * u[1], c[2] + k * s["slope"] * half)
            for k in (-1.0, 1.0)]


def bend_ends(s):
    """A bend's end axis points (mm): centre + bend_radius u(yaw) and u(yaw + 90)."""
    c, rb = s["center_mm"], s["bend_radius_mm"]
    return [(c[0] + rb * unit(s["yaw_deg"] + deg)[0], c[1] + rb * unit(s["yaw_deg"] + deg)[1],
             c[2]) for deg in (0.0, 90.0)]


def matches(p, q):
    return math.hypot(p[0] - q[0], p[1] - q[1]) <= END_XY_MM and abs(p[2] - q[2]) <= END_Z_MM


class BoxIndex:
    """Boxes bucketed on a coarse x/y grid for point queries."""
    CELL = 20000.0

    def __init__(self, boxes):
        self.cells = collections.defaultdict(list)
        for b in boxes:
            c, h = b["center_mm"], b["half_mm"]
            for gx in range(int(math.floor((c[0] - h[0]) / self.CELL)),
                            int(math.floor((c[0] + h[0]) / self.CELL)) + 1):
                for gy in range(int(math.floor((c[1] - h[1]) / self.CELL)),
                                int(math.floor((c[1] + h[1]) / self.CELL)) + 1):
                    self.cells[(gx, gy)].append(b)

    def containing(self, p):
        key = (int(math.floor(p[0] / self.CELL)), int(math.floor(p[1] / self.CELL)))
        return [b for b in self.cells.get(key, ())
                if all(abs(p[i] - b["center_mm"][i]) < b["half_mm"][i] for i in range(3))]


def clearance_points(axis, across):
    """Points CLEARANCE_MM from an axis point at 0 and +-45 degrees from straight down, across
    being the horizontal unit vector perpendicular to the axis."""
    pts = []
    for ang in (-45.0, 0.0, 45.0):
        s, c = math.sin(math.radians(ang)), math.cos(math.radians(ang))
        pts.append((axis[0] + CLEARANCE_MM * s * across[0], axis[1] + CLEARANCE_MM * s * across[1],
                    axis[2] - CLEARANCE_MM * c))
    return pts


class ArxNovenaRideTest(unittest.TestCase):

    @classmethod
    def setUpClass(cls):
        doc = manifest("ta_arx_novena")
        cls.structures = doc["structures"]
        cls.bends = [s for s in cls.structures if s["kind"] == "bend"]
        cls.boxes = [s for s in cls.structures if s["kind"] == "box"]
        sweep = cls.bends[0]["sweep_deg"] if cls.bends else None
        cls.network = [s for s in cls.structures if s["kind"] == "arc" and s.get("concave")
                       and s["radius_mm"] == TROUGH_RADIUS_MM and sweep is not None
                       and abs(s["sweep_deg"] - sweep) <= 0.01]

    def test_four_concave_quarter_bends_of_one_radius(self):
        self.assertEqual(len(self.bends), 4)
        radii = [b["bend_radius_mm"] for b in self.bends]
        self.assertLessEqual(max(radii) - min(radii), 1.0)
        for b in self.bends:
            self.assertEqual(b["bend_deg"], 90.0)
            self.assertEqual(b["radius_mm"], TROUGH_RADIUS_MM)
            self.assertIs(b["concave"], True)
            # concave bend: its outer shell stays inside the bend radius
            self.assertGreaterEqual(b["bend_radius_mm"], b["radius_mm"] + b["thickness_mm"])

    def test_network_arcs_and_bends_share_one_thickness(self):
        self.assertTrue(self.network)
        self.assertEqual({s["thickness_mm"] for s in self.network + self.bends},
                         {self.bends[0]["thickness_mm"]})

    def ends(self):
        out = []
        for i, s in enumerate(self.network + self.bends):
            pts = arc_ends(s) if s["kind"] == "arc" else bend_ends(s)
            out += [(i, p) for p in pts]
        return out

    def test_arcs_and_bends_form_one_chain_with_two_open_ends(self):
        ends = self.ends()
        unmatched = []
        for k, (i, p) in enumerate(ends):
            partners = [j for j, (o, q) in enumerate(ends) if j != k and o != i and matches(p, q)]
            self.assertLessEqual(len(partners), 1, p)
            if not partners:
                unmatched.append(p)
        self.assertEqual(len(unmatched), 2, unmatched)
        a, b = unmatched
        # the two open ends are each other's point reflection through the map centre
        self.assertLessEqual(math.hypot(a[0] + b[0], a[1] + b[1]), 1000.0)
        # one chain: walking the joints from one open end visits every piece
        pieces = len(self.network) + len(self.bends)
        by_piece = collections.defaultdict(list)
        for i, p in ends:
            by_piece[i].append(p)
        start = next(i for i, p in ends if p is a)
        seen, cur, came = {start}, start, a
        while True:
            out = next(p for p in by_piece[cur] if p is not came)
            nxt = [(j, q) for j, q in ends if j != cur and matches(out, q)]
            if not nxt:
                break
            cur, came = nxt[0]
            self.assertNotIn(cur, seen)
            seen.add(cur)
        self.assertEqual(len(seen), pieces)

    def joined_arcs(self, bend):
        return [a for a in self.network
                if any(matches(e, q) for e in bend_ends(bend) for q in arc_ends(a))]

    def test_arcs_at_a_bend_are_gently_sloped_and_as_thick_as_the_bend(self):
        for b in self.bends:
            joined = self.joined_arcs(b)
            self.assertEqual(len(joined), 2, b)
            for a in joined:
                self.assertLessEqual(abs(a["slope"]), ta_ride.CORNER_SLOPE_MAX)
                self.assertEqual(a["thickness_mm"], b["thickness_mm"])

    def test_no_box_inside_the_trough_clearance(self):
        index = BoxIndex(self.boxes)
        self.assertTrue(index.containing(self.boxes[0]["center_mm"]))
        hits = []
        for a in self.network:
            u = unit(a["yaw_deg"] + 90.0)
            across = (-u[1], u[0])
            n = int(a["length_mm"] // STEP_MM)
            for k in range(n + 1):
                t = -a["length_mm"] / 2 + k * STEP_MM
                c = a["center_mm"]
                axis = (c[0] + t * u[0], c[1] + t * u[1], c[2] + a["slope"] * t)
                hits += [(p, "arc") for p in clearance_points(axis, across)
                         if index.containing(p)]
        for b in self.bends:
            c, rb = b["center_mm"], b["bend_radius_mm"]
            n = int((math.pi / 2 * rb) // STEP_MM)
            for k in range(n + 1):
                phi = 90.0 * k / n
                radial = unit(b["yaw_deg"] + phi)
                axis = (c[0] + rb * radial[0], c[1] + rb * radial[1], c[2])
                hits += [(p, "bend") for p in clearance_points(axis, radial)
                         if index.containing(p)]
        self.assertEqual(hits, [])

    def test_every_bend_has_a_point_reflected_partner(self):
        for b in self.bends:
            c = b["center_mm"]
            partners = [o for o in self.bends
                        if abs(o["bend_radius_mm"] - b["bend_radius_mm"]) <= 1.0
                        and math.hypot(o["center_mm"][0] + c[0], o["center_mm"][1] + c[1]) <= 150.0
                        and abs(o["center_mm"][2] - c[2]) <= 50.0]
            self.assertTrue(partners, b)

    def test_every_network_arc_has_a_point_reflected_partner(self):
        for a in self.network:
            c = a["center_mm"]
            u = unit(a["yaw_deg"] + 90.0)
            rc = (-c[0], -c[1], c[2])
            found = False
            for o in self.network:
                ou = unit(o["yaw_deg"] + 90.0)
                if abs(u[0] * ou[1] - u[1] * ou[0]) > 1e-3:
                    continue
                oc = o["center_mm"]
                off_line = abs((oc[0] - rc[0]) * -u[1] + (oc[1] - rc[1]) * u[0])
                if (off_line <= 200.0 and abs(abs(o["slope"]) - abs(a["slope"])) <= 0.002
                        and abs(o["length_mm"] - a["length_mm"]) <= 2500.0
                        and math.dist(oc, rc) <= 1500.0):
                    found = True
            self.assertTrue(found, a)


if __name__ == "__main__":
    unittest.main()
