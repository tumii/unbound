#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for widen_spawn_zones.py against its module and function docstrings, plus a check that
every shipped two-team manifest (//maps:widened_spawn_manifests) already meets the rule."""
import copy
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import widen_spawn_zones as wsz

TOOL = str(Path(__file__).resolve().parent / "widen_spawn_zones.py")
PLAY = (-1000.0, 1000.0, -500.0, 500.0)
OWN_Y = (0.0, -300.0)
ENEMY_Y = (0.0, 300.0)
WIDTH_MIN = 2000.0 * 2.0 / 3.0


def rect(x0, x1, y0, y1, team=1):
    return {"shape": "polygon", "points_mm": [[x0, y0], [x1, y0], [x1, y1], [x0, y1]],
            "team": team}


def bbox(zone):
    xs = [p[0] for p in zone["points_mm"]]
    ys = [p[1] for p in zone["points_mm"]]
    return min(xs), max(xs), min(ys), max(ys)


def png_bytes(cols, rows):
    """A minimal valid 8-bit grey PNG of cols x rows."""
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(
            ">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    raw = b"".join(b"\x00" + b"\x00" * cols for _ in range(rows))
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", cols, rows, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def manifest(zones, flags=((1, -300.0), (2, 300.0))):
    return {
        "name": "synthetic",
        "cell_size_mm": 100.0,
        "layers": [{"heightmap": "layer0.png"}],
        "play_bounds": {"shape": "rectangle", "x_mm": [-1000.0, 1000.0],
                        "y_mm": [-500.0, 500.0]},
        "spawn_zones": zones,
        "objectives": [{"kind": "flag_stand", "team": t, "position_mm": [0.0, y, 0.0]}
                       for t, y in flags],
        "modes": ["ctf"],
    }


class WidenTeamZonesTest(unittest.TestCase):
    def widen_one(self, zone, own=OWN_Y, enemy=ENEMY_Y):
        out = wsz.widen_team_zones([zone], own, enemy, PLAY)
        self.assertEqual(len(out), 1)
        return bbox(out[0])

    def test_narrow_shallow_zone_grows_both_ways_keeping_front(self):
        x0, x1, y0, y1 = self.widen_one(rect(-100, 100, -300, -200))
        self.assertAlmostEqual(x1 - x0, WIDTH_MIN, delta=1e-6)
        self.assertAlmostEqual(y1, -200, delta=1e-6)  # front edge faces the enemy flag (+y)
        self.assertAlmostEqual(y1 - y0, 2.0 / 3.0 * (-200 - -500), delta=1e-6)
        self.assertAlmostEqual((x0 + x1) / 2, 0, delta=1e-6)

    def test_wide_but_shallow_zone_keeps_width_grows_depth(self):
        x0, x1, y0, y1 = self.widen_one(rect(-900, 900, -300, -200))
        self.assertAlmostEqual(x0, -900, delta=1e-6)
        self.assertAlmostEqual(x1, 900, delta=1e-6)
        self.assertAlmostEqual(y1, -200, delta=1e-6)
        self.assertGreater(y1 - y0, 100)

    def test_satisfied_zones_come_back_equal(self):
        zones = [rect(-800, 800, -480, -200)]
        before = copy.deepcopy(zones)
        self.assertEqual(wsz.widen_team_zones(zones, OWN_Y, ENEMY_Y, PLAY), before)

    def test_zone_near_side_is_shifted_inside_play(self):
        x0, x1, y0, y1 = self.widen_one(rect(850, 950, -300, -200))
        self.assertAlmostEqual(x1, 1000, delta=1e-6)
        self.assertGreaterEqual(x0, -1000)
        self.assertAlmostEqual(x1 - x0, WIDTH_MIN, delta=1e-6)

    def test_mirror_team_moves_rear_edge_toward_plus_y(self):
        x0, x1, y0, y1 = self.widen_one(rect(-100, 100, 200, 300, team=2), own=ENEMY_Y,
                                        enemy=OWN_Y)
        self.assertAlmostEqual(y0, 200, delta=1e-6)  # front edge, facing -y
        self.assertAlmostEqual(y1, 200 + 2.0 / 3.0 * 300, delta=1e-6)
        self.assertLessEqual(y1, 500)

    def test_axis_x_measures_width_along_y(self):
        x0, x1, y0, y1 = self.widen_one(rect(-800, -700, -50, 50), own=(-600.0, 0.0),
                                        enemy=(600.0, 0.0))
        self.assertAlmostEqual(y1 - y0, 1000 * 2.0 / 3.0, delta=1e-6)
        self.assertAlmostEqual(x1, -700, delta=1e-6)
        self.assertAlmostEqual(x1 - x0, 2.0 / 3.0 * 300, delta=1e-6)

    def test_width_tolerance_boundary(self):
        short = WIDTH_MIN / 2 - 0.75  # 1.5 mm short: past the 1 mm tolerance
        x0, x1, _, _ = self.widen_one(rect(-short, short, -480, -200))
        self.assertAlmostEqual(x1 - x0, WIDTH_MIN, delta=1e-6)
        inside = WIDTH_MIN / 2 - 0.25  # 0.5 mm short: within the 1 mm tolerance
        zones = [rect(-inside, inside, -480, -200)]
        self.assertEqual(wsz.widen_team_zones(zones, OWN_Y, ENEMY_Y, PLAY), zones)

    def test_two_unsatisfied_zones_raise(self):
        with self.assertRaises(ValueError):
            wsz.widen_team_zones([rect(-100, 0, -300, -200), rect(0, 100, -300, -200)], OWN_Y,
                                 ENEMY_Y, PLAY)

    def test_non_rectangular_zone_raises(self):
        tri = {"shape": "polygon", "points_mm": [[-100, -300], [100, -300], [0, -200]],
               "team": 1}
        with self.assertRaises(ValueError):
            wsz.widen_team_zones([tri], OWN_Y, ENEMY_Y, PLAY)

    def test_widened_zone_is_rectangle_and_input_untouched(self):
        zones = [rect(-100, 100, -300, -200)]
        out = wsz.widen_team_zones(zones, OWN_Y, ENEMY_Y, PLAY)
        self.assertEqual(out[0]["shape"], "polygon")
        self.assertEqual(len(out[0]["points_mm"]), 4)
        self.assertEqual(zones, [rect(-100, 100, -300, -200)])


class PlayRectTest(unittest.TestCase):
    def test_play_bounds_rectangle(self):
        self.assertEqual(tuple(wsz.play_rect(manifest([]), "/nonexistent")), PLAY)

    def test_png_extent_without_play_bounds(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "layer0.png").write_bytes(png_bytes(21, 11))
            m = manifest([])
            del m["play_bounds"]
            x0, x1, y0, y1 = wsz.play_rect(m, d)
        self.assertAlmostEqual(x1 - x0, 20 * 100.0)
        self.assertAlmostEqual(y1 - y0, 10 * 100.0)
        self.assertAlmostEqual(x0 + x1, 0.0)
        self.assertAlmostEqual(y0 + y1, 0.0)

    def test_circle_raises(self):
        m = manifest([])
        m["play_bounds"] = {"shape": "circle", "radius_mm": 500.0}
        with self.assertRaises(ValueError):
            wsz.play_rect(m, "/nonexistent")


class WidenManifestTest(unittest.TestCase):
    def test_missing_team2_flag_raises(self):
        m = manifest([rect(-100, 100, -300, -200, 1), rect(-100, 100, 200, 300, 2)],
                     flags=((1, -300.0),))
        with self.assertRaises(ValueError):
            wsz.widen_manifest(m, "/nonexistent")

    def test_other_keys_and_team0_zones_unchanged(self):
        m = manifest([rect(-50, 50, -10, 10, 0), rect(-100, 100, -300, -200, 1),
                      rect(-100, 100, 200, 300, 2)])
        before = copy.deepcopy(m)
        out = wsz.widen_manifest(m, "/nonexistent")
        self.assertEqual(m, before)
        for key in before:
            if key != "spawn_zones":
                self.assertEqual(out[key], before[key], key)
        self.assertEqual(out["spawn_zones"][0], before["spawn_zones"][0])
        self.assertNotEqual(out["spawn_zones"][1], before["spawn_zones"][1])
        self.assertAlmostEqual(bbox(out["spawn_zones"][2])[2], 200, delta=1e-6)


def run_tool(*args):
    return subprocess.run([sys.executable, TOOL, *args], capture_output=True, text=True)


class MainTest(unittest.TestCase):
    def test_check_then_apply_then_check(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d, "m.json")
            path.write_text(json.dumps(manifest([rect(-100, 100, -300, -200, 1),
                                                 rect(-100, 100, 200, 300, 2)])))
            before = path.read_text()
            self.assertEqual(run_tool("--check", str(path)).returncode, 1)
            self.assertEqual(path.read_text(), before)  # --check writes nothing
            self.assertEqual(run_tool(str(path)).returncode, 0)
            self.assertNotEqual(path.read_text(), before)
            self.assertEqual(run_tool("--check", str(path)).returncode, 0)

    def test_malformed_manifest_exit_2_one_line(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d, "m.json")
            path.write_text(json.dumps(manifest([rect(-100, 100, -300, -200, 1)],
                                                flags=((1, -300.0),))))
            r = run_tool("--check", str(path))
        self.assertEqual(r.returncode, 2)
        lines = r.stderr.strip().splitlines()
        self.assertEqual(len(lines), 1)
        self.assertTrue(lines[0].startswith(str(path)))


class ShippedManifestsTest(unittest.TestCase):
    def test_every_shipped_manifest_meets_the_rule(self):
        maps_dir = Path(os.path.abspath(__file__)).parent.parent
        paths = sorted(str(p) for p in maps_dir.glob("*_source/*.json"))
        self.assertGreaterEqual(len(paths), 24)
        r = run_tool("--check", *paths)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


if __name__ == "__main__":
    unittest.main()
