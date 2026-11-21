#!/usr/bin/env python3
"""Tests for maps/tools/ta_to_source.py from its docstrings and the README section
"ta_to_source.py", end to end on a synthetic level bundle written into a temp dir.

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

import ta_to_source as m

BOUNDS = (-100.0, 100.0, -100.0, 100.0)


class ImporterToOursTest(unittest.TestCase):

    def test_y_up_maps_to_z_up_with_negated_y(self):
        self.assertEqual(tuple(m.importer_to_ours((1.0, 2.0, 3.0))), (1.0, -3.0, 2.0))


class InstanceClassTest(unittest.TestCase):

    def cls(self, name, hidden=False, force_field=False, centre=(0.0, 0.0), extent=10.0):
        return m.instance_class(name, hidden, force_field, centre, extent, BOUNDS)

    def test_plain_mesh_is_a_building(self):
        self.assertEqual(self.cls("SM_Base_Wall_01"), "building")

    def test_hidden_is_skipped(self):
        self.assertEqual(self.cls("SM_Base_Wall_01", hidden=True), "skip")

    def test_force_field_is_skipped(self):
        self.assertEqual(self.cls("SM_Base_Wall_01", force_field=True), "skip")

    def test_centre_outside_the_bounds_is_skipped(self):
        self.assertEqual(self.cls("SM_Base_Wall_01", centre=(150.0, 0.0)), "skip")

    def test_small_extent_is_skipped(self):
        self.assertEqual(self.cls("SM_Base_Wall_01", extent=1.0), "skip")

    def test_foliage_is_skipped(self):
        self.assertEqual(self.cls("SM_PineTree_02"), "skip")

    def test_rock_is_skipped(self):
        self.assertEqual(self.cls("SM_Rock_Large_03"), "skip")

    def test_hp_name_is_a_half_pipe_except_the_aqueduct_body(self):
        self.assertEqual(self.cls("SM_WW_HP_01"), "half_pipe")
        self.assertEqual(self.cls("SM_Aquaduct_Straight_HP"), "building")

    def test_corvette_and_ship_part_are_hulls(self):
        self.assertEqual(self.cls("SM_Corvette_01"), "hull")
        self.assertEqual(self.cls("SM_ShipPart_Engine"), "hull")

    def test_first_match_wins(self):
        self.assertEqual(self.cls("SM_Rock_01", hidden=True), "skip")
        self.assertEqual(self.cls("SM_ShipPart_Engine", centre=(0.0, -101.0)), "skip")
        self.assertEqual(self.cls("SM_WW_HP_01", extent=1.0), "skip")

    def test_centre_on_a_bound_is_inside(self):
        self.assertEqual(self.cls("SM_Base_Wall_01", centre=(100.0, -100.0)), "building")
        self.assertEqual(self.cls("SM_Base_Wall_01", centre=(-100.0, 100.0)), "building")

    def test_cliff_building_is_not_a_cliff(self):
        self.assertEqual(self.cls("SM_DryDock_CliffBldg_02"), "building")
        self.assertEqual(self.cls("SM_DryDock_LargeCliff_C"), "skip")

    def test_patterns_ignore_case(self):
        self.assertEqual(self.cls("sm_ww_hp_01"), "half_pipe")
        self.assertEqual(self.cls("SM_SHIPPART_x"), "hull")
        self.assertEqual(self.cls("sm_ROCK"), "skip")
        self.assertEqual(self.cls("SM_TREE_A"), "skip")


# --- the synthetic bundle (importer frame: metres, y up; ours = (x, -z, y)) ---------------------

RES = 65
CELL = 5.12
ORIGIN = -(RES - 1) * CELL / 2  # grid centre at 0, 0
TROUGH_RADIUS = 11.0
TROUGH_CHORD = 20.0


def box_mesh(name, lo, hi):
    (x0, y0, z0), (x1, y1, z1) = lo, hi
    positions = []
    for x in (x0, x1):
        for y in (y0, y1):
            for z in (z0, z1):
                positions += [x, y, z]
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    indices = []
    for a, b, c, d in quads:
        indices += [a, b, c, a, c, d]
    return {"name": name, "hidden": False, "force_field": False, "positions": positions,
            "indices": indices}


def half_pipe_mesh(name):
    """A 100 m trough along importer x, rim at y = 20, plus a 10 m box (viaduct) below it."""
    theta = math.asin(TROUGH_CHORD / (2 * TROUGH_RADIUS))
    axis = 20.0 + math.sqrt(TROUGH_RADIUS ** 2 - (TROUGH_CHORD / 2) ** 2)
    segs, rings = 16, 5
    positions, indices = [], []
    for r in range(rings):
        x = -50.0 + 100.0 * r / (rings - 1)
        for k in range(segs + 1):
            phi = -theta + 2 * theta * k / segs
            positions += [x, axis - TROUGH_RADIUS * math.cos(phi), TROUGH_RADIUS * math.sin(phi)]
    for r in range(rings - 1):
        for k in range(segs):
            a, b = r * (segs + 1) + k, (r + 1) * (segs + 1) + k
            indices += [a, a + 1, b + 1, a, b + 1, b]
    viaduct = box_mesh("", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0))
    base = len(positions) // 3
    positions += viaduct["positions"]
    indices += [i + base for i in viaduct["indices"]]
    return {"name": name, "hidden": False, "force_field": False, "positions": positions,
            "indices": indices}


def translate(x, y, z):
    return [1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z]


def flag(team, x, y, z):
    return {"kind": "flag_stand", "team": team, "x": x, "y": y, "z": z, "yaw": 0.0}


# Our-frame plan positions of the pieces.
BUILDING_XY = (0.0, -125.0)   # team-1 flag on its roof (importer z = +125)
TERRAIN_FLAG_XY = (0.0, 125.0)
HULL_XY = (80.0, 60.0)
TROUGH_XY = (-80.0, 30.0)
CRATE_XY = (40.0, -40.0)
ROCK_XY = (40.0, 40.0)
TREE_XY = (-40.0, -40.0)
WALL_XY = [(-150.0, 0.0), (150.0, 0.0), (0.0, -190.0), (0.0, 190.0)]


def bundle():
    meshes = [
        box_mesh("SM_CreativityWall", (-2.0, 0.0, -2.0), (2.0, 4.0, 2.0)),
        box_mesh("SM_Base_Bunker_01", (-6.0, 0.0, -6.0), (6.0, 12.0, 6.0)),
        box_mesh("SM_Corvette_01", (-30.0, 5.0, -10.0), (30.0, 15.0, 10.0)),
        half_pipe_mesh("SM_Test_HP_01"),
        box_mesh("SM_Crate_01", (-1.0, 0.0, -1.0), (1.0, 2.0, 1.0)),
        box_mesh("SM_Rock_01", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0)),
        box_mesh("SM_Tree_01", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0)),
    ]

    def at(mesh, xy):
        return {"mesh": mesh, "m": translate(xy[0], 0.0, -xy[1])}

    instances = [at(0, xy) for xy in WALL_XY] + [
        at(1, BUILDING_XY), at(2, HULL_XY), at(3, TROUGH_XY), at(4, CRATE_XY), at(5, ROCK_XY),
        at(6, TREE_XY)]
    hole_i = round((BUILDING_XY[0] - ORIGIN) / CELL)
    hole_j = int((-BUILDING_XY[1] - ORIGIN) / CELL)
    return {
        "level": "TrCTF-Test",
        "terrain": {"res_x": RES, "res_z": RES, "cell_x": CELL, "cell_z": CELL,
                    "origin_x": ORIGIN, "origin_z": ORIGIN, "heights": "TrCTF-Test.heights.f32",
                    "holes": [hole_j * RES + hole_i]},
        "entities": [flag(0, BUILDING_XY[0], 12.0, -BUILDING_XY[1]),
                     flag(1, TERRAIN_FLAG_XY[0], 0.0, -TERRAIN_FLAG_XY[1]),
                     {"kind": "spawn", "team": 0, "x": 0.0, "y": 0.0, "z": 0.0, "yaw": 0.0}],
        "meshes": meshes,
        "instances": instances,
    }


def heights():
    """Flat at 0 with the lowest sample -3.2 and the highest 10 in two corners."""
    h = [0.0] * (RES * RES)
    h[0] = -3.2
    h[-1] = 10.0
    return h


def png_size(path):
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    return struct.unpack(">II", data[16:24])


class TaToSourceMainTest(unittest.TestCase):

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.data = self.root / "data"
        self.data.mkdir()
        self.out = self.root / "ta_test_source"

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, b, h):
        (self.data / "TrCTF-Test.ta.json").write_text(json.dumps(b))
        if h is not None:
            (self.data / "TrCTF-Test.heights.f32").write_bytes(struct.pack(f"<{len(h)}f", *h))

    def run_main(self, b=None, h=None, write_heights=True):
        self.write(bundle() if b is None else b,
                   (heights() if h is None else h) if write_heights else None)
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            code = m.main(["--ta-data", str(self.data), "--level", "TrCTF-Test", "--name", "ta_test",
                           "--out", str(self.out), "--skybox", "skybox/ta_test_sky.png"])
        return code, stdout.getvalue(), stderr.getvalue()

    def assert_error(self, b=None, h=None, write_heights=True):
        code, _, err = self.run_main(b, h, write_heights)
        self.assertEqual(code, 2)
        self.assertIn("ta_to_source: ", err)


class TaToSourceEndToEndTest(TaToSourceMainTest):
    """One conversion of the full synthetic bundle, shared by the checks."""

    @classmethod
    def setUpClass(cls):
        cls.tmp_cls = tempfile.TemporaryDirectory()
        root = Path(cls.tmp_cls.name)
        data = root / "data"
        data.mkdir()
        (data / "TrCTF-Test.ta.json").write_text(json.dumps(bundle()))
        h = heights()
        (data / "TrCTF-Test.heights.f32").write_bytes(struct.pack(f"<{len(h)}f", *h))
        cls.out = root / "ta_test_source"
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            cls.code = m.main(["--ta-data", str(data), "--level", "TrCTF-Test", "--name", "ta_test",
                               "--out", str(cls.out), "--skybox", "skybox/ta_test_sky.png"])
        cls.stdout, cls.stderr = stdout.getvalue(), stderr.getvalue()
        manifest = cls.out / "ta_test.json"
        cls.manifest = json.loads(manifest.read_text()) if manifest.exists() else None

    @classmethod
    def tearDownClass(cls):
        cls.tmp_cls.cleanup()

    def setUp(self):
        self.assertEqual(self.code, 0, self.stderr)
        self.assertIsNotNone(self.manifest)

    def tearDown(self):
        pass

    def boxes(self):
        return [s for s in self.manifest["structures"] if s["kind"] == "box"]

    def arcs(self):
        return [s for s in self.manifest["structures"] if s["kind"] == "arc"]

    def box_contains(self, box, x_mm, y_mm, z_mm):
        c, h = box["center_mm"], box["half_mm"]
        return all(abs(p - c[i]) <= h[i] for i, p in enumerate((x_mm, y_mm, z_mm)))

    def test_prints_one_summary_line(self):
        lines = self.stdout.strip().splitlines()
        self.assertEqual(len(lines), 1)
        self.assertRegex(lines[0], r"^ta_to_source: grid \d+x\d+, bounds .* m, buildings \d+ "
                                   r"instances, boxes \d+, cylinders \d+, carves \d+$")

    def test_manifest_has_the_assembly_keys(self):
        for key in ("structures", "spawn_zones", "objectives", "layers", "skybox",
                    "rotate_quarter_turns", "mirror", "name", "cell_size_mm", "play_bounds"):
            self.assertIn(key, self.manifest)
        self.assertEqual(self.manifest["name"], "ta_test")
        self.assertEqual(self.manifest["mirror"], "none")
        self.assertEqual(self.manifest["cell_size_mm"], 5120)
        self.assertEqual(self.manifest["skybox"]["equirect"], "skybox/ta_test_sky.png")
        layer = self.manifest["layers"][0]
        self.assertEqual(layer["z_zero_mm"], 0)
        self.assertEqual(layer["z_step_mm"], 31.25)

    def test_flags_are_teams_one_and_two_raised_by_z_off_with_y_negated(self):
        flags = {o["team"]: o["position_mm"] for o in self.manifest["objectives"]
                 if o["kind"] == "flag_stand"}
        self.assertEqual(set(flags), {1, 2})
        # z_off = -floor(-3.2) = 4 m.
        self.assertAlmostEqual(flags[1][2], (12.0 + 4.0) * 1000.0, delta=1.0)
        self.assertAlmostEqual(flags[2][2], (0.0 + 4.0) * 1000.0, delta=1.0)
        # Bundle team 0 at importer z = +125 lands at our y = -125.
        self.assertAlmostEqual(flags[1][0], BUILDING_XY[0] * 1000.0, delta=1.0)
        self.assertAlmostEqual(flags[1][1], BUILDING_XY[1] * 1000.0, delta=1.0)
        self.assertLess(flags[1][1], 0.0)
        self.assertAlmostEqual(flags[2][1], TERRAIN_FLAG_XY[1] * 1000.0, delta=1.0)

    def test_play_bounds_are_the_wall_centres(self):
        bounds = self.manifest["play_bounds"]
        xs = [p[0] * 1000.0 for p in WALL_XY]
        ys = [p[1] * 1000.0 for p in WALL_XY]
        self.assertAlmostEqual(bounds["x_mm"][0], min(xs), delta=1.0)
        self.assertAlmostEqual(bounds["x_mm"][1], max(xs), delta=1.0)
        self.assertAlmostEqual(bounds["y_mm"][0], min(ys), delta=1.0)
        self.assertAlmostEqual(bounds["y_mm"][1], max(ys), delta=1.0)

    def test_hull_cluster_becomes_one_closed_cylinder(self):
        cylinders = [a for a in self.arcs() if a["sweep_deg"] == 360]
        self.assertEqual(len(cylinders), 1)
        c = cylinders[0]["center_mm"]
        self.assertAlmostEqual(c[0], HULL_XY[0] * 1000.0, delta=1000.0)
        self.assertAlmostEqual(c[1], HULL_XY[1] * 1000.0, delta=1000.0)
        self.assertFalse(any(self.box_contains(b, c[0], c[1], c[2]) for b in self.boxes()))

    def test_half_pipe_becomes_one_concave_trough_arc(self):
        troughs = [a for a in self.arcs() if a.get("concave")]
        self.assertEqual(len(troughs), 1)
        self.assertEqual(troughs[0]["radius_mm"], 11000)
        self.assertLess(troughs[0]["sweep_deg"], 180.0)

    def test_viaduct_below_the_trough_stays_boxes(self):
        trough = [a for a in self.arcs() if a.get("concave")][0]
        cx, cy, cz = trough["center_mm"]
        under = [b for b in self.boxes()
                 if abs(b["center_mm"][0] - cx) < 10000.0 and abs(b["center_mm"][1] - cy) < 10000.0
                 and b["center_mm"][2] + b["half_mm"][2] < cz]
        self.assertTrue(under)
        # The trough surface itself is not voxelized: nothing at rim height over the trough.
        rim_mm = (20.0 + 4.0) * 1000.0
        self.assertFalse(any(self.box_contains(b, cx + 30000.0, cy, rim_mm - 2000.0)
                             for b in self.boxes()))

    def test_building_becomes_boxes(self):
        x, y = BUILDING_XY[0] * 1000.0, BUILDING_XY[1] * 1000.0
        self.assertTrue(any(self.box_contains(b, x + 4000.0, y + 4000.0, 10000.0)
                            for b in self.boxes()))

    def test_crate_rock_and_tree_give_no_structure(self):
        for xy in (CRATE_XY, ROCK_XY, TREE_XY):
            x, y = xy[0] * 1000.0, xy[1] * 1000.0
            for z in (4500.0, 8000.0):
                for s in self.manifest["structures"]:
                    if s["kind"] == "box":
                        self.assertFalse(self.box_contains(s, x, y, z), (xy, s))
                    else:
                        self.assertFalse(abs(s["center_mm"][0] - x) < 5000.0
                                         and abs(s["center_mm"][1] - y) < 5000.0, (xy, s))

    def test_spawn_zones_for_both_teams(self):
        self.assertEqual(sorted(z["team"] for z in self.manifest["spawn_zones"]), [1, 2])

    def test_png_has_the_terrain_resolution(self):
        layer = self.manifest["layers"][0]
        self.assertEqual(png_size(self.out / layer["heightmap"]), (RES, RES))
        self.assertTrue((self.out / "ta_test_layer0.png").exists())


class TaToSourceErrorTest(TaToSourceMainTest):

    def test_three_walls(self):
        b = bundle()
        b["instances"] = b["instances"][1:]
        self.assert_error(b)

    def test_two_flags_for_one_team(self):
        b = bundle()
        b["entities"][1]["team"] = 0
        self.assert_error(b)

    def test_unequal_cells(self):
        b = bundle()
        b["terrain"]["cell_z"] = 5.0
        self.assert_error(b)

    def test_missing_heights(self):
        self.assert_error(write_heights=False)

    def test_flag_a_metre_under_the_terrain(self):
        b = bundle()
        b["entities"][1]["y"] = -1.0
        self.assert_error(b)


if __name__ == "__main__":
    unittest.main()
