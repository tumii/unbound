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
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import t2_to_source as m
import ter_to_source
from ter_to_source import TER_HEADER_BYTES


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
        want_objectives, pedestals = cp.flag_objectives_and_pedestals(flags_mm)
        for got, want in zip(got_objectives, want_objectives):
            self.assertEqual(got["kind"], "flag_stand")
            self.assertEqual(got["team"], want["team"])
            self.assertFalse(got["ground_relative"])
            for g, w in zip(got["position_mm"], want["position_mm"]):
                self.assertAlmostEqual(g, w, places=2)

        building = cp.interior_box(tuple(map(float, BUILDING[1].split())), m.t2_yaw(tuple(map(float, BUILDING[2].split()))),
                                   BUILDING[3], (ox, oy))
        deck = cp.interior_box(tuple(map(float, BRIDGE[1].split())), 0.0,
                               m.bridge_deck_bounds(BRIDGE[3], (1.0, 1.0, 1.0)), (ox, oy))
        self.assertAlmostEqual(deck["half_mm"][2], 750.0)
        want = cp.clear_flags([building, deck], flags_mm) + list(pedestals)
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

    def test_missing_mission_exits_2(self):
        self.data.mkdir()
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())


LOW = 0x0101   # both bytes equal: a byte shift inside a run of samples keeps the value
HIGH = 0x7F7F


def split_ter():
    """Columns < 128 (world x < 0 under the engine's -128-square origin) are HIGH, the rest LOW."""
    row = struct.pack("<128H", *([HIGH] * 128)) + struct.pack("<128H", *([LOW] * 128))
    return b"\0" * TER_HEADER_BYTES + row * 256


def square_mission(square_size, terrain_position):
    """Flags at x 100 and 400 (east half), 20 m up; area x -200..700 centred on (250, 0)."""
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
        '    new Item() {\n      dataBlock = "Flag";\n      position = "100 0 20";\n    };\n'
        '  };\n'
        '  new SimGroup(Team2) {\n'
        '    new Item() {\n      dataBlock = "Flag";\n      position = "400 0 20";\n    };\n'
        '  };\n'
        '};\n' % (terrain_position, square_size))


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
        for got, want in zip(objectives, [(-150000.0, 0.0, 20000.0), (150000.0, 0.0, 20000.0)]):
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
            square_mission("8", "-1024 -1024 0").replace('"100 0 20"', '"-100 0 20"'))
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


# A ramp in both axes: neighbours along a row differ by RAMP_DC, along a column by RAMP_DR, and the
# highest vertex stays below FLAG_Z so the flags are not buried.
RAMP_DC, RAMP_DR = 7, 3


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
        build_t2_data(self.data)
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
        '};\n' % (FLAG_Z, FLAG_Z))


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

if __name__ == "__main__":
    unittest.main()
