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


class ClearFlagsMinHeightTest(unittest.TestCase):
    FLAG = (1, 0.0, 0.0, 10000.0)

    def _lowered_to(self, height_mm, min_height_mm=None):
        # Bottom 0 under the flag: the top is lowered to FLAG.z - FLAG_STAND_DROP_MM.
        flag = (1, 0.0, 0.0, height_mm + cp.FLAG_STAND_DROP_MM)
        box = _box(0.0, 0.0, 0.0, 20000.0)
        if min_height_mm is None:
            return cp.clear_flags([box], [flag])
        return cp.clear_flags([box], [flag], min_height_mm)

    def test_lowered_box_shorter_than_the_minimum_is_dropped(self):
        self.assertEqual(self._lowered_to(400.0, 500.0), [])

    def test_lowered_box_taller_than_the_minimum_is_kept(self):
        out = self._lowered_to(600.0, 500.0)
        self.assertEqual(len(out), 1)
        bottom, top = _bottom_top(out[0])
        self.assertAlmostEqual(top - bottom, 600.0)

    def test_raised_box_shorter_than_the_minimum_is_dropped(self):
        limit = self.FLAG[3] + cp.FLAG_HEADROOM_MM
        box = _box(0.0, 0.0, limit - 1000.0, limit + 400.0)
        self.assertEqual(cp.clear_flags([box], [self.FLAG], 500.0), [])

    def test_untouched_short_box_is_kept(self):
        short = _box(50000.0, 0.0, 0.0, 100.0)
        self.assertEqual(cp.clear_flags([short], [self.FLAG], 500.0), [short])

    def test_default_keeps_the_rules_without_a_minimum(self):
        out = self._lowered_to(400.0)
        self.assertEqual(len(out), 1)
        bottom, top = _bottom_top(out[0])
        self.assertAlmostEqual(top - bottom, 400.0)


class PlaceInteriorBoxesTest(unittest.TestCase):

    def test_maps_interior_box_over_the_boxes_in_order(self):
        boxes = [((-1.0, -2.0, 0.0), (3.0, 4.0, 6.0)), ((5.0, 0.5, 1.0), (6.0, 1.5, 9.0)),
                 ((-8.0, -8.0, -1.0), (-7.0, 8.0, 0.0))]
        for yaw, scale in ((0.0, (1.0, 1.0, 1.0)), (0.7, (1.0, 2.0, 0.5)), (-2.1, (0.75, 0.75, 1.25))):
            got = cp.place_interior_boxes((10.0, 20.0, 5.0), yaw, boxes, (3.0, -4.0), scale)
            want = [cp.interior_box((10.0, 20.0, 5.0), yaw, b, (3.0, -4.0), scale) for b in boxes]
            self.assertEqual(got, want)

    def test_default_scale_is_unit(self):
        boxes = [((-1.0, -2.0, 0.0), (3.0, 4.0, 6.0))]
        self.assertEqual(cp.place_interior_boxes((1.0, 2.0, 3.0), 0.3, boxes, (0.0, 0.0)),
                         [cp.interior_box((1.0, 2.0, 3.0), 0.3, boxes[0], (0.0, 0.0))])

    def test_no_boxes_give_none(self):
        self.assertEqual(cp.place_interior_boxes((1.0, 2.0, 3.0), 0.3, [], (0.0, 0.0)), [])


class DropBuriedTest(unittest.TestCase):

    def test_box_above_flat_terrain_is_kept(self):
        box = _box(0.0, 0.0, 2000.0, 5000.0)
        out = cp.drop_buried([box], lambda x, y: 0.0)
        self.assertEqual(len(out), 1)
        self.assertIs(out[0], box)

    def test_top_clearing_the_terrain_at_one_corner_only_is_kept(self):
        box = _box(0.0, 0.0, -9000.0, 1000.0)  # half 2000 x 2000

        def height(x, y):
            return 0.0 if x < -1999.0 and y < -1999.0 else 5000.0
        self.assertEqual(cp.drop_buried([box], height), [box])

    def test_top_under_the_terrain_everywhere_is_dropped(self):
        box = _box(0.0, 0.0, -9000.0, 1000.0)
        self.assertEqual(cp.drop_buried([box], lambda x, y: 5000.0), [])

    def test_top_equal_to_the_minimum_is_dropped(self):
        box = _box(0.0, 0.0, -9000.0, 1000.0)
        self.assertEqual(cp.drop_buried([box], lambda x, y: 1000.0), [])

    def test_yawed_box_samples_its_rotated_footprint(self):
        # Long along local x; turned 90 degrees it reaches world y = +-4000. The terrain is low
        # only out there, outside the unrotated footprint.
        def height(x, y):
            return 0.0 if abs(y) > 2000.0 and abs(x) < 600.0 else 5000.0
        yawed = _box(0.0, 0.0, -9000.0, 1000.0, half_xy=(4000.0, 500.0), yaw_deg=90.0)
        unyawed = _box(0.0, 0.0, -9000.0, 1000.0, half_xy=(4000.0, 500.0))
        self.assertEqual(cp.drop_buried([yawed], height), [yawed])
        self.assertEqual(cp.drop_buried([unyawed], height), [])

    def test_kept_boxes_keep_their_order(self):
        a = _box(0.0, 0.0, 0.0, 3000.0)
        b = _box(9000.0, 0.0, -5000.0, -1000.0)
        c = _box(-9000.0, 0.0, 0.0, 3000.0)
        self.assertEqual(cp.drop_buried([a, b, c], lambda x, y: 0.0), [a, c])


# --- wedges and tilted interiors ---

class _Wedge:
    """A SlopeWedge-shaped value (the fields place_interior_wedges reads)."""

    def __init__(self, axis, rises_positive, a0, a1, b0, b1, z_lo, z_hi):
        self.axis, self.rises_positive = axis, rises_positive
        self.a0, self.a1, self.b0, self.b1, self.z_lo, self.z_hi = a0, a1, b0, b1, z_lo, z_hi


class _DownWedge(_Wedge):
    """A SlopeWedge-shaped value carrying `down`."""

    def __init__(self, *args, down=True):
        super().__init__(*args)
        self.down = down


def _rz(a):
    c, s = math.cos(a), math.sin(a)
    return ((c, -s, 0.0), (s, c, 0.0), (0.0, 0.0, 1.0))


def _ry(a):
    c, s = math.cos(a), math.sin(a)
    return ((c, 0.0, s), (0.0, 1.0, 0.0), (-s, 0.0, c))


def _rx(a):
    c, s = math.cos(a), math.sin(a)
    return ((1.0, 0.0, 0.0), (0.0, c, -s), (0.0, s, c))


def _mul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)) for i in range(3))


def _apply(m, v):
    return tuple(sum(m[i][k] * v[k] for k in range(3)) for i in range(3))


def _wedge_local_corners(w):
    """The six local corners (metres) of a SlopeWedge's solid: the footprint at z_lo, then the
    high edge at z_hi."""
    high = w.a1 if w.rises_positive else w.a0

    def p(a, b, z):
        return (a, b, z) if w.axis == 0 else (b, a, z)
    return ([p(a, b, w.z_lo) for a in (w.a0, w.a1) for b in (w.b0, w.b1)]
            + [p(high, b, w.z_hi) for b in (w.b0, w.b1)])


def _down_wedge_local_corners(w):
    """The six local corners (metres) of a downward SlopeWedge's solid: the footprint at z_hi,
    then the low edge at z_lo."""
    low = w.a0 if w.rises_positive else w.a1

    def p(a, b, z):
        return (a, b, z) if w.axis == 0 else (b, a, z)
    return ([p(a, b, w.z_hi) for a in (w.a0, w.a1) for b in (w.b0, w.b1)]
            + [p(low, b, w.z_lo) for b in (w.b0, w.b1)])


def _box_local_corners(lo, hi):
    return [(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]


def _norm180(deg):
    deg = math.fmod(deg, 360.0)
    if deg <= -180.0:
        deg += 360.0
    if deg > 180.0:
        deg -= 360.0
    return deg


def _close(test, got, want, delta):
    test.assertEqual(len(got), len(want))
    for g, w in zip(sorted(got), sorted(want)):
        for k in range(3):
            test.assertAlmostEqual(g[k], w[k], delta=delta, msg=(g, w))


def _same_points(test, got, want, delta):
    """got and want hold the same points to delta, in any order (one to one)."""
    test.assertEqual(len(got), len(want))
    left = list(got)
    for w in want:
        hit = [g for g in left if all(abs(g[k] - w[k]) <= delta for k in range(3))]
        test.assertTrue(hit, (w, got))
        left.remove(hit[0])


RAMP_X = _Wedge(0, True, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
POS = (100.0, 50.0, 20.0)
ORIGIN = (10.0, -5.0)


def _world(p, r, scale):
    x, y, z = _apply(r, tuple(p[k] * scale[k] for k in range(3)))
    return ((POS[0] - ORIGIN[0] + x) * 1000.0, (POS[1] - ORIGIN[1] + y) * 1000.0,
            (POS[2] + z) * 1000.0)


class PlaceInteriorWedgesTest(unittest.TestCase):

    def test_turn_per_axis_and_direction_is_added_to_the_yaw(self):
        yaw = 30.0
        for axis, rising, turn in ((0, True, 0.0), (0, False, 180.0), (1, True, 90.0),
                                   (1, False, -90.0)):
            w = _Wedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
            out, = cp.place_interior_wedges(POS, math.radians(yaw), [w], ORIGIN)
            self.assertEqual(out["kind"], "wedge")
            self.assertFalse(out["ground_relative"])
            self.assertAlmostEqual(out["yaw_deg"], _norm180(yaw + turn), places=6)
            self.assertGreater(out["yaw_deg"], -180.0)
            self.assertLessEqual(out["yaw_deg"], 180.0)

    def test_zero_yaw_is_omitted(self):
        out, = cp.place_interior_wedges(POS, 0.0, [RAMP_X], ORIGIN)
        self.assertNotIn("yaw_deg", out)

    def test_high_edge_lies_at_the_high_end_of_the_slope(self):
        yaw = math.radians(-35.0)
        scale = (1.5, 0.5, 2.0)
        for axis in (0, 1):
            for rising in (True, False):
                w = _Wedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                out, = cp.place_interior_wedges(POS, yaw, [w], ORIGIN, scale)
                corners = [tuple(c) for c in cp.structure_world_corners(out)]
                local = _wedge_local_corners(w)
                _close(self, corners, [_world(p, _rz(yaw), scale) for p in local], 1e-3)
                # The structure's two top corners (wedge-local +x) are the slope's high edge.
                _close(self, corners[4:], [_world(p, _rz(yaw), scale) for p in local[4:]], 1e-3)

    def test_scale_applies_per_local_axis(self):
        scale = (2.0, 3.0, 0.5)
        x_ramp, = cp.place_interior_wedges(POS, 0.0, [RAMP_X], ORIGIN, scale)
        for got, want in zip(x_ramp["half_mm"], (2.0 * 2000.0, 3.0 * 2000.0, 0.5 * 1000.0)):
            self.assertAlmostEqual(got, want, places=6)
        y_ramp = _Wedge(1, True, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
        out, = cp.place_interior_wedges(POS, 0.0, [y_ramp], ORIGIN, scale)
        # Wedge-local x runs along the slope, interior y here.
        for got, want in zip(out["half_mm"], (3.0 * 2000.0, 2.0 * 2000.0, 0.5 * 1000.0)):
            self.assertAlmostEqual(got, want, places=6)

    def test_order_is_kept(self):
        a = _Wedge(0, True, 0.0, 2.0, 0.0, 2.0, 0.0, 1.0)
        b = _Wedge(0, True, 10.0, 12.0, 0.0, 2.0, 0.0, 1.0)
        out = cp.place_interior_wedges(POS, 0.0, [a, b], ORIGIN)
        self.assertLess(out[0]["center_mm"][0], out[1]["center_mm"][0])


TURN = {(0, True): 0.0, (0, False): 180.0, (1, True): 90.0, (1, False): -90.0}
CASES = [(axis, rising) for axis in (0, 1) for rising in (True, False)]


class PlaceDownwardWedgesTest(unittest.TestCase):

    def test_downward_wedge_rolls_half_a_turn_with_the_mirrored_yaw(self):
        yaw = 30.0
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                w = _DownWedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                out, = cp.place_interior_wedges(POS, math.radians(yaw), [w], ORIGIN)
                self.assertEqual(out["kind"], "wedge")
                self.assertFalse(out["ground_relative"])
                self.assertEqual(out["roll_deg"], 180.0)
                self.assertNotIn("pitch_deg", out)
                want = _norm180(yaw + TURN[(axis, not rising)])
                self.assertAlmostEqual(out.get("yaw_deg", 0.0), want, places=6)

    def test_downward_wedge_keeps_the_upward_centre_and_half_extents(self):
        scale = (1.5, 0.5, 2.0)
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                args = (axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                up, = cp.place_interior_wedges(POS, 0.4, [_Wedge(*args)], ORIGIN, scale)
                down, = cp.place_interior_wedges(POS, 0.4, [_DownWedge(*args)], ORIGIN, scale)
                for k in range(3):
                    self.assertAlmostEqual(down["center_mm"][k], up["center_mm"][k], places=6)
                    self.assertAlmostEqual(down["half_mm"][k], up["half_mm"][k], places=6)

    def test_downward_corners_are_the_top_face_and_the_low_edge(self):
        yaw = math.radians(-35.0)
        scale = (1.5, 0.5, 2.0)
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                w = _DownWedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                out, = cp.place_interior_wedges(POS, yaw, [w], ORIGIN, scale)
                corners = [tuple(c) for c in cp.structure_world_corners(out)]
                want = [_world(p, _rz(yaw), scale) for p in _down_wedge_local_corners(w)]
                _same_points(self, corners, want, 1e-3)
                z_hi_mm, z_lo_mm = (POS[2] + scale[2] * 2.5) * 1000.0, (POS[2] + scale[2] * 0.5) * 1000.0
                self.assertEqual(sum(abs(c[2] - z_hi_mm) < 1e-3 for c in corners), 4)
                lows = [c for c in corners if abs(c[2] - z_lo_mm) < 1e-3]
                self.assertEqual(len(lows), 2)
                # Their `axis` coordinate is the slope's low end.
                low_end = 1.0 if rising else 5.0
                b_mid = 0.0
                for c in lows:
                    local = (c[0] / 1000.0 - POS[0] + ORIGIN[0], c[1] / 1000.0 - POS[1] + ORIGIN[1])
                    back = _apply(_rz(-yaw), (local[0], local[1], 0.0))
                    self.assertAlmostEqual(back[axis] / scale[axis], low_end, delta=1e-6)
                    b_mid += back[1 - axis] / scale[1 - axis]
                self.assertAlmostEqual(b_mid, 0.0, delta=1e-6)

    def test_tilted_path_at_zero_angles_matches_the_untilted_corners(self):
        scale = (1.5, 0.5, 2.0)
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                w = _DownWedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                flat, = cp.place_interior_wedges(POS, 0.0, [w], ORIGIN, scale)
                tilted, = cp.place_tilted_interior(POS, (0.0, 0.0, 0.0), [], [w], ORIGIN, scale)
                _same_points(self, [tuple(c) for c in cp.structure_world_corners(tilted)],
                       [tuple(c) for c in cp.structure_world_corners(flat)], 1e-6)

    def test_tilted_downward_corners_follow_r_times_local_corners(self):
        angles = (0.0, 0.0, math.radians(9.74))
        r = _rx(angles[2])
        scale = (1.0, 1.0, 1.0)
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                w = _DownWedge(axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                out, = cp.place_tilted_interior(POS, angles, [], [w], ORIGIN, scale)
                _same_points(self, [tuple(c) for c in cp.structure_world_corners(out)],
                       [_world(p, r, scale) for p in _down_wedge_local_corners(w)], 1e-6)

    def test_down_false_and_missing_down_place_as_upward(self):
        yaw = math.radians(20.0)
        angles = (0.3, -0.2, 0.1)
        for axis, rising in CASES:
            with self.subTest(axis=axis, rising=rising):
                args = (axis, rising, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)
                plain, explicit = _Wedge(*args), _DownWedge(*args, down=False)
                self.assertFalse(hasattr(plain, "down"))
                self.assertEqual(cp.place_interior_wedges(POS, yaw, [plain], ORIGIN),
                                 cp.place_interior_wedges(POS, yaw, [explicit], ORIGIN))
                self.assertEqual(cp.place_tilted_interior(POS, angles, [], [plain], ORIGIN),
                                 cp.place_tilted_interior(POS, angles, [], [explicit], ORIGIN))
                out, = cp.place_interior_wedges(POS, yaw, [plain], ORIGIN)
                self.assertNotIn("roll_deg", out)
                _same_points(self, [tuple(c) for c in cp.structure_world_corners(out)],
                       [_world(p, _rz(yaw), (1.0, 1.0, 1.0)) for p in _wedge_local_corners(plain)],
                       1e-3)


class PlaceTiltedInteriorTest(unittest.TestCase):

    ANGLES = (math.radians(25.0), math.radians(-12.0), math.radians(8.0))
    SCALE = (1.5, 0.75, 2.0)

    def test_world_corners_follow_the_documented_relation(self):
        r = _mul(_mul(_rz(self.ANGLES[0]), _ry(self.ANGLES[1])), _rx(self.ANGLES[2]))
        boxes = [((-3.0, -1.0, 0.0), (2.0, 4.0, 1.5)), ((2.0, -1.0, 0.0), (6.0, 1.0, 3.0))]
        wedges = [RAMP_X, _Wedge(1, False, 1.0, 5.0, -2.0, 2.0, 0.5, 2.5)]
        out = cp.place_tilted_interior(POS, self.ANGLES, boxes, wedges, ORIGIN, self.SCALE)
        self.assertEqual([s["kind"] for s in out], ["box", "box", "wedge", "wedge"])
        locals_ = [_box_local_corners(*b) for b in boxes] + [_wedge_local_corners(w) for w in wedges]
        for s, local in zip(out, locals_):
            corners = [tuple(c) for c in cp.structure_world_corners(s)]
            _close(self, corners, [_world(p, r, self.SCALE) for p in local], 1e-2)
            self.assertTrue(cp.is_tilted(s))
            self.assertFalse(s["ground_relative"])
        for s in out[:2]:
            self.assertAlmostEqual(s["yaw_deg"], 25.0, places=5)
            self.assertAlmostEqual(s["pitch_deg"], -12.0, places=5)
            self.assertAlmostEqual(s["roll_deg"], 8.0, places=5)

    def test_zero_angles_are_omitted(self):
        box = ((0.0, 0.0, 0.0), (1.0, 1.0, 1.0))
        s, = cp.place_tilted_interior(POS, (0.0, 1e-12, math.radians(10.0)), [box], [], ORIGIN)
        self.assertNotIn("yaw_deg", s)
        self.assertNotIn("pitch_deg", s)
        self.assertAlmostEqual(s["roll_deg"], 10.0, places=6)


class StructureWorldCornersTest(unittest.TestCase):

    def test_untilted_box_is_centre_plus_minus_half(self):
        box = {"kind": "box", "center_mm": [10.0, 20.0, 30.0], "half_mm": [1.0, 2.0, 3.0]}
        corners = [tuple(c) for c in cp.structure_world_corners(box)]
        self.assertEqual(len(corners), 8)
        _close(self, corners, [(10.0 + sx, 20.0 + sy, 30.0 + sz) for sx in (-1.0, 1.0)
                               for sy in (-2.0, 2.0) for sz in (-3.0, 3.0)], 1e-9)

    def test_bottom_face_comes_first_in_the_documented_order(self):
        box = {"kind": "box", "center_mm": [0.0, 0.0, 0.0], "half_mm": [1.0, 2.0, 3.0]}
        corners = cp.structure_world_corners(box)
        for c, (x, y) in zip(corners[:4], ((-1, -2), (1, -2), (1, 2), (-1, 2))):
            for k, v in enumerate((x, y, -3.0)):
                self.assertAlmostEqual(c[k], v, places=9)

    def test_roll_ninety_turns_local_plus_y_to_world_plus_z(self):
        box = {"kind": "box", "center_mm": [0.0, 0.0, 0.0], "half_mm": [1.0, 2.0, 3.0],
               "roll_deg": 90.0}
        corners = cp.structure_world_corners(box)
        # Corner 2 is local (hx, hy, -hz): local +y goes to world +z, local -z to world +y.
        for k, v in enumerate((1.0, 3.0, 2.0)):
            self.assertAlmostEqual(corners[2][k], v, places=9)
        self.assertAlmostEqual(max(c[2] for c in corners), 2.0, places=9)

    def test_wedge_has_six_corners_with_the_high_edge_at_plus_x(self):
        wedge = {"kind": "wedge", "center_mm": [0.0, 0.0, 0.0], "half_mm": [1.0, 2.0, 3.0]}
        corners = cp.structure_world_corners(wedge)
        self.assertEqual(len(corners), 6)
        for c in corners[4:]:
            self.assertAlmostEqual(c[0], 1.0, places=9)
            self.assertAlmostEqual(c[2], 3.0, places=9)


def _tilted_box(x, y, z, half=(2000.0, 2000.0, 500.0), roll=20.0):
    return {"kind": "box", "center_mm": [x, y, z], "half_mm": list(half),
            "ground_relative": False, "roll_deg": roll}


class WedgeAndTiltFlagRulesTest(unittest.TestCase):

    FLAG = (1, 0.0, 0.0, 10000.0)

    def test_wedge_over_a_flag_is_dropped_not_clipped(self):
        wedge = {"kind": "wedge", "center_mm": [500.0, 0.0, 5000.0],
                 "half_mm": [2000.0, 2000.0, 1000.0], "ground_relative": False}
        self.assertEqual(cp.clear_flags([wedge], [self.FLAG]), [])

    def test_wedge_beside_a_flag_is_kept(self):
        wedge = {"kind": "wedge", "center_mm": [9000.0, 0.0, 5000.0],
                 "half_mm": [2000.0, 2000.0, 1000.0], "ground_relative": False}
        self.assertEqual(cp.clear_flags([wedge], [self.FLAG]), [wedge])

    def test_tilted_box_whose_corner_rectangle_holds_the_flag_is_dropped(self):
        # High above the flag: an untilted box there would be left alone.
        box = _tilted_box(1500.0, 0.0, 40000.0)
        self.assertEqual(cp.clear_flags([box], [self.FLAG]), [])

    def test_tilted_box_away_from_the_flag_is_kept(self):
        box = _tilted_box(20000.0, 0.0, 40000.0)
        self.assertEqual(cp.clear_flags([box], [self.FLAG]), [box])

    def test_untilted_box_is_still_clipped(self):
        out, = cp.clear_flags([_box(0.0, 0.0, 5000.0, 20000.0)], [self.FLAG])
        bottom, top = _bottom_top(out)
        self.assertAlmostEqual(bottom, 5000.0)
        self.assertAlmostEqual(top, 10000.0 - cp.FLAG_STAND_DROP_MM)

    def test_tilted_box_whose_highest_corner_clears_the_terrain_is_kept(self):
        box = _tilted_box(0.0, 0.0, 0.0, roll=30.0)
        top = max(c[2] for c in cp.structure_world_corners(box))
        self.assertGreater(top, box["half_mm"][2])  # the tilt raises the highest corner
        kept = cp.drop_buried([box], lambda x, y: top - 10.0)
        self.assertEqual(len(kept), 1)
        self.assertIs(kept[0], box)

    def test_tilted_box_entirely_below_the_terrain_is_dropped(self):
        box = _tilted_box(0.0, 0.0, 0.0, roll=30.0)
        top = max(c[2] for c in cp.structure_world_corners(box))
        self.assertEqual(cp.drop_buried([box], lambda x, y: top + 10.0), [])

    def test_is_tilted(self):
        self.assertFalse(cp.is_tilted({"yaw_deg": 30.0}))
        self.assertFalse(cp.is_tilted({"pitch_deg": 0.0, "roll_deg": 0.0}))
        self.assertTrue(cp.is_tilted({"pitch_deg": 1.0}))
        self.assertTrue(cp.is_tilted({"roll_deg": -9.7}))


if __name__ == "__main__":
    unittest.main()
