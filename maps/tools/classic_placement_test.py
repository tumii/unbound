#!/usr/bin/env python3
"""Tests for maps/tools/classic_placement.py, from its docstrings."""
import copy
import math
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp


def _box(x, y, z_bottom, z_top, half_xy=(2000.0, 2000.0), yaw_deg=None):
    box = {
        "kind": "box",
        "center_mm": [x, y, (z_bottom + z_top) / 2.0],
        "half_mm": [half_xy[0], half_xy[1], (z_top - z_bottom) / 2.0],
        "ground_relative": False,
    }
    if yaw_deg is not None:
        box["yaw_deg"] = yaw_deg
    return box


def _bottom_top(box):
    return (box["center_mm"][2] - box["half_mm"][2], box["center_mm"][2] + box["half_mm"][2])


class InteriorBoxTest(unittest.TestCase):

    def assertVec(self, got, want, places=6):
        self.assertEqual(len(got), len(want))
        for g, w in zip(got, want):
            self.assertAlmostEqual(g, w, places=places)

    def test_yaw_zero_centres_on_position_plus_bounds_midpoint(self):
        box = cp.interior_box((10.0, 20.0, 5.0), 0.0, ((-1.0, -2.0, 0.0), (3.0, 4.0, 6.0)), (0.0, 0.0))
        self.assertEqual(box["kind"], "box")
        self.assertIs(box["ground_relative"], False)
        self.assertVec(box["center_mm"], (11000.0, 21000.0, 8000.0))
        self.assertVec(box["half_mm"], (2000.0, 3000.0, 3000.0))
        self.assertEqual(set(box), {"kind", "center_mm", "half_mm", "ground_relative"})

    def test_origin_is_subtracted_from_x_and_y_only(self):
        bounds = ((-1.0, -1.0, 0.0), (1.0, 1.0, 2.0))
        at_zero = cp.interior_box((10.0, 20.0, 5.0), 0.0, bounds, (0.0, 0.0))
        shifted = cp.interior_box((10.0, 20.0, 5.0), 0.0, bounds, (4.0, -3.0))
        self.assertVec(shifted["center_mm"], (at_zero["center_mm"][0] - 4000.0,
                                              at_zero["center_mm"][1] + 3000.0,
                                              at_zero["center_mm"][2]))

    def test_quarter_yaw_turns_local_plus_y_to_world_minus_x(self):
        box = cp.interior_box((0.0, 0.0, 0.0), math.pi / 2, ((-1.0, 0.0, 0.0), (1.0, 4.0, 2.0)), (0.0, 0.0))
        self.assertVec(box["center_mm"], (-2000.0, 0.0, 1000.0), places=3)
        self.assertVec(box["half_mm"], (1000.0, 2000.0, 1000.0))
        self.assertAlmostEqual(box["yaw_deg"], 90.0)
        self.assertEqual(set(box), {"kind", "center_mm", "half_mm", "ground_relative", "yaw_deg"})

    def test_yaw_deg_is_degrees_of_yaw(self):
        box = cp.interior_box((0.0, 0.0, 0.0), -0.47998, ((-1.0, -1.0, 0.0), (1.0, 1.0, 1.0)), (0.0, 0.0))
        self.assertAlmostEqual(box["yaw_deg"], math.degrees(-0.47998))

    def test_scale_scales_half_extents_and_centre_offset(self):
        bounds = ((-2.0, -2.0, 0.0), (6.0, 2.0, 8.0))
        box = cp.interior_box((0.0, 0.0, 1.0), 0.0, bounds, (0.0, 0.0), scale=(0.5, 0.5, 0.75))
        self.assertVec(box["half_mm"], (2000.0, 1000.0, 3000.0))
        self.assertVec(box["center_mm"], (1000.0, 0.0, 1000.0 + 3000.0))


class ClearFlagsTest(unittest.TestCase):
    FLAG = (1, 0.0, 0.0, 10000.0)

    def _one(self, box):
        return cp.clear_flags([box], [self.FLAG])

    def test_box_holding_flag_from_below_gets_top_under_the_flag(self):
        out = self._one(_box(0.0, 0.0, 5000.0, 20000.0))
        self.assertEqual(len(out), 1)
        bottom, top = _bottom_top(out[0])
        self.assertAlmostEqual(bottom, 5000.0)
        self.assertAlmostEqual(top, self.FLAG[3] - cp.FLAG_STAND_DROP_MM)

    def test_box_below_flag_clipped_only_when_its_top_is_above_the_stand_drop(self):
        high = self._one(_box(0.0, 0.0, 5000.0, 9500.0))
        self.assertAlmostEqual(_bottom_top(high[0])[1], self.FLAG[3] - cp.FLAG_STAND_DROP_MM)
        low = _box(0.0, 0.0, 5000.0, 8000.0)
        self.assertEqual(self._one(low), [low])

    def test_bottom_just_under_headroom_is_raised_to_headroom(self):
        limit = self.FLAG[3] + cp.FLAG_HEADROOM_MM
        out = self._one(_box(0.0, 0.0, limit - 1.0, 30000.0))
        bottom, top = _bottom_top(out[0])
        self.assertAlmostEqual(bottom, limit)
        self.assertAlmostEqual(top, 30000.0)

    def test_bottom_just_above_headroom_is_unchanged(self):
        box = _box(0.0, 0.0, self.FLAG[3] + cp.FLAG_HEADROOM_MM + 1.0, 30000.0)
        self.assertEqual(self._one(box), [box])

    def test_box_clipped_to_zero_height_is_dropped(self):
        self.assertEqual(self._one(_box(0.0, 0.0, 9000.0, 15000.0)), [])
        self.assertEqual(self._one(_box(0.0, 0.0, 10000.0, 12000.0)), [])

    def test_box_beside_the_flag_is_unchanged_and_order_kept(self):
        a = _box(50000.0, 0.0, 0.0, 20000.0)
        b = _box(0.0, 50000.0, 0.0, 20000.0)
        self.assertEqual(cp.clear_flags([a, b], [self.FLAG]), [a, b])

    def test_footprint_follows_yaw(self):
        # Long along local y; turned 90 degrees it is long along world x.
        flag = (1, 5000.0, 0.0, 10000.0)
        yawed = _box(0.0, 0.0, 5000.0, 20000.0, half_xy=(1000.0, 10000.0), yaw_deg=90.0)
        out = cp.clear_flags([yawed], [flag])
        self.assertAlmostEqual(_bottom_top(out[0])[1], 9000.0)
        unyawed = _box(0.0, 0.0, 5000.0, 20000.0, half_xy=(1000.0, 10000.0))
        self.assertEqual(cp.clear_flags([unyawed], [flag]), [unyawed])

    def test_box_without_centre_or_half_raises_key_error(self):
        for missing in ("center_mm", "half_mm"):
            box = _box(50000.0, 0.0, 0.0, 20000.0)
            del box[missing]
            with self.subTest(missing=missing), self.assertRaises(KeyError):
                cp.clear_flags([box], [self.FLAG])

    def test_other_keys_are_copied(self):
        box = dict(_box(0.0, 0.0, 5000.0, 20000.0), fill_color=[1, 0, 0, 1])
        self.assertEqual(cp.clear_flags([box], [self.FLAG])[0]["fill_color"], [1, 0, 0, 1])

    def test_inputs_are_not_modified_and_footprint_is_kept(self):
        box = _box(100.0, -200.0, 5000.0, 20000.0, half_xy=(3000.0, 4000.0), yaw_deg=30.0)
        before = copy.deepcopy(box)
        flags = [self.FLAG]
        out = cp.clear_flags([box], flags)
        self.assertEqual(box, before)
        self.assertEqual(flags, [self.FLAG])
        self.assertEqual(list(out[0]["center_mm"][:2]), before["center_mm"][:2])
        self.assertEqual(list(out[0]["half_mm"][:2]), before["half_mm"][:2])
        self.assertEqual(out[0]["yaw_deg"], 30.0)


class QuarterTurnsTest(unittest.TestCase):

    def test_axis_directions(self):
        for (dx, dy), k in (((0, 10), 0), ((10, 0), 1), ((0, -10), 2), ((-10, 0), 3)):
            with self.subTest(dx=dx, dy=dy):
                flags = [(1, 5.0, 5.0, 0.0), (2, 5.0 + dx, 5.0 + dy, 0.0)]
                self.assertEqual(cp.quarter_turns(flags), k)

    def test_ties_go_to_the_lower_k(self):
        self.assertEqual(cp.quarter_turns([(1, 0.0, 0.0, 0.0), (2, 10.0, 10.0, 0.0)]), 0)


class FlagObjectivesAndPedestalsTest(unittest.TestCase):

    def test_one_stand_and_one_pedestal_per_team_sorted(self):
        objectives, pedestals = cp.flag_objectives_and_pedestals(
            [(2, 100.0, 200.0, 3000.0), (1, -100.0, -200.0, 4000.0)])
        self.assertEqual([o["team"] for o in objectives], [1, 2])
        for o in objectives:
            self.assertEqual(o["kind"], "flag_stand")
            self.assertIs(o["ground_relative"], False)
            self.assertEqual(set(o), {"kind", "team", "position_mm", "ground_relative"})
        self.assertEqual(list(objectives[0]["position_mm"]), [-100.0, -200.0, 4000.0])
        self.assertEqual(list(objectives[1]["position_mm"]), [100.0, 200.0, 3000.0])
        self.assertEqual(len(pedestals), 2)
        self.assertEqual(list(pedestals[0]["center_mm"]), [-100.0, -200.0, 3500.0])
        self.assertEqual(list(pedestals[1]["center_mm"]), [100.0, 200.0, 2500.0])
        for p in pedestals:
            self.assertEqual(p["kind"], "box")
            self.assertIs(p["ground_relative"], False)
            self.assertEqual(set(p), {"kind", "center_mm", "half_mm", "ground_relative"})
            self.assertEqual(list(p["half_mm"]), list(cp.PEDESTAL_HALF_MM))


if __name__ == "__main__":
    unittest.main()
