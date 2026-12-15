#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/t2_to_source.py on synthetic missions, terrains and interiors, from its
docstrings and the README section "t2_to_source.py".

No Tribes data is needed.
"""
import contextlib
import io
import json
import math
import re
import struct
import sys
import tempfile
import unittest
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import interior_bytes_testlib
import interior_fit
import t2_to_source as m
import interior_solid
import ter_to_source
from interior_bytes_testlib import box_bsp_nodes
from ter_to_source import TER_HEADER_BYTES


def dif_bytes(lo=(-10.0, -8.0, -5.0), hi=(10.0, 8.0, 10.0)):
    return interior_bytes_testlib.dif_bytes(lo, hi, box_bsp_nodes(lo, hi))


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


# Every u16 sample is 0x0A0A, so the height is the same whatever header length read_ter skips.
TERRAIN_M = 0x0A0A / 32.0
# Flags stand 0.2 m above the flat terrain, which is their floor.
FLAG_Z = TERRAIN_M + 0.2
# The building over team 1's flag hangs about 1.2 m above its floor: inside the flag headroom,
# not sealing the flag.
BUILDING = ("bbunk1", "-300 0 86.5", "0 0 1 30", ((-10.0, -8.0, -5.0), (10.0, 8.0, 10.0)))
BRIDGE = ("bbrdg1", "0 100 82", "1 0 0 0", ((-3.0, -20.0, -4.0), (3.0, 20.0, 7.0)))


def t2_mission(flag1_z=FLAG_Z, flag2_z=FLAG_Z):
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
        '  };\n' % (flag1_z, flag2_z)
        + interior(BUILDING[0], BUILDING[1], BUILDING[2])
        + interior(BRIDGE[0], BRIDGE[1], BRIDGE[2])
        + interior("brock7", "100 -100 81", "1 0 0 0")
        + '};\n')


def hollow_nodes(outer, room):
    """InteriorBsp nodes of the solid box `outer` holding the closed empty box `room`."""
    nodes = []
    for i, n in enumerate(box_bsp_nodes(*room)):
        nodes.append(n[:4] + (6, i + 1 if i < 5 else -1))
    for i, n in enumerate(box_bsp_nodes(*outer)):
        nodes.append(n[:4] + (-1, 7 + i if i < 5 else -2))
    return tuple(nodes)


def build_t2_data(root, flag1_z=FLAG_Z, with_bridge_dif=True, flag2_z=FLAG_Z):
    for sub in ("missions", "terrains", "interiors"):
        (root / sub).mkdir(parents=True)
    (root / "missions" / "Test.mis").write_text(t2_mission(flag1_z, flag2_z))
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
        self.assertEqual(doc["structure_outline_color"], list(cp.STRUCTURE_OUTLINE_RGBA))
        self.assertEqual(doc["skybox"]["equirect"], "skybox/t2_test_sky.png")

        # MissionArea is centred on the world origin; the converter shifts it by less than half a
        # square (8 m) so the crop samples sit on .ter vertices. Read that shift off team 1's flag.
        got_objectives = sorted(doc["objectives"], key=lambda o: o["team"])
        self.assertEqual(len(got_objectives), 2)
        ox = -(got_objectives[0]["position_mm"][0] + 300000.0) / 1000.0
        oy = -got_objectives[0]["position_mm"][1] / 1000.0
        self.assertLessEqual(abs(ox), 4.0)
        self.assertLessEqual(abs(oy), 4.0)
        flags_mm = [(1, (-300.0 - ox) * 1000.0, -oy * 1000.0, FLAG_Z * 1000.0),
                    (2, (300.0 - ox) * 1000.0, -oy * 1000.0, FLAG_Z * 1000.0)]
        floors_mm = [(t, x, y, TERRAIN_M * 1000.0) for t, x, y, _ in flags_mm]
        want_objectives = cp.flag_objectives(floors_mm)
        for got, want in zip(got_objectives, want_objectives):
            self.assertEqual(got["kind"], "flag_stand")
            self.assertEqual(got["team"], want["team"])
            self.assertFalse(got["ground_relative"])
            for g, w in zip(got["position_mm"], want["position_mm"]):
                self.assertAlmostEqual(g, w, places=2)

        building = cp.interior_box(tuple(map(float, BUILDING[1].split())), m.t2_yaw(tuple(map(float, BUILDING[2].split()))),
                                   BUILDING[3], (ox, oy))
        deck = cp.interior_box(tuple(map(float, BRIDGE[1].split())), 0.0, BRIDGE[3], (ox, oy))
        want = cp.clear_flag_headroom([building, deck], floors_mm, cp.MIN_CLEARED_HEIGHT_MM)
        self.assertEqual(sorted(map(box_key, doc["structures"])), sorted(map(box_key, want)))

        self.assertEqual(doc["rotate_quarter_turns"], cp.quarter_turns(flags_mm))
        zones = {z["team"]: z for z in doc["spawn_zones"]}
        self.assertEqual(set(zones), {1, 2})
        self.assertTrue(all(p[0] < flags_mm[0][1] for p in zones[1]["points_mm"]))
        self.assertTrue(all(p[0] > flags_mm[1][1] for p in zones[2]["points_mm"]))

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

    def test_flag_sealed_in_a_closed_room_exits_2(self):
        # The building over team 1's flag becomes a closed room reaching below the flag, whose
        # floor lies about 0.3 m under it.
        build_t2_data(self.data)
        z = float(BUILDING[1].split()[2])
        outer = ((-10.0, -8.0, FLAG_Z - z - 2.0), (10.0, 8.0, 10.0))
        room = ((-9.5, -7.5, FLAG_Z - z - 0.3), (9.5, 7.5, 9.5))
        (self.data / "interiors" / "bbunk1.dif").write_bytes(
            interior_bytes_testlib.dif_bytes(outer[0], outer[1], hollow_nodes(outer, room)))
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertIn("is sealed inside interior", stderr)

    def test_flag_without_a_floor_exits_2(self):
        # Flag 2 hangs 5 m over the flat terrain with no interior under it.
        build_t2_data(self.data, flag2_z=TERRAIN_M + 5.0)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertIn("has no floor within", stderr)

    def test_summary_line_names_frusta_and_fitted_files(self):
        build_t2_data(self.data)
        code, stdout, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        summary = stdout.strip()
        self.assertEqual(len(summary.splitlines()), 1, summary)
        structures = self.doc()["structures"]
        frusta = sum(1 for s in structures if s["kind"] == "frustum")
        self.assertEqual(int(re.search(r"\bfrusta (\d+)", summary).group(1)), frusta, summary)
        boxes = sum(1 for s in structures if s["kind"] == "box")
        self.assertEqual(int(re.search(r"\bboxes (\d+)", summary).group(1)), boxes, summary)
        # Two non-rock interior files (bbunk1, bbrdg1), each one solid box with every extent
        # >= 2 m: the fit gives exactly one box, no more than the legacy shapes, and ties go to
        # the fit, so both files are fitted.
        self.assertEqual(int(re.search(r"\bfitted (\d+)", summary).group(1)), 2, summary)

    def test_flags_stand_on_their_floor_without_a_pedestal(self):
        build_t2_data(self.data)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        doc = self.doc()
        for o in doc["objectives"]:
            self.assertAlmostEqual(o["position_mm"][2], TERRAIN_M * 1000.0, places=2)
            for s in doc["structures"]:
                self.assertFalse(s["kind"] == "box" and s["half_mm"] == [4000.0, 4000.0, 500.0]
                                 and abs(s["center_mm"][0] - o["position_mm"][0]) <= 1.0, s)

    def test_missing_mission_exits_2(self):
        self.data.mkdir()
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())


LOW = 0x0101   # both bytes equal: a byte shift inside a run of samples keeps the value
# The square missions' flags stand 0.2 m above the LOW half, their floor.
SQUARE_FLAG_Z = "%.4f" % (LOW / 32.0 + 0.2)
HIGH = 0x7F7F


def split_ter():
    """Columns < 128 (world x < 0 under the engine's -128-square origin) are HIGH, the rest LOW."""
    row = struct.pack("<128H", *([HIGH] * 128)) + struct.pack("<128H", *([LOW] * 128))
    return b"\0" * TER_HEADER_BYTES + row * 256


def square_mission(square_size, terrain_position):
    """Flags at x 100 and 400 (east half), 0.2 m above the LOW half; area x -200..700 centred on
    (250, 0)."""
    return (
        'new SimGroup(MissionGroup) {\n'
        '  new TerrainBlock(Terrain) {\n'
        '    position = "%s";\n'
        '    squareSize = "%s";\n'
        '    terrainFile = "Sq.ter";\n'
        '  };\n'
        '  new MissionArea(MissionArea) {\n'
        '    area = "-200 -300 900 600";\n'
        '  };\n'
        '  new SimGroup(Team1) {\n'
        '    new Item() {\n      dataBlock = "Flag";\n      position = "100 0 %s";\n    };\n'
        '  };\n'
        '  new SimGroup(Team2) {\n'
        '    new Item() {\n      dataBlock = "Flag";\n      position = "400 0 %s";\n    };\n'
        '  };\n'
        '};\n' % (terrain_position, square_size, SQUARE_FLAG_Z, SQUARE_FLAG_Z))


class SquareSizeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.out = self.root / "out"

    def tearDown(self):
        self._tmp.cleanup()

    def convert(self, square_size, terrain_position):
        (self.root / "Sq.mis").write_text(square_mission(square_size, terrain_position))
        (self.root / "Sq.ter").write_bytes(split_ter())
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--t2-data", str(self.root), "--mission", "Sq", "--name", "sq",
                           "--out", str(self.out), "--skybox", "skybox/sq.png"])
        return code, stderr.getvalue()

    def test_nine_metre_squares_set_the_cell_size(self):
        code, stderr = self.convert("9", "-1024 -1024 0")
        self.assertEqual(code, 0, stderr)
        doc = json.loads((self.out / "sq.json").read_text())
        self.assertEqual(doc["cell_size_mm"], 9000)
        objectives = sorted(doc["objectives"], key=lambda o: o["team"])
        self.assertEqual(len(objectives), 2)
        # The area may shift by up to half a 9 m square to sit on the .ter vertices.
        floor_mm = LOW / 32.0 * 1000.0
        for got, want in zip(objectives, [(-150000.0, 0.0, floor_mm), (150000.0, 0.0, floor_mm)]):
            for g, w in zip(got["position_mm"][:2], want[:2]):
                self.assertLessEqual(abs(g - w), 4500.0)
            self.assertAlmostEqual(got["position_mm"][2], want[2], places=2)
        self.assertAlmostEqual(objectives[1]["position_mm"][0] - objectives[0]["position_mm"][0],
                               300000.0, places=2)

    def test_ten_metre_squares_exit_2(self):
        code, stderr = self.convert("10", "-1280 -1280 0")
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())

    def test_terrain_origin_ignores_the_terrain_block_position(self):
        # Honouring "200 200 0" would put the flags over the HIGH columns and bury them (exit 2);
        # the engine origin -128 squares puts them over the LOW half.
        for square_size in ("8", "9"):
            with self.subTest(square_size=square_size):
                code, stderr = self.convert(square_size, "200 200 0")
                self.assertEqual(code, 0, stderr)

    def test_flag_over_the_high_half_is_buried(self):
        # Control for the test above: the same terrain does bury a flag west of x 0.
        (self.root / "Sq.mis").write_text(
            square_mission("8", "-1024 -1024 0").replace('"100 0 %s"' % SQUARE_FLAG_Z,
                                                         '"-100 0 %s"' % SQUARE_FLAG_Z))
        (self.root / "Sq.ter").write_bytes(split_ter())
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            code = m.main(["--t2-data", str(self.root), "--mission", "Sq", "--name", "sq",
                           "--out", str(self.out), "--skybox", "skybox/sq.png"])
        self.assertEqual(code, 2)


def read_png16_gray(path):
    """`grid[row][col]` of a 16-bit grayscale PNG, row 0 = the image's top row (north)."""
    data = Path(path).read_bytes()
    pos, idat, width, height = 8, b"", 0, 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
            assert (depth, color) == (16, 0), (depth, color)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw, stride, bpp = zlib.decompress(idat), width * 2, 2
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(height):
        ftype, line = raw[i], bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ftype == 1:
                line[x] = (line[x] + a) & 0xFF
            elif ftype == 2:
                line[x] = (line[x] + b) & 0xFF
            elif ftype == 3:
                line[x] = (line[x] + (a + b) // 2) & 0xFF
            elif ftype == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append(list(struct.unpack(">%dH" % width, bytes(line))))
        prev = line
    return rows


# A ramp in both axes: neighbours along a row differ by RAMP_DC, along a column by RAMP_DR.
RAMP_DC, RAMP_DR = 7, 3


def ramp_flag_z(x, y):
    """A flag z 0.2 m above the ramp at world (x, y), away from the terrain's wrap seam: the ramp's
    height there is (RAMP_DC * column + RAMP_DR * row) / 32 with column (x + 1024) / 8 mod 256 and
    row (y + 1024) / 8."""
    column = ((x + 1024.0) / 8.0) % 256.0
    row = (y + 1024.0) / 8.0
    return (RAMP_DC * column + RAMP_DR * row) / 32.0 + 0.2


def ramp_ter():
    return b"\0" * TER_HEADER_BYTES + b"".join(
        struct.pack("<256H", *(RAMP_DC * c + RAMP_DR * r for c in range(256))) for r in range(256))


class FullResolutionTest(unittest.TestCase):
    """The smoke mission's area (1024 m on an 8 m grid) crops an even sample count on both axes."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.data = self.root / "t2"
        self.out = self.root / "out"
        build_t2_data(self.data, flag1_z=ramp_flag_z(-300.0, 0.0), flag2_z=ramp_flag_z(300.0, 0.0))
        (self.data / "terrains" / "Test.ter").write_bytes(ramp_ter())
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as err:
            self.code = m.main(["--t2-data", str(self.data), "--mission", "Test", "--name", "t2_test",
                                "--out", str(self.out), "--skybox", "skybox/t2_test_sky.png"])
        self.stderr = err.getvalue()

    def tearDown(self):
        self._tmp.cleanup()

    def grid(self):
        self.assertEqual(self.code, 0, self.stderr)
        return read_png16_gray(self.out / "t2_test_layer0.png")[::-1]   # row 0 = south

    def test_neighbouring_samples_are_distinct(self):
        grid = self.grid()
        for row in range(len(grid)):
            for col in range(len(grid[0])):
                if col + 1 < len(grid[0]):
                    self.assertNotEqual(grid[row][col], grid[row][col + 1], (row, col))
                if row + 1 < len(grid):
                    self.assertNotEqual(grid[row][col], grid[row + 1][col], (row, col))

    def test_each_sample_is_the_ter_vertex_at_one_integer_offset(self):
        grid = self.grid()
        rows, cols = len(grid), len(grid[0])
        self.assertEqual(rows % 2, 0)
        self.assertEqual(cols % 2, 0)
        # Heights may be stored with a constant offset; the steps carry the full-resolution claim.
        base = grid[0][0]
        for row in range(rows):
            for col in range(cols):
                self.assertEqual(grid[row][col] - base, RAMP_DC * col + RAMP_DR * row, (row, col))

    def test_the_area_moves_by_at_most_half_a_square(self):
        self.assertEqual(self.code, 0, self.stderr)
        doc = json.loads((self.out / "t2_test.json").read_text())
        flag1 = next(o for o in doc["objectives"] if o["team"] == 1)
        self.assertLessEqual(abs(flag1["position_mm"][0] + 300000.0), 4000.0)
        self.assertLessEqual(abs(flag1["position_mm"][1]), 4000.0)


def seam_mission():
    """Area x -1200..-600 crosses the terrain's west edge at x = -128 * 8 = -1024; flags inside."""
    return (
        'new SimGroup(MissionGroup) {\n'
        '  new TerrainBlock(Terrain) {\n'
        '    position = "-1024 -1024 0";\n'
        '    squareSize = "8";\n'
        '    terrainFile = "Seam.ter";\n'
        '  };\n'
        '  new MissionArea(MissionArea) {\n'
        '    area = "-1200 -300 600 600";\n'
        '  };\n'
        '  new SimGroup(Team1) {\n'
        '    new Item() {\n      dataBlock = "Flag";\n      position = "-1100 0 %s";\n    };\n'
        '  };\n'
        '  new SimGroup(Team2) {\n'
        '    new Item() {\n      dataBlock = "Flag";\n      position = "-700 0 %s";\n    };\n'
        '  };\n'
        '};\n' % (ramp_flag_z(-1100.0, 0.0), ramp_flag_z(-700.0, 0.0)))


class AreaPastTheTerrainEdgeTest(unittest.TestCase):
    """main: a MissionArea past the terrain's edge reads the terrain repeated."""

    def test_area_west_of_the_edge_reads_the_east_columns(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "Seam.mis").write_text(seam_mission())
            (root / "Seam.ter").write_bytes(ramp_ter())
            with contextlib.redirect_stdout(io.StringIO()), \
                    contextlib.redirect_stderr(io.StringIO()) as err:
                code = m.main(["--t2-data", str(root), "--mission", "Seam", "--name", "seam",
                               "--out", str(root / "out"), "--skybox", "skybox/seam.png"])
            self.assertEqual(code, 0, err.getvalue())
            grid = read_png16_gray(root / "out" / "seam_layer0.png")[::-1]
        cols = len(grid[0])
        for row in range(len(grid)):
            steps = [grid[row][c + 1] - grid[row][c] for c in range(cols - 1)]
            seams = [c for c, d in enumerate(steps) if d != RAMP_DC]
            # Exactly one wrap from .ter column 255 back to column 0, strictly inside the grid:
            # the samples west of it carry the terrain's east columns.
            self.assertEqual(len(seams), 1, (row, seams))
            self.assertEqual(steps[seams[0]], -255 * RAMP_DC, row)
            self.assertGreater(seams[0], 0)
            self.assertLess(seams[0], cols - 2)


class EmptySquaresTest(unittest.TestCase):

    def _mission(self, value):
        return ('new TerrainBlock(Terrain) {\n  squareSize = "8";\n  emptySquares = "%s";\n};\n'
                % value)

    def test_run_zero_and_one_give_one_square(self):
        self.assertEqual(m.empty_squares(self._mission(5 | (7 << 8))), [(5, 7)])
        self.assertEqual(m.empty_squares(self._mission(5 | (7 << 8) | (1 << 16))), [(5, 7)])

    def test_run_three_gives_three_squares_along_x(self):
        self.assertEqual(m.empty_squares(self._mission(5 | (7 << 8) | (3 << 16))),
                         [(5, 7), (6, 7), (7, 7)])

    def test_several_values_in_field_order(self):
        text = self._mission("%d %d" % (9 | (2 << 8), 1 | (200 << 8) | (2 << 16)))
        self.assertEqual(m.empty_squares(text), [(9, 2), (1, 200), (2, 200)])

    def test_run_past_255_is_not_wrapped(self):
        self.assertEqual(m.empty_squares(self._mission(255 | (3 << 8) | (2 << 16))),
                         [(255, 3), (256, 3)])

    def test_field_name_is_case_insensitive(self):
        text = 'new TerrainBlock(Terrain) {\n  EMPTYSQUARES = "%d";\n};\n' % (4 | (4 << 8))
        self.assertEqual(m.empty_squares(text), [(4, 4)])

    def test_mission_without_the_field_gives_none(self):
        self.assertEqual(m.empty_squares(t2_mission()), [])

    def test_non_integer_entry_raises(self):
        with self.assertRaises(ValueError):
            m.empty_squares(self._mission("12 x7"))


class TerrainHeightTest(unittest.TestCase):

    GRID = [[0.0, 1.0, 2.0, 4.0],
            [8.0, 3.0, 5.0, 6.0],
            [7.0, 9.0, 1.5, 2.5]]
    ORIGIN = (100.0, -40.0)
    CELL = 8.0

    def _vertex(self, row, col):
        rows, cols = len(self.GRID), len(self.GRID[0])
        return (self.ORIGIN[0] + (col - (cols - 1) / 2.0) * self.CELL,
                self.ORIGIN[1] + (row - (rows - 1) / 2.0) * self.CELL)

    def _h(self, x, y):
        return m.terrain_height_m(self.GRID, self.ORIGIN, self.CELL, x, y)

    def _at(self, row, col):
        return ter_to_source.sample_grid_height_m(self.GRID, self.ORIGIN, *self._vertex(row, col),
                                                  self.CELL)

    def test_equals_the_grid_sample_at_vertices(self):
        for row in range(3):
            for col in range(4):
                x, y = self._vertex(row, col)
                want = ter_to_source.sample_grid_height_m(self.GRID, self.ORIGIN, x, y, self.CELL)
                self.assertAlmostEqual(self._h(x, y), want)

    def test_edge_midpoint_is_midway(self):
        x0, y0 = self._vertex(1, 1)
        x1, _ = self._vertex(1, 2)
        _, y1 = self._vertex(2, 1)
        self.assertAlmostEqual(self._h((x0 + x1) / 2, y0), (self._at(1, 1) + self._at(1, 2)) / 2)
        self.assertAlmostEqual(self._h(x0, (y0 + y1) / 2), (self._at(1, 1) + self._at(2, 1)) / 2)

    def test_clamps_outside_the_grid(self):
        x, y = self._vertex(2, 0)
        self.assertAlmostEqual(self._h(x - 500.0, y + 500.0), self._at(2, 0))
        x, y = self._vertex(0, 3)
        self.assertAlmostEqual(self._h(x + 500.0, y - 500.0), self._at(0, 3))
        x, y = self._vertex(1, 3)
        self.assertAlmostEqual(self._h(x + 500.0, y), self._at(1, 3))


def _zbox(x, y, z_bottom, z_top, half_xy=(6000.0, 6000.0)):
    return {"kind": "box", "center_mm": [x, y, (z_bottom + z_top) / 2.0],
            "half_mm": [half_xy[0], half_xy[1], (z_top - z_bottom) / 2.0], "ground_relative": False}


class HoleCarveTest(unittest.TestCase):

    TERRAIN = 10000.0
    Z_MAX = 50000.0

    def _carve(self, boxes, center=(1000.0, -2000.0), square=8000.0):
        return m.hole_carve(center, square, boxes, self.TERRAIN, self.Z_MAX)

    def test_box_straddling_the_terrain_gives_none(self):
        boxes = [_zbox(0.0, 0.0, 0.0, 4000.0), _zbox(0.0, 0.0, 5000.0, 12000.0)]
        self.assertIsNone(self._carve(boxes))

    def test_no_box_under_the_centre_gives_none(self):
        self.assertIsNone(self._carve([_zbox(50000.0, 0.0, 0.0, 4000.0)]))
        self.assertIsNone(self._carve([]))

    def test_shallow_hole_gives_none(self):
        depth = m.HOLE_MIN_DEPTH_M * 1000.0 - 10.0
        self.assertIsNone(self._carve([_zbox(0.0, 0.0, 0.0, self.TERRAIN - depth)]))

    def test_deep_enough_hole_floors_on_the_highest_top_below_the_terrain(self):
        floor = self.TERRAIN - (m.HOLE_MIN_DEPTH_M * 1000.0 + 10.0)
        boxes = [_zbox(0.0, 0.0, 0.0, 3000.0),
                 _zbox(0.0, 0.0, 4000.0, floor),
                 _zbox(0.0, 0.0, 14000.0, 20000.0),               # above the terrain: no floor
                 _zbox(60000.0, 0.0, 0.0, self.TERRAIN - 100.0)]  # not under the centre
        region = self._carve(boxes)
        self.assertIsNotNone(region)
        self.assertAlmostEqual(region["z_min_mm"], floor)
        self.assertEqual(region["z_max_mm"], self.Z_MAX)
        self.assertEqual(region["shape"], "polygon")
        self.assertEqual(region["sign"], "void")
        self.assertEqual(region["extent"], "z_span")
        self.assertEqual(region["base_layer"], 0)

    def test_square_corners_are_counter_clockwise_from_minus_minus(self):
        region = self._carve([_zbox(0.0, 0.0, 0.0, 3000.0)])
        pts = [tuple(p) for p in region["points_mm"]]
        self.assertEqual(len(pts), 4)
        self.assertEqual(pts[0], (1000.0 - 4000.0, -2000.0 - 4000.0))
        self.assertEqual(set(pts), {(-3000.0, -6000.0), (5000.0, -6000.0), (5000.0, 2000.0),
                                    (-3000.0, 2000.0)})
        area2 = sum(pts[i][0] * pts[(i + 1) % 4][1] - pts[(i + 1) % 4][0] * pts[i][1]
                    for i in range(4))
        self.assertGreater(area2, 0.0)


# The smoke's interior: an axis-aligned arch (floor slab, two pillars, lintel) with its faces off
# the 2 m lattice; the tunnel between the pillars runs along local y.
ARCH_PARTS = (((-7.3, -2.7, 0.3), (7.3, 2.7, 1.3)),
              ((-7.3, -2.7, 1.3), (-4.1, 2.7, 9.1)),
              ((4.1, -2.7, 1.3), (7.3, 2.7, 9.1)),
              ((-7.3, -2.7, 9.1), (7.3, 2.7, 12.7)))
ARCH_LOW, ARCH_HIGH = (-7.3, -2.7, 0.3), (7.3, 2.7, 12.7)
ARCH_GAP_X = 4.1
# Three hole squares (x 128..130, y 130): centres at mission x 4, 12, 20, y 20. With the arch at
# x 6.5 they lie over the tunnel (local x -2.5), over the east pillar (5.5) and beside it (13.5).
# The terrain cuts the pillars 5 m above the arch's base.
ARCH_POS = (6.5, 20.0, TERRAIN_M - 5.0)
HOLE_VALUE = 128 | (130 << 8) | (3 << 16)


def arch_nodes():
    nodes = []
    for b, (lo, hi) in enumerate(ARCH_PARTS):
        nxt = 6 * b + 6 if b + 1 < len(ARCH_PARTS) else -1
        for i, (nx, ny, nz, d, _, back) in enumerate(box_bsp_nodes(lo, hi)):
            nodes.append((nx, ny, nz, d, nxt, 6 * b + back if i < 5 else -2))
    return tuple(nodes)


def arch_mission():
    return (
        'new SimGroup(MissionGroup) {\n'
        '  new TerrainBlock(Terrain) {\n'
        '    position = "-1024 -1024 0";\n'
        '    squareSize = "8";\n'
        '    terrainFile = "Test.ter";\n'
        '    emptySquares = "%d";\n'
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
        '  };\n'
        '  new InteriorInstance() {\n    position = "%s %s %s";\n    rotation = "1 0 0 0";\n'
        '    scale = "1 1 1";\n    interiorFile = "darch.dif";\n  };\n'
        '};\n' % ((HOLE_VALUE, FLAG_Z, FLAG_Z) + ARCH_POS))


def _footprint_holds(box, x, y):
    yaw = math.radians(box.get("yaw_deg", 0.0))
    dx, dy = x - box["center_mm"][0], y - box["center_mm"][1]
    u = math.cos(yaw) * dx + math.sin(yaw) * dy
    v = -math.sin(yaw) * dx + math.cos(yaw) * dy
    return abs(u) <= box["half_mm"][0] + 1.0 and abs(v) <= box["half_mm"][1] + 1.0


class HoleCarveThroughTest(unittest.TestCase):

    TERRAIN = 10000.0
    Z_MAX = 50000.0

    def _carve(self, boxes, carve_through):
        return m.hole_carve((1000.0, -2000.0), 8000.0, boxes, self.TERRAIN, self.Z_MAX,
                            carve_through=carve_through)

    def test_one_straddling_box_carves_down_to_its_bottom(self):
        boxes = [_zbox(0.0, 0.0, 5000.0, 12000.0)]
        region = self._carve(boxes, True)
        self.assertIsNotNone(region)
        self.assertAlmostEqual(region["z_min_mm"], 5000.0)
        self.assertEqual(region["z_max_mm"], self.Z_MAX)
        self.assertIsNone(self._carve(boxes, False))
        self.assertIsNone(m.hole_carve((1000.0, -2000.0), 8000.0, boxes, self.TERRAIN, self.Z_MAX))

    def test_two_straddling_boxes_carve_to_the_lower_bottom(self):
        boxes = [_zbox(0.0, 0.0, 5000.0, 12000.0), _zbox(500.0, 0.0, 3000.0, 11000.0)]
        self.assertAlmostEqual(self._carve(boxes, True)["z_min_mm"], 3000.0)

    def test_box_wholly_below_does_not_set_the_through_floor(self):
        boxes = [_zbox(0.0, 0.0, 6000.0, 12000.0), _zbox(0.0, 0.0, 0.0, 4000.0)]
        self.assertAlmostEqual(self._carve(boxes, True)["z_min_mm"], 6000.0)

    def test_shallow_straddling_box_still_carves(self):
        bottom = self.TERRAIN - 100.0
        region = self._carve([_zbox(0.0, 0.0, bottom, 12000.0)], True)
        self.assertIsNotNone(region)
        self.assertAlmostEqual(region["z_min_mm"], bottom)

    def test_no_holder_gives_none_with_either_flag(self):
        for boxes in ([], [_zbox(50000.0, 0.0, 5000.0, 12000.0)]):
            for flag in (False, True):
                self.assertIsNone(self._carve(boxes, flag))

    def test_without_a_straddling_holder_the_flag_changes_nothing(self):
        deep = self.TERRAIN - (m.HOLE_MIN_DEPTH_M * 1000.0 + 10.0)
        shallow = self.TERRAIN - (m.HOLE_MIN_DEPTH_M * 1000.0 - 10.0)
        for top in (deep, shallow):
            boxes = [_zbox(0.0, 0.0, 0.0, top), _zbox(0.0, 0.0, 14000.0, 20000.0)]
            self.assertEqual(self._carve(boxes, True), self._carve(boxes, False))
        self.assertIsNotNone(self._carve([_zbox(0.0, 0.0, 0.0, deep)], True))
        self.assertIsNone(self._carve([_zbox(0.0, 0.0, 0.0, shallow)], True))

    def test_through_region_has_the_documented_shape(self):
        region = self._carve([_zbox(0.0, 0.0, 5000.0, 12000.0)], True)
        self.assertEqual(set(region), {"shape", "points_mm", "sign", "extent", "base_layer",
                                       "z_min_mm", "z_max_mm"})
        self.assertEqual((region["shape"], region["sign"], region["extent"], region["base_layer"]),
                         ("polygon", "void", "z_span", 0))
        self.assertEqual([tuple(p) for p in region["points_mm"]],
                         [(-3000.0, -6000.0), (5000.0, -6000.0), (5000.0, 2000.0), (-3000.0, 2000.0)])


class HoleSmokeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.data = self.root / "t2"
        self.out = self.root / "out"
        for sub in ("missions", "terrains", "interiors"):
            (self.data / sub).mkdir(parents=True)
        (self.data / "missions" / "Test.mis").write_text(arch_mission())
        (self.data / "terrains" / "Test.ter").write_bytes(b"\x0a" * (256 * 256 * 2 + 64))
        self.dif = interior_bytes_testlib.dif_bytes(ARCH_LOW, ARCH_HIGH, arch_nodes())
        (self.data / "interiors" / "darch.dif").write_bytes(self.dif)

    def tearDown(self):
        self._tmp.cleanup()

    def test_arch_mission_gets_its_boxes_and_one_floored_carve_over_the_tunnel(self):
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--t2-data", str(self.data), "--mission", "Test", "--name", "t2_test",
                           "--out", str(self.out), "--skybox", "skybox/t2_test_sky.png"])
        self.assertEqual(code, 0, stderr.getvalue())
        doc = json.loads((self.out / "t2_test.json").read_text())

        objectives = sorted(doc["objectives"], key=lambda o: o["team"])
        ox = -(objectives[0]["position_mm"][0] + 300000.0) / 1000.0
        oy = -objectives[0]["position_mm"][1] / 1000.0
        terrain_mm = TERRAIN_M * 1000.0
        floors_mm = [(1, (-300.0 - ox) * 1000.0, -oy * 1000.0, terrain_mm),
                     (2, (300.0 - ox) * 1000.0, -oy * 1000.0, terrain_mm)]

        shape = interior_fit.classic_shapes(interior_solid.dif_bsp(self.dif))
        if shape[0] == "fit":
            boxes = cp.place_fitted(ARCH_POS, (0.0, 0.0, 0.0), shape[1], (ox, oy))
        else:
            boxes = cp.place_interior_boxes(ARCH_POS, 0.0, shape[1], (ox, oy))
        kept = cp.clear_flag_headroom(cp.drop_buried(boxes, lambda x, y: terrain_mm), floors_mm,
                                      cp.MIN_CLEARED_HEIGHT_MM)
        self.assertTrue(kept)
        self.assertEqual(sorted(map(box_key, doc["structures"])), sorted(map(box_key, kept)))

        regions = doc.get("regions", [])
        self.assertTrue(regions)
        tunnel = []
        for region in regions:
            self.assertEqual((region["sign"], region["extent"]), ("void", "z_span"))
            self.assertAlmostEqual(region["z_max_mm"], terrain_mm + m.CARVE_SKY_MARGIN_MM, places=3)
            cx = sum(p[0] for p in region["points_mm"]) / 4.0
            cy = sum(p[1] for p in region["points_mm"]) / 4.0
            holders = [b for b in boxes if _footprint_holds(b, cx, cy)]
            through = [b for b in holders if b["center_mm"][2] - b["half_mm"][2] < terrain_mm
                       < b["center_mm"][2] + b["half_mm"][2]]
            under = [b for b in holders if b["center_mm"][2] + b["half_mm"][2] <= terrain_mm]
            if through:  # the converter carves through: down to the lowest straddling bottom
                self.assertAlmostEqual(
                    region["z_min_mm"],
                    min(b["center_mm"][2] - b["half_mm"][2] for b in through), places=3)
                continue
            self.assertTrue(under)
            self.assertAlmostEqual(region["z_min_mm"],
                                   max(b["center_mm"][2] + b["half_mm"][2] for b in under), places=3)
            self.assertLess(region["z_min_mm"], terrain_mm - m.HOLE_MIN_DEPTH_M * 1000.0)
            if abs(cx - (ARCH_POS[0] - ox) * 1000.0) < ARCH_GAP_X * 1000.0:
                tunnel.append(region)
        self.assertEqual(len(tunnel), 1, regions)

        summary = stdout.getvalue().strip()
        self.assertEqual(len(summary.splitlines()), 1, summary)
        n_boxes = len(doc["structures"])
        dropped = shape[-1]
        self.assertEqual(int(re.search(r"\bboxes (\d+)", summary).group(1)), n_boxes, summary)
        self.assertEqual(int(re.search(r"\bcarves (\d+)", summary).group(1)), len(regions), summary)
        self.assertEqual(int(re.search(r"fragments dropped (\d+)$", summary).group(1)), dropped,
                         summary)


def rodrigues_matrix(axis, angle):
    return [rodrigues(e, axis, angle) for e in ((1, 0, 0), (0, 1, 0), (0, 0, 1))]


def euler_matrix(yaw, pitch, roll):
    cy, sy, cp_, sp, cr, sr = (math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch),
                               math.cos(roll), math.sin(roll))
    rz = ((cy, -sy, 0.0), (sy, cy, 0.0), (0.0, 0.0, 1.0))
    ry = ((cp_, 0.0, sp), (0.0, 1.0, 0.0), (-sp, 0.0, cp_))
    rx = ((1.0, 0.0, 0.0), (0.0, cr, -sr), (0.0, sr, cr))

    def mul(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    return mul(mul(rz, ry), rx)


class T2AnglesTest(unittest.TestCase):

    def test_recomposition_equals_the_rodrigues_turn(self):
        for rotation in ((1, 0, 0, 10), (0.3, -0.5, 0.8, 47), (-1, 2, 0.5, -120),
                         (0, 0, 1, 30), (0.1, 0.9, -0.2, 75)):
            yaw, pitch, roll = m.t2_angles(rotation)
            want = rodrigues_matrix(rotation[:3], -math.radians(rotation[3]))  # columns
            got = euler_matrix(yaw, pitch, roll)
            for i in range(3):
                for j in range(3):
                    self.assertAlmostEqual(got[i][j], want[j][i], delta=1e-12, msg=rotation)
            self.assertAlmostEqual(yaw, m.t2_yaw(rotation), delta=1e-12)

    def test_documented_axis_cases(self):
        yaw, pitch, roll = m.t2_angles((1, 0, 0, 30))
        self.assertAlmostEqual(roll, math.radians(-30.0), delta=1e-12)
        self.assertAlmostEqual(yaw, 0.0, delta=1e-12)
        self.assertAlmostEqual(pitch, 0.0, delta=1e-12)
        yaw, pitch, roll = m.t2_angles((0, 1, 0, 30))
        self.assertAlmostEqual(pitch, math.radians(-30.0), delta=1e-12)
        self.assertAlmostEqual(roll, 0.0, delta=1e-12)
        yaw, pitch, roll = m.t2_angles((0, 0, 1, 40))
        self.assertAlmostEqual(pitch, 0.0, delta=1e-12)
        self.assertAlmostEqual(roll, 0.0, delta=1e-12)

    def test_zero_angle_gives_zeros(self):
        self.assertEqual(tuple(m.t2_angles((0.3, 0.4, 0.5, 0))), (0.0, 0.0, 0.0))
        self.assertEqual(tuple(m.t2_angles((0, 0, 0, 0))), (0.0, 0.0, 0.0))

    def test_pitch_at_ninety_degrees_raises(self):
        for deg in (90, -90):
            with self.assertRaises(ValueError):
                m.t2_angles((0, 1, 0, deg))

    def test_zero_axis_with_an_angle_raises(self):
        with self.assertRaises(ValueError):
            m.t2_angles((0, 0, 0, 15))


RAMP_LOW = (0.0, 0.0, 0.0)
RAMP_HIGH = (8.0, 4.0, 9.0)
RAMP_POS = (-100.0, 50.0, TERRAIN_M)
TILT_BOX = ((-10.0, -8.0, -5.0), (10.0, 8.0, 10.0))
TILT_POS = (100.0, 50.0, TERRAIN_M + 6.0)


def ramp_nodes():
    """A block [RAMP_LOW, RAMP_HIGH] topped by a 30 degree ramp rising along +x from z = 1."""
    t = math.radians(30.0)
    n = (-math.sin(t), 0.0, math.cos(t))
    slope = n + (-(n[2] * 1.0),)
    box = box_bsp_nodes(RAMP_LOW, RAMP_HIGH)
    nodes = [b[:4] + (-1, i + 1) for i, b in enumerate(box)]
    nodes.append(slope + (-1, -2))
    return tuple(nodes)


def slope_mission():
    def interior(name, pos, rot):
        return ('  new InteriorInstance() {\n    position = "%s %s %s";\n    rotation = "%s";\n'
                '    scale = "1 1 1";\n    interiorFile = "%s.dif";\n  };\n'
                % (pos + (rot, name)))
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
        '  };\n' % (FLAG_Z, FLAG_Z)
        + interior("bramp", RAMP_POS, "0 0 1 -30")
        + interior("btilt", TILT_POS, "1 0 0 10")
        + '};\n')


class SlopeSmokeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.data = self.root / "t2"
        self.out = self.root / "out"
        for sub in ("missions", "terrains", "interiors"):
            (self.data / sub).mkdir(parents=True)
        (self.data / "missions" / "Test.mis").write_text(slope_mission())
        (self.data / "terrains" / "Test.ter").write_bytes(b"\x0a" * (256 * 256 * 2 + 64))
        (self.data / "interiors" / "bramp.dif").write_bytes(
            interior_bytes_testlib.dif_bytes(RAMP_LOW, RAMP_HIGH, ramp_nodes()))
        (self.data / "interiors" / "btilt.dif").write_bytes(dif_bytes(*TILT_BOX))

    def tearDown(self):
        self._tmp.cleanup()

    def test_ramp_gives_a_yawed_slope_and_the_tilted_box_its_roll(self):
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--t2-data", str(self.data), "--mission", "Test", "--name", "t2_test",
                           "--out", str(self.out), "--skybox", "skybox/t2_test_sky.png"])
        self.assertEqual(code, 0, stderr.getvalue())
        doc = json.loads((self.out / "t2_test.json").read_text())
        structures = doc["structures"]
        ramp = [s for s in structures if s["center_mm"][0] < 0.0]
        tilt = [s for s in structures if s["center_mm"][0] > 0.0]

        wedges = [s for s in structures if s["kind"] == "wedge"]
        for w in wedges:
            self.assertAlmostEqual(w["yaw_deg"], 30.0, places=4)
            self.assertFalse(cp.is_tilted(w))

        # The ramp's slope, rising toward yaw 30 degrees, is a wedge or a box laid on it: a box
        # whose local z is the slope normal (30 degrees off vertical, leaning toward yaw 210).
        def local_z(s):
            # The bottom face's local x edge cross its local y edge (structureCorners order).
            c = cp.structure_world_corners(s)
            a = [c[1][k] - c[0][k] for k in range(3)]
            b = [c[3][k] - c[0][k] for k in range(3)]
            n = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
            length = math.sqrt(sum(v * v for v in n))
            return tuple(v / length for v in n)

        def on_slope(s):
            z = local_z(s)
            azimuth = math.degrees(math.atan2(z[1], z[0])) % 360.0
            return (s["kind"] == "box" and abs(math.degrees(math.acos(z[2])) - 30.0) < 1e-3
                    and abs(azimuth - 210.0) < 1e-3)

        self.assertTrue(wedges or any(on_slope(s) for s in ramp), ramp)

        self.assertTrue(tilt, structures)
        for s in tilt:
            self.assertEqual(s["kind"], "box")
            self.assertAlmostEqual(s["roll_deg"], -10.0, places=4)
            self.assertNotIn("pitch_deg", s)

        summary = stdout.getvalue().strip()
        self.assertEqual(len(summary.splitlines()), 1, summary)
        self.assertEqual(int(re.search(r"\bwedges (\d+)", summary).group(1)), len(wedges),
                         summary)
        n_boxes = len([s for s in structures if s["kind"] == "box"])
        self.assertEqual(int(re.search(r"\bboxes (\d+)", summary).group(1)), n_boxes, summary)


if __name__ == "__main__":
    unittest.main()
