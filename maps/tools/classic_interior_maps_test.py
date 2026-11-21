#!/usr/bin/env python3
"""Checks over the ten committed T1/T2 classic manifests (//maps:classic_t12_manifests): the
interior boxes stay within their budget, keep the known arches open, carry hole carves only
where the missions have holes, and leave no thin sliver over a flag."""
import json
import math
import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp

# Interior structure ceiling per map (boxes and wedges, pedestals excluded): the box and wedge
# total measured over every placed non-rock interior with no crop, burial drop or tightening
# drop applied (an upper bound), plus 5 % rounded down.
BUDGET = {
    "t1_raindance": 463,
    "t1_dangerous_crossing": 247,
    "t1_rollercoaster": 201,
    "t1_stonehenge": 144,
    "t1_scarabrae": 220,
    "t2_dangerous_crossing": 216,
    "t2_katabatic": 3028,
    "t2_raindance": 563,
    "t2_riverdance": 697,
    "t2_scarabrae": 1017,
}
WITH_HOLES = ("t2_katabatic", "t2_raindance")
MAY_HAVE_HOLES = ("t2_riverdance",)
# Maps whose interiors have visible, walkable, axis-aligned slopes.
WITH_WEDGES = ("t1_raindance", "t1_dangerous_crossing", "t2_dangerous_crossing", "t2_katabatic",
               "t2_raindance", "t2_riverdance", "t2_scarabrae")
# The RiverDance mission tilts its bridge interiors about local x; the source's roll, in the
# engine's convention.
BRIDGE_ROLL_DEG = -9.740
BRIDGE_MIN_PIECES = 8


def manifest(name):
    with open(os.path.join("maps", name + "_source", name + ".json")) as f:
        return json.load(f)


def holds(box, p, tol=0.0):
    """Whether point p (x, y, z) mm lies strictly inside the yawed box, shrunk by tol."""
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx = p[0] - box["center_mm"][0]
    dy = p[1] - box["center_mm"][1]
    dz = p[2] - box["center_mm"][2]
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    hx, hy, hz = box["half_mm"]
    return abs(u) < hx - tol and abs(v) < hy - tol and abs(dz) < hz - tol


def footprint_holds(box, x, y):
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx, dy = x - box["center_mm"][0], y - box["center_mm"][1]
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    return (abs(u) <= box["half_mm"][0] + cp.FOOTPRINT_TOLERANCE_MM
            and abs(v) <= box["half_mm"][1] + cp.FOOTPRINT_TOLERANCE_MM)


def flags_mm(doc):
    return [(o["team"], *o["position_mm"]) for o in doc["objectives"] if o["kind"] == "flag_stand"]


def interior_boxes(doc):
    """The manifest's structures without the flag pedestals."""
    _, pedestals = cp.flag_objectives_and_pedestals(flags_mm(doc))

    def key(b):
        return tuple(round(v, 1) for v in list(b["center_mm"]) + list(b["half_mm"]))
    pedestal_keys = {key(p) for p in pedestals}
    return [s for s in doc["structures"] if key(s) not in pedestal_keys]


class ClassicInteriorMapsTest(unittest.TestCase):

    def test_box_budget(self):
        for name, budget in BUDGET.items():
            with self.subTest(name):
                doc = manifest(name)
                self.assertLessEqual(len(doc["structures"]), budget + 2)
                self.assertEqual(len(doc["structures"]) - len(interior_boxes(doc)), 2)

    def test_stonehenge_arch_is_open(self):
        boxes = interior_boxes(manifest("t1_stonehenge"))
        yaw = math.radians(46.98)
        d = (-math.sin(yaw), math.cos(yaw))
        base = (-13275.2, 1913.9, 126030.3)
        for n in range(-38, 39):
            t = n * 500.0
            p = (base[0] + d[0] * t, base[1] + d[1] * t, base[2])
            for b in boxes:
                self.assertFalse(holds(b, p), (p, b))

    def test_raindance_bridge_arch_is_open(self):
        p = (-27141.0, -91693.0, 50000.0)
        for b in interior_boxes(manifest("t1_raindance")):
            self.assertFalse(holds(b, p), b)

    def test_hole_carves_only_where_the_missions_have_holes(self):
        for name in BUDGET:
            with self.subTest(name):
                doc = manifest(name)
                if name in WITH_HOLES:
                    self.assertGreaterEqual(len(doc.get("regions", [])), 1)
                elif name not in MAY_HAVE_HOLES:
                    self.assertNotIn("regions", doc)
                for r in doc.get("regions", []):
                    self.assertEqual(r["shape"], "polygon")
                    self.assertEqual(r["sign"], "void")
                    self.assertEqual(r["extent"], "z_span")
                    self.assertLess(r["z_min_mm"], r["z_max_mm"])

    def test_no_sliver_over_a_flag(self):
        for name in BUDGET:
            doc = manifest(name)
            for _, x, y, _ in flags_mm(doc):
                for b in interior_boxes(doc):
                    if footprint_holds(b, x, y):
                        with self.subTest(name, box=b):
                            self.assertGreaterEqual(2.0 * b["half_mm"][2], cp.MIN_CLEARED_HEIGHT_MM)

    def test_maps_with_walkable_slopes_hold_wedges(self):
        for name in WITH_WEDGES:
            with self.subTest(name):
                kinds = [s["kind"] for s in manifest(name)["structures"]]
                self.assertIn("wedge", kinds)

    def test_no_wedge_is_tilted(self):
        for name in BUDGET:
            for s in manifest(name)["structures"]:
                if s["kind"] == "wedge":
                    with self.subTest(name, wedge=s):
                        self.assertNotIn("pitch_deg", s)
                        self.assertNotIn("roll_deg", s)

    def test_riverdance_bridge_pieces_carry_the_mission_roll(self):
        bridge = [s for s in manifest("t2_riverdance")["structures"]
                  if s["kind"] == "box" and abs(s.get("roll_deg", 0.0) - BRIDGE_ROLL_DEG) <= 0.01]
        self.assertGreaterEqual(len(bridge), BRIDGE_MIN_PIECES)

    def test_only_the_riverdance_bridge_is_tilted(self):
        for name in BUDGET:
            for s in manifest(name)["structures"]:
                if "roll_deg" in s or "pitch_deg" in s:
                    with self.subTest(name, structure=s):
                        self.assertEqual(name, "t2_riverdance")
                        self.assertEqual(s["kind"], "box")
                        self.assertLessEqual(abs(s.get("roll_deg", 0.0) - BRIDGE_ROLL_DEG), 0.01)
                        self.assertLess(abs(s.get("pitch_deg", 0.0)), 0.01)


if __name__ == "__main__":
    unittest.main()
