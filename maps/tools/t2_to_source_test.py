#!/usr/bin/env python3
"""Tests for maps/tools/t2_to_source.py on synthetic missions, terrains and interiors, from its
docstrings and the README section "t2_to_source.py".

No Tribes data is needed.
"""
import contextlib
import io
import json
import math
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import t2_to_source as m


def dif_bytes(lo=(-10.0, -8.0, -5.0), hi=(10.0, 8.0, 10.0), version=44, preview=0, details=1):
    data = struct.pack("<IBI", version, preview, details)
    for _ in range(details):
        data += struct.pack("<III", 0, 0, 0) + struct.pack("<6f", *lo, *hi)
    return data


class DifBoundsTest(unittest.TestCase):

    def test_returns_detail_zero_box(self):
        self.assertEqual(m.dif_bounds(dif_bytes()), ((-10.0, -8.0, -5.0), (10.0, 8.0, 10.0)))

    def test_version_43_raises(self):
        with self.assertRaises(ValueError):
            m.dif_bounds(dif_bytes(version=43))

    def test_preview_raises(self):
        with self.assertRaises(ValueError):
            m.dif_bounds(dif_bytes(preview=1))

    def test_zero_details_raises(self):
        with self.assertRaises(ValueError):
            m.dif_bounds(dif_bytes(details=0) + b"\0" * 64)

    def test_data_cut_before_byte_45_raises(self):
        with self.assertRaises(ValueError):
            m.dif_bounds(dif_bytes()[:44])

    def test_empty_axis_raises(self):
        with self.assertRaises(ValueError):
            m.dif_bounds(dif_bytes(lo=(0.0, 0.0, 3.0), hi=(1.0, 1.0, 3.0)))


def rodrigues(v, axis, angle):
    n = math.sqrt(sum(a * a for a in axis))
    k = [a / n for a in axis]
    c, s = math.cos(angle), math.sin(angle)
    cross = (k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0])
    dot = sum(a * b for a, b in zip(k, v))
    return [v[i] * c + cross[i] * s + k[i] * dot * (1 - c) for i in range(3)]


class T2YawTest(unittest.TestCase):

    def test_up_axis_turns_clockwise(self):
        self.assertAlmostEqual(m.t2_yaw((0.0, 0.0, 1.0, 30.0)), -math.pi / 6, delta=1e-9)

    def test_down_axis_turns_counter_clockwise(self):
        self.assertAlmostEqual(m.t2_yaw((0.0, 0.0, -1.0, 30.0)), math.pi / 6, delta=1e-9)

    def test_zero_angle_is_zero_whatever_the_axis(self):
        self.assertAlmostEqual(m.t2_yaw((1.0, 0.0, 0.0, 0.0)), 0.0, delta=1e-9)

    def test_tilted_axis_gives_heading_of_rotated_x(self):
        axis = (0.22, -0.083, 0.972)
        x, y, _ = rodrigues((1.0, 0.0, 0.0), axis, -math.radians(42.34))
        self.assertAlmostEqual(m.t2_yaw((0.22, -0.083, 0.972, 42.34)), math.atan2(y, x), delta=1e-9)

    def test_zero_axis_with_angle_raises(self):
        with self.assertRaises(ValueError):
            m.t2_yaw((0.0, 0.0, 0.0, 10.0))


class ParseT2InteriorsTest(unittest.TestCase):

    def test_case_defaults_skip_and_order(self):
        text = (
            'new SimGroup(MissionGroup) {\n'
            '  NEW interiorinstance(A) {\n'
            '    INTERIORFILE = "bbunk1.dif";\n'
            '    Position = "1 2 3";\n'
            '    ROTATION = "0 0 1 45";\n'
            '    scale = "2 2 0.5";\n'
            '  };\n'
            '  new InteriorInstance(NoPos) {\n'
            '    interiorFile = "skipme.dif";\n'
            '  };\n'
            '  new InteriorInstance(B) {\n'
            '    interiorFile = "sub\\\\dir/bbrdg2.dif";\n'
            '    position = "4 5 6";\n'
            '  };\n'
            '};\n')
        got = m.parse_t2_interiors(text)
        self.assertEqual(len(got), 2)
        name, pos, rot, scale = got[0]
        self.assertEqual(name.lower(), "bbunk1.dif")
        self.assertEqual(tuple(pos), (1.0, 2.0, 3.0))
        self.assertEqual(tuple(rot), (0.0, 0.0, 1.0, 45.0))
        self.assertEqual(tuple(scale), (2.0, 2.0, 0.5))
        name, pos, rot, scale = got[1]
        self.assertEqual(name.lower(), "bbrdg2.dif")
        self.assertEqual(tuple(pos), (4.0, 5.0, 6.0))
        self.assertEqual(tuple(rot), (1.0, 0.0, 0.0, 0.0))
        self.assertEqual(tuple(scale), (1.0, 1.0, 1.0))

    def test_wrong_number_count_raises(self):
        with self.assertRaises(ValueError):
            m.parse_t2_interiors('new InteriorInstance(A) {\n interiorFile = "a.dif";\n'
                                 ' position = "1 2";\n};\n')


class BridgeDeckBoundsTest(unittest.TestCase):

    BOUNDS = ((-3.0, -20.0, -4.0), (3.0, 20.0, 7.0))

    def _check(self, scale, z_hi):
        (lx, ly, lz), (hx, hy, hz) = m.bridge_deck_bounds(self.BOUNDS, scale)
        self.assertEqual((lx, ly, hx, hy), (-3.0, -20.0, 3.0, 20.0))
        self.assertAlmostEqual(lz, 0.0)
        self.assertAlmostEqual(hz, z_hi)

    def test_unit_scale_deck_is_one_and_a_half_metres(self):
        self._check((1.0, 1.0, 1.0), 1.5)

    def test_scaled_deck_stays_one_and_a_half_metres(self):
        self._check((1.0, 1.0, 0.75), 2.0)


# Every u16 sample is 0x0A0A, so the height is the same whatever header length read_ter skips.
TERRAIN_M = 0x0A0A / 32.0
FLAG_Z = 90.0
BUILDING = ("bbunk1", "-300 0 85", "0 0 1 30", ((-10.0, -8.0, -5.0), (10.0, 8.0, 10.0)))
BRIDGE = ("bbrdg1", "0 100 82", "1 0 0 0", ((-3.0, -20.0, -4.0), (3.0, 20.0, 7.0)))


def t2_mission(flag1_z=FLAG_Z):
    def interior(name, pos, rot):
        return ('    new InteriorInstance() {\n      position = "%s";\n      rotation = "%s";\n'
                '      scale = "1 1 1";\n      interiorFile = "%s.dif";\n    };\n' % (pos, rot, name))
    return (
        'new SimGroup(MissionGroup) {\n'
        '  new TerrainBlock(Terrain) {\n'
        '    position = "-1024 -1024 0";\n'
        '    squareSize = "8";\n'
        '    terrainFile = "Test.ter";\n'
        '  };\n'
        '  new MissionArea(MissionArea) {\n'
        '    area = "-512 -512 1024 1024";\n'
        '  };\n'
        '  new SimGroup(Teams) {\n'
        '    new SimGroup(Team1) {\n'
        '      new Item() {\n        dataBlock = "Flag";\n        position = "-300 0 %s";\n      };\n'
        '    };\n'
        '    new SimGroup(Team2) {\n'
        '      new Item() {\n        dataBlock = "Flag";\n        position = "300 0 %s";\n      };\n'
        '    };\n'
        '  };\n' % (flag1_z, FLAG_Z)
        + interior(BUILDING[0], BUILDING[1], BUILDING[2])
        + interior(BRIDGE[0], BRIDGE[1], BRIDGE[2])
        + interior("brock7", "100 -100 81", "1 0 0 0")
        + '};\n')


def build_t2_data(root, flag1_z=FLAG_Z, with_bridge_dif=True):
    for sub in ("missions", "terrains", "interiors"):
        (root / sub).mkdir(parents=True)
    (root / "missions" / "Test.mis").write_text(t2_mission(flag1_z))
    (root / "terrains" / "Test.ter").write_bytes(b"\x0a" * (256 * 256 * 2 + 64))
    (root / "interiors" / "bbunk1.dif").write_bytes(dif_bytes(*BUILDING[3]))
    if with_bridge_dif:
        (root / "interiors" / "bbrdg1.dif").write_bytes(dif_bytes(*BRIDGE[3]))
    (root / "interiors" / "brock7.dif").write_bytes(dif_bytes())


def box_key(b):
    return tuple(round(v, 2) for v in list(b["center_mm"]) + list(b["half_mm"])
                 + [b.get("yaw_deg", 0.0)]) + (b.get("ground_relative", False),)


class MainSmokeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.data = self.root / "t2"
        self.out = self.root / "out"

    def tearDown(self):
        self._tmp.cleanup()

    def run_main(self, *extra):
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--t2-data", str(self.data), "--mission", "Test", "--name", "t2_test",
                           "--out", str(self.out), "--skybox", "skybox/t2_test_sky.png", *extra])
        return code, stdout.getvalue(), stderr.getvalue()

    def doc(self):
        return json.loads((self.out / "t2_test.json").read_text())

    def test_converts_a_synthetic_mission(self):
        build_t2_data(self.data)
        code, stdout, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        self.assertTrue(stdout.strip())
        self.assertEqual((self.out / "t2_test_layer0.png").read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        doc = self.doc()
        self.assertEqual(doc["skybox"]["equirect"], "skybox/t2_test_sky.png")

        # MissionArea is centred on the world origin, so local mm = world m * 1000.
        flags_mm = [(1, -300000.0, 0.0, FLAG_Z * 1000.0), (2, 300000.0, 0.0, FLAG_Z * 1000.0)]
        want_objectives, pedestals = cp.flag_objectives_and_pedestals(flags_mm)
        got_objectives = sorted(doc["objectives"], key=lambda o: o["team"])
        self.assertEqual(len(got_objectives), 2)
        for got, want in zip(got_objectives, want_objectives):
            self.assertEqual(got["kind"], "flag_stand")
            self.assertEqual(got["team"], want["team"])
            self.assertFalse(got["ground_relative"])
            for g, w in zip(got["position_mm"], want["position_mm"]):
                self.assertAlmostEqual(g, w, places=2)

        building = cp.interior_box(tuple(map(float, BUILDING[1].split())), m.t2_yaw(tuple(map(float, BUILDING[2].split()))),
                                   BUILDING[3], (0.0, 0.0))
        deck = cp.interior_box(tuple(map(float, BRIDGE[1].split())), 0.0,
                               m.bridge_deck_bounds(BRIDGE[3], (1.0, 1.0, 1.0)), (0.0, 0.0))
        self.assertAlmostEqual(deck["half_mm"][2], 750.0)
        want = cp.clear_flags([building, deck], flags_mm) + list(pedestals)
        self.assertEqual(sorted(map(box_key, doc["structures"])), sorted(map(box_key, want)))

        self.assertEqual(doc["rotate_quarter_turns"], cp.quarter_turns(flags_mm))
        zones = {z["team"]: z for z in doc["spawn_zones"]}
        self.assertEqual(set(zones), {1, 2})
        self.assertTrue(all(p[0] < -300000.0 for p in zones[1]["points_mm"]))
        self.assertTrue(all(p[0] > 300000.0 for p in zones[2]["points_mm"]))

    def test_style_from_copies_only_the_style_keys(self):
        build_t2_data(self.data)
        style = self.root / "style.json"
        layer = {"fill_color": [1, 2, 3], "grid_color": [4, 5, 6], "height_line_color": [7, 8, 9],
                 "fade_color": [10, 11, 12], "fade_heights_mm": [100, 200],
                 "z_step_mm": 999, "heightmap": "other.png"}
        sky = {"stars": True, "sun": {"azimuth_deg": 12, "elevation_deg": 34},
               "equirect": "skybox/other.png", "face_size": 7}
        style.write_text(json.dumps({"layers": [layer], "skybox": sky, "cell_size_mm": 1,
                                     "objectives": [], "structures": []}))
        code, _, stderr = self.run_main("--style-from", str(style))
        self.assertEqual(code, 0, stderr)
        doc = self.doc()
        plain_out = self.root / "plain"
        self.out, saved = plain_out, self.out
        self.assertEqual(self.run_main()[0], 0)
        plain = self.doc()
        self.out = saved

        out_layer, plain_layer = doc["layers"][0], plain["layers"][0]
        for k in ("fill_color", "grid_color", "height_line_color", "fade_color", "fade_heights_mm"):
            self.assertEqual(out_layer[k], layer[k])
        for k in set(out_layer) | set(plain_layer):
            if k not in ("fill_color", "grid_color", "height_line_color", "fade_color", "fade_heights_mm"):
                self.assertEqual(out_layer.get(k), plain_layer.get(k), k)
        self.assertEqual(doc["skybox"]["stars"], True)
        self.assertEqual(doc["skybox"]["sun"], sky["sun"])
        for k in set(doc["skybox"]) | set(plain["skybox"]):
            if k not in ("stars", "sun"):
                self.assertEqual(doc["skybox"].get(k), plain["skybox"].get(k), k)
        for k in set(doc) | set(plain):
            if k not in ("layers", "skybox"):
                self.assertEqual(doc.get(k), plain.get(k), k)

    def test_style_from_adds_no_defaults_for_missing_keys(self):
        build_t2_data(self.data)
        style = self.root / "style.json"
        style.write_text(json.dumps({"layers": [{"fill_color": [1, 2, 3]}], "skybox": {"stars": True}}))
        code, _, stderr = self.run_main("--style-from", str(style))
        self.assertEqual(code, 0, stderr)
        doc = self.doc()
        self.assertEqual(doc["layers"][0]["fill_color"], [1, 2, 3])
        for k in ("grid_color", "height_line_color", "fade_color", "fade_heights_mm"):
            self.assertNotIn(k, doc["layers"][0])
        self.assertNotIn("sun", doc["skybox"])

    def test_style_from_may_be_the_overwritten_manifest(self):
        build_t2_data(self.data)
        self.out.mkdir()
        target = self.out / "t2_test.json"
        target.write_text(json.dumps({"layers": [{"fill_color": [9, 9, 9]}], "skybox": {}}))
        code, _, stderr = self.run_main("--style-from", str(target))
        self.assertEqual(code, 0, stderr)
        self.assertEqual(self.doc()["layers"][0]["fill_color"], [9, 9, 9])

    def test_unreadable_style_from_exits_2(self):
        build_t2_data(self.data)
        code, _, stderr = self.run_main("--style-from", str(self.root / "absent.json"))
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())

    def test_missing_dif_exits_2(self):
        build_t2_data(self.data, with_bridge_dif=False)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())

    def test_flag_buried_beyond_tolerance_exits_2(self):
        build_t2_data(self.data, flag1_z=TERRAIN_M - 0.6)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())

    def test_missing_mission_exits_2(self):
        self.data.mkdir()
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())


if __name__ == "__main__":
    unittest.main()
