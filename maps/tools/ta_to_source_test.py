#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for maps/tools/ta_to_source.py from its docstrings and the README section
"ta_to_source.py", end to end on a synthetic level bundle written into a temp dir.

No Tribes data is needed.
"""
import contextlib
import copy
import io
import json
import math
import re
import struct
import sys
import tempfile
import zlib
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import classic_placement as cp
import interior_fit
import mesh_fit
import mesh_solid
import ta_ride
import ta_rocks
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

    def test_water_is_skipped_even_in_the_ride_family(self):
        self.assertEqual(self.cls("SM_Lake_Water_01"), "skip")
        self.assertEqual(self.cls("SM_ArxNovena_WW_Water_01"), "skip")

    def test_name_ending_in_ww_ramp_is_a_ride_ramp(self):
        self.assertEqual(self.cls("SM_ArxNovena_WW_Ramp"), "ride_ramp")
        self.assertEqual(self.cls("sm_arxnovena_ww_ramp"), "ride_ramp")

    def test_ww_anywhere_else_is_a_ride_section(self):
        self.assertEqual(self.cls("SM_ArxNovena_WW_Straight_01"), "ride_section")
        self.assertEqual(self.cls("SM_ArxNovena_WW_Ramp_02"), "ride_section")

    def test_half_pipe_rule_comes_before_the_ride_family(self):
        self.assertEqual(self.cls("SM_ArxNovena_WW_HP_01"), "half_pipe")

    def test_small_ride_piece_is_skipped(self):
        self.assertEqual(self.cls("SM_ArxNovena_WW_Ramp", extent=1.0), "skip")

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
BUILDING_XY = (0.0, -125.0)   # team-1 flag over its roof (importer z = +125)
TEAM1_FLAG_Y = 13.2           # importer y: 1.2 m over the 12 m bunker roof, the TA stand height
Z_OFF_M = 4.0                 # -floor(-3.2): the lowest terrain sample lifted to 0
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
        "entities": [flag(0, BUILDING_XY[0], TEAM1_FLAG_Y, -BUILDING_XY[1]),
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


def block_contains(box, x_mm, y_mm, z_mm):
    """Whether an untilted, unyawed manifest box holds the point (inclusive)."""
    c, h = box["center_mm"], box["half_mm"]
    return all(abs(p - c[i]) <= h[i] for i, p in enumerate((x_mm, y_mm, z_mm)))


def placed_untilted(box):
    """An unyawed, untilted manifest box (mm) as ta_rocks.placed_boxes returns it (metres)."""
    assert box.get("yaw_deg", 0.0) == 0.0 and "pitch_deg" not in box and "roll_deg" not in box, box
    centre = tuple(v / 1000.0 for v in box["center_mm"])
    half = tuple(v / 1000.0 for v in box["half_mm"])
    return ta_rocks.placed_boxes([(centre, half)], [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0])[0]


def world_triangles(mesh, xy):
    """Our-frame triangles of `mesh` placed by at(mesh, xy) (README rule 1)."""
    p, idx = mesh["positions"], mesh["indices"]
    pts = [ta_rocks.importer_to_ours((p[3 * k] + xy[0], p[3 * k + 1], p[3 * k + 2] - xy[1]))
           for k in range(len(p) // 3)]
    return [(pts[idx[n]], pts[idx[n + 1]], pts[idx[n + 2]]) for n in range(0, len(idx), 3)]


def pad_top_mm(x_mm, y_mm):
    """The top of the pad a flag gets on the synthetic flat terrain (bundle 0 lifted by z_off)."""
    pad = cp.flag_pad(lambda _x, _y: Z_OFF_M * 1000.0, x_mm, y_mm)
    return pad["center_mm"][2] + pad["half_mm"][2]


def read_png16_gray(path):
    """`grid[row][col]` of a 16-bit grayscale PNG, row 0 = the image's top row."""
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
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        rows.append([(line[2 * k] << 8) | line[2 * k + 1] for k in range(width)])
        prev = line
    return rows


def png_unit(grid, i, j):
    """The height unit of terrain sample (i, j): the image's top row is the north one, j = 0
    (README rule 2: grid row 0, the image's bottom row, is the south one, j = RES - 1)."""
    return grid[j][i]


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

    def test_manifest_carries_the_shared_structure_outline_colour(self):
        self.assertEqual(self.manifest["structure_outline_color"],
                         list(cp.STRUCTURE_OUTLINE_RGBA))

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
                                   r"instances, solids \d+ \(fitted \d+\), features \d+ "
                                   r"\(blocks \d+\), cylinders \d+, troughs \d+, bends \d+, "
                                   r"carves \d+$")
        solids, fitted = map(int, re.search(r"solids (\d+) \(fitted (\d+)\)", lines[0]).groups())
        self.assertLessEqual(fitted, solids)

    def test_summary_features_and_blocks_match_the_manifest(self):
        features, blocks = map(int, re.search(r"features (\d+) \(blocks (\d+)\)",
                                              self.stdout).groups())
        self.assertEqual(features, len(self.features()))
        self.assertEqual(blocks, sum(len(f["blocks"]) for f in self.features()))
        self.assertGreater(features, 0)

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
        # Team 2's flag stands on flat terrain (bundle y 0 lifted by z_off), so on its pad's top.
        x, y, _z = flags[2]
        self.assertAlmostEqual(flags[2][2], pad_top_mm(x, y), delta=1.0)
        # Bundle team 0 at importer z = +125 lands at our y = -125.
        self.assertAlmostEqual(flags[1][0], BUILDING_XY[0] * 1000.0, delta=1.0)
        self.assertAlmostEqual(flags[1][1], BUILDING_XY[1] * 1000.0, delta=1.0)
        self.assertLess(flags[1][1], 0.0)
        self.assertAlmostEqual(flags[2][1], TERRAIN_FLAG_XY[1] * 1000.0, delta=1.0)

    def flags(self):
        return {o["team"]: o["position_mm"] for o in self.manifest["objectives"]
                if o["kind"] == "flag_stand"}

    def test_team_one_flag_stands_on_a_box_top_within_the_floor_window(self):
        stand_mm = (TEAM1_FLAG_Y + Z_OFF_M) * 1000.0
        x, y, z = self.flags()[1]
        self.assertGreaterEqual(z, stand_mm - m.FLAG_FLOOR_BELOW_MM - 1.0)
        self.assertLessEqual(z, stand_mm + cp.FLAG_FLOOR_ABOVE_MM + 1.0)
        tops = [b for b in self.boxes() if self.box_contains(b, x, y, z - 1.0)
                and abs(b["center_mm"][2] + b["half_mm"][2] - z) <= 1.0]
        self.assertTrue(tops, "no box whose top carries team 1's flag")

    def test_no_pedestal_box_under_either_flag(self):
        for team, (x, y, _z) in self.flags().items():
            for b in self.boxes():
                with self.subTest(team=team):
                    self.assertFalse(
                        b["half_mm"] == [4000.0, 4000.0, 500.0]
                        and math.hypot(b["center_mm"][0] - x, b["center_mm"][1] - y) <= 1.0)

    def test_asymmetric_bases_get_no_copy(self):
        # The bunker under team 1's flag has no image under team 2's: a copy would put one there.
        x, y, _z = self.flags()[2]
        self.assertFalse(any(self.box_contains(b, x, y, (Z_OFF_M + 6.0) * 1000.0)
                             for b in self.boxes()))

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

    def features(self):
        return self.manifest.get("features", [])

    def features_at(self, xy, z_m):
        """The features with a block holding our (x, y) at z_m metres above the bundle's 0."""
        p = (xy[0] * 1000.0, xy[1] * 1000.0, (z_m + Z_OFF_M) * 1000.0)
        return [f for f in self.features() if any(block_contains(b, *p) for b in f["blocks"])]

    def test_rock_carrying_a_building_is_a_feature_not_a_structure(self):
        self.assertFalse(self.boxes_at(ROCK_UNDER_HUT_XY, 4.5))
        self.assertEqual(len(self.features_at(ROCK_UNDER_HUT_XY, 4.5)), 1)

    def test_rock_carrying_a_building_gets_support_blocks_under_it(self):
        ledge = self.features_at(ROCK_UNDER_HUT_XY, 4.5)[0]
        meshes = bundle()["meshes"]
        hut = world_triangles(meshes[8], ROCK_UNDER_HUT_XY)
        rock_mesh = meshes[14]
        bottoms = {}
        for ix, iy, iz in mesh_solid.surface_cells(hut):
            bottoms[(ix, iy)] = min(iz, bottoms.get((ix, iy), iz))
        contacts = ta_rocks.contact_columns(
            bottoms, mesh_solid.surface_cells(world_triangles(rock_mesh, ROCK_UNDER_HUT_XY)))
        self.assertTrue(contacts)
        m_rock = translate(ROCK_UNDER_HUT_XY[0], 0.0, -ROCK_UNDER_HUT_XY[1])
        cover = ta_rocks.asset_cover(rock_mesh["positions"], rock_mesh["indices"], 1.0)
        want = ta_rocks.support_boxes(ta_rocks.placed_boxes(cover, m_rock), contacts)
        self.assertTrue(want, "the synthetic hut needs support")
        # The cover blocks come first, then the support blocks, untilted, lifted by z_off.
        support = ledge["blocks"][len(cover):]
        self.assertEqual(len(support), len(want), ledge)
        for blk, (lo, hi) in zip(support, want):
            self.assertEqual(blk.get("yaw_deg", 0.0), 0.0, blk)
            self.assertNotIn("pitch_deg", blk)
            self.assertNotIn("roll_deg", blk)
            for k in range(3):
                off = Z_OFF_M if k == 2 else 0.0
                self.assertAlmostEqual(blk["center_mm"][k] - blk["half_mm"][k],
                                       (lo[k] + off) * 1000.0, delta=1.0, msg=blk)
                self.assertAlmostEqual(blk["center_mm"][k] + blk["half_mm"][k],
                                       (hi[k] + off) * 1000.0, delta=1.0, msg=blk)
        # Every contact column has a block top within the support tolerance under the hut.
        boxes = [placed_untilted(b) for b in ledge["blocks"]]
        for (ix, iy), (bottom, _iz) in contacts.items():
            top = ta_rocks.column_top(boxes, ix + 0.5, iy + 0.5)
            with self.subTest(ix=ix, iy=iy):
                self.assertIsNotNone(top)
                self.assertGreaterEqual(top, bottom + Z_OFF_M - ta_rocks.SUPPORT_TOLERANCE_M)

    def test_rock_a_hole_opens_into_is_a_feature_not_a_structure(self):
        self.assertFalse(self.boxes_at(ROCK_HOLE_XY, 5.0))
        found = self.features_at(ROCK_HOLE_XY, 5.0)
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0]["look"], "rock")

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

    def test_rock_under_a_rock_carrying_a_building_is_a_feature_not_a_structure(self):
        self.assertFalse(self.boxes_at(ROCK_UNDER_HUT_XY, 1.5))
        self.assertEqual(len(self.features_at(ROCK_UNDER_HUT_XY, 1.5)), 1)

    def test_rock_rising_three_metres_is_one_rock_feature_and_no_structure(self):
        self.assertFalse(self.boxes_at(ROCK_BESIDE_XY, 1.5))
        found = self.features_at(ROCK_BESIDE_XY, 1.5)
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0]["look"], "rock")
        self.assertGreaterEqual(len(found[0]["blocks"]), 1)

    def test_every_feature_block_is_a_ground_fixed_box(self):
        for f in self.features():
            self.assertTrue(f["blocks"], f)
            for b in f["blocks"]:
                self.assertEqual(b["kind"], "box")
                self.assertIs(b["ground_relative"], False)

    def test_terrain_floored_flag_stands_on_one_pad(self):
        x, y, z = self.flags()[2]
        pads = [b for b in self.boxes() if block_contains(b, x, y, z - 1.0)
                and abs(b["center_mm"][2] + b["half_mm"][2] - z) <= 1.0]
        self.assertEqual(len(pads), 1, pads)
        pad = pads[0]
        r = cp.FLAG_STAND_RADIUS_MM
        self.assertEqual(pad["center_mm"][:2], [x, y])
        self.assertEqual(pad["half_mm"][:2], [r, r])
        for key in ("yaw_deg", "pitch_deg", "roll_deg"):
            self.assertNotIn(key, pad)
        terrain_mm = Z_OFF_M * 1000.0   # the flat terrain at the flag, within a height unit
        self.assertGreaterEqual(z, terrain_mm + cp.FLAG_PAD_RISE_MM - 1.0)
        self.assertLessEqual(pad["center_mm"][2] - pad["half_mm"][2],
                             terrain_mm - cp.FLAG_PAD_SEAT_MM + 1.0)
        self.assert_headroom_clear(x, y, z)

    def assert_headroom_clear(self, x, y, floor_mm):
        for s in self.boxes() + [b for f in self.features() for b in f["blocks"]]:
            if not block_contains(s, x, y, s["center_mm"][2]):
                continue
            bottom = s["center_mm"][2] - s["half_mm"][2]
            top = s["center_mm"][2] + s["half_mm"][2]
            self.assertFalse(top > floor_mm + 1.0 and bottom < floor_mm + cp.FLAG_HEADROOM_MM - 1.0,
                             s)

    def test_flag_on_a_building_floor_gets_no_pad(self):
        x, y, z = self.flags()[1]
        self.assertAlmostEqual(z, (12.0 + Z_OFF_M) * 1000.0, delta=1.0)   # the bunker roof
        r = cp.FLAG_STAND_RADIUS_MM
        self.assertFalse([b for b in self.boxes() if b["half_mm"][:2] == [r, r]
                          and b["center_mm"][:2] == [x, y]])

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

    def test_flag_with_no_floor_in_its_window(self):
        b = bundle()
        b["entities"][0]["y"] = TEAM1_FLAG_Y + 8.0   # far over the roof, high over the terrain
        code, _, err = self.run_main(b)
        self.assertEqual(code, 2)
        self.assertIn("ta_to_source: ", err)
        self.assertIn("floor", err)

    def test_flag_a_metre_under_the_terrain(self):
        b = bundle()
        b["entities"][1]["y"] = -1.0
        self.assert_error(b)


class SplitRangesTest(unittest.TestCase):

    def ranges(self, lo, hi, splits):
        return [tuple(r) for r in m._split_ranges(lo, hi, splits)]

    def test_no_splits_give_the_whole_range(self):
        self.assertEqual(self.ranges(0.0, 100.0, []), [(0.0, 100.0)])

    def test_splits_cut_into_consecutive_ranges(self):
        self.assertEqual(self.ranges(0.0, 100.0, [20.0, 60.0]),
                         [(0.0, 20.0), (20.0, 60.0), (60.0, 100.0)])

    def test_split_within_contact_of_the_low_edge_is_not_used(self):
        self.assertEqual(self.ranges(0.0, 100.0, [m.CONTACT_MM / 2, 50.0]),
                         [(0.0, 50.0), (50.0, 100.0)])

    def test_split_within_contact_of_the_high_edge_is_not_used(self):
        self.assertEqual(self.ranges(0.0, 100.0, [50.0, 100.0 - m.CONTACT_MM / 2]),
                         [(0.0, 50.0), (50.0, 100.0)])

    def test_split_within_contact_of_another_split_is_not_used(self):
        got = self.ranges(0.0, 100.0, [50.0, 50.0 + m.CONTACT_MM / 2])
        self.assertEqual(len(got), 2)
        self.assertEqual(got[0][0], 0.0)
        self.assertEqual(got[-1][1], 100.0)
        for a, b in got:
            self.assertGreaterEqual(b - a, m.CONTACT_MM)

    def test_split_at_contact_from_the_edge_is_used(self):
        self.assertEqual(self.ranges(0.0, 100.0, [m.CONTACT_MM]),
                         [(0.0, m.CONTACT_MM), (m.CONTACT_MM, 100.0)])

    def test_splits_outside_the_range_are_not_used(self):
        self.assertEqual(self.ranges(0.0, 100.0, [-50.0, 150.0]), [(0.0, 100.0)])

    def test_range_thinner_than_contact_stays_whole(self):
        self.assertEqual(self.ranges(0.0, m.CONTACT_MM / 2, [m.CONTACT_MM / 4]),
                         [(0.0, m.CONTACT_MM / 2)])


# A level bend: centre (0, 0), axis 20 m up, bend radius 20, quarter from yaw 0 (+x) to +y, chord
# 20 (w = 10). Its trough spans ride floor 9 m to rim about 15.42 m.
BEND_FIT = {"center": (0.0, 0.0, 20.0), "bend_radius": 20.0, "yaw_deg": 0.0, "chord": 20.0}
NO_FRAME = (0.0, 0.0, 0.0)
INSIDE_TROUGH_Z_M = 12.0


def mbox_range(x0, x1, y0, y1, z0, z1):
    return {"kind": "box", "center_mm": [(x0 + x1) * 500.0, (y0 + y1) * 500.0, (z0 + z1) * 500.0],
            "half_mm": [(x1 - x0) * 500.0, (y1 - y0) * 500.0, (z1 - z0) * 500.0],
            "ground_relative": False}


def any_contains(boxes, x_m, y_m, z_m):
    p = (x_m * 1000.0, y_m * 1000.0, z_m * 1000.0)
    return any(all(abs(p[i] - b["center_mm"][i]) < b["half_mm"][i] for i in range(3))
               for b in boxes)


class BendBandTest(unittest.TestCase):

    def test_box_across_the_trough_loses_its_open_space_only(self):
        box = mbox_range(-1.0, 14.0, 12.0, 16.0, 0.0, 30.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertFalse(any_contains(out, 10.0, 14.0, INSIDE_TROUGH_Z_M))
        self.assertTrue(any_contains(out, 10.0, 14.0, 2.0))
        self.assertTrue(any_contains(out, 10.0, 14.0, 25.0))

    def test_box_outside_the_quadrant_square_is_the_same_object(self):
        box = mbox_range(-5.0, -2.0, 15.0, 25.0, 0.0, 30.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertEqual(len(out), 1)
        self.assertIs(out[0], box)

    def test_box_wholly_under_the_ride_floor_is_the_same_object(self):
        box = mbox_range(5.0, 15.0, 5.0, 15.0, 0.0, 5.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertEqual(len(out), 1)
        self.assertIs(out[0], box)

    def test_square_reaches_the_carve_grow_behind_the_end_planes(self):
        g = m.TROUGH_CARVE_GROW_M
        # just behind the phi = 90 end plane (x = 0) at the bend radius: inside the square
        box = mbox_range(-0.8 * g, -0.2 * g, 16.0, 24.0, 0.0, 30.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertFalse(any_contains(out, -0.5 * g, 20.0, INSIDE_TROUGH_Z_M))
        self.assertTrue(any_contains(out, -0.5 * g, 20.0, 2.0))
        # farther behind: outside the square, untouched
        far = mbox_range(-3.0 * g, -1.5 * g, 16.0, 24.0, 0.0, 30.0)
        self.assertIs(m.bend_band([far], BEND_FIT, NO_FRAME)[0], far)

    def test_frame_shifts_the_cut(self):
        frame = (100.0, -50.0, 7.0)
        box = mbox_range(-1.0 - 100.0, 14.0 - 100.0, 12.0 + 50.0, 16.0 + 50.0, 7.0, 37.0)
        out = m.bend_band([box], BEND_FIT, frame)
        self.assertFalse(any_contains(out, 10.0 - 100.0, 14.0 + 50.0, INSIDE_TROUGH_Z_M + 7.0))
        self.assertTrue(any_contains(out, 10.0 - 100.0, 14.0 + 50.0, 2.0 + 7.0))

    def test_yaw_within_align_eps_of_a_right_angle_cuts_as_the_right_angle(self):
        box = mbox_range(-14.0, 1.0, 12.0, 16.0, 0.0, 30.0)
        exact = dict(BEND_FIT, yaw_deg=90.0)
        near = dict(BEND_FIT, yaw_deg=90.0 + math.degrees(m.ALIGN_EPS) / 2)
        self.assertEqual(m.bend_band([box], near, NO_FRAME), m.bend_band([box], exact, NO_FRAME))
        self.assertFalse(any_contains(m.bend_band([box], near, NO_FRAME), -10.0, 14.0,
                                      INSIDE_TROUGH_Z_M))

    def test_yaw_off_a_right_angle_raises(self):
        box = mbox_range(-14.0, 1.0, 12.0, 16.0, 0.0, 30.0)
        with self.assertRaises(ValueError):
            m.bend_band([box], dict(BEND_FIT, yaw_deg=90.0 + 4 * math.degrees(m.ALIGN_EPS)),
                        NO_FRAME)

    def test_no_piece_is_thinner_than_contact(self):
        box = mbox_range(-1.0, 30.0, 0.0004, 30.0, 0.0, 30.0)
        for b in m.bend_band([box], BEND_FIT, NO_FRAME):
            for h in b["half_mm"]:
                self.assertGreaterEqual(2 * h, m.CONTACT_MM - 1e-9)

    def test_box_edge_under_contact_outside_the_square_still_counts_inside(self):
        g = m.TROUGH_CARVE_GROW_M
        slack_m = m.CONTACT_MM / 2 / 1000.0
        box = mbox_range(-g - slack_m, -0.2 * g, 16.0, 24.0, 0.0, 30.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertFalse(any_contains(out, -0.5 * g, 20.0, INSIDE_TROUGH_Z_M))
        self.assertFalse(any_contains(out, -g - slack_m / 2, 20.0, INSIDE_TROUGH_Z_M))
        self.assertTrue(any_contains(out, -0.5 * g, 20.0, 2.0))

    def test_box_edge_beyond_contact_outside_the_square_keeps_its_outer_piece(self):
        g = m.TROUGH_CARVE_GROW_M
        slack_m = 3 * m.CONTACT_MM / 1000.0
        box = mbox_range(-g - slack_m, -0.2 * g, 16.0, 24.0, 0.0, 30.0)
        out = m.bend_band([box], BEND_FIT, NO_FRAME)
        self.assertFalse(any_contains(out, -0.5 * g, 20.0, INSIDE_TROUGH_Z_M))
        self.assertTrue(any_contains(out, -g - slack_m / 2, 20.0, INSIDE_TROUGH_Z_M))


class NetworkThicknessTest(unittest.TestCase):

    def test_network_without_arcs_has_the_minimum_thickness(self):
        net = ta_ride.ride_network([], [])
        self.assertEqual(m.network_thickness(net, [], set()), m.TROUGH_THICKNESS_M)

    def test_arcs_with_nothing_under_them_have_the_minimum_thickness(self):
        net = ta_ride.RideNetwork(arcs=[ta_ride.RideArc((0.0, 0.0, 10.0), (40.0, 0.0, 10.0))],
                                  bends=[], delta=11.0, chord=20.0, lines=[], cut_z=None)
        fits = [ta_ride.arc_fit(a, net.delta, net.chord) for a in net.arcs]
        self.assertEqual(m.network_thickness(net, fits, set()), m.TROUGH_THICKNESS_M)

    def deep_network(self, bends):
        net = ta_ride.RideNetwork(arcs=[ta_ride.RideArc((0.0, 0.0, 10.0), (40.0, 0.0, 10.0))],
                                  bends=bends, delta=11.0, chord=20.0, lines=[], cut_z=None)
        fits = [ta_ride.arc_fit(a, net.delta, net.chord) for a in net.arcs]
        # a deck about 6 m under the ride floor (10 m) along the whole arc
        cells = {(ix, iy, 3) for ix in range(-3, 44) for iy in range(-3, 4)}
        return net, fits, cells

    def bend(self, radius):
        return ta_ride.RideBend(centre=(100.0, 100.0), bend_radius=radius, yaw_deg=0.0,
                                floor=10.0)

    def test_deck_under_the_arcs_thickens_the_shell(self):
        net, fits, cells = self.deep_network([])
        self.assertGreater(m.network_thickness(net, fits, cells), m.TROUGH_THICKNESS_M)

    def test_tight_bend_clamps_the_thickness_to_keep_radius_plus_thickness(self):
        net, fits, cells = self.deep_network([])
        free = m.network_thickness(net, fits, cells)
        radius = m.TROUGH_RADIUS_M + m.TROUGH_THICKNESS_M + m.BEND_THICKNESS_GAP_M \
            + (free - m.TROUGH_THICKNESS_M) / 2
        net, fits, cells = self.deep_network([self.bend(radius), self.bend(radius + 5.0)])
        got = m.network_thickness(net, fits, cells)
        self.assertLess(got, free)
        self.assertAlmostEqual(got, radius - m.TROUGH_RADIUS_M - m.BEND_THICKNESS_GAP_M,
                               delta=1e-9)

    def test_wide_bend_leaves_the_thickness_unclamped(self):
        net, fits, cells = self.deep_network([])
        free = m.network_thickness(net, fits, cells)
        net, fits, cells = self.deep_network([self.bend(m.TROUGH_RADIUS_M + free + 5.0)])
        self.assertEqual(m.network_thickness(net, fits, cells), free)

    def test_bend_at_the_least_radius_takes_the_minimum_thickness(self):
        net, fits, cells = self.deep_network(
            [self.bend(m.TROUGH_RADIUS_M + m.TROUGH_THICKNESS_M + m.BEND_THICKNESS_GAP_M)])
        self.assertAlmostEqual(m.network_thickness(net, fits, cells), m.TROUGH_THICKNESS_M,
                               delta=1e-9)

    def test_bend_tighter_than_the_least_radius_raises(self):
        net, fits, cells = self.deep_network(
            [self.bend(m.TROUGH_RADIUS_M + m.TROUGH_THICKNESS_M + m.BEND_THICKNESS_GAP_M - 0.1)])
        with self.assertRaises(ValueError):
            m.network_thickness(net, fits, cells)


# --- the ride bundle: the synthetic bundle plus waterway pieces --------------------------------
# A line of mirrored half section pairs along our +y at x = -10 meets the half pipe (axis y = 30,
# x up to -30) at a 20 m corner; one unpaired section, a water plane and a ramp stand apart.

SECTION_X = -10.0
SECTION_Y = (50.0, 110.0)
LONE_SECTION_XY = (-40.0, -100.0)
WATER_XY = (-80.0, -120.0)
RAMP_XY = (60.0, -100.0)


def trough_ring_mesh(name, xs, phis, axis, slope=0.0):
    """Rings of the 11 m ride circle at local x in xs over the angles phis (0 straight down,
    positive towards local +z), local y up; the axis at height axis + slope * x."""
    positions, indices = [], []
    for x in xs:
        for phi in phis:
            positions += [x, axis + slope * x - TROUGH_RADIUS * math.cos(phi),
                          TROUGH_RADIUS * math.sin(phi)]
    n = len(phis)
    for r in range(len(xs) - 1):
        for k in range(n - 1):
            a, b = r * n + k, (r + 1) * n + k
            indices += [a, a + 1, b + 1, a, b + 1, b]
    return {"name": name, "hidden": False, "force_field": False, "positions": positions,
            "indices": indices}


def half_section_mesh(name):
    """Local x 0..10 along the axis: the z >= 0 half of half_pipe_mesh's trough profile."""
    theta = math.asin(TROUGH_CHORD / (2 * TROUGH_RADIUS))
    axis = 20.0 + math.sqrt(TROUGH_RADIUS ** 2 - (TROUGH_CHORD / 2) ** 2)
    return trough_ring_mesh(name, [0.0, 5.0, 10.0], [theta * k / 8 for k in range(9)], axis)


def ramp_mesh(name, chord=12.0):
    """A 16 m trough of chord 12 along local x rising 0.1, its rim at 8 m mid-length."""
    theta = math.asin(chord / (2 * TROUGH_RADIUS))
    axis = 8.0 + math.sqrt(TROUGH_RADIUS ** 2 - (chord / 2) ** 2)
    return trough_ring_mesh(name, [-8.0, 0.0, 8.0],
                            [-theta + 2 * theta * k / 12 for k in range(13)], axis, slope=0.1)


def along_plus_y(xy, mirrored):
    """Instance matrix: local x along our +y (importer -z), local z along our +x, or -x when
    mirrored (determinant < 0)."""
    s = -1 if mirrored else 1
    return [0, 0, s, xy[0], 0, 1, 0, 0.0, -1, 0, 0, -xy[1]]


def ride_bundle():
    b = bundle()
    meshes = b["meshes"]
    sec = len(meshes)
    meshes.append(half_section_mesh("SM_ArxNovena_WW_Straight_01"))
    water = len(meshes)
    meshes.append(box_mesh("SM_Lake_Water_01", (-5.0, 0.0, -5.0), (5.0, 5.0, 5.0)))
    ramp = len(meshes)
    meshes.append(ramp_mesh("SM_ArxNovena_WW_Ramp"))
    y = SECTION_Y[0]
    while y < SECTION_Y[1] - 1e-9:
        for mirrored in (False, True):
            b["instances"].append({"mesh": sec, "m": along_plus_y((SECTION_X, y), mirrored)})
        y += 10.0
    b["instances"].append({"mesh": sec, "m": along_plus_y(LONE_SECTION_XY, False)})
    b["instances"].append({"mesh": water, "m": translate(WATER_XY[0], 0.0, -WATER_XY[1])})
    b["instances"].append({"mesh": ramp, "m": translate(RAMP_XY[0], 0.0, -RAMP_XY[1])})
    return b


def unit_deg(deg):
    return (math.cos(math.radians(deg)), math.sin(math.radians(deg)))


def clearance_around(axis, across):
    """Points 10 m from an axis point (mm) at 0 and +-45 degrees from straight down."""
    out = []
    for ang in (-45.0, 0.0, 45.0):
        s, c = math.sin(math.radians(ang)), math.cos(math.radians(ang))
        out.append((axis[0] + 10000.0 * s * across[0], axis[1] + 10000.0 * s * across[1],
                    axis[2] - 10000.0 * c))
    return out


class TaToSourceRideTest(unittest.TestCase):
    """One conversion of the ride bundle, shared by the checks."""

    @classmethod
    def setUpClass(cls):
        cls.tmp_cls = tempfile.TemporaryDirectory()
        root = Path(cls.tmp_cls.name)
        data = root / "data"
        data.mkdir()
        (data / "TrCTF-Test.ta.json").write_text(json.dumps(ride_bundle()))
        h = heights()
        (data / "TrCTF-Test.heights.f32").write_bytes(struct.pack(f"<{len(h)}f", *h))
        out = root / "ta_test_source"
        stdout, stderr = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(stdout), contextlib.redirect_stderr(stderr):
            cls.code = m.main(["--ta-data", str(data), "--level", "TrCTF-Test", "--name", "ta_test",
                               "--out", str(out), "--skybox", "skybox/ta_test_sky.png"])
        cls.stdout, cls.stderr = stdout.getvalue(), stderr.getvalue()
        path = out / "ta_test.json"
        cls.manifest = json.loads(path.read_text()) if path.exists() else None

    @classmethod
    def tearDownClass(cls):
        cls.tmp_cls.cleanup()

    def setUp(self):
        self.assertEqual(self.code, 0, self.stderr)
        self.assertIsNotNone(self.manifest)

    def kind(self, k):
        return [s for s in self.manifest["structures"] if s["kind"] == k]

    def network_arcs(self):
        sweep = self.kind("bend")[0]["sweep_deg"]
        return [a for a in self.kind("arc") if a["concave"] and a["sweep_deg"] == sweep]

    def test_summary_counts_the_troughs_and_one_bend(self):
        line = self.stdout.strip().splitlines()[0]
        self.assertIn(", bends 1, ", line)
        troughs = int(line.split("troughs ")[1].split(",")[0])
        self.assertEqual(troughs, len([a for a in self.kind("arc") if a["concave"]]))

    def test_corner_gives_one_concave_quarter_bend(self):
        bends = self.kind("bend")
        self.assertEqual(len(bends), 1)
        self.assertEqual(bends[0]["bend_deg"], 90.0)
        self.assertIs(bends[0]["concave"], True)

    def test_ride_gives_two_network_arcs_and_the_ramp_its_own(self):
        net = self.network_arcs()
        self.assertEqual(len(net), 2)
        ramps = [a for a in self.kind("arc") if a["concave"] and a not in net]
        self.assertEqual(len(ramps), 1)
        self.assertAlmostEqual(abs(ramps[0]["slope"]), 0.1, places=3)
        self.assertIs(ramps[0]["concave"], True)
        self.assertEqual(ramps[0]["radius_mm"], 11000.0)

    def test_bend_meets_both_network_arcs(self):
        bend = self.kind("bend")[0]
        c, rb = bend["center_mm"], bend["bend_radius_mm"]
        bend_ends = [(c[0] + rb * unit_deg(bend["yaw_deg"] + d)[0],
                      c[1] + rb * unit_deg(bend["yaw_deg"] + d)[1], c[2]) for d in (0.0, 90.0)]
        arc_ends = []
        for a in self.network_arcs():
            u, half = unit_deg(a["yaw_deg"] + 90.0), a["length_mm"] / 2
            ac = a["center_mm"]
            arc_ends += [(ac[0] + k * half * u[0], ac[1] + k * half * u[1],
                          ac[2] + k * a["slope"] * half) for k in (-1.0, 1.0)]
        for e in bend_ends:
            self.assertEqual(len([p for p in arc_ends if math.dist(p, e) <= 1.0]), 1, e)

    def clearance_points(self):
        pts = []
        for a in self.network_arcs():
            u = unit_deg(a["yaw_deg"] + 90.0)
            across, c = (-u[1], u[0]), a["center_mm"]
            n = int(a["length_mm"] // 2000.0)
            for k in range(n + 1):
                t = -a["length_mm"] / 2 + k * 2000.0
                pts += clearance_around((c[0] + t * u[0], c[1] + t * u[1], c[2] + a["slope"] * t),
                                        across)
        for b in self.kind("bend"):
            c, rb = b["center_mm"], b["bend_radius_mm"]
            n = int((math.pi / 2 * rb) // 2000.0)
            for k in range(n + 1):
                radial = unit_deg(b["yaw_deg"] + 90.0 * k / n)
                pts += clearance_around((c[0] + rb * radial[0], c[1] + rb * radial[1], c[2]),
                                        radial)
        return pts

    def test_no_box_inside_the_trough_clearance(self):
        boxes = self.kind("box")
        hits = [p for p in self.clearance_points()
                if any(all(abs(p[i] - b["center_mm"][i]) < b["half_mm"][i] for i in range(3))
                       for b in boxes)]
        self.assertEqual(hits, [])

    def boxes_over(self, xy_m):
        """Boxes whose footprint covers the our-frame point xy_m, placed through the bend
        centre, whose our-frame position is the synthetic corner's."""
        bend = self.kind("bend")[0]
        corner = (SECTION_X - 20.0, TROUGH_XY[1] + 20.0)
        px = bend["center_mm"][0] + (xy_m[0] - corner[0]) * 1000.0
        py = bend["center_mm"][1] + (xy_m[1] - corner[1]) * 1000.0
        return [b for b in self.kind("box")
                if abs(px - b["center_mm"][0]) < b["half_mm"][0]
                and abs(py - b["center_mm"][1]) < b["half_mm"][1]]

    def test_frame_reference_finds_the_building(self):
        self.assertTrue(self.boxes_over(BUILDING_XY))

    def test_water_plane_gives_no_structure(self):
        self.assertEqual(self.boxes_over(WATER_XY), [])

    def test_unpaired_section_is_dropped(self):
        self.assertEqual(self.boxes_over((LONE_SECTION_XY[0] + 5.0, LONE_SECTION_XY[1] + 5.0)),
                         [])

    def test_ramp_is_not_voxelized(self):
        self.assertEqual(self.boxes_over(RAMP_XY), [])


# --- open shell near the flags and twin bases ---


class NearFlagTest(unittest.TestCase):

    CELL = (0, 0, 0)   # centre (0.5, 0.5, 0.5)

    def test_horizontal_radius_is_inclusive_from_inside(self):
        r = m.NEAR_FLAG_R_M
        self.assertTrue(m.near_flag(self.CELL, [(0.5, 0.5 + r - 0.01, 0.5)]))
        self.assertFalse(m.near_flag(self.CELL, [(0.5, 0.5 + r + 0.01, 0.5)]))

    def test_lower_z_bound_is_inclusive(self):
        # The centre at stand z - NEAR_FLAG_BELOW_M is inside, 0.01 m lower is out.
        self.assertTrue(m.near_flag(self.CELL, [(0.5, 0.5, 0.5 + m.NEAR_FLAG_BELOW_M)]))
        self.assertFalse(m.near_flag(self.CELL, [(0.5, 0.5, 0.5 + m.NEAR_FLAG_BELOW_M + 0.01)]))

    def test_upper_z_bound_is_inclusive(self):
        self.assertTrue(m.near_flag(self.CELL, [(0.5, 0.5, 0.5 - m.NEAR_FLAG_ABOVE_M)]))
        self.assertFalse(m.near_flag(self.CELL, [(0.5, 0.5, 0.5 - m.NEAR_FLAG_ABOVE_M - 0.01)]))

    def test_any_stand_counts(self):
        far = (500.0, 500.0, 0.5)
        self.assertTrue(m.near_flag(self.CELL, [far, (0.5, 0.5, 0.5)]))

    def test_no_stands_give_false(self):
        self.assertFalse(m.near_flag(self.CELL, []))


def room_cells(doorway):
    """A room with 1 m walls, 4 x 4 x 3 m inside (cells 1..4 x 1..4 x 1..3), floor and roof
    included; with doorway, a 2 m wide, 2 m high opening in the x = 0 wall."""
    cells = set()
    for ix in range(6):
        for iy in range(6):
            for iz in range(5):
                if 1 <= ix <= 4 and 1 <= iy <= 4 and 1 <= iz <= 3:
                    continue
                if doorway and ix == 0 and iy in (2, 3) and iz in (1, 2):
                    continue
                cells.add((ix, iy, iz))
    return cells


ROOM_BOUNDS = (-20, 26, -20, 26)
ROOM_MIDDLE = (3.0, 3.0, 2.5)
STAND_IN_ROOM = [(3.0, 3.0, 1.0)]
STAND_FAR = [(3.0, 3.0 + 5.0 * m.NEAR_FLAG_R_M, 1.0)]


def in_some_box(boxes, p):
    return any(all(lo[k] <= p[k] <= hi[k] for k in range(3)) for lo, hi in boxes)


class BuildingBoxesTest(unittest.TestCase):

    def test_no_near_cell_equals_the_plain_shell(self):
        cells = room_cells(doorway=True)
        self.assertEqual(m.building_boxes(cells, ROOM_BOUNDS, STAND_FAR),
                         list(mesh_solid.tiled_shell_boxes(cells, ROOM_BOUNDS)))

    def test_room_with_a_doorway_near_a_flag_stays_open(self):
        boxes = m.building_boxes(room_cells(doorway=True), ROOM_BOUNDS, STAND_IN_ROOM)
        self.assertFalse(in_some_box(boxes, ROOM_MIDDLE))

    def test_room_with_a_small_doorway_away_from_the_flags_is_filled(self):
        boxes = m.building_boxes(room_cells(doorway=True), ROOM_BOUNDS, STAND_FAR)
        self.assertTrue(in_some_box(boxes, ROOM_MIDDLE))

    def test_closed_room_near_a_flag_is_filled(self):
        boxes = m.building_boxes(room_cells(doorway=False), ROOM_BOUNDS, STAND_IN_ROOM)
        self.assertTrue(in_some_box(boxes, ROOM_MIDDLE))

    def test_every_cell_lies_in_some_box(self):
        for doorway in (True, False):
            for stands in (STAND_IN_ROOM, STAND_FAR):
                cells = room_cells(doorway)
                boxes = m.building_boxes(cells, ROOM_BOUNDS, stands)
                for c in cells:
                    with self.subTest(doorway=doorway, near=stands is STAND_IN_ROOM, cell=c):
                        self.assertTrue(in_some_box(boxes, (c[0] + 0.5, c[1] + 0.5, c[2] + 0.5)))


def inst(index, centre, name="SM_Base_Block", half=(2.0, 2.0, 2.0)):
    lo = tuple(centre[k] - half[k] for k in range(3))
    hi = tuple(centre[k] + half[k] for k in range(3))
    return (index, name, lo, hi)


STANDS_Y = [(0.0, -200.0, 0.0), (0.0, 200.0, 0.0)]


class SymmetryModeTest(unittest.TestCase):

    def test_point_symmetric_instances_give_point(self):
        instances = [inst(0, (10.0, -190.0, 5.0)), inst(0, (-10.0, 190.0, 5.0)),
                     inst(1, (-20.0, -170.0, 3.0)), inst(1, (20.0, 170.0, 3.0))]
        mode, fractions = m.symmetry_mode(instances, STANDS_Y)
        self.assertEqual(mode, "point")
        self.assertEqual(fractions["point"], 1.0)

    def test_candidates_follow_the_flag_axis(self):
        _mode, fractions = m.symmetry_mode([inst(0, (10.0, -190.0, 5.0))], STANDS_Y)
        self.assertEqual(set(fractions), {"point", "mirror_y"})

    def test_x_mirrored_instances_give_mirror_x(self):
        stands = [(-300.0, 0.0, 0.0), (300.0, 0.0, 0.0)]
        instances = [inst(0, (-290.0, 10.0, 5.0)), inst(0, (290.0, 10.0, 5.0)),
                     inst(1, (-280.0, -20.0, 3.0)), inst(1, (280.0, -20.0, 3.0))]
        mode, fractions = m.symmetry_mode(instances, stands)
        self.assertEqual(mode, "mirror_x")
        self.assertLess(fractions["point"], m.SYMMETRY_MIN_FRACTION)

    def test_fraction_under_the_minimum_gives_none_with_fractions(self):
        # Three point pairs and two loners: 6 of 8 paired.
        instances = [inst(0, (10.0, -190.0, 5.0)), inst(0, (-10.0, 190.0, 5.0)),
                     inst(0, (20.0, -180.0, 5.0)), inst(0, (-20.0, 180.0, 5.0)),
                     inst(0, (-15.0, -185.0, 5.0)), inst(0, (15.0, 185.0, 5.0)),
                     inst(1, (5.0, -165.0, 5.0)), inst(2, (-25.0, 165.0, 5.0))]
        mode, fractions = m.symmetry_mode(instances, STANDS_Y)
        self.assertLess(0.75, m.SYMMETRY_MIN_FRACTION)
        self.assertIsNone(mode)
        self.assertEqual(fractions["point"], 0.75)

    def test_other_mesh_at_the_image_does_not_pair(self):
        instances = [inst(0, (10.0, -190.0, 5.0)), inst(1, (-10.0, 190.0, 5.0))]
        mode, fractions = m.symmetry_mode(instances, STANDS_Y)
        self.assertIsNone(mode)
        self.assertEqual(fractions["point"], 0.0)

    def test_bsp_instances_are_ignored(self):
        instances = [inst(0, (10.0, -190.0, 5.0)), inst(0, (-10.0, 190.0, 5.0)),
                     inst(3, (30.0, -170.0, 5.0), name="SM_Base_BSP"),
                     inst(4, (-35.0, 175.0, 5.0), name="sm_base_bsp")]
        mode, fractions = m.symmetry_mode(instances, STANDS_Y)
        self.assertEqual(mode, "point")
        self.assertEqual(fractions["point"], 1.0)

    def test_nothing_near_either_stand_gives_none_and_zero_fractions(self):
        instances = [inst(0, (150.0, 0.0, 5.0)), inst(0, (-150.0, 0.0, 5.0))]
        mode, fractions = m.symmetry_mode(instances, STANDS_Y)
        self.assertIsNone(mode)
        self.assertTrue(fractions)
        self.assertEqual(set(fractions.values()), {0.0})

    def test_tolerance_boundary(self):
        def fraction(offset):
            instances = [inst(0, (10.0, -190.0, 5.0)), inst(0, (-10.0 + offset, 190.0, 5.0))]
            return m.symmetry_mode(instances, STANDS_Y)[1]["point"]
        self.assertEqual(fraction(0.49), 1.0)
        self.assertEqual(fraction(0.51), 0.0)


class ImageBoxTest(unittest.TestCase):

    LO, HI = (1.0, 2.0, 3.0), (4.0, 6.0, 9.0)
    CENTRE = (10.0, 20.0)

    def test_each_mode(self):
        want = {"point": ((16.0, 34.0, 3.0), (19.0, 38.0, 9.0)),
                "mirror_x": ((16.0, 2.0, 3.0), (19.0, 6.0, 9.0)),
                "mirror_y": ((1.0, 34.0, 3.0), (4.0, 38.0, 9.0))}
        for mode, (lo, hi) in want.items():
            with self.subTest(mode=mode):
                got_lo, got_hi = m.image_box(self.LO, self.HI, mode, self.CENTRE)
                for k in range(3):
                    self.assertAlmostEqual(got_lo[k], lo[k])
                    self.assertAlmostEqual(got_hi[k], hi[k])
                    self.assertLess(got_lo[k], got_hi[k])

    def test_twice_is_the_identity(self):
        for mode in ("point", "mirror_x", "mirror_y"):
            with self.subTest(mode=mode):
                lo, hi = m.image_box(*m.image_box(self.LO, self.HI, mode, self.CENTRE), mode,
                                     self.CENTRE)
                for k in range(3):
                    self.assertAlmostEqual(lo[k], self.LO[k])
                    self.assertAlmostEqual(hi[k], self.HI[k])


def meets(box, square):
    (lo, hi), (slo, shi) = box, square
    return lo[0] < shi[0] and hi[0] > slo[0] and lo[1] < shi[1] and hi[1] > slo[1]


class CopyBaseTest(unittest.TestCase):

    # Stands at (0, -200) and (0, 200): S1 = x [-H, H], y [-200 - H, -200 + H]; S2 its point image.
    H = m.BASE_SQUARE_HALF_M
    S2 = ((-H, 200.0 - H), (H, 200.0 + H))

    def copy(self, boxes):
        return m.copy_base(boxes, STANDS_Y, "point")

    def test_box_inside_team_twos_square_disappears(self):
        box = ((-1.0, 200.0, 0.0), (1.0, 202.0, 5.0))
        self.assertEqual(self.copy([box]), [])

    def test_box_inside_team_ones_square_stays_and_gains_its_image(self):
        box = ((1.0, -205.0, 0.0), (3.0, -201.0, 5.0))
        out = self.copy([box])
        self.assertEqual(len(out), 2)
        self.assertEqual(out[0], box)
        want = m.image_box(box[0], box[1], "point", (0.0, 0.0))
        for k in range(3):
            self.assertAlmostEqual(out[1][0][k], want[0][k])
            self.assertAlmostEqual(out[1][1][k], want[1][k])

    def test_box_straddling_an_edge_is_cut_at_it(self):
        edge = self.S2[1][0]
        box = ((edge - 5.0, 200.0, 1.0), (edge + 5.0, 204.0, 7.0))
        out = self.copy([box])
        self.assertEqual(len(out), 1)
        (lo, hi), = out
        self.assertAlmostEqual(lo[0], edge)
        self.assertEqual((lo[1], lo[2], hi[0], hi[1], hi[2]),
                         (box[0][1], box[0][2], box[1][0], box[1][1], box[1][2]))

    def test_box_covering_the_square_leaves_four_slabs(self):
        (sx0, sy0), (sx1, sy1) = self.S2
        box = ((sx0 - 10.0, sy0 - 10.0, 0.0), (sx1 + 10.0, sy1 + 10.0, 5.0))
        out = self.copy([box])
        self.assertEqual(len(out), 4)
        area = sum((hi[0] - lo[0]) * (hi[1] - lo[1]) for lo, hi in out)
        self.assertAlmostEqual(area, (sx1 - sx0 + 20.0) * (sy1 - sy0 + 20.0)
                               - (sx1 - sx0) * (sy1 - sy0))
        for lo, hi in out:
            self.assertFalse(meets((lo, hi), self.S2))
            self.assertEqual((lo[2], hi[2]), (0.0, 5.0))

    def test_boxes_away_from_both_squares_are_unchanged_and_in_order(self):
        a = ((300.0, 0.0, 0.0), (302.0, 2.0, 1.0))
        b = ((-300.0, 0.0, 0.0), (-298.0, 2.0, 1.0))
        inside_s2 = ((-1.0, 200.0, 0.0), (1.0, 202.0, 5.0))
        self.assertEqual(self.copy([a, inside_s2, b]), [a, b])

    def test_overlapping_squares_raise(self):
        with self.assertRaises(ValueError):
            m.copy_base([], [(0.0, -self.H / 2, 0.0), (0.0, self.H / 2, 0.0)], "point")


class BspReTest(unittest.TestCase):

    def test_matches_a_trailing_bsp_in_any_case(self):
        for name in ("SM_Arx_Ter_bsp", "x_BSP", "Ter_Bsp"):
            with self.subTest(name=name):
                self.assertTrue(m.BSP_RE.search(name))

    def test_bsp_elsewhere_in_the_name_does_not_match(self):
        for name in ("SM_bsp_Tower", "SM_Base_Bunker_01", "SM_Ter_bsp_01"):
            with self.subTest(name=name):
                self.assertFalse(m.BSP_RE.search(name))


CYLINDER = {"center": (0.0, 0.0, 20.0), "yaw_rad": 0.0, "length": 50.0, "radius": 5.0}


class MeetsBandTest(unittest.TestCase):
    """A cylinder fit (our frame, metres) of radius 5 m and length 50 m, axis along x at yaw 0,
    through (0, 0, 20)."""

    def meets(self, lo, hi, cylinders=(CYLINDER,)):
        return m.meets_band(lo, hi, NO_FRAME, list(cylinders), [], [], 0.0, TROUGH_CHORD)

    def beside(self, gap_m):
        y0 = CYLINDER["radius"] + gap_m
        return self.meets((-2.0, y0, 18.0), (2.0, y0 + 3.0, 22.0))

    def test_no_fits_and_no_bends_give_false(self):
        self.assertFalse(self.meets((-2.0, -2.0, 18.0), (2.0, 2.0, 22.0), ()))

    def test_box_through_the_axis_meets(self):
        self.assertTrue(self.meets((-2.0, -2.0, 18.0), (2.0, 2.0, 22.0)))

    def test_box_just_within_the_margin_beside_the_cylinder_meets(self):
        self.assertTrue(self.beside(m.GROUP_BAND_MARGIN_M - 0.1))

    def test_box_just_beyond_the_margin_beside_the_cylinder_does_not_meet(self):
        self.assertFalse(self.beside(m.GROUP_BAND_MARGIN_M + 0.1))

    def test_box_well_above_the_cylinder_does_not_meet(self):
        top = CYLINDER["center"][2] + CYLINDER["radius"]
        gap = m.GROUP_BAND_MARGIN_M + 1.0
        self.assertFalse(self.meets((-2.0, -2.0, top + gap), (2.0, 2.0, top + gap + 3.0)))

    def test_frame_does_not_change_the_answer(self):
        frame = (100.0, -50.0, 7.0)
        for gap, want in ((m.GROUP_BAND_MARGIN_M - 0.1, True), (m.GROUP_BAND_MARGIN_M + 0.1, False)):
            y0 = CYLINDER["radius"] + gap
            with self.subTest(gap=gap):
                self.assertEqual(m.meets_band((-2.0, y0, 18.0), (2.0, y0 + 3.0, 22.0), frame,
                                              [CYLINDER], [], [], 0.0, TROUGH_CHORD), want)

    def test_yaw_turns_the_axis(self):
        along_y = dict(CYLINDER, yaw_rad=math.pi / 2)
        y0 = CYLINDER["radius"] + m.GROUP_BAND_MARGIN_M + 0.1
        # Beside the x-axis cylinder in y: on the y-axis cylinder's axis instead.
        self.assertTrue(self.meets((-2.0, y0, 18.0), (2.0, y0 + 3.0, 22.0), (along_y,)))
        # Beside the y-axis cylinder in x.
        self.assertFalse(self.meets((y0, -2.0, 18.0), (y0 + 3.0, 2.0, 22.0), (along_y,)))


def fit_box(x, y, z=2.0):
    return interior_fit.FitPiece("box", (x, y, z), (1.0, 1.0, 1.0), 0.0)


class CopyBasePiecesTest(unittest.TestCase):
    """Stands on the x axis, H + 40 m either side of the origin: S1 holds x1 +- H."""

    H = m.BASE_SQUARE_HALF_M
    X1 = -(m.BASE_SQUARE_HALF_M + 40.0)
    STANDS = [(X1, 0.0, 0.0), (-X1, 0.0, 0.0)]

    def copy(self, pieces):
        return m.copy_base_pieces(pieces, self.STANDS, "point")

    def test_piece_in_team_ones_square_gains_its_image(self):
        a = fit_box(self.X1 + 10.0, 5.0)
        out, _twins = self.copy([a])
        self.assertEqual(len(out), 2)
        self.assertIs(out[0], a)
        self.assertAlmostEqual(out[1].centre[0], -self.X1 - 10.0)
        self.assertAlmostEqual(out[1].centre[1], -5.0)

    def test_piece_in_team_twos_square_is_dropped(self):
        out, twins = self.copy([fit_box(-self.X1 - 5.0, 0.0)])
        self.assertEqual(list(out), [])
        self.assertEqual(list(twins), [])

    def test_piece_between_the_squares_stays(self):
        c = fit_box(0.0, 0.0)
        out, twins = self.copy([c])
        self.assertEqual(len(out), 1)
        self.assertIs(out[0], c)
        self.assertEqual(list(twins), [])

    def test_twins_pair_each_original_with_its_image(self):
        a, b, c = fit_box(self.X1 + 10.0, 5.0), fit_box(-self.X1 - 5.0, 0.0), fit_box(0.0, 0.0)
        out, twins = self.copy([a, b, c])
        self.assertEqual([tuple(t) for t in twins], [(0, 2)])
        self.assertEqual(len(out), 3)
        self.assertIs(out[0], a)
        self.assertIs(out[1], c)
        want = mesh_fit.image_piece(a, "point", (0.0, 0.0))
        for k in range(3):
            self.assertAlmostEqual(out[2].centre[k], want.centre[k])
        self.assertAlmostEqual(out[2].yaw_deg, want.yaw_deg)

    def test_no_piece_in_team_ones_square_gives_no_twins(self):
        _out, twins = self.copy([fit_box(0.0, 0.0), fit_box(-self.X1 - 5.0, 0.0)])
        self.assertEqual(list(twins), [])

    def test_overlapping_squares_raise(self):
        with self.assertRaises(ValueError):
            m.copy_base_pieces([], [(-self.H / 2, 0.0, 0.0), (self.H / 2, 0.0, 0.0)], "point")


class DropBuriedTwinsTest(unittest.TestCase):
    """Flat terrain at 0."""

    def test_buried_twin_of_a_kept_structure_is_kept(self):
        buried, up = mbox(0.0, 0.0, -3.0, -1.0), mbox(20.0, 0.0, 0.0, 3.0)
        out = m.drop_buried_twins([buried, up], [(0, 1)], flat)
        self.assertEqual(len(out), 2)
        self.assertIs(out[0], buried)
        self.assertIs(out[1], up)

    def test_pair_of_buried_structures_is_dropped(self):
        a, b = mbox(0.0, 0.0, -3.0, -1.0), mbox(20.0, 0.0, -3.0, -1.0)
        self.assertEqual(list(m.drop_buried_twins([a, b], [(0, 1)], flat)), [])

    def test_structures_in_no_pair_follow_drop_buried(self):
        buried, up = mbox(0.0, 0.0, -3.0, -1.0), mbox(20.0, 0.0, 0.0, 3.0)
        lone_up = mbox(40.0, 0.0, 0.0, 3.0)
        out = m.drop_buried_twins([buried, up, lone_up], [(1, 2)], flat)
        self.assertEqual(len(out), 2)
        self.assertIs(out[0], up)
        self.assertIs(out[1], lone_up)

    def test_without_twins_equals_drop_buried(self):
        boxes = [mbox(0.0, 0.0, -3.0, -1.0), mbox(20.0, 0.0, 0.0, 3.0), mbox(40.0, 0.0, -1.0, 0.0)]
        out = m.drop_buried_twins(boxes, [], flat)
        want = cp.drop_buried(boxes, flat)
        self.assertEqual(len(out), len(want))
        for got, w in zip(out, want):
            self.assertIs(got, w)


GAP_MM = ta_rocks.ROCK_REST_GAP_M * 1000.0


def ubox(x, y, bottom, top, half=2000.0, **extra):
    b = {"kind": "box", "center_mm": [x, y, (bottom + top) / 2],
         "half_mm": [half, half, (top - bottom) / 2], "ground_relative": False}
    b.update(extra)
    return b


def feature(*blocks):
    return {"look": "rock", "blocks": list(blocks)}


def flat_mm(_x, _y):
    return 0.0


class CarriedFeaturesTest(unittest.TestCase):

    def test_grounded_feature_is_kept(self):
        f = feature(ubox(0.0, 0.0, GAP_MM - 100.0, 5000.0))
        self.assertEqual(m.carried_features([f], [], flat_mm), [f])

    def test_feature_floating_over_nothing_is_dropped(self):
        f = feature(ubox(0.0, 0.0, GAP_MM + 500.0, 5000.0))
        self.assertEqual(m.carried_features([f], [], flat_mm), [])

    def test_feature_wholly_below_the_terrain_is_grounded(self):
        f = feature(ubox(0.0, 0.0, -5000.0, -3000.0))
        self.assertEqual(m.carried_features([f], [], flat_mm), [f])

    def test_tilted_block_sunk_into_a_slope_with_its_lowest_corner_downhill_is_grounded(self):
        def slope(x, _y):
            return -2.0 * x   # downhill toward +x
        b = ubox(0.0, 0.0, -500.0, 500.0, pitch_deg=20.0)
        rot = cp.structure_rotation(0.0, 20.0, 0.0)
        corners = [[sum(rot[i][k] * q[k] for k in range(3)) for i in range(3)]
                   for q in [(sx * 2000.0, sy * 2000.0, sz * 500.0)
                             for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]]
        lowest = min(corners, key=lambda c: c[2])
        self.assertGreater(lowest[0], 0.0)   # the lowest corner lies downhill
        self.assertGreater(lowest[2] - slope(lowest[0], 0.0), GAP_MM)   # and far over the ground
        self.assertTrue(any(c[2] < slope(c[0], 0.0) for c in corners))   # sunk uphill
        f = feature(b)
        self.assertEqual(m.carried_features([f], [], slope), [f])

    def test_rock_on_a_lower_box_under_a_roof_box_is_carried(self):
        def deep(_x, _y):
            return -50000.0
        rock = feature(ubox(0.0, 0.0, 4000.0, 5500.0))
        lower = ubox(0.0, 0.0, 0.0, 4000.0 - GAP_MM / 2, half=5000.0)
        roof = ubox(0.0, 0.0, 6000.0, 7000.0, half=5000.0)
        self.assertEqual(m.carried_features([rock], [roof, lower], deep), [rock])
        self.assertEqual(m.carried_features([rock], [roof], deep), [])

    def test_rock_inside_a_box_is_carried(self):
        def deep(_x, _y):
            return -50000.0
        rock = feature(ubox(0.0, 0.0, 2000.0, 3000.0, half=1000.0))
        self.assertEqual(m.carried_features([rock], [ubox(0.0, 0.0, 0.0, 9000.0, half=5000.0)],
                                            deep), [rock])

    def test_feature_on_a_box_structure_is_kept(self):
        f = feature(ubox(0.0, 0.0, 8000.0, 10000.0))
        under = ubox(0.0, 0.0, 0.0, 8000.0 - GAP_MM + 100.0, half=5000.0)
        self.assertEqual(m.carried_features([f], [under], flat_mm), [f])

    def test_box_topping_out_beyond_the_gap_does_not_carry(self):
        f = feature(ubox(0.0, 0.0, 8000.0, 10000.0))
        under = ubox(0.0, 0.0, 0.0, 8000.0 - GAP_MM - 500.0, half=5000.0)
        self.assertEqual(m.carried_features([f], [under], flat_mm), [])

    def test_structures_other_than_boxes_never_carry(self):
        f = feature(ubox(0.0, 0.0, 8000.0, 10000.0))
        under = ubox(0.0, 0.0, 0.0, 8000.0, half=5000.0)
        under["kind"] = "wedge"
        self.assertEqual(m.carried_features([f], [under], flat_mm), [])

    def test_chain_of_features_on_a_grounded_one_is_kept_in_order(self):
        top = feature(ubox(0.0, 0.0, 8000.0, 10000.0))
        mid = feature(ubox(0.0, 0.0, 4000.0, 8000.0, half=3000.0))
        ground = feature(ubox(0.0, 0.0, 0.0, 4000.0, half=4000.0))
        self.assertEqual(m.carried_features([top, mid, ground], [], flat_mm), [top, mid, ground])

    def test_feature_resting_only_on_a_dropped_feature_is_dropped(self):
        top = feature(ubox(0.0, 0.0, 30000.0, 32000.0))
        floating = feature(ubox(0.0, 0.0, 20000.0, 30000.0, half=3000.0))
        self.assertEqual(m.carried_features([top, floating], [], flat_mm), [])


class SeatOnMergedTest(unittest.TestCase):
    CELL = 5120.0
    RAISED = [(0.0, 0.0)]

    def seat(self, structures, terrain=flat_mm, raised=None):
        return m.seat_on_merged(structures, self.RAISED if raised is None else raised,
                                self.CELL, terrain)

    def test_box_hanging_within_the_gap_is_lowered_to_the_terrain_keeping_its_top(self):
        b = ubox(1000.0, 0.0, 600.0, 5000.0)
        before = copy.deepcopy(b)
        out = self.seat([b])
        self.assertEqual(b, before)   # inputs not modified
        self.assertAlmostEqual(out[0]["center_mm"][2] - out[0]["half_mm"][2], 0.0, delta=1e-6)
        self.assertAlmostEqual(out[0]["center_mm"][2] + out[0]["half_mm"][2], 5000.0, delta=1e-6)
        self.assertEqual(out[0]["center_mm"][:2], b["center_mm"][:2])

    def test_bottom_goes_to_the_least_terrain_under_the_footprint(self):
        def slope(x, _y):
            return 0.1 * x
        b = ubox(1000.0, 0.0, 400.0, 5000.0)   # terrain 100..300 under it
        out = self.seat([b], slope)
        self.assertAlmostEqual(out[0]["center_mm"][2] - out[0]["half_mm"][2], 0.1 * -1000.0,
                               delta=1.0)

    def test_box_hanging_beyond_the_gap_is_unchanged(self):
        b = ubox(1000.0, 0.0, GAP_MM + 500.0, 5000.0)
        self.assertEqual(self.seat([b]), [b])

    def test_box_far_from_any_raised_node_is_unchanged(self):
        b = ubox(1000.0, 0.0, 600.0, 5000.0)
        self.assertEqual(self.seat([b], raised=[(50000.0, 0.0)]), [b])

    def test_tilted_and_tapered_boxes_are_unchanged(self):
        tilted = ubox(1000.0, 0.0, 600.0, 5000.0, pitch_deg=10.0)
        tapered = ubox(1000.0, 0.0, 600.0, 5000.0, top_inset_mm=[100.0, 100.0, 100.0, 100.0])
        self.assertEqual(self.seat([tilted, tapered]), [tilted, tapered])

    def test_order_is_kept(self):
        a, b = ubox(1000.0, 0.0, GAP_MM + 500.0, 5000.0), ubox(-1000.0, 0.0, 600.0, 4000.0)
        out = self.seat([a, b])
        self.assertEqual(out[0], a)
        self.assertAlmostEqual(out[1]["center_mm"][2] + out[1]["half_mm"][2], 4000.0, delta=1e-6)


# A 9.6 x 5.7 x 4.4 m block (off whole metres) on flat ground, once as a building and once as a
# terrain sculpt mesh (no caves: merged); team 1's flag 1.4 m over the bunker roof. A second sculpt
# plate 3 m over the terrain holds a rock buried under its top and a hole square under its nodes.
BLOCK_XY = (50.0, 150.0)
BSP_BLOCK_XY = (-50.4, 150.3)
BLOCK_HALF_M = (4.8, 2.85, 2.2)
FITTED_FLAG_Y = 12.0 + 1.4


SCULPT_XY = (-100.0, -150.0)          # a 30 x 30 m plate, top 3 m over the flat terrain
SCULPT_TOP_M = 3.0
SCULPT_ROCK_XY = (-107.0, -157.0)     # a 2 m rock under the plate's top
SCULPT_HOLE_XY = (-92.0, -142.0)      # a hole square under the plate, a cave floor below it
SCULPT_SHED_XY = (-108.0, -141.0)     # a 4 x 4 x 3 m shed standing on the plate's top


def at_xy(mesh, xy):
    return {"mesh": mesh, "m": translate(xy[0], 0.0, -xy[1])}


def fit_bundle():
    b = bundle()
    hx, hy, hz = BLOCK_HALF_M
    base = len(b["meshes"])
    b["meshes"] += [box_mesh("SM_Test_Block", (-hx, 0.0, -hy), (hx, 2 * hz, hy)),
                    box_mesh("SM_Test_Ter_bsp", (-hx, 0.0, -hy), (hx, 2 * hz, hy)),
                    box_mesh("SM_Test_Plate_bsp", (-15.0, -1.0, -15.0), (15.0, SCULPT_TOP_M, 15.0)),
                    box_mesh("SM_Rock_Buried", (-5.0, 0.0, -5.0), (5.0, 2.0, 5.0)),
                    box_mesh("SM_Test_Shed", (-2.0, SCULPT_TOP_M, -2.0),
                             (2.0, SCULPT_TOP_M + 3.0, 2.0))]
    b["instances"] += [at_xy(base, BLOCK_XY), at_xy(base + 1, BSP_BLOCK_XY),
                       at_xy(base + 2, SCULPT_XY), at_xy(base + 3, SCULPT_ROCK_XY),
                       at_xy(13, SCULPT_HOLE_XY), at_xy(base + 4, SCULPT_SHED_XY)]
    b["terrain"]["holes"].append(hole_vertex(SCULPT_HOLE_XY))
    b["entities"][0]["y"] = FITTED_FLAG_Y
    return b


class TaToSourceFitTest(TaToSourceMainTest):
    """One conversion of the synthetic bundle with the two blocks added (also the smoke run)."""

    @classmethod
    def setUpClass(cls):
        cls.tmp_cls = tempfile.TemporaryDirectory()
        root = Path(cls.tmp_cls.name)
        data = root / "data"
        data.mkdir()
        (data / "TrCTF-Test.ta.json").write_text(json.dumps(fit_bundle()))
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

    setUp = TaToSourceEndToEndTest.setUp
    tearDown = TaToSourceEndToEndTest.tearDown
    flags = TaToSourceEndToEndTest.flags
    box_contains = TaToSourceEndToEndTest.box_contains

    def near(self, xy, reach_m=8.0):
        return [s for s in self.manifest["structures"]
                if abs(s["center_mm"][0] - xy[0] * 1000.0) <= reach_m * 1000.0
                and abs(s["center_mm"][1] - xy[1] * 1000.0) <= reach_m * 1000.0]

    def test_closed_box_building_becomes_one_fitted_box(self):
        near = self.near(BLOCK_XY)
        self.assertEqual(len(near), 1, near)
        s = near[0]
        self.assertEqual(s["kind"], "box")
        for got, want in zip(sorted(s["half_mm"]), sorted(BLOCK_HALF_M)):
            self.assertAlmostEqual(got, want * 1000.0, delta=250.0, msg=s)

    def nodes_under(self, xy, hx, hy, margin=0.01):
        """(i, j) of the terrain samples strictly inside the our-frame rectangle about xy."""
        out = []
        for j in range(RES):
            for i in range(RES):
                x, y = ORIGIN + i * CELL, -(ORIGIN + j * CELL)
                if abs(x - xy[0]) < hx - margin and abs(y - xy[1]) < hy - margin:
                    out.append((i, j))
        return out

    def png(self):
        return read_png16_gray(self.out / self.manifest["layers"][0]["heightmap"])

    def test_bsp_cap_is_merged_into_the_terrain_rows(self):
        hx, hy, hz = BLOCK_HALF_M
        grid = self.png()
        nodes = self.nodes_under(BSP_BLOCK_XY, hx, hy)
        self.assertTrue(nodes)
        for i, j in nodes:
            self.assertEqual(png_unit(grid, i, j), round((2 * hz + Z_OFF_M) * 32), (i, j))
        i, j = nodes[0]
        self.assertEqual(png_unit(grid, i, j + 3), round(Z_OFF_M * 32))   # flat beyond it

    def test_bsp_cap_gives_no_structure(self):
        self.assertFalse(self.near(BSP_BLOCK_XY))
        shed_x, shed_y = SCULPT_SHED_XY[0] * 1000.0, SCULPT_SHED_XY[1] * 1000.0
        self.assertFalse([st for st in self.near(SCULPT_XY, 15.0)
                          if not block_contains(st, shed_x, shed_y, st["center_mm"][2])])

    def test_box_standing_on_the_merged_sculpt_sits_on_the_new_terrain(self):
        x, y = SCULPT_SHED_XY[0] * 1000.0, SCULPT_SHED_XY[1] * 1000.0
        z = (SCULPT_TOP_M + 1.5 + Z_OFF_M) * 1000.0
        shed = [s for s in self.manifest["structures"] if s["kind"] == "box"
                and block_contains(s, x, y, z)]
        self.assertTrue(shed)
        ground_mm = (SCULPT_TOP_M + Z_OFF_M) * 1000.0   # the merged terrain, a height unit exact
        self.assertAlmostEqual(min(s["center_mm"][2] - s["half_mm"][2] for s in shed), ground_mm,
                               delta=32.0)

    def test_rock_buried_under_the_merged_sculpt_gives_no_feature(self):
        x, y = SCULPT_ROCK_XY[0] * 1000.0, SCULPT_ROCK_XY[1] * 1000.0
        for f in self.manifest.get("features", []):
            for b in f["blocks"]:
                self.assertFalse(abs(b["center_mm"][0] - x) < 5000.0
                                 and abs(b["center_mm"][1] - y) < 5000.0, f)

    def test_hole_under_a_raised_sculpt_node_writes_no_carve(self):
        x, y = hole_square_centre(SCULPT_HOLE_XY)
        for r in self.manifest.get("regions", []):
            xs = [p[0] for p in r["points_mm"]]
            ys = [p[1] for p in r["points_mm"]]
            self.assertFalse(min(xs) < x * 1000.0 < max(xs) and min(ys) < y * 1000.0 < max(ys), r)

    def test_open_hole_beside_the_sculpt_keeps_its_carve(self):
        x, y = hole_square_centre(OPEN_HOLE_XY)
        self.assertTrue([r for r in self.manifest.get("regions", []) if r["sign"] == "void"
                         and min(p[0] for p in r["points_mm"]) < x * 1000.0
                         < max(p[0] for p in r["points_mm"])
                         and min(p[1] for p in r["points_mm"]) < y * 1000.0
                         < max(p[1] for p in r["points_mm"])])

    def test_flag_1_4_m_over_a_fitted_floor_stands_on_it(self):
        x, y, z = self.flags()[1]
        self.assertAlmostEqual(z, (12.0 + Z_OFF_M) * 1000.0, delta=250.0)
        tops = [s for s in self.manifest["structures"] if s["kind"] == "box"
                and self.box_contains(s, x, y, z - 1.0)
                and abs(s["center_mm"][2] + s["half_mm"][2] - z) <= 1.0]
        self.assertTrue(tops, "no box whose top carries team 1's flag")

    def test_smoke_has_a_fitted_solid_and_both_flags_on_a_floor(self):
        solids, fitted = map(int, re.search(r"solids (\d+) \(fitted (\d+)\)", self.stdout).groups())
        self.assertGreaterEqual(fitted, 1)
        self.assertLessEqual(fitted, solids)
        flags = self.flags()
        self.assertEqual(set(flags), {1, 2})
        x, y, z = flags[2]   # on flat terrain: on its pad's top
        self.assertAlmostEqual(z, pad_top_mm(x, y), delta=1.0)


# The rock rules on the synthetic bundle plus: a cliff, a rock too low to show, a cliff building,
# a rock spire through team 2's flag headroom and a terrain sculpt mesh with caves (not merged).
CLIFF_XY = (-60.0, -100.0)
LOW_ROCK_XY = (-60.0, -150.0)
CLIFF_BLDG_XY = (60.0, -150.0)
SPIRE_XY = (TERRAIN_FLAG_XY[0], TERRAIN_FLAG_XY[1] + 1.0)   # its 4 x 4 m footprint holds the flag
FLOAT_ROCK_XY = (60.0, -100.0)        # a rock 20 m over open terrain, nothing under it


def rock_bundle():
    b = bundle()
    hx, hy, _hz = BLOCK_HALF_M
    cave_bsp = box_mesh("SM_Test_Ter_bsp", (-hx, 0.0, -hy), (hx, 1.0, hy))
    upper = box_mesh("", (-hx, 1.0 + ta_rocks.SCULPT_CAVE_GAP_M + 0.5, -hy),
                     (hx, 2.0 + ta_rocks.SCULPT_CAVE_GAP_M + 0.5, hy))
    cave_bsp["indices"] += [i + len(cave_bsp["positions"]) // 3 for i in upper["indices"]]
    cave_bsp["positions"] += upper["positions"]
    base = len(b["meshes"])
    b["meshes"] += [box_mesh("SM_Cliff_Face_01", (-5.0, 0.0, -5.0), (5.0, 3.0, 5.0)),
                    box_mesh("SM_Rock_Low_01", (-3.0, 0.0, -3.0), (3.0, 0.4, 3.0)),
                    box_mesh("SM_CliffBldg_01", (-4.0, 0.0, -4.0), (4.0, 8.0, 4.0)),
                    box_mesh("SM_Rock_Spire_01", (-2.0, 0.0, -2.0), (2.0, 10.0, 2.0)),
                    cave_bsp,
                    box_mesh("SM_Rock_Floating_01", (-3.0, 20.0, -3.0), (3.0, 23.0, 3.0))]
    b["instances"] += [at_xy(base, CLIFF_XY), at_xy(base + 1, LOW_ROCK_XY),
                       at_xy(base + 2, CLIFF_BLDG_XY), at_xy(base + 3, SPIRE_XY),
                       at_xy(base + 4, BSP_BLOCK_XY), at_xy(base + 5, FLOAT_ROCK_XY)]
    return b


class TaToSourceRockTest(TaToSourceMainTest):
    """One conversion of rock_bundle()."""

    @classmethod
    def setUpClass(cls):
        cls.tmp_cls = tempfile.TemporaryDirectory()
        root = Path(cls.tmp_cls.name)
        data = root / "data"
        data.mkdir()
        (data / "TrCTF-Test.ta.json").write_text(json.dumps(rock_bundle()))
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

    setUp = TaToSourceEndToEndTest.setUp
    tearDown = TaToSourceEndToEndTest.tearDown
    flags = TaToSourceEndToEndTest.flags
    boxes = TaToSourceEndToEndTest.boxes
    boxes_at = TaToSourceEndToEndTest.boxes_at
    box_contains = TaToSourceEndToEndTest.box_contains
    features = TaToSourceEndToEndTest.features
    features_at = TaToSourceEndToEndTest.features_at
    near = TaToSourceFitTest.near

    def test_cliff_name_gives_a_cliff_feature(self):
        found = self.features_at(CLIFF_XY, 1.5)
        self.assertEqual(len(found), 1)
        self.assertEqual(found[0]["look"], "cliff")
        self.assertFalse(self.boxes_at(CLIFF_XY, 1.5))

    def test_rock_rising_less_than_the_feature_margin_gives_nothing(self):
        x, y = LOW_ROCK_XY[0] * 1000.0, LOW_ROCK_XY[1] * 1000.0
        for f in self.features():
            for b in f["blocks"]:
                self.assertFalse(abs(b["center_mm"][0] - x) < 3000.0
                                 and abs(b["center_mm"][1] - y) < 3000.0, f)
        self.assertFalse(self.near(LOW_ROCK_XY, 3.0))

    def test_rock_floating_over_nothing_is_dropped(self):
        self.assertFalse(self.features_at(FLOAT_ROCK_XY, 21.5))
        self.assertFalse(self.boxes_at(FLOAT_ROCK_XY, 21.5))

    def test_cliff_building_stays_a_building(self):
        self.assertTrue(self.boxes_at(CLIFF_BLDG_XY, 4.0))
        self.assertFalse(self.features_at(CLIFF_BLDG_XY, 4.0))

    def test_feature_block_in_a_flag_headroom_column_is_cleared(self):
        x, y, z = self.flags()[2]
        spire = self.features_at(SPIRE_XY, 9.0)
        self.assertEqual(len(spire), 1)   # the spire above the headroom stays a feature
        for f in self.features():
            for b in f["blocks"]:
                if not block_contains(b, x, y, b["center_mm"][2]):
                    continue
                bottom = b["center_mm"][2] - b["half_mm"][2]
                top = b["center_mm"][2] + b["half_mm"][2]
                self.assertFalse(top > z + 1.0 and bottom < z + cp.FLAG_HEADROOM_MM - 1.0, b)

    def test_bsp_with_caves_over_the_gate_becomes_lattice_boxes(self):
        near = self.near(BSP_BLOCK_XY)
        self.assertTrue(near)
        residues = {0: set(), 1: set(), 2: set()}
        for s in near:
            with self.subTest(s=s):
                self.assertEqual(s["kind"], "box")
                self.assertNotIn("yaw_deg", s)
                self.assertNotIn("top_inset_mm", s)
                for a in range(3):
                    for sign in (-1.0, 1.0):
                        face = s["center_mm"][a] + sign * s["half_mm"][a]
                        residues[a].add(round(face) % 1000)
                    self.assertAlmostEqual((2.0 * s["half_mm"][a]) % 1000.0, 0.0, delta=1.0)
        for a in range(3):
            self.assertEqual(len(residues[a]), 1, residues)

    def test_bsp_with_caves_leaves_the_terrain_rows(self):
        hx, hy, _hz = BLOCK_HALF_M
        grid = TaToSourceFitTest.png(self)
        nodes = TaToSourceFitTest.nodes_under(self, BSP_BLOCK_XY, hx, hy)
        self.assertTrue(nodes)
        for i, j in nodes:
            self.assertEqual(png_unit(grid, i, j), round(Z_OFF_M * 32), (i, j))


if __name__ == "__main__":
    unittest.main()
