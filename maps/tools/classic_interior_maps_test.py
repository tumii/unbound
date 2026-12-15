#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Checks over the twenty committed T1/T2 classic manifests (//maps:classic_t12_manifests): the
interior structures stay within their budget with no flag pedestal, keep the known arches open,
carry hole carves only where the missions have holes, and leave no thin sliver over a flag."""
import json
import math
import os
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp

# Interior structure ceiling per map (every structure is an interior's): the map's structure
# count with the fitted interior shapes (Rule S), plus 5 %, rounded down.
# ISSUE 26-12-15-12 Interior map BUDGET comment does not match its slab-map values
BUDGET = {
    "t1_raindance": 197,
    "t1_dangerous_crossing": 92,
    "t1_rollercoaster": 86,
    "t1_stonehenge": 102,
    "t1_scarabrae": 1506,
    "t2_dangerous_crossing": 134,
    "t2_katabatic": 1386,
    "t2_raindance": 361,
    "t2_riverdance": 3076,
    "t2_scarabrae": 232,
    "t1_ice_ridge": 197,
    "t1_snowblind": 180,
    "t2_slapdash": 1251,
    "t2_reversion": 2322,
    "t2_quagmire": 2841,
    "t2_firestorm": 956,
    "t2_desiccator": 2156,
    "t2_death_birds_fly": 3026,
    "t2_damnation": 3332,
    "t2_sanctuary": 3456,
}
# The interior structure count per map before the fitted shapes (boxes + wedges). Each map stays
# within 1.10 x its count, and the maps together within half of their sum, except the
# SLAB_MAPS, which trade count for clean faces and are bounded by their BUDGET alone.
BEFORE_FIT = {
    "t1_raindance": 419,
    "t1_dangerous_crossing": 233,
    "t1_rollercoaster": 1119,
    "t1_stonehenge": 103,
    "t1_scarabrae": 1041,
    "t2_dangerous_crossing": 251,
    "t2_katabatic": 2841,
    "t2_raindance": 590,
    "t2_riverdance": 676,
    "t2_scarabrae": 3026,
}
PER_MAP_SLACK = 1.10
# Maps holding a file kept by the round extraction for its open round surface (README, Rule S
# step 1), exempt from the per-map bound; t2_riverdance is bounded by its BUDGET instead.
ROUND_SURFACE_EXEMPT = ("t2_riverdance",)
# Maps whose interiors are regenerated with the facet slab pool (README, Rule S): their slab
# boxes may lie tilted on their faces.
SLAB_MAPS = (
    "t1_scarabrae", "t2_riverdance", "t1_ice_ridge", "t1_snowblind", "t2_slapdash", "t2_reversion",
    "t2_quagmire", "t2_firestorm", "t2_desiccator", "t2_death_birds_fly", "t2_damnation",
    "t2_sanctuary")
WITH_HOLES = (
    "t2_katabatic", "t2_raindance", "t2_desiccator", "t2_death_birds_fly", "t2_damnation")
MAY_HAVE_HOLES = ("t2_riverdance",)
PEDESTAL_HALF_MM = (4000.0, 4000.0, 500.0)
# The RiverDance mission tilts its bridge interiors about local x; the source's roll, in the
# engine's convention.
BRIDGE_ROLL_DEG = -9.740
BRIDGE_MIN_PIECES = 8


def manifest(name):
    with open(os.path.join("maps", name + "_source", name + ".json")) as f:
        return json.load(f)


def holds(box, p, tol=0.0):
    """Whether point p (x, y, z) mm lies strictly inside the yawed box (a frustum: the cylinder of
    its larger radius), shrunk by tol."""
    if box["kind"] == "frustum":
        r = max(box["bottom_radius_mm"], box["top_radius_mm"])
        return (math.hypot(p[0] - box["center_mm"][0], p[1] - box["center_mm"][1]) < r - tol
                and abs(p[2] - box["center_mm"][2]) < box["half_height_mm"] - tol)
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx = p[0] - box["center_mm"][0]
    dy = p[1] - box["center_mm"][1]
    dz = p[2] - box["center_mm"][2]
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    hx, hy, hz = box["half_mm"]
    return abs(u) < hx - tol and abs(v) < hy - tol and abs(dz) < hz - tol


def footprint_holds(box, x, y):
    """Whether (x, y) mm lies in the structure's footprint (FOOTPRINT_TOLERANCE_MM tolerance): a
    frustum's circle of its larger radius, a tilted structure's axis-aligned rectangle around the
    (x, y) of its world corners, otherwise its yawed rectangle of half_mm."""
    tolerance = cp.FOOTPRINT_TOLERANCE_MM
    if box["kind"] == "frustum":
        r = max(box["bottom_radius_mm"], box["top_radius_mm"])
        return (math.hypot(x - box["center_mm"][0], y - box["center_mm"][1])
                <= r + tolerance)
    if cp.is_tilted(box):
        corners = cp.structure_world_corners(box)
        xs = [corner[0] for corner in corners]
        ys = [corner[1] for corner in corners]
        return (min(xs) - tolerance <= x <= max(xs) + tolerance
                and min(ys) - tolerance <= y <= max(ys) + tolerance)
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx, dy = x - box["center_mm"][0], y - box["center_mm"][1]
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    return (abs(u) <= box["half_mm"][0] + cp.FOOTPRINT_TOLERANCE_MM
            and abs(v) <= box["half_mm"][1] + cp.FOOTPRINT_TOLERANCE_MM)


def flags_mm(doc):
    return [(o["team"], *o["position_mm"]) for o in doc["objectives"] if o["kind"] == "flag_stand"]


def local_z(s):
    """The unit local z of a structure in world axes: the bottom face's local x edge cross its
    local y edge (structure_world_corners order); world +z for a frustum (no angle keys)."""
    if s["kind"] == "frustum":
        return (0.0, 0.0, 1.0)
    c = cp.structure_world_corners(s)
    a = [c[1][k] - c[0][k] for k in range(3)]
    b = [c[3][k] - c[0][k] for k in range(3)]
    n = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    length = math.sqrt(sum(v * v for v in n))
    return tuple(v / length for v in n)


def interior_boxes(doc):
    """The manifest's structures (all of them are interior structures)."""
    return list(doc["structures"])


def z_range_mm(s):
    """A structure's (bottom, top) z (mm); a tilted one's from its world corners."""
    if cp.is_tilted(s):
        zs = [c[2] for c in cp.structure_world_corners(s)]
        return min(zs), max(zs)
    return s["center_mm"][2] - height_mm(s) / 2.0, s["center_mm"][2] + height_mm(s) / 2.0


def height_mm(s):
    """A structure's height (mm)."""
    return 2.0 * (s["half_height_mm"] if s["kind"] == "frustum" else s["half_mm"][2])


class ClassicInteriorMapsTest(unittest.TestCase):

    def test_box_budget(self):
        for name, budget in BUDGET.items():
            with self.subTest(name):
                doc = manifest(name)
                self.assertLessEqual(len(doc["structures"]), budget)
                for _, x, y, z in flags_mm(doc):
                    for s in doc["structures"]:
                        self.assertFalse(
                            s["kind"] == "box" and s.get("half_mm") == list(PEDESTAL_HALF_MM)
                            and abs(s["center_mm"][0] - x) <= 1.0
                            and abs(s["center_mm"][1] - y) <= 1.0, s)

    def test_count_within_the_per_map_slack_of_the_count_before_the_fit(self):
        for name, before in BEFORE_FIT.items():
            if name in ROUND_SURFACE_EXEMPT or name in SLAB_MAPS:
                continue
            with self.subTest(name):
                self.assertLessEqual(len(manifest(name)["structures"]), PER_MAP_SLACK * before)

    def test_maps_without_slabs_together_stay_within_half_of_their_count_before_the_fit(self):
        names = [name for name in BEFORE_FIT if name not in SLAB_MAPS]
        self.assertEqual(len(names), 8)
        total = sum(len(manifest(name)["structures"]) for name in names)
        self.assertLessEqual(total, sum(BEFORE_FIT[name] for name in names) // 2)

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
        # Over the flag: above the floor it stands on (the floor itself is the interior's own).
        for name in BUDGET:
            doc = manifest(name)
            for _, x, y, z in flags_mm(doc):
                for b in interior_boxes(doc):
                    bottom = b["center_mm"][2] - height_mm(b) / 2.0
                    if footprint_holds(b, x, y) and bottom >= z - cp.FOOTPRINT_TOLERANCE_MM:
                        with self.subTest(name, box=b):
                            self.assertGreaterEqual(height_mm(b), cp.MIN_CLEARED_HEIGHT_MM)

    def test_nothing_in_a_flag_column_touches_its_stand_disc(self):
        # A flag's z is its floor; no structure entering the 3 m column above it may reach into
        # the stand disc (clear_flag_headroom), so no crate is left beside the flag point.
        for name in BUDGET:
            doc = manifest(name)
            for _, x, y, z in flags_mm(doc):
                disc = list(cp.stand_disc_samples(x, y))
                for s in doc["structures"]:
                    bottom, top = z_range_mm(s)
                    if top <= z + cp.FOOTPRINT_TOLERANCE_MM or bottom >= z + cp.FLAG_HEADROOM_MM:
                        continue
                    with self.subTest(name, structure=s):
                        self.assertFalse(any(footprint_holds(s, px, py) for px, py in disc))

    def test_riverdance_bridge_pieces_carry_the_mission_roll(self):
        bridge = [s for s in manifest("t2_riverdance")["structures"]
                  if s["kind"] == "box" and abs(s.get("roll_deg", 0.0) - BRIDGE_ROLL_DEG) <= 0.01]
        self.assertGreaterEqual(len(bridge), BRIDGE_MIN_PIECES)

    def test_local_z_is_vertical_but_for_the_riverdance_bridge(self):
        # Local z is parallel or antiparallel to world z; on RiverDance it may instead make the
        # bridge roll with world +z or -z, and on a SLAB_MAPS map a box (a facet slab) may lie
        # tilted (its local z then may point down). Otherwise antiparallel only for a wedge.
        for name in BUDGET:
            for s in manifest(name)["structures"]:
                zz = max(-1.0, min(1.0, local_z(s)[2]))
                angle = math.degrees(math.acos(abs(zz)))
                tilted_slab = angle > 0.01 and name in SLAB_MAPS and s["kind"] == "box"
                with self.subTest(name, structure=s):
                    if angle > 0.01:
                        bridge = (name == "t2_riverdance"
                                  and abs(angle - abs(BRIDGE_ROLL_DEG)) <= 0.01)
                        self.assertTrue(bridge or tilted_slab)
                    if zz < 0.0 and not tilted_slab:
                        self.assertEqual(s["kind"], "wedge")


if __name__ == "__main__":
    unittest.main()
