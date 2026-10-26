"""gen_tutorial.py against its docstring: writing reproduces the checked-in outputs, --check exits 0
when both match and 1 naming the first differing output, build() returns {file name: bytes},
read_png16 gives rows with row 0 southmost; the terrain functions match their docstrings."""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "gen_tutorial.py")
OUTPUTS = ("tutorial.json", "tutorial_layer0.png")

sys.path.insert(0, HERE)
import gen_tutorial  # noqa: E402


def run(script, *args):
    return subprocess.run([sys.executable, script, *args], capture_output=True, text=True,
                          check=False)


class GenTutorialTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.script = os.path.join(self.dir, "gen_tutorial.py")
        shutil.copy(SCRIPT, self.script)

    def tearDown(self):
        shutil.rmtree(self.dir)

    def read(self, root, name):
        with open(os.path.join(root, name), "rb") as f:
            return f.read()

    def test_no_args_writes_the_checked_in_outputs_byte_for_byte(self):
        self.assertEqual(run(self.script).returncode, 0)
        for name in OUTPUTS:
            self.assertEqual(self.read(self.dir, name), self.read(HERE, name), name)

    def test_check_exits_zero_when_both_match(self):
        run(self.script)
        result = run(self.script, "--check")
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_check_exits_one_naming_a_differing_output(self):
        run(self.script)
        for name in OUTPUTS:
            with open(os.path.join(self.dir, name), "ab") as f:
                f.write(b"x")
            result = run(self.script, "--check")
            self.assertEqual(result.returncode, 1, name)
            self.assertIn(name + " differs", result.stdout)
            run(self.script)

    def test_check_does_not_write(self):
        result = run(self.script, "--check")
        self.assertEqual(result.returncode, 1)
        for name in OUTPUTS:
            self.assertFalse(os.path.exists(os.path.join(self.dir, name)), name)

    def test_build_returns_the_outputs_by_file_name(self):
        outputs = gen_tutorial.build()
        self.assertEqual(sorted(outputs), sorted(OUTPUTS))
        for name, data in outputs.items():
            self.assertIsInstance(data, bytes)
            self.assertEqual(data, self.read(HERE, name), name)

    def test_read_png16_row_zero_is_the_south_edge(self):
        """The volcano stands in the north-west corner; the south edge is lowland."""
        rows = gen_tutorial.read_png16(os.path.join(HERE, "tutorial_layer0.png"))
        self.assertGreater(len(rows), 1)
        self.assertGreater(max(rows[-1]), max(rows[0]))


class GenTutorialTerrainTest(unittest.TestCase):
    """The terrain functions against their docstrings."""

    def test_valley_floor_is_flat_across_its_flat_band(self):
        g = gen_tutorial
        for x in (18.0, 30.0, 41.0, 56.0):
            for y in (-g.VALLEY_FLAT_Y, -1.0, 0.0, 2.0, g.VALLEY_FLAT_Y):
                self.assertAlmostEqual(g.valley_z(x, y), g.VALLEY_FLOOR_Z, places=9, msg=(x, y))

    def test_valley_reaches_the_hills_at_their_edge(self):
        g = gen_tutorial
        for x in (20.0, 37.0, 50.0):
            for y in (g.HILL_Y[0], -g.HILL_Y[0]):
                self.assertAlmostEqual(g.valley_z(x, y), g.HILL_Z, delta=g.BOWL_RIPPLE + 1e-9)

    def test_valley_rises_off_its_floor(self):
        g = gen_tutorial
        for x in (24.0, 40.0):
            mid = (g.VALLEY_FLAT_Y + g.HILL_Y[0]) / 2.0
            self.assertGreater(g.valley_z(x, mid), g.VALLEY_FLOOR_Z + g.BOWL_RIPPLE)
            self.assertLess(g.valley_z(x, mid), g.HILL_Z - g.BOWL_RIPPLE)

    def test_valley_end_blend_is_sheer_near_the_axis_and_twelve_far_out(self):
        f = gen_tutorial.valley_end_blend
        for y in (0.0, 2.0, 4.0, -4.0):
            self.assertEqual(f(y), 0.0, y)
        for y in (12.0, -12.0, 30.0, -60.0):
            self.assertAlmostEqual(f(y), 12.0, places=9, msg=y)
        prev = 0.0
        for i in range(81):
            v = f(4.0 + i * 0.1)
            self.assertGreaterEqual(v, prev)
            self.assertLessEqual(v, 12.0)
            prev = v
        self.assertEqual(f(7.0), f(-7.0))

    def test_runout_is_short_beside_the_strip_and_long_north_of_the_belt(self):
        g = gen_tutorial
        self.assertAlmostEqual(g.runout(0.0), g.VOLCANO_FOOT_FALL, places=9)
        self.assertAlmostEqual(g.runout(200.0), g.VOLCANO_RUNOUT, places=9)
        prev = g.runout(0.0)
        for y in range(0, 201, 2):
            self.assertGreaterEqual(g.runout(float(y)), prev)
            prev = g.runout(float(y))

    def test_volcano_is_floor_inside_the_crater_and_rim_out_to_r_top(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        for deg in range(0, 360, 30):
            a = math.radians(deg)
            self.assertEqual(g.volcano_z(cx, cy), g.CRATER_FLOOR_Z)
            for d in (g.CRATER_R, (g.CRATER_R + g.R_TOP) / 2.0, g.R_TOP):
                self.assertEqual(g.volcano_z(cx + d * math.cos(a), cy + d * math.sin(a)), g.RIM_Z)

    def test_volcano_flank_lies_below_the_rim(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        for deg in (-90.0, -45.0, 0.0):
            a = math.radians(deg)
            d = g.R_TOP + 10.0
            self.assertLess(g.volcano_z(cx + d * math.cos(a), cy + d * math.sin(a)), g.RIM_Z)

    def test_hill_is_flat_on_bs_knoll_top_and_meets_the_lowland_past_its_fall(self):
        g = gen_tutorial
        for deg in range(0, 360, 45):
            a = math.radians(deg)
            for r in (0.0, g.KNOLL_TOP_R):
                x, y = g.X_B + r * math.cos(a), g.Y_N + r * math.sin(a)
                self.assertAlmostEqual(g.hill_z(x, y), g.HILL_Z, places=9, msg=(deg, r))
        for deg in (0, 45, 90, 135, 180):
            a = math.radians(deg)
            r = g.KNOLL_TOP_R + g.KNOLL_FALL + 1.0
            x, y = g.X_B + r * math.cos(a), g.Y_N + r * math.sin(a)
            self.assertAlmostEqual(g.hill_z(x, y), g.base_z(x, y), places=9, msg=deg)


class TutorialOutputTest(unittest.TestCase):
    """The checked-in manifest's layer step and its single region."""

    def setUp(self):
        with open(os.path.join(HERE, "tutorial.json"), encoding="utf-8") as f:
            self.manifest = json.load(f)

    def test_layer_step_is_three_millimetres(self):
        self.assertEqual(self.manifest["layers"][0]["z_step_mm"], 3)

    def test_the_only_region_is_the_crater_void_circle(self):
        g = gen_tutorial
        regions = self.manifest["regions"]
        self.assertEqual(len(regions), 1)
        r = regions[0]
        self.assertEqual(r["shape"], "circle")
        self.assertEqual(r["sign"], "void")
        self.assertEqual(r["center_mm"], [g.mm(g.CRATER_C[0]), g.mm(g.CRATER_C[1])])
        self.assertEqual(r["radius_mm"], g.mm(g.CRATER_R))


class GenTutorialRoundOneTest(unittest.TestCase):
    """smooth_foot_distance, valley_blend and the baked strip against their contracts."""

    def ray(self, deg, r):
        cx, cy = gen_tutorial.CRATER_C
        a = math.radians(deg)
        return cx + r * math.cos(a), cy + r * math.sin(a)

    def test_smooth_foot_distance_is_inf_at_the_crater_centre(self):
        self.assertEqual(gen_tutorial.smooth_foot_distance(*gen_tutorial.CRATER_C), math.inf)

    def test_smooth_foot_distance_depends_only_on_the_ray(self):
        f = gen_tutorial.smooth_foot_distance
        for deg in (-90.0, -45.0, 0.0):
            self.assertAlmostEqual(f(*self.ray(deg, 5.0)), f(*self.ray(deg, 80.0)), places=9)

    def test_smooth_foot_distance_averages_the_rays_it_spreads_over(self):
        g = gen_tutorial
        half = g.FOOT_SMOOTH_DEG / 2.0
        for deg in (-90.0, -67.5, -45.0, -22.5, 0.0):
            hits = [g.foot_distance(*self.ray(deg - half + i * 0.25, 10.0))
                    for i in range(int(g.FOOT_SMOOTH_DEG / 0.25) + 1)]
            hits = [h for h in hits if h != math.inf]
            v = g.smooth_foot_distance(*self.ray(deg, 10.0))
            self.assertGreaterEqual(v, min(hits) - 1e-6, deg)
            self.assertLessEqual(v, max(hits) + 1e-6, deg)

    def test_smooth_foot_distance_is_inf_where_every_ray_misses(self):
        g = gen_tutorial
        deg = 135.0
        half = g.FOOT_SMOOTH_DEG / 2.0
        misses = all(g.foot_distance(*self.ray(deg + a, 10.0)) == math.inf
                     for a in (-half, 0.0, half))
        self.assertTrue(misses, "no ray toward the NW corner misses the foot")
        self.assertEqual(g.smooth_foot_distance(*self.ray(deg, 10.0)), math.inf)

    def test_valley_blend_leaves_z_alone_beyond_the_hills(self):
        g = gen_tutorial
        for y in (g.HILL_Y[0] + 0.5, -g.HILL_Y[0] - 0.5, 90.0):
            self.assertEqual(g.valley_blend(40.0, y, 7.25), 7.25)

    def test_valley_blend_is_the_valley_inside_valley_x_clear_of_its_east_ease_and_the_seam(self):
        g = gen_tutorial
        for x in (g.VALLEY_X[0], 37.0, g.VALLEY_X[1] - 12.0):  # the east end eases inward
            for y in (0.0, 20.0, -20.0, -g.HILL_Y[0]):
                self.assertAlmostEqual(g.valley_blend(x, y, 99.0), g.valley_z(x, y), places=9,
                                       msg=(x, y))

    def test_valley_blend_changes_nothing_east_of_valley_x(self):
        g = gen_tutorial
        for x in (g.VALLEY_X[1] + 0.1, g.VALLEY_X[1] + 5.0, 100.0):
            for y in (0.0, 10.0, -30.0):
                self.assertEqual(g.valley_blend(x, y, 3.5), 3.5, (x, y))

    def test_valley_blend_west_end_is_sheer_near_the_axis_and_eases_out_further_off(self):
        g = gen_tutorial
        x0 = g.VALLEY_X[0]
        self.assertEqual(g.valley_blend(x0 - 0.5, 0.0, 3.5), 3.5)
        w = g.valley_end_blend(-30.0)
        self.assertEqual(g.valley_blend(x0 - w - 0.5, -30.0, 3.5), 3.5)
        inner = g.valley_blend(x0 - w / 2.0, -30.0, 30.0)
        self.assertLess(inner, 30.0)
        self.assertGreater(inner, g.valley_z(x0, -30.0))

    def test_the_baked_strip_matches_the_profile_to_the_quantum(self):
        """Criterion 2: at y = 0 every sample x <= STRIP_X_MAX is STRIP_PROFILE_M within one
        Z_STEP_MM step."""
        g = gen_tutorial
        rows = g.read_png16(os.path.join(HERE, "tutorial_layer0.png"))
        row = rows[(g.NY - 1) // 2]
        self.assertEqual(g.sample_y((g.NY - 1) // 2), 0.0)
        checked = 0
        for ix in range(g.NX):
            x = g.sample_x(ix)
            if x > g.STRIP_X_MAX:
                continue
            z_m = (g.Z_ZERO_MM + row[ix] * g.Z_STEP_MM) / 1000.0
            self.assertAlmostEqual(z_m, g.STRIP_PROFILE_M[ix], delta=g.Z_STEP_MM / 1000.0,
                                   msg="x=%g" % x)
            checked += 1
        self.assertEqual(checked, len(g.STRIP_PROFILE_M))


if __name__ == "__main__":
    unittest.main()
