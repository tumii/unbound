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
    """A 100 m trough along importer x, rim at y = 20, on a 10 m high viaduct box its length."""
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
    viaduct = box_mesh("", (-50.0, 0.0, -5.0), (50.0, 10.0, 5.0))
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
ROCK_UNDER_HUT_XY = (100.0, -20.0)   # hut on a rock ledge on a rock plinth
ROCK_HOLE_XY = (100.0, -100.0)       # a rock a hole opens into
OPEN_HOLE_XY = (-120.0, 100.0)       # a hole in open terrain over a buried cave floor
AQUADUCT_XY = (100.0, 110.0)
PILLAR_XY = (HULL_XY[0] + 20.0, HULL_XY[1])   # reaches into the cylinder from below
ROCK_BESIDE_XY = (ROCK_UNDER_HUT_XY[0] + 15.0, ROCK_UNDER_HUT_XY[1])   # beside the plinth
RIDGE_X = (TROUGH_XY[0] - 38.0, TROUGH_XY[0] - 32.0)   # terrain ridge across the trough
RIDGE_M = 16.0
BRIDGE_XY = (TROUGH_XY[0] + 30.0, TROUGH_XY[1])   # spans the trough above its rims
MAST_XY = (HULL_XY[0] - 20.0, HULL_XY[1])         # reaches into the cylinder from above
SPINE_XY = (HULL_XY[0] + 10.0, HULL_XY[1])        # passes through the cylinder
HIGH_GROUND_XY = (-100.0, -60.0)     # terrain 0.6 m: a slab top 0.4 m above it goes
LOW_GROUND_XY = (-100.0, 60.0)       # terrain 0.4 m: an isolated slab top 0.6 m above it goes
SLAB_TOP_M = 1.0                     # lowest cell iz -13 (cave): the global z lattice is odd
WALL_XY = [(-150.0, 0.0), (150.0, 0.0), (0.0, -190.0), (0.0, 190.0)]


def hole_vertex(xy):
    i = int((xy[0] - ORIGIN) / CELL)
    j = int((-xy[1] - ORIGIN) / CELL)
    return j * RES + i


def hole_square_centre(xy):
    """Our-frame centre of the hole square of hole_vertex(xy) (README Rule 2 and the schema)."""
    k = hole_vertex(xy)
    i, j = k % RES, k // RES
    return ORIGIN + (i + 0.5) * CELL, -(ORIGIN + (j + 0.5) * CELL)


def bundle():
    meshes = [
        box_mesh("SM_CreativityWall", (-2.0, 0.0, -2.0), (2.0, 4.0, 2.0)),
        box_mesh("SM_Base_Bunker_01", (-6.0, 0.0, -6.0), (6.0, 12.0, 6.0)),
        box_mesh("SM_Corvette_01", (-30.0, 5.0, -10.0), (30.0, 15.0, 10.0)),
        half_pipe_mesh("SM_Test_HP_01"),
        box_mesh("SM_Crate_01", (-1.0, 0.0, -1.0), (1.0, 2.0, 1.0)),
        box_mesh("SM_Rock_01", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0)),
        box_mesh("SM_Tree_01", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0)),
        box_mesh("SM_Rock_Ledge_02", (-5.0, 0.0, -5.0), (5.0, 6.0, 5.0)),
        box_mesh("SM_Base_Hut_01", (-4.0, 6.0, -4.0), (4.0, 14.0, 4.0)),
        box_mesh("SM_Aquaduct_Ramp_HP01", (-5.0, 0.0, -5.0), (5.0, 10.0, 5.0)),
        box_mesh("SM_Hull_Core", (-2.0, 8.0, -2.0), (2.0, 12.0, 2.0)),
        box_mesh("SM_Hull_Pillar", (-2.0, 0.0, -2.0), (2.0, 12.0, 2.0)),
        box_mesh("SM_Floor_Slab", (-3.0, -2.5, -3.0), (3.0, -0.5, 3.0)),
        box_mesh("SM_Cave_Floor", (-5.0, -12.5, -5.0), (5.0, -9.5, 5.0)),
        box_mesh("SM_Rock_Ledge_03", (-5.0, 3.0, -5.0), (5.0, 6.0, 5.0)),
        box_mesh("SM_Rock_Plinth", (-5.0, 0.0, -5.0), (5.0, 3.0, 5.0)),
        box_mesh("SM_Bridge_Span", (-1.5, 22.0, -15.0), (1.5, 24.0, 15.0)),
        box_mesh("SM_Hull_Mast", (-2.0, 12.0, -2.0), (2.0, 24.0, 2.0)),
        box_mesh("SM_Hull_Spine", (-2.0, 0.0, -2.0), (2.0, 24.0, 2.0)),
    ]

    def at(mesh, xy):
        return {"mesh": mesh, "m": translate(xy[0], 0.0, -xy[1])}

    instances = [at(0, xy) for xy in WALL_XY] + [
        at(1, BUILDING_XY), at(2, HULL_XY), at(3, TROUGH_XY), at(4, CRATE_XY), at(5, ROCK_XY),
        at(6, TREE_XY), at(14, ROCK_UNDER_HUT_XY), at(8, ROCK_UNDER_HUT_XY), at(7, ROCK_HOLE_XY),
        at(9, AQUADUCT_XY), at(10, HULL_XY), at(11, PILLAR_XY), at(12, HIGH_GROUND_XY),
        at(12, LOW_GROUND_XY), at(13, OPEN_HOLE_XY),
        at(15, ROCK_UNDER_HUT_XY), at(15, ROCK_BESIDE_XY), at(16, BRIDGE_XY), at(17, MAST_XY),
        at(18, SPINE_XY)]
    return {
        "level": "TrCTF-Test",
        "terrain": {"res_x": RES, "res_z": RES, "cell_x": CELL, "cell_z": CELL,
                    "origin_x": ORIGIN, "origin_z": ORIGIN, "heights": "TrCTF-Test.heights.f32",
                    "holes": [hole_vertex(OPEN_HOLE_XY), hole_vertex(ROCK_HOLE_XY)]},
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
    # A 16 m ridge across the trough's west end, above its ride floor (13.6 m) and under its rim.
    for i in range(int((RIDGE_X[0] - ORIGIN) / CELL), int((RIDGE_X[1] - ORIGIN) / CELL) + 1):
        for j in range(int((-TROUGH_XY[1] - 15.0 - ORIGIN) / CELL),
                       int((-TROUGH_XY[1] + 15.0 - ORIGIN) / CELL) + 1):
            h[j * RES + i] = RIDGE_M
    for xy, z in ((HIGH_GROUND_XY, 0.6), (LOW_GROUND_XY, 0.4)):
        ci = round((xy[0] - ORIGIN) / CELL)
        cj = round((-xy[1] - ORIGIN) / CELL)
        for j in range(cj - 3, cj + 4):
            for i in range(ci - 3, ci + 4):
                h[j * RES + i] = z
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
                                   r"instances, boxes \d+, cylinders \d+, troughs \d+, bends \d+, carves \d+$")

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

    def boxes_at(self, xy, z_m):
        return [b for b in self.boxes()
                if self.box_contains(b, xy[0] * 1000.0, xy[1] * 1000.0, (z_m + 4.0) * 1000.0)]

    def test_open_hole_becomes_a_void_carve(self):
        x, y = hole_square_centre(OPEN_HOLE_XY)
        carves = [r for r in self.manifest.get("regions", [])
                  if r["sign"] == "void"
                  and min(p[0] for p in r["points_mm"]) < x * 1000.0 < max(p[0] for p in r["points_mm"])
                  and min(p[1] for p in r["points_mm"]) < y * 1000.0 < max(p[1] for p in r["points_mm"])]
        self.assertEqual(len(carves), 1)
        self.assertRegex(self.stdout, r"carves [1-9]\d*$")

    def test_rock_carrying_a_building_is_voxelized(self):
        self.assertTrue(self.boxes_at(ROCK_UNDER_HUT_XY, 3.0))
        self.assertTrue(self.boxes_at(ROCK_UNDER_HUT_XY, 10.0))

    def test_rock_a_hole_opens_into_is_voxelized(self):
        self.assertTrue(self.boxes_at(ROCK_HOLE_XY, 5.0))

    def test_aquaduct_body_is_a_building_not_a_trough(self):
        self.assertTrue(self.boxes_at(AQUADUCT_XY, 5.0))
        self.assertEqual(len([a for a in self.arcs() if a.get("concave")]), 1)

    def test_trough_thickness_reaches_the_viaduct_under_it(self):
        trough = [a for a in self.arcs() if a.get("concave")][0]
        cx, cy, cz = trough["center_mm"]
        floor_mm = cz - trough["radius_mm"]
        self.assertGreater(trough["thickness_mm"], 1000.0)
        tops = [b["center_mm"][2] + b["half_mm"][2] for b in self.boxes()
                if self.box_contains(b, cx, cy, b["center_mm"][2])]
        self.assertTrue(tops)
        self.assertAlmostEqual(floor_mm - trough["thickness_mm"], max(tops), delta=2000.0)

    def test_boxes_under_the_trough_end_at_its_ride_surface(self):
        trough = [a for a in self.arcs() if a.get("concave")][0]
        cx, cy, cz = trough["center_mm"]
        floor_mm = cz - trough["radius_mm"]
        for dx in range(-40000, 40001, 10000):
            for b in self.boxes():
                if self.box_contains(b, cx + dx, cy, b["center_mm"][2]) \
                        and b["center_mm"][2] - b["half_mm"][2] < floor_mm:
                    self.assertLessEqual(b["center_mm"][2] + b["half_mm"][2], floor_mm + 1.0, b)

    def test_boxes_inside_the_cylinder_are_dropped_and_pillars_cut_under_it(self):
        cyl = [a for a in self.arcs() if a["sweep_deg"] == 360][0]
        cx, cy, cz = cyl["center_mm"]
        r = cyl["radius_mm"]
        for dx in (-20000.0, 0.0, 10000.0, 20000.0):
            for dz in (-0.8 * r, 0.0, 0.8 * r):
                self.assertFalse(any(self.box_contains(b, cx + dx, cy, cz + dz)
                                     for b in self.boxes()), (dx, dz))
        pillar = [b for b in self.boxes()
                  if self.box_contains(b, PILLAR_XY[0] * 1000.0, PILLAR_XY[1] * 1000.0,
                                       b["center_mm"][2])]
        self.assertTrue(pillar)
        for b in pillar:
            self.assertLessEqual(b["center_mm"][2] + b["half_mm"][2], cz - r + 1.0, b)

    def test_box_barely_breaking_the_ground_is_dropped(self):
        self.assertFalse(self.boxes_at(HIGH_GROUND_XY, SLAB_TOP_M - 0.1))

    def test_isolated_slab_less_than_one_and_a_half_metres_above_the_ground_is_dropped(self):
        self.assertFalse(self.boxes_at(LOW_GROUND_XY, SLAB_TOP_M - 0.1))

    def test_rock_under_a_load_bearing_rock_is_voxelized(self):
        self.assertTrue(self.boxes_at(ROCK_UNDER_HUT_XY, 1.5))

    def test_rock_beside_a_load_bearing_rock_stays_out(self):
        self.assertFalse(self.boxes_at(ROCK_BESIDE_XY, 1.5))

    def test_rock_filling_a_hole_writes_no_carve_there(self):
        x, y = hole_square_centre(ROCK_HOLE_XY)
        for r in self.manifest.get("regions", []):
            xs = [p[0] for p in r["points_mm"]]
            ys = [p[1] for p in r["points_mm"]]
            self.assertFalse(min(xs) < x * 1000.0 < max(xs) and min(ys) < y * 1000.0 < max(ys), r)

    def test_box_above_the_trough_rims_stays_whole(self):
        trough = [a for a in self.arcs() if a.get("concave")][0]
        cy = trough["center_mm"][1]
        z = (23.0 + 4.0) * 1000.0
        for dy in (-12000.0, 0.0, 12000.0):
            self.assertTrue(any(self.box_contains(b, BRIDGE_XY[0] * 1000.0, cy + dy, z)
                                for b in self.boxes()), dy)

    def trough(self):
        return [a for a in self.arcs() if a.get("concave")][0]

    def void_regions_at(self, x_mm, y_mm):
        out = []
        for r in self.manifest.get("regions", []):
            xs = [p[0] for p in r["points_mm"]]
            ys = [p[1] for p in r["points_mm"]]
            if r["sign"] == "void" and min(xs) <= x_mm <= max(xs) and min(ys) <= y_mm <= max(ys):
                out.append(r)
        return out

    def test_trough_carves_cover_its_length(self):
        cx, cy, _ = self.trough()["center_mm"]
        half = self.trough()["length_mm"] / 2
        for dx in range(-int(half) + 1000, int(half), 4000):
            for dy in (-9000.0, 0.0, 9000.0):
                self.assertTrue(self.void_regions_at(cx + dx, cy + dy), (dx, dy))

    def test_ridge_inside_the_trough_is_carved_below_its_ride_surface(self):
        t = self.trough()
        cx, cy, cz = t["center_mm"]
        r = t["radius_mm"]
        ridge_mm = (RIDGE_M + 4.0) * 1000.0   # the carve reaches up past the terrain there
        for x_m in (RIDGE_X[0] + 1.0, sum(RIDGE_X) / 2, RIDGE_X[1] - 1.0):
            for dy in (-9000.0, -4500.0, 0.0, 4500.0, 9000.0):
                ride_mm = cz - math.sqrt(r * r - dy * dy)
                carves = self.void_regions_at(x_m * 1000.0, cy + dy)
                self.assertTrue(any(c["z_min_mm"] <= ride_mm and c["z_max_mm"] > ridge_mm
                                    for c in carves), (x_m, dy))

    def test_summary_counts_hole_and_trough_carves(self):
        regions = self.manifest.get("regions", [])
        cx, cy, _ = self.trough()["center_mm"]
        trough_regions = [c for c in regions if c in self.void_regions_at(cx, cy)
                          or c in self.void_regions_at(cx - 40000.0, cy)
                          or c in self.void_regions_at(cx + 40000.0, cy)]
        self.assertTrue(trough_regions)
        self.assertGreater(len(regions), len(trough_regions))   # the open hole's carve too
        self.assertRegex(self.stdout, rf"carves {len(regions)}$")

    def cylinder(self):
        return [a for a in self.arcs() if a["sweep_deg"] == 360][0]

    def test_box_reaching_into_the_cylinder_from_above_is_raised_to_its_top(self):
        cz, r = self.cylinder()["center_mm"][2], self.cylinder()["radius_mm"]
        mast = self.boxes_at(MAST_XY, 22.0)
        self.assertTrue(mast)
        for b in mast:
            self.assertGreaterEqual(b["center_mm"][2] - b["half_mm"][2], cz + r - 1.0, b)

    def test_box_through_the_cylinder_splits_below_and_above(self):
        cz, r = self.cylinder()["center_mm"][2], self.cylinder()["radius_mm"]
        below = self.boxes_at(SPINE_XY, 1.0)
        above = self.boxes_at(SPINE_XY, 22.0)
        self.assertTrue(below)
        self.assertTrue(above)
        for b in below:
            self.assertLessEqual(b["center_mm"][2] + b["half_mm"][2], cz - r + 1.0, b)
        for b in above:
            self.assertGreaterEqual(b["center_mm"][2] - b["half_mm"][2], cz + r - 1.0, b)

    def test_spawn_zones_for_both_teams(self):
        self.assertEqual(sorted(z["team"] for z in self.manifest["spawn_zones"]), [1, 2])

    def test_png_has_the_terrain_resolution(self):
        layer = self.manifest["layers"][0]
        self.assertEqual(png_size(self.out / layer["heightmap"]), (RES, RES))
        self.assertTrue((self.out / "ta_test_layer0.png").exists())


def mbox(x_m, y_m, z0_m, z1_m, half_xy_m=2.0):
    return {"kind": "box", "center_mm": [x_m * 1000.0, y_m * 1000.0, (z0_m + z1_m) * 500.0],
            "half_mm": [half_xy_m * 1000.0, half_xy_m * 1000.0, (z1_m - z0_m) * 500.0],
            "ground_relative": False}


def flat(_x_mm, _y_mm):
    return 0.0


class DropLowPatchesTest(unittest.TestCase):
    STEP = 1000.0

    def test_isolated_low_box_is_dropped(self):
        self.assertEqual(m.drop_low_patches([mbox(0, 0, -1, 1)], flat, self.STEP), [])

    def test_isolated_tall_box_is_kept(self):
        box = mbox(0, 0, -1, 3)
        kept = m.drop_low_patches([box], flat, self.STEP)
        self.assertEqual(len(kept), 1)
        self.assertIs(kept[0], box)

    def test_low_box_touching_a_tall_box_is_kept(self):
        low, tall = mbox(0, 0, -1, 1), mbox(4, 0, -1, 6)
        kept = m.drop_low_patches([low, tall], flat, self.STEP)
        self.assertEqual(len(kept), 2)
        self.assertIs(kept[0], low)
        self.assertIs(kept[1], tall)

    def test_low_box_apart_from_a_tall_box_is_dropped_alone(self):
        low, tall = mbox(0, 0, -1, 1), mbox(50, 0, -1, 6)
        kept = m.drop_low_patches([tall, low], flat, self.STEP)
        self.assertEqual(len(kept), 1)
        self.assertIs(kept[0], tall)

    def test_height_is_taken_at_the_highest_terrain_under_the_footprint(self):
        def slope(x_mm, _y_mm):
            return x_mm / 10.0   # 0 m at x = 0 to 2 m at x = 20 m
        box = mbox(10, 0, -1, 3, half_xy_m=10.0)   # 3 m above the lowest, 1 m above the highest
        self.assertEqual(m.drop_low_patches([box], slope, self.STEP), [])

    def test_no_boxes_give_no_boxes(self):
        self.assertEqual(list(m.drop_low_patches([], flat, self.STEP)), [])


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

    def test_flags_too_close_for_spawn_boxes(self):
        b = bundle()
        b["entities"][1]["z"] = -(BUILDING_XY[1] + 150.0)
        self.assert_error(b)

    def test_flag_a_metre_under_the_terrain(self):
        b = bundle()
        b["entities"][1]["y"] = -1.0
        self.assert_error(b)


if __name__ == "__main__":
    unittest.main()
