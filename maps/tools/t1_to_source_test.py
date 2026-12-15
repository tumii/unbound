#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/t1_to_source.py on synthetic missions and game-data folders, from its
docstrings and the README section "t1_to_source.py".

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
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import t1_to_source as m
from darkstar_volume import TerrainBlock
from interior_bytes_testlib import box_bsp_nodes, dig_bytes
from ter_to_source import CROP_MARGIN_M


def _obj(cls, name, body, **keys):
    head = 'instant %s "%s" {\n' % (cls, name) if name is not None else "instant %s {\n" % cls
    fields = "".join('  %s = "%s";\n' % kv for kv in keys.items())
    return head + fields + "".join(body) + "};\n"


def mission_text(flags=((0, "-150 0 12"), (1, "150 0 12")), drop_z="10.5", interiors=None,
                 terrain=True, center=True, planet=True, snowfall=False, extra=()):
    teams = []
    for team, pos in flags:
        teams.append(_obj("TeamGroup", "team%d" % team, [
            _obj("SimGroup", "DropPoints", [
                _obj("Marker", "dp", [], position="%s %s %s" % (pos.split()[0], pos.split()[1], drop_z)),
            ]),
            _obj("SimGroup", "base", [_obj("Item", "Flag%d" % team, [], dataBlock="Flag", position=pos)]),
        ]))
    body = []
    if terrain:
        body.append(_obj("SimTerrain", "Terrain", [], tedFileName="Test.dtf", position="0 0 0"))
    if center:
        body.append(_obj("MissionCenterPos", "MissionCenterPos", [], x="-200", y="-200", w="400", h="400"))
    if planet:
        body.append(_obj("Planet", "Sun", [], azimuth="30", incidence="50"))
    if snowfall:
        body.append(_obj("Snowfall", "Rain", [], intensity="1"))
    if interiors is None:
        interiors = [("BETower2.0.dis", "0 40 5", "0 0 0.5")]
    for file_name, pos, rot in interiors:
        keys = {"fileName": file_name, "position": pos}
        if rot is not None:
            keys["rotation"] = rot
        body.append(_obj("InteriorShape", "i", [], **keys))
    body.append(_obj("SimGroup", "Teams", teams))
    body.extend(extra)
    return _obj("SimGroup", "MissionGroup", body)


class ParseT1MissionTest(unittest.TestCase):

    def test_basic_fields(self):
        mis = m.parse_t1_mission(mission_text())
        self.assertEqual(mis.ted_stem, "Test")
        self.assertEqual(tuple(mis.terrain_position_m), (0.0, 0.0, 0.0))
        self.assertEqual(tuple(mis.area_m), (-200.0, -200.0, 400.0, 400.0))
        self.assertEqual([tuple(f) for f in mis.flags], [(1, -150.0, 0.0, 12.0), (2, 150.0, 0.0, 12.0)])
        self.assertEqual(len(mis.interiors), 1)
        name, pos, rot = mis.interiors[0]
        self.assertEqual(name, "BETower2.0.dis")
        self.assertEqual(tuple(pos), (0.0, 40.0, 5.0))
        self.assertEqual(tuple(rot), (0.0, 0.0, 0.5))
        self.assertEqual(tuple(mis.sun), (30.0, 50.0))
        self.assertFalse(mis.has_snowfall)

    def test_classes_and_keys_compare_case_insensitively(self):
        text = (mission_text(terrain=False, flags=((0, "-150 0 12"),))
                + _obj("SIMTERRAIN", "T", [], TEDFILENAME="Mixed.dtf", Position="1 2 3"))
        text = text.replace("instant Item", "instant ITEM").replace("dataBlock", "DATABLOCK")
        text = text.replace('"Flag"', '"fLaG"')
        text += _obj("teamgroup", "team1", [_obj("item", "f", [], datablock="FLAG", POSITION="150 0 12")])
        mis = m.parse_t1_mission(text)
        self.assertEqual(mis.ted_stem, "Mixed")
        self.assertEqual(tuple(mis.terrain_position_m), (1.0, 2.0, 3.0))
        self.assertEqual([f[0] for f in mis.flags], [1, 2])

    def test_flag_team_comes_from_innermost_team_group(self):
        inner = _obj("TeamGroup", "team1", [_obj("Item", "f", [], dataBlock="Flag", position="5 5 5")])
        text = mission_text(flags=((0, "-150 0 12"),),
                            extra=[_obj("TeamGroup", "team0", [_obj("SimGroup", "g", [inner])])])
        mis = m.parse_t1_mission(text)
        self.assertEqual([tuple(f) for f in mis.flags], [(1, -150.0, 0.0, 12.0), (2, 5.0, 5.0, 5.0)])

    def test_two_flags_for_one_team_raise(self):
        with self.assertRaises(ValueError):
            m.parse_t1_mission(mission_text(flags=((0, "-150 0 12"), (0, "150 0 12"))))

    def test_missing_team_flag_raises(self):
        with self.assertRaises(ValueError):
            m.parse_t1_mission(mission_text(flags=((0, "-150 0 12"),)))

    def test_flag_outside_teams_counts_against(self):
        stray = _obj("Item", "f", [], dataBlock="Flag", position="0 0 0")
        with self.assertRaises(ValueError):
            m.parse_t1_mission(mission_text(extra=[stray]))

    def test_missing_terrain_or_center_raises(self):
        for kw in ({"terrain": False}, {"center": False}):
            with self.subTest(**kw), self.assertRaises(ValueError):
                m.parse_t1_mission(mission_text(**kw))

    def test_missing_area_key_raises(self):
        for key in ("x", "y", "w", "h"):
            text = mission_text().replace('  %s = "' % key, '  unused_%s = "' % key, 1)
            with self.subTest(key=key), self.assertRaises(ValueError):
                m.parse_t1_mission(text)

    def test_missing_ted_file_name_raises(self):
        with self.assertRaises(ValueError):
            m.parse_t1_mission(mission_text().replace("tedFileName", "otherName"))

    def test_objects_without_position_raise(self):
        cases = {
            "flag": mission_text().replace('dataBlock = "Flag";\n  position', 'dataBlock = "Flag";\n  where', 1),
            "interior": mission_text(extra=[_obj("InteriorShape", "i", [], fileName="a.dis")]),
            "drop point": mission_text(extra=[_obj("DropPointGroup", "g", [_obj("Marker", "d", [])])]),
        }
        for what, text in cases.items():
            with self.subTest(what=what), self.assertRaises(ValueError):
                m.parse_t1_mission(text)

    def test_malformed_number_raises(self):
        with self.assertRaises(ValueError):
            m.parse_t1_mission(mission_text().replace('w = "400"', 'w = "wide"'))

    def test_documented_defaults(self):
        text = mission_text(terrain=False, planet=False, interiors=[],
                            extra=[_obj("SimTerrain", "T", [], tedFileName="Test.dtf"),
                                   _obj("Planet", "Sun", []),
                                   _obj("InteriorShape", "i", [], position="1 2 3")])
        mis = m.parse_t1_mission(text)
        self.assertEqual(tuple(mis.terrain_position_m), (0.0, 0.0, 0.0))
        self.assertEqual(tuple(mis.sun), (0.0, 0.0))
        self.assertEqual(mis.interiors[0][0], "")

    def test_drop_points_from_both_group_kinds_but_not_observer(self):
        extra = [
            _obj("DropPointGroup", "Random", [_obj("Marker", "a", [], position="1 2 3")]),
            _obj("SimGroup", "ObserverDropPoints", [_obj("Marker", "b", [], position="7 8 9")]),
        ]
        mis = m.parse_t1_mission(mission_text(extra=extra))
        got = sorted(tuple(p) for p in mis.drop_points)
        self.assertEqual(got, sorted([(-150.0, 0.0, 10.5), (150.0, 0.0, 10.5), (1.0, 2.0, 3.0)]))

    def test_missing_rotation_is_zero_and_interiors_in_file_order(self):
        mis = m.parse_t1_mission(mission_text(interiors=[("a.dis", "1 2 3", None), ("b.dis", "4 5 6", "0 0 1")]))
        self.assertEqual([i[0] for i in mis.interiors], ["a.dis", "b.dis"])
        self.assertEqual(tuple(mis.interiors[0][2]), (0.0, 0.0, 0.0))

    def test_no_planet_gives_no_sun_and_snowfall_is_seen(self):
        mis = m.parse_t1_mission(mission_text(planet=False, snowfall=True))
        self.assertIsNone(mis.sun)
        self.assertTrue(mis.has_snowfall)


def index_block(size):
    """A block whose height at (row, column) is row * 100 + column."""
    n = size + 1
    return TerrainBlock(size=size, heights_m=tuple(float(r * 100 + c) for r in range(n) for c in range(n)))


class TerrainHeightTest(unittest.TestCase):
    POS = (100.0, 200.0, 5.0)

    def test_row_is_y_and_column_is_x(self):
        block = index_block(4)
        for r in range(4):
            for c in range(4):
                h = m.terrain_height_m(block, 8, self.POS, 100.0 + 8 * c, 200.0 + 8 * r)
                self.assertEqual(h, r * 100 + c + 5.0)

    def test_block_repeats(self):
        block = index_block(4)
        base = m.terrain_height_m(block, 8, self.POS, 116.0, 208.0)
        self.assertEqual(m.terrain_height_m(block, 8, self.POS, 116.0 + 32, 208.0), base)
        self.assertEqual(m.terrain_height_m(block, 8, self.POS, 116.0, 208.0 + 64), base)

    def test_negative_offsets_wrap(self):
        block = index_block(4)
        self.assertEqual(m.terrain_height_m(block, 8, self.POS, 100.0 - 8, 200.0 - 16),
                         m.terrain_height_m(block, 8, self.POS, 100.0 + 24, 200.0 + 16))


class CropT1GridTest(unittest.TestCase):

    def test_extent_lattice_and_sample_count(self):
        mis = m.parse_t1_mission(mission_text().replace('"0 0 0"', '"3 5 0"', 1))
        self.assertEqual(tuple(mis.terrain_position_m), (3.0, 5.0, 0.0))
        unit = 8
        block = index_block(4)
        grid, (cx, cy), (x0, y0, w, h) = m.crop_t1_grid(mis, block, unit)
        ax, ay, aw, ah = mis.area_m
        self.assertLessEqual(x0, ax - CROP_MARGIN_M)
        self.assertLessEqual(y0, ay - CROP_MARGIN_M)
        self.assertGreaterEqual(x0 + w, ax + aw + CROP_MARGIN_M)
        self.assertGreaterEqual(y0 + h, ay + ah + CROP_MARGIN_M)
        # Snapped outward to the nearest lattice line, not further.
        self.assertGreater(x0, ax - CROP_MARGIN_M - unit)
        self.assertLess(x0 + w, ax + aw + CROP_MARGIN_M + unit)
        for v in ((x0 - 3.0) / unit, (y0 - 5.0) / unit, w / unit, h / unit):
            self.assertEqual(v, math.floor(v))
        self.assertEqual(len(grid), int(h / unit) + 1)
        for row in grid:
            self.assertEqual(len(row), int(w / unit) + 1)
        self.assertAlmostEqual(cx, x0 + w / 2)
        self.assertAlmostEqual(cy, y0 + h / 2)

    def test_row_zero_is_south_and_samples_are_lattice_heights(self):
        mis = m.parse_t1_mission(mission_text())
        block = index_block(4)
        grid, _, (x0, y0, _, _) = m.crop_t1_grid(mis, block, 8)
        pos = mis.terrain_position_m
        for r in (0, 1, len(grid) - 1):
            for c in (0, 3):
                self.assertEqual(grid[r][c], m.terrain_height_m(block, 8, pos, x0 + 8 * c, y0 + 8 * r))
        self.assertNotEqual(grid[0][0], grid[1][0])


# ---- The smoke: main() on a synthetic game-data folder ----

FLAT_M = 10.0
SIZE = 4
DIG_LO = (-10.0, -10.0, 0.0)
DIG_HI = (10.0, 10.0, 44.0)


def _gfil(material, scale, block_map):
    name = material.encode()
    head = b"GFIL" + struct.pack("<iii", 0, 0, len(name)) + name
    after = bytearray(struct.pack("<iii", 0, 1, scale))
    after += b"\0" * (52 - len(after))
    after += struct.pack("<ii", 1, 1)
    after += b"\0" * (60 - len(after))
    after += struct.pack("<%di" % len(block_map), *block_map)
    return head + bytes(after)


def _gblk(size, height):
    heights = [height] * ((size + 1) ** 2)
    body = struct.pack("<%df" % len(heights), *heights)
    return struct.pack("<4sIi16siiffii", b"GBLK", 52 + len(body), 0, b"blk", 0, 0, height, height,
                       size, size) + body


def _itrs(names):
    block = b"".join(n.encode() + b"\0" for n in names)
    return b"ITRs" + b"\0" * 8 + struct.pack("<IIIII", 0, 0, 0, 0, len(block)) + block


def _dig(lo, hi):
    return dig_bytes(lo, hi, box_bsp_nodes(lo, hi))


INTERIORS = [("BETower2.0.dis", "0 40 5", "0 0 0.5"),   # free-standing
             ("BETower2.0.dis", "-150 0 0", "0 0 0")]   # under flag 1
# Flag 1 stands 0.2 m above the top of the tower under it, flag 2 0.2 m above the flat terrain.
SMOKE_FLAGS = ((0, "-150 0 44.2"), (1, "150 0 10.2"))
SMOKE_FLOORS_MM = {1: DIG_HI[2] * 1000.0, 2: FLAT_M * 1000.0}


def hollow_nodes(outer, room):
    """InteriorBsp nodes of the solid box `outer` holding the closed empty box `room`."""
    nodes = []
    for i, n in enumerate(box_bsp_nodes(*room)):
        nodes.append(n[:4] + (6, i + 1 if i < 5 else -1))
    for i, n in enumerate(box_bsp_nodes(*outer)):
        nodes.append(n[:4] + (-1, 7 + i if i < 5 else -2))
    return tuple(nodes)


def build_game_data(root, drop_z="10.5", with_dig=True, flags=SMOKE_FLAGS, dig=None):
    missions = root / "missions"
    missions.mkdir(parents=True)
    (missions / "Test.mis").write_text(mission_text(flags=flags, drop_z=drop_z,
                                                    interiors=INTERIORS))
    with zipfile.ZipFile(missions / "Test.ted", "w") as z:
        z.writestr("Test.dtf", _gfil("lush.dml", 3, [0]))
        z.writestr("Test#0.dtb", _gblk(SIZE, FLAT_M))
    with zipfile.ZipFile(missions / "Test.zip", "w") as z:
        z.writestr("BETower2.0.dis", _itrs(["BETower2-00.dig"]))
    if with_dig:
        with zipfile.ZipFile(root / "human1DML.zip", "w") as z:
            z.writestr("BETower2-00.dig", dig if dig is not None else _dig(DIG_LO, DIG_HI))


class LayerStylesTest(unittest.TestCase):

    def test_keys_are_lower_case_material_lists(self):
        for key in m.LAYER_STYLES:
            with self.subTest(key):
                self.assertEqual(key, key.lower())
                self.assertTrue(key.endswith(".dml"))

    def test_every_style_has_three_rgba_colours_in_the_unit_range(self):
        for key, style in m.LAYER_STYLES.items():
            with self.subTest(key):
                self.assertEqual(set(style),
                                 {"fill_color", "grid_color", "height_line_color"})
                for colour in style.values():
                    self.assertEqual(len(colour), 4)
                    for c in colour:
                        self.assertIsInstance(c, float)
                        self.assertTrue(0.0 <= c <= 1.0, colour)

    def test_ice_and_desert_material_lists_have_a_style(self):
        self.assertIn("ice.dml", m.LAYER_STYLES)
        self.assertIn("desert.dml", m.LAYER_STYLES)


class MainSmokeTest(unittest.TestCase):

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.out = self.root / "out"

    def tearDown(self):
        self._tmp.cleanup()

    def run_main(self):
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--game-data", str(self.root / "gd"), "--mission", "Test", "--name", "t1_test",
                           "--out", str(self.out), "--skybox", "skybox/t1_test_sky.png"])
        return code, stdout.getvalue(), stderr.getvalue()

    def test_converts_a_synthetic_mission(self):
        build_game_data(self.root / "gd")
        code, stdout, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        self.assertTrue(stdout.strip())
        self.assertEqual((self.out / "t1_test_layer0.png").read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
        doc = json.loads((self.out / "t1_test.json").read_text())
        self.assertEqual(doc["structure_outline_color"], list(cp.STRUCTURE_OUTLINE_RGBA))

        mis = m.parse_t1_mission(mission_text(flags=SMOKE_FLAGS, interiors=INTERIORS))
        block = TerrainBlock(size=SIZE, heights_m=(FLAT_M,) * ((SIZE + 1) ** 2))
        _, (cx, cy), _ = m.crop_t1_grid(mis, block, 8)
        flags_mm = [(t, (x - cx) * 1000.0, (y - cy) * 1000.0, z * 1000.0) for t, x, y, z in mis.flags]

        self.assertEqual(doc["cell_size_mm"], 8000)
        self.assertEqual(doc["skybox"]["equirect"], "skybox/t1_test_sky.png")

        want_objectives = cp.flag_objectives([(t, x, y, SMOKE_FLOORS_MM[t]) for t, x, y, _ in flags_mm])
        self.assertEqual(len(doc["objectives"]), 2)
        for got, want in zip(sorted(doc["objectives"], key=lambda o: o["team"]), want_objectives):
            self.assertEqual(got["kind"], "flag_stand")
            self.assertEqual(got["team"], want["team"])
            for g, w in zip(got["position_mm"], want["position_mm"]):
                self.assertAlmostEqual(g, w, places=3)

        boxes = [cp.interior_box(tuple(map(float, p.split())), float(r.split()[2]), (DIG_LO, DIG_HI), (cx, cy))
                 for _, p, r in INTERIORS]
        want_structures = boxes

        def key(b):
            return tuple(round(v, 3) for v in list(b["center_mm"]) + list(b["half_mm"])
                         + [b.get("yaw_deg", 0.0)]) + (b.get("ground_relative", False),)
        self.assertEqual(sorted(map(key, doc["structures"])), sorted(map(key, want_structures)))

        self.assertEqual(doc["rotate_quarter_turns"], cp.quarter_turns(flags_mm))
        self.assertEqual(doc["rotate_quarter_turns"], 1)
        zones = {z["team"]: z for z in doc["spawn_zones"]}
        self.assertEqual(set(zones), {1, 2})
        flag_x = {t: x for t, x, _, _ in flags_mm}
        self.assertTrue(all(p[0] < flag_x[1] for p in zones[1]["points_mm"]))  # behind flag 1 (west)
        self.assertTrue(all(p[0] > flag_x[2] for p in zones[2]["points_mm"]))  # behind flag 2 (east)

    def test_summary_line_names_the_interior_box_count(self):
        build_game_data(self.root / "gd")
        code, stdout, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        summary = stdout.strip()
        self.assertEqual(len(summary.splitlines()), 1, summary)
        doc = json.loads((self.out / "t1_test.json").read_text())
        n_boxes = len(doc["structures"])  # no pedestals
        self.assertEqual(int(re.search(r"\bboxes (\d+)", summary).group(1)), n_boxes, summary)
        self.assertEqual(int(re.search(r"\bfrusta (\d+)", summary).group(1)), 0, summary)
        self.assertEqual(int(re.search(r"\bfitted (\d+)", summary).group(1)), 1, summary)
        # The synthetic .dig is one solid box: nothing detached to drop.
        self.assertEqual(int(re.search(r"fragments dropped (\d+)$", summary).group(1)), 0, summary)

    def test_drop_point_buried_beyond_tolerance_exits_2(self):
        build_game_data(self.root / "gd", drop_z=str(FLAT_M - 0.6))
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())

    def test_flag_without_a_floor_exits_2(self):
        # Flag 2 hangs 5 m over the flat terrain with nothing under it.
        build_game_data(self.root / "gd", flags=(SMOKE_FLAGS[0], (1, "150 0 %.1f" % (FLAT_M + 5.0))))
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertIn("has no floor within", stderr)

    def test_flag_stands_on_its_floor_without_a_pedestal(self):
        build_game_data(self.root / "gd")
        code, _, stderr = self.run_main()
        self.assertEqual(code, 0, stderr)
        doc = json.loads((self.out / "t1_test.json").read_text())
        floors = sorted(SMOKE_FLOORS_MM.values())
        self.assertEqual(sorted(o["position_mm"][2] for o in doc["objectives"]), floors)
        for o in doc["objectives"]:
            x, y = o["position_mm"][0], o["position_mm"][1]
            for s in doc["structures"]:
                self.assertFalse(s["kind"] == "box" and s.get("half_mm") == [4000.0, 4000.0, 500.0]
                                 and abs(s["center_mm"][0] - x) <= 1.0
                                 and abs(s["center_mm"][1] - y) <= 1.0, s)
        self.assertEqual(len(doc["structures"]), len(INTERIORS))

    def test_flag_sealed_in_a_closed_room_exits_2(self):
        # The tower is a closed room whose floor lies 0.5 m above the flat terrain; flag 1 stands
        # on that floor, inside the room.
        room = ((-9.5, -9.5, FLAT_M + 0.5), (9.5, 9.5, DIG_HI[2] - 0.5))
        dig = dig_bytes(DIG_LO, DIG_HI, hollow_nodes((DIG_LO, DIG_HI), room))
        flags = ((0, "-150 0 %.1f" % (FLAT_M + 0.7)), SMOKE_FLAGS[1])
        build_game_data(self.root / "gd", flags=flags, dig=dig)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertIn("is sealed inside interior", stderr)

    def test_missing_dig_exits_2(self):
        build_game_data(self.root / "gd", with_dig=False)
        code, _, stderr = self.run_main()
        self.assertEqual(code, 2)
        self.assertTrue(stderr.strip())


if __name__ == "__main__":
    unittest.main()
