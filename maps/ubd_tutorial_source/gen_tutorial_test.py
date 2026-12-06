# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""gen_tutorial.py against its docstring: writing reproduces the checked-in outputs, --check exits 0
when both match and 1 naming the first differing output, build() returns {file name: bytes},
read_png16 gives rows with row 0 southmost; the terrain functions match their docstrings; the SW
building, the leaky pipe and the booths match theirs."""
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "gen_tutorial.py")
OUTPUTS = ("ubd_tutorial.json", "ubd_tutorial_layer0.png", "ubd_tutorial_layer1.png", "ubd_tutorial_layer2.png")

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
        rows = gen_tutorial.read_png16(os.path.join(HERE, "ubd_tutorial_layer0.png"))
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

    def test_volcano_is_floor_inside_the_pit_and_rim_out_to_r_top(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        for deg in range(0, 360, 30):
            a = math.radians(deg)
            self.assertEqual(g.volcano_z(cx, cy), g.CRATER_FLOOR_Z)
            for d in (g.CRATER_R, g.CRATER_PIT_R - 0.01):
                self.assertEqual(g.volcano_z(cx + d * math.cos(a), cy + d * math.sin(a)),
                                 g.CRATER_FLOOR_Z)
            for d in (g.CRATER_PIT_R, g.R_TOP):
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
    """The checked-in manifest's layer step and its crater wall regions."""

    def setUp(self):
        with open(os.path.join(HERE, "ubd_tutorial.json"), encoding="utf-8") as f:
            self.manifest = json.load(f)

    def test_tube_is_twice_the_light_apex_plus_suit_and_margin_over_the_pillar_top(self):
        g = gen_tutorial
        self.assertEqual(g.TUBE_TOP - g.TOP_Z,
                         2 * (math.ceil(g.LIGHT_DISC_APEX) + math.ceil(g.LIGHT_H) + g.TUBE_MARGIN))

    def test_pillar_b_tube_boxes_top_at_tube_top(self):
        g = gen_tutorial
        tops = sorted({b["center_mm"][2] + b["half_mm"][2] for b in g.pillars()
                       if b["kind"] == "box"})
        self.assertAlmostEqual(tops[-1], g.mm(g.TUBE_TOP), delta=1)  # mm rounding of centre+half
        self.assertGreater(tops[-1], g.mm(g.TOP_Z + max(p["stopper_h"] for p in g.PILLARS)))

    def test_layer_step_is_three_millimetres(self):
        self.assertEqual(self.manifest["layers"][0]["z_step_mm"], 3)

    def test_the_crater_wall_regions_are_in_the_manifest(self):
        for r in gen_tutorial.crater_wall():
            self.assertIn(r, self.manifest["regions"])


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
        rows = g.read_png16(os.path.join(HERE, "ubd_tutorial_layer2.png"))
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


class GenTutorialArmoryTest(unittest.TestCase):
    """sw_building, pipe_gap_clocks, leaky_pipe, booths and booth_stands against their
    docstrings."""

    def test_strip_floors_carry_the_strip_floor_style_and_other_slabs_do_not(self):
        g = gen_tutorial
        style = g.STRIP_FLOOR_STYLE
        floors = [b for b in g.sw_building() if all(b.get(k) == v for k, v in style.items())]
        self.assertEqual(len(floors), len(g.FLOOR_TOPS))
        for b in g.sw_building():
            if b not in floors:
                self.assertNotEqual(b.get("fill_color"), g.STRIP_FLOOR_STYLE["fill_color"])

    def test_sw_building_is_boxes_reaching_the_roof(self):
        g = gen_tutorial
        parts = g.sw_building()
        self.assertTrue(parts)
        for p in parts:
            self.assertEqual(p["kind"], "box")
            self.assertLessEqual(p["center_mm"][2] + p["half_mm"][2], g.mm(g.SW_ROOF_Z))
        self.assertTrue(any(p["center_mm"][2] + p["half_mm"][2] == g.mm(g.SW_ROOF_Z)
                            for p in parts))
        for top in g.FLOOR_TOPS:
            self.assertTrue(any(p["center_mm"][2] + p["half_mm"][2] == g.mm(top) for p in parts),
                            top)

    def test_pipe_gap_clocks_start_at_twelve_and_stay_on_the_clock(self):
        g = gen_tutorial
        clocks = g.pipe_gap_clocks()
        self.assertEqual(len(clocks), g.PIPE_SEGMENTS)
        self.assertEqual(clocks[0], 12)
        for h in clocks:
            self.assertIn(h, range(1, 13))
        self.assertEqual(g.pipe_gap_clocks(), clocks)

    def test_pipe_gap_clocks_open_the_hole_segments_at_six_and_keep_the_lcg_for_the_rest(self):
        g = gen_tutorial
        clocks = g.pipe_gap_clocks()
        seed = g.PIPE_GAP_SEED
        for i in range(1, g.PIPE_SEGMENTS):
            if i in g.PIPE_HOLE_SEGMENTS:
                self.assertEqual(clocks[i], 6, i)
            elif i < g.PIPE_HOLE_SEGMENTS[0] - 1:
                early = g.PIPE_GAP_HOURS_EARLY
                self.assertEqual(clocks[i], early[(seed >> 16) % len(early)], i)
            else:
                self.assertEqual(clocks[i], 1 + ((seed >> 16) % 12), i)
            seed = (g.LCG_MUL * seed + g.LCG_ADD) % g.LCG_MOD

    def test_pipe_gap_clocks_keep_the_floor_closed_before_the_segment_ahead_of_the_hole(self):
        g = gen_tutorial
        clocks = g.pipe_gap_clocks()
        for i in range(1, g.PIPE_HOLE_SEGMENTS[0] - 1):
            self.assertIn(clocks[i], g.PIPE_GAP_HOURS_EARLY, i)
            off = abs(clocks[i] - 6) % 12
            self.assertGreater(min(off, 12 - off), 1.5, i)

    def test_pipe_hole_zone_spans_its_segments_about_the_axis(self):
        g = gen_tutorial
        zone = g.pipe_hole_zone()
        self.assertEqual(zone["name"], "pipe_hole")
        self.assertIn(zone, g.zones())
        arcs = g.leaky_pipe()
        first, last = g.PIPE_HOLE_ZONE_SEGMENTS
        for i in range(first, last + 1):
            cx, cy, cz = arcs[i]["center_mm"]
            floor = cz - g.mm(g.PIPE_R) + 500
            self.assertTrue(point_in_zone(zone, cx, cy, floor), i)
        for i in (first - 1, last + 1):
            cx, cy, cz = arcs[i]["center_mm"]
            self.assertFalse(point_in_zone(zone, cx, cy, cz), i)

    def test_pipe_catch_ramp_ends_at_the_catch_segment_flush_with_its_floor_below_the_pipe(self):
        g = gen_tutorial
        ramp = g.pipe_catch_ramp()
        self.assertIn(ramp, g.structures())
        ax, ay, az = g.PIPE_A
        bx, by, bz = g.PIPE_B
        plan = math.hypot(bx - ax, by - ay)
        ux, uy = (bx - ax) / plan, (by - ay) / plan
        cx, cy, cz = (c / 1000.0 for c in ramp["center_mm"])
        hw, hl, hz = (h / 1000.0 for h in ramp["half_mm"])
        top = cz + hz

        def plan_t(x, y):
            return ((x - ax) * ux + (y - ay) * uy) / plan

        t_end = g.PIPE_CATCH_SEGMENT / g.PIPE_SEGMENTS
        # Its downhill end lies at the catch segment's start; its top meets that floor.
        self.assertAlmostEqual(plan_t(cx + hl * ux, cy + hl * uy), t_end, delta=0.002 / plan)
        self.assertAlmostEqual(top, g.lerp(az, bz, t_end) - g.PIPE_R, delta=0.002)
        # Every top corner lies below the pipe's inner surface at its lateral offset.
        inner_drop = math.sqrt(g.PIPE_R ** 2 - hw ** 2)
        for along in (-hl, hl):
            for side in (-hw, hw):
                x = cx + along * ux - side * uy
                y = cy + along * uy + side * ux
                axis_z = g.lerp(az, bz, plan_t(x, y))
                self.assertLessEqual(top, axis_z - inner_drop + 0.002, (along, side))

    def test_leaky_pipe_segments_are_three_quarter_arcs_gapped_at_their_clock(self):
        g = gen_tutorial
        arcs = g.leaky_pipe()
        self.assertEqual(len(arcs), g.PIPE_SEGMENTS)
        for i, (arc, h) in enumerate(zip(arcs, g.pipe_gap_clocks())):
            self.assertEqual(arc["kind"], "arc", i)
            self.assertEqual(arc["radius_mm"], g.mm(g.PIPE_R), i)
            self.assertAlmostEqual(arc["sweep_deg"], g.PIPE_SWEEP_DEG, i)
            self.assertEqual(arc["edge"], "rounded", i)
            gap = (arc["sweep_start_deg"] + arc["sweep_deg"] + (360.0 - arc["sweep_deg"]) / 2.0)
            # 12 o'clock is straight up (180 from the zero below the axis), 3 is local +x (90).
            self.assertAlmostEqual(gap % 360.0, (180.0 - 30.0 * h) % 360.0, 6, i)

    def test_leaky_pipe_steps_equally_in_plan_from_a_to_b(self):
        g = gen_tutorial
        arcs = g.leaky_pipe()
        steps = [math.dist(a["center_mm"][:2], b["center_mm"][:2]) for a, b in zip(arcs, arcs[1:])]
        for s in steps:
            self.assertAlmostEqual(s, steps[0], delta=2.0)
        self.assertLess(math.dist(arcs[0]["center_mm"][:2], [g.mm(c) for c in g.PIPE_A[:2]]),
                        math.dist(arcs[-1]["center_mm"][:2], [g.mm(c) for c in g.PIPE_A[:2]]))

    def test_booths_are_unique_rows_westward_on_known_floors(self):
        g = gen_tutorial
        booths = g.booths()
        names = [b[0] for b in booths]
        self.assertEqual(len(names), len(set(names)))
        strip_mid = (g.STRIP_Y[0] + g.STRIP_Y[1]) / 2
        rows = {}
        for name, x, y, top, facing in booths:
            if facing is None:
                continue
            if top != g.LOWLAND_Z:
                self.assertIn(top, g.FLOOR_TOPS, name)
                self.assertEqual(y, strip_mid, name)
                self.assertEqual(facing, "south", name)
                rows.setdefault(top, []).append(x)
        for key, xs in rows.items():
            for a, b in zip(xs, xs[1:]):
                self.assertAlmostEqual(a - b, g.BOOTH_DX, msg=key)
        firsts = {top: n for n, _, _, top, f in reversed(booths) if f and top != g.LOWLAND_Z}
        self.assertEqual(firsts[g.FLOOR_TOPS[2]], "suit_light")
        self.assertEqual(firsts[g.FLOOR_TOPS[1]], "suit_medium")
        self.assertEqual(firsts[g.FLOOR_TOPS[0]], "suit_heavy")
        self.assertNotIn(g.NICHE_BOOTH, [n for n, _, _, top, _ in booths
                                         if top == g.FLOOR_TOPS[3]])

    def test_the_impaler_xs_booths_stand_west_of_the_thumper(self):
        x_of = {b[0]: b[1] for b in gen_tutorial.booths()}
        self.assertLess(x_of["impaler_xs"], x_of["thumper"])
        self.assertLess(x_of["imploder_xs"], x_of["thumper"])

    def test_booth_stands_stand_behind_each_facing_booth_and_leave_the_zone_clear(self):
        g = gen_tutorial
        facing = [b for b in g.booths() if b[4] is not None]
        stands = g.booth_stands()
        self.assertEqual(len(stands), len(facing))
        h = g.BOOTH_PAD / 2
        for (name, x, y, top, f), stand in zip(facing, stands):
            cx, cy, cz = stand["center_mm"]
            hx, hy, hz = stand["half_mm"]
            self.assertEqual(cz - hz, g.mm(top), name)
            if f == "south":
                self.assertGreaterEqual(cy - hy, g.mm(y + h), name)
            else:
                self.assertLessEqual(cx + hx, g.mm(x - h), name)

    def test_every_booth_has_a_course_zone(self):
        names = [z.get("name") for z in gen_tutorial.zones()]
        for name, _, _, _, _ in gen_tutorial.booths():
            self.assertEqual(names.count("booth_" + name), 1, name)


class GenTutorialFinaleTest(unittest.TestCase):
    """in_cavity, layer_m, tunnel_walls, spiral_platforms, half_pipe, strip_edges,
    tunnel_floor, the finale zones and the volcano_bottom spawn against their docstrings."""

    def test_in_cavity_spans_the_tunnel_width_plus_a_cell_from_y0_to_y1(self):
        g = gen_tutorial
        w = g.TUNNEL_HALF_W + g.CELL_M
        self.assertTrue(g.in_cavity(g.TUNNEL_X, g.Y_MID))
        self.assertTrue(g.in_cavity(g.TUNNEL_X + w, g.TUNNEL_Y0))
        self.assertTrue(g.in_cavity(g.TUNNEL_X - w, g.TUNNEL_Y1))
        self.assertFalse(g.in_cavity(g.TUNNEL_X + w + 0.01, g.Y_MID))
        self.assertFalse(g.in_cavity(g.TUNNEL_X, g.TUNNEL_Y0 - 0.01))
        self.assertFalse(g.in_cavity(g.TUNNEL_X, g.TUNNEL_Y1 + 0.01))

    def test_terrain_grid_defaults_to_the_top_layer(self):
        self.assertEqual(gen_tutorial.terrain_grid(), gen_tutorial.terrain_grid(2))

    def test_tunnel_walls_are_two_boxes_flanking_the_tunnel(self):
        g = gen_tutorial
        walls = g.tunnel_walls()
        self.assertEqual(len(walls), 2)
        sides = []
        for w in walls:
            self.assertEqual(w["kind"], "box")
            (cx, cy, cz), (hx, hy, hz) = w["center_mm"], w["half_mm"]
            self.assertEqual(cz + hz, g.mm(g.TUNNEL_FLOOR_Z + g.TUNNEL_H))
            xs = [cx - hx, cx + hx]
            ys = [cy - hy, cy + hy]
            inner = min(xs) if min(xs) >= g.mm(g.TUNNEL_X) else max(xs)
            outer = max(xs) if inner == min(xs) else min(xs)
            self.assertEqual(abs(inner - g.mm(g.TUNNEL_X)), g.mm(g.TUNNEL_HALF_W))
            self.assertEqual(abs(outer - inner), g.mm(g.TUNNEL_WALL_T))
            self.assertLessEqual(min(ys), g.mm(g.TUNNEL_Y0))
            self.assertGreaterEqual(max(ys), g.mm(g.TUNNEL_Y1))
            sides.append(inner > g.mm(g.TUNNEL_X))
        self.assertEqual(sorted(sides), [False, True])

    def test_spiral_platforms_climb_in_sectors_against_the_crater_wall(self):
        g = gen_tutorial
        plats = g.spiral_platforms()
        self.assertEqual(len(plats), g.PLATFORMS)
        cx, cy = g.CRATER_C
        for k, p in enumerate(plats):
            self.assertEqual((p["sign"], p["extent"]), ("solid", "z_span"), k)
            top = g.TUNNEL_FLOOR_Z + g.PLATFORM_RISE * (k + 1)
            self.assertEqual(p["z_max_mm"], g.mm(top), k)
            self.assertEqual(p["z_max_mm"] - p["z_min_mm"], g.mm(g.PLATFORM_T), k)
            start = g.SPIRAL_START_DEG + g.PLATFORM_STEP_DEG * k
            for x, y in p["points_mm"]:
                r = math.hypot(x / 1000.0 - cx, y / 1000.0 - cy)
                self.assertGreaterEqual(r, g.CRATER_R - g.PLATFORM_W - 0.01, k)
                self.assertLessEqual(r, g.CRATER_R + 0.01, k)
                a = (math.degrees(math.atan2(y / 1000.0 - cy, x / 1000.0 - cx)) - start) % 360.0
                if a > 359.9:
                    a -= 360.0
                self.assertGreaterEqual(a, -0.01, k)
                self.assertLessEqual(a, g.PLATFORM_SPAN_DEG + 0.01, k)

    def test_half_pipe_is_two_lanes_joined_by_two_quarter_bends(self):
        g = gen_tutorial
        parts = g.half_pipe()
        bends = [p for p in parts if p["kind"] == "bend"]
        arcs = [p for p in parts if p["kind"] == "arc"]
        self.assertEqual(len(bends), 2)
        for b in bends:
            self.assertEqual(b["bend_deg"], 90.0)
            self.assertEqual(b["bend_radius_mm"], g.mm(g.BEND_R))
            self.assertEqual(b["center_mm"][0], g.mm(g.TUNNEL_X))
            self.assertLess(abs(b["center_mm"][1] - g.mm(g.Y_MID)), g.mm(6.0))
            self.assertEqual(b["center_mm"][2], g.mm(g.TUNNEL_FLOOR_Z - g.HALF_PIPE_DROP))
        for a in arcs:
            self.assertEqual(a["radius_mm"], g.mm(g.HALF_PIPE_R))
            self.assertEqual((a["sweep_start_deg"] % 360.0, a["sweep_deg"]), (270.0, 180.0))
            self.assertEqual(a["center_mm"][2], g.mm(g.TUNNEL_FLOOR_Z - g.HALF_PIPE_DROP))
            self.assertLessEqual(a["length_mm"], g.mm(g.HALF_PIPE_SEGMENT_MAX))
            south = a["center_mm"][1] < g.mm(g.Y_MID)
            want = g.TUNNEL_X + (g.HALF_PIPE_LANE_DX if south else -g.HALF_PIPE_LANE_DX)
            self.assertEqual(a["center_mm"][0], g.mm(want))
        south = sorted((a["center_mm"][1], a["length_mm"]) for a in arcs
                       if a["center_mm"][1] < g.mm(g.Y_MID))
        north = sorted((a["center_mm"][1], a["length_mm"]) for a in arcs
                       if a["center_mm"][1] > g.mm(g.Y_MID))
        self.assertAlmostEqual(sum(n for _, n in south),
                               g.mm(g.Y_MID - g.BEND_R - g.TUNNEL_Y0), delta=len(south))
        self.assertAlmostEqual(sum(n for _, n in north),
                               g.mm(g.Y_END - g.Y_MID - g.BEND_R), delta=len(north))
        # The lanes' outer ends lie on the tunnel's end lines.
        self.assertAlmostEqual(min(c - n / 2 for c, n in south), g.mm(g.TUNNEL_Y0), delta=1)
        self.assertAlmostEqual(max(c + n / 2 for c, n in north), g.mm(g.Y_END), delta=1)
        self.assertFalse([p for p in parts if "bowl_ends" in p])

    def test_lane_end_ramps_fill_each_lane_end_rising_toward_it(self):
        g = gen_tutorial
        ramps = g.lane_end_ramps()
        self.assertEqual(len(ramps), 2)
        run = g.PIPE_DEPTH / math.tan(math.radians(g.HALF_PIPE_RAMP_DEG))
        lanes = ((g.TUNNEL_X + g.HALF_PIPE_LANE_DX, g.TUNNEL_Y0, -1),
                 (g.TUNNEL_X - g.HALF_PIPE_LANE_DX, g.Y_END, 1))
        for (lane_x, end_y, toward), r in zip(lanes, sorted(ramps, key=lambda b: b["center_mm"][1])):
            self.assertEqual(r["kind"], "box")
            for k, v in g.TUNNEL_STYLE.items():
                self.assertEqual(r[k], v)
            cx, cy, cz = r["center_mm"]
            hx, hy, hz = r["half_mm"]
            self.assertEqual(cz + hz, g.mm(g.TUNNEL_FLOOR_Z))
            self.assertEqual(cz - hz, g.mm(g.TUNNEL_FLOOR_Z - g.PIPE_DEPTH))
            x0 = max(lane_x - g.R_OUT, g.TUNNEL_X - g.TUNNEL_HALF_W)
            x1 = min(lane_x + g.R_OUT, g.TUNNEL_X + g.TUNNEL_HALF_W)
            self.assertAlmostEqual(cx - hx, g.mm(x0), delta=1)
            self.assertAlmostEqual(cx + hx, g.mm(x1), delta=1)
            # Its end edge lies on the tunnel's end line; the inset is on the far side.
            self.assertAlmostEqual(cy + toward * hy, g.mm(end_y), delta=1)
            self.assertGreater(2 * hy, g.mm(run))
            inset = r["top_inset_mm"]
            away = 2 if toward > 0 else 3
            self.assertAlmostEqual(inset[away], g.mm(run), delta=1)
            self.assertEqual([v for i, v in enumerate(inset) if i != away], [0, 0, 0])

    def test_tunnel_floor_holds_no_box_inside_a_lane_end_ramp(self):
        g = gen_tutorial

        def span(b, i):
            return b["center_mm"][i] - b["half_mm"][i], b["center_mm"][i] + b["half_mm"][i]

        # Beside a ramp only the walkways remain, and they never reach inside HALF_PIPE_R of the
        # lane's centre line: no bowl-floor box sits in the groove at the lane ends.
        lanes = (g.TUNNEL_X + g.HALF_PIPE_LANE_DX, g.TUNNEL_X - g.HALF_PIPE_LANE_DX)
        for lane_x, r in zip(lanes, sorted(g.lane_end_ramps(), key=lambda b: b["center_mm"][1])):
            ry0, ry1 = span(r, 1)
            gx0, gx1 = g.mm(lane_x - g.HALF_PIPE_R), g.mm(lane_x + g.HALF_PIPE_R)
            for b in g.tunnel_floor():
                (bx0, bx1), (by0, by1) = span(b, 0), span(b, 1)
                if min(ry1, by1) - max(ry0, by0) <= 1:
                    continue
                self.assertLessEqual(min(gx1, bx1) - max(gx0, bx0), 1,
                                     (r["center_mm"], b["center_mm"]))

    def test_bend_strip_edges_start_at_zero_end_at_the_wall_and_keep_the_slack(self):
        g = gen_tutorial
        e = g.strip_edges(g.BEND_R, g.TUNNEL_HALF_W)
        self.assertEqual(e[0], 0.0)
        self.assertEqual(e[-1], g.TUNNEL_HALF_W)
        r_out = g.HALF_PIPE_R + g.HALF_PIPE_T
        slack = (g.BEND_R + r_out) ** 2 - (g.BEND_R + g.HALF_PIPE_R) ** 2
        for a, b in zip(e, e[1:]):
            self.assertGreater(b, a)
            if b < g.TUNNEL_HALF_W:
                self.assertAlmostEqual(b * b - a * a, slack, 9)
            else:
                self.assertLessEqual(b * b - a * a, slack + 1e-9)

    def test_tunnel_floor_boxes_span_pipe_depth_up_to_the_floor(self):
        g = gen_tutorial
        boxes = g.tunnel_floor()
        self.assertTrue(boxes)
        for b in boxes:
            self.assertEqual(b["kind"], "box")
            self.assertEqual(b["center_mm"][2] + b["half_mm"][2], g.mm(g.TUNNEL_FLOOR_Z))
            self.assertEqual(b["center_mm"][2] - b["half_mm"][2],
                             g.mm(g.TUNNEL_FLOOR_Z - g.PIPE_DEPTH))

    def test_finale_zones_have_their_footprints_and_spans(self):
        g = gen_tutorial
        zs = {z["name"]: z for z in g.zones()}
        floor = g.mm(g.TUNNEL_FLOOR_Z)
        t = zs["tunnel_entrance"]
        self.assertEqual(t["z_span_mm"], [floor, g.mm(g.TUNNEL_FLOOR_Z + g.TUNNEL_H)])
        xs = [p[0] for p in t["points_mm"]]
        ys = [p[1] for p in t["points_mm"]]
        self.assertEqual((min(xs), max(xs)), (g.mm(g.TUNNEL_X - g.TUNNEL_HALF_W),
                                              g.mm(g.TUNNEL_X + g.TUNNEL_HALF_W)))
        self.assertLessEqual(max(ys), g.mm(g.SW_Y1 - g.WALL_T))
        v = zs["volcano_bottom"]
        self.assertEqual(v["center_mm"], [g.mm(c) for c in g.CRATER_C])
        self.assertEqual(v["radius_mm"], g.mm(g.VOLCANO_BOTTOM_R))
        self.assertEqual(v["z_span_mm"], t["z_span_mm"])
        c = zs["crater_glow"]
        self.assertEqual(c["center_mm"], [g.mm(x) for x in g.CRATER_C])
        self.assertEqual(c["radius_mm"], g.mm(g.CRATER_R - g.CRATER_GLOW_INSET))
        self.assertEqual(c["z_span_mm"], [floor, g.mm(g.TUNNEL_FLOOR_Z + g.CRATER_GLOW_H)])

    def test_a_spawn_on_the_crater_floor_is_linked_to_volcano_bottom(self):
        g = gen_tutorial
        zone_list = g.zones()
        index = [z["name"] for z in zone_list].index("volcano_bottom")
        linked = [s for s in g.spawn_zones(zone_list) if s["zone"] == index]
        self.assertEqual(len(linked), 1)
        s = linked[0]
        self.assertEqual(s["center_mm"], [g.mm(c) for c in g.CRATER_C])
        self.assertEqual(s["radius_mm"], g.mm(g.VOLCANO_BOTTOM_R - 1.0))
        lo, hi = s["z_span_mm"]
        self.assertLessEqual(lo, g.mm(g.TUNNEL_FLOOR_Z))
        self.assertGreaterEqual(hi, g.mm(g.TUNNEL_FLOOR_Z))


def inside_polygon(pts, x, y):
    """Even-odd point-in-polygon test on [[x, y], ...]."""
    inside = False
    for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            inside = not inside
    return inside


def point_in_zone(zone, x, y, z):
    """Whether (x, y, z) mm lies in a polygon course zone's footprint and z span."""
    lo, hi = zone["z_span_mm"]
    return inside_polygon(zone["points_mm"], x, y) and lo <= z <= hi


class GenTutorialCraterWallTest(unittest.TestCase):
    """crater_wall, ring_piece and the pit against their docstrings."""

    def radius(self, p):
        cx, cy = gen_tutorial.CRATER_C
        return math.hypot(p[0] / 1000.0 - cx, p[1] / 1000.0 - cy)

    def test_ring_piece_traces_both_arcs_a_point_at_least_every_point_deg(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        pts = g.ring_piece(10.0, 40.0, 12.0, 38.0)
        inner = [p for p in pts if abs(self.radius(p) - g.CRATER_R) < 0.01]
        outer = [p for p in pts if abs(self.radius(p) - g.R_TOP) < 0.01]
        self.assertEqual(len(inner) + len(outer), len(pts))
        for arc, (a0, a1) in ((inner, (10.0, 40.0)), (outer, (12.0, 38.0))):
            angs = sorted(math.degrees(math.atan2(p[1] / 1000.0 - cy, p[0] / 1000.0 - cx))
                          for p in arc)
            self.assertAlmostEqual(angs[0], a0, delta=0.01)
            self.assertAlmostEqual(angs[-1], a1, delta=0.01)
            for u, v in zip(angs, angs[1:]):
                self.assertLessEqual(v - u, g.CRATER_WALL_POINT_DEG + 0.01)

    def test_crater_wall_is_the_mouth_piece_and_the_sectors_on_the_annulus(self):
        g = gen_tutorial
        wall = g.crater_wall()
        self.assertEqual(len(wall), g.CRATER_WALL_SECTORS + 1)
        ceiling = g.mm(g.TUNNEL_FLOOR_Z + g.TUNNEL_H)
        mouths = [r for r in wall if r["z_min_mm"] == ceiling]
        self.assertEqual(len(mouths), 1)
        for r in wall:
            self.assertEqual((r["sign"], r["extent"]), ("solid", "z_span"))
            self.assertEqual(r["z_max_mm"], g.mm(g.RIM_Z - g.CRATER_WALL_TOP_DROP))
            if r is not mouths[0]:
                self.assertEqual(r["z_min_mm"], g.mm(g.CRATER_FLOOR_Z))
            for p in r["points_mm"]:
                self.assertGreaterEqual(self.radius(p), g.CRATER_R - 0.01)
                self.assertLessEqual(self.radius(p), g.R_TOP + 0.01)
        jamb = g.mm(g.TUNNEL_HALF_W + g.MOUTH_JAMB_GAP)
        for p in mouths[0]["points_mm"]:
            self.assertLessEqual(abs(p[0] - g.mm(g.TUNNEL_X)), jamb + 2)
            self.assertLess(p[1], g.mm(g.CRATER_C[1]))

    def test_crater_wall_pieces_cover_the_ring_once(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        r = (g.CRATER_R + g.R_TOP) / 2.0
        wall = g.crater_wall()
        mouth = [w for w in wall if w["z_min_mm"] != g.mm(g.CRATER_FLOOR_Z)][0]
        for i in range(720):
            a = math.radians(i / 2.0 + 0.25)
            x, y = g.mm(cx + r * math.cos(a)), g.mm(cy + r * math.sin(a))
            hits = sum(inside_polygon(w["points_mm"], x, y) for w in wall)
            self.assertEqual(hits, 1, i / 2.0)
        self.assertTrue(inside_polygon(mouth["points_mm"], g.mm(g.TUNNEL_X), g.mm(cy - r)))

    def test_regions_start_with_the_crater_wall(self):
        g = gen_tutorial
        self.assertEqual(g.regions()[:len(g.crater_wall())], g.crater_wall())

    def test_the_pit_is_flat_out_to_the_pit_radius_past_the_wall(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        self.assertGreater(g.CRATER_PIT_R, g.CRATER_R)
        for deg in range(0, 360, 15):
            a = math.radians(deg)
            for d in (0.0, g.CRATER_R / 2, g.CRATER_R + 0.01, g.CRATER_PIT_R - 0.01):
                self.assertEqual(g.volcano_z(cx + d * math.cos(a), cy + d * math.sin(a)),
                                 g.CRATER_FLOOR_Z, (deg, d))


class GenTutorialEndsTest(unittest.TestCase):
    """is_tunnel near the tunnel's ends, the rim out to R_FLANK and the exact floor and rim
    heights against their docstrings."""

    def end_samples(self):
        """Every sample within three cells of the cavity's x range and of either end row."""
        g = gen_tutorial
        out = []
        for iy in range(g.NY):
            y = g.sample_y(iy)
            if min(abs(y - g.TUNNEL_Y0), abs(y - g.TUNNEL_Y1)) > 3 * g.CELL_M:
                continue
            for ix in range(g.NX):
                x = g.sample_x(ix)
                if abs(x - g.TUNNEL_X) <= g.TUNNEL_HALF_W + 4 * g.CELL_M:
                    out.append((ix, iy, x, y))
        return out

    def ceiling_m(self):
        g = gen_tutorial
        return g.TUNNEL_FLOOR_Z + g.TUNNEL_H + g.TUNNEL_CEILING_MIN

    def with_terrain(self, z_m):
        return mock.patch.object(gen_tutorial, "terrain_m", lambda x, y: z_m)

    def test_is_tunnel_is_a_cavity_sample_north_of_y0_under_enough_terrain(self):
        g = gen_tutorial
        for _, _, x, y in self.end_samples():
            want = (g.in_cavity(x, y) and y > g.TUNNEL_Y0
                    and g.terrain_m(x, y) >= self.ceiling_m())
            self.assertEqual(g.is_tunnel(x, y), want, (x, y))
        self.assertTrue(g.is_tunnel(g.TUNNEL_X, g.Y_MID))

    def test_is_tunnel_is_true_in_the_cavity_under_enough_terrain(self):
        g = gen_tutorial
        y = g.TUNNEL_Y0 + g.CELL_M
        for z in (self.ceiling_m(), self.ceiling_m() + 10.0):
            with self.with_terrain(z):
                self.assertTrue(g.is_tunnel(g.TUNNEL_X, y), z)
                self.assertTrue(g.is_tunnel(g.TUNNEL_X, g.TUNNEL_Y1), z)

    def test_is_tunnel_is_false_in_the_cavity_under_too_little_terrain(self):
        g = gen_tutorial
        with self.with_terrain(self.ceiling_m() - 0.01):
            self.assertFalse(g.is_tunnel(g.TUNNEL_X, g.Y_MID))
            self.assertFalse(g.is_tunnel(g.TUNNEL_X, g.TUNNEL_Y0 + g.CELL_M))

    def test_is_tunnel_is_false_on_the_row_y0_whatever_the_terrain(self):
        g = gen_tutorial
        self.assertTrue(g.in_cavity(g.TUNNEL_X, g.TUNNEL_Y0))
        for z in (self.ceiling_m() - 1.0, self.ceiling_m(), self.ceiling_m() + 100.0):
            with self.with_terrain(z):
                self.assertFalse(g.is_tunnel(g.TUNNEL_X, g.TUNNEL_Y0), z)
        self.assertFalse(g.is_tunnel(g.TUNNEL_X, g.TUNNEL_Y0))

    def test_is_tunnel_is_false_outside_the_cavity_whatever_the_terrain(self):
        g = gen_tutorial
        outside = ((g.TUNNEL_X, g.TUNNEL_Y0 - g.CELL_M), (g.TUNNEL_X, g.TUNNEL_Y1 + g.CELL_M),
                   (g.TUNNEL_X + g.TUNNEL_HALF_W + 2 * g.CELL_M, g.Y_MID),
                   (g.TUNNEL_X - g.TUNNEL_HALF_W - 2 * g.CELL_M, g.Y_MID))
        with self.with_terrain(self.ceiling_m() + 100.0):
            for x, y in outside:
                self.assertFalse(g.in_cavity(x, y), (x, y))
                self.assertFalse(g.is_tunnel(x, y), (x, y))

    def test_the_rim_is_flat_out_to_r_flank(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        self.assertGreater(g.R_FLANK, g.R_TOP)
        for deg in range(0, 360, 15):
            a = math.radians(deg)
            for d in (g.CRATER_PIT_R + 0.01, g.R_TOP, g.R_FLANK - 0.01):
                self.assertEqual(g.volcano_z(cx + d * math.cos(a), cy + d * math.sin(a)), g.RIM_Z,
                                 (deg, d))

    def test_the_floor_and_the_rim_quantise_exactly(self):
        g = gen_tutorial
        for z in (g.TUNNEL_FLOOR_Z, g.RIM_Z):
            self.assertEqual(g.Z_ZERO_MM + g.quantise(z) * g.Z_STEP_MM, g.mm(z), z)


def bearing_deg(a, b):
    return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def clockwise_from(start_deg, deg):
    """How far `deg` lies clockwise of `start_deg`, in [0, 360)."""
    return (start_deg - deg) % 360.0


class GenTutorialStopperTest(unittest.TestCase):
    """pillars() against its docstring: each pillar's stopper segments sweep clockwise from its
    from clock, pillar A's open_deg drops the segments about its centre angle, pillar B alone
    carries a tube above its stopper, and the bearing toward the next leg lies outside the sweep."""
    g = gen_tutorial

    def ring_boxes(self, pillar, bottom_z):
        """The boxes on `pillar`'s top whose bottom lies at `bottom_z` (1 mm)."""
        cx, cy = pillar["center"]
        r = self.g.top_radius(pillar)
        out = []
        for rec in self.g.pillars():
            if rec["kind"] != "box":
                continue
            px, py = rec["center_mm"][0] / 1000.0, rec["center_mm"][1] / 1000.0
            if math.hypot(px - cx, py - cy) > r:
                continue
            if abs(rec["center_mm"][2] - rec["half_mm"][2] - self.g.mm(bottom_z)) <= 1:
                out.append(rec)
        return out

    def bearing_of(self, pillar, rec):
        return bearing_deg(pillar["center"],
                           (rec["center_mm"][0] / 1000.0, rec["center_mm"][1] / 1000.0))

    def offsets(self, pillar, bottom_z, start):
        return sorted(clockwise_from(start, self.bearing_of(pillar, r))
                      for r in self.ring_boxes(pillar, bottom_z))

    def stopper_offsets(self, pillar):
        return self.offsets(pillar, self.g.TOP_Z, self.g.clock_deg(pillar["from_clock"]))

    def test_segments_step_through_the_sweep_from_the_from_clock_minus_the_open_ones(self):
        g = self.g
        step = g.STOPPER_SWEEP_DEG / g.STOPPER_SEGMENTS
        for p in g.PILLARS:
            start = g.clock_deg(p["from_clock"])
            sweep = clockwise_from(start, g.clock_deg(p["to_clock"]))
            self.assertAlmostEqual(sweep, g.STOPPER_SWEEP_DEG, msg=p["name"])
            expected = []
            for i in range(g.STOPPER_SEGMENTS):
                off = (i + 0.5) * step
                if "open_deg" in p:
                    gap = abs((start - off - p["open_deg"][0] + 180.0) % 360.0 - 180.0)
                    if gap < p["open_deg"][1]:
                        continue
                expected.append(off)
            offsets = self.stopper_offsets(p)
            self.assertEqual(len(offsets), len(expected), p["name"])
            for off, want in zip(offsets, expected):
                # Centres are whole millimetres: a few millidegrees of rounding.
                self.assertAlmostEqual(off, want, delta=0.05, msg=p["name"])

    def test_pillar_a_lacks_exactly_three_segments_and_the_others_have_all(self):
        g = self.g
        for p in g.PILLARS:
            want = g.STOPPER_SEGMENTS - (3 if p["name"] == "pillar_a" else 0)
            self.assertEqual(len(self.stopper_offsets(p)), want, p["name"])
        a = next(p for p in g.PILLARS if p["name"] == "pillar_a")
        for rec in self.ring_boxes(a, g.TOP_Z):
            gap = abs((self.bearing_of(a, rec) - a["open_deg"][0] + 180.0) % 360.0 - 180.0)
            self.assertGreaterEqual(gap, a["open_deg"][1] - 0.05)

    def test_a_segment_centred_exactly_on_the_open_half_width_is_kept(self):
        g = self.g
        a = dict(g.PILLARS[0])
        start = g.clock_deg(a["from_clock"])
        step = g.STOPPER_SWEEP_DEG / g.STOPPER_SEGMENTS
        # Open about segment 1's centre, half-width one step: segments 0 and 2 sit exactly on
        # the boundary and are kept.
        a["open_deg"] = (start - 1.5 * step, step)
        with mock.patch.object(g, "PILLARS", [a] + list(g.PILLARS[1:])):
            offsets = self.stopper_offsets(a)
        self.assertEqual(len(offsets), g.STOPPER_SEGMENTS - 1)
        self.assertTrue(all(abs(o - 1.5 * step) > 1.0 for o in offsets))

    def test_stopper_boxes_rise_stopper_h_from_the_top(self):
        g = self.g
        for p in g.PILLARS:
            for rec in self.ring_boxes(p, g.TOP_Z):
                top = rec["center_mm"][2] + rec["half_mm"][2]
                self.assertAlmostEqual(top, g.mm(g.TOP_Z + p["stopper_h"]), delta=1, msg=p["name"])

    def test_only_pillar_b_has_a_tube_stepping_from_its_tube_clock_up_to_tube_top(self):
        g = self.g
        step = g.STOPPER_SWEEP_DEG / g.STOPPER_SEGMENTS
        for p in g.PILLARS:
            tube = self.ring_boxes(p, g.TOP_Z + p["stopper_h"])
            if p["name"] != "pillar_b":
                self.assertEqual(tube, [], p["name"])
                continue
            self.assertEqual(p.get("tube_from_clock"), 6)
            self.assertEqual(len(tube), g.STOPPER_SEGMENTS)
            for rec in tube:
                top = rec["center_mm"][2] + rec["half_mm"][2]
                self.assertAlmostEqual(top, g.mm(g.TUBE_TOP), delta=1)
            offs = self.offsets(p, g.TOP_Z + p["stopper_h"], g.clock_deg(p["tube_from_clock"]))
            for i, off in enumerate(offs):
                self.assertAlmostEqual(off, (i + 0.5) * step, delta=0.05)

    def test_the_bearing_toward_the_next_leg_lies_outside_the_sweep(self):
        g = self.g
        by_name = {p["name"]: p for p in g.PILLARS}
        pairs = [("pillar_a", by_name["pillar_b"]["center"]),
                 ("pillar_b", by_name["pillar_c"]["center"]),
                 ("pillar_c", by_name["pillar_d"]["center"]),
                 ("pillar_d", g.ORB_XY)]
        for name, target in pairs:
            p = by_name[name]
            start = g.clock_deg(p["from_clock"])
            off = clockwise_from(start, bearing_deg(p["center"], target))
            self.assertGreater(off, g.STOPPER_SWEEP_DEG, (name, target))


class GenTutorialLegATest(unittest.TestCase):
    """leg_a_walls() against its docstring."""
    g = gen_tutorial

    def test_one_wall_from_the_roof_edge_past_as_east_segment_on_as_rim_band(self):
        g = self.g
        walls = g.leg_a_walls()
        self.assertEqual(len(walls), len(g.WALLS))
        self.assertEqual(len(walls), 1)
        rec, spec = walls[0], g.WALLS[0]
        self.assertEqual(rec["kind"], "box")
        (cx, cy, cz), (hx, hy, hz) = rec["center_mm"], rec["half_mm"]
        self.assertAlmostEqual(cx - hx, g.mm(g.X_A + g.R_A - g.STOPPER_T / 2), delta=1)
        self.assertAlmostEqual(cx + hx, g.mm(g.X_A + g.R_A + g.STOPPER_T / 2), delta=1)
        self.assertAlmostEqual(cx - hx, g.mm(spec["x"][0]), delta=1)
        self.assertAlmostEqual(cx + hx, g.mm(spec["x"][1]), delta=1)
        self.assertAlmostEqual(cy - hy, g.mm(g.ROOF_HALF_Y), delta=1)
        north = g.Y_N + g.R_A * math.sin(math.radians(15.0)) + g.STOPPER_OVERLAP
        self.assertAlmostEqual(cy + hy, g.mm(north), delta=1)
        self.assertAlmostEqual(cz - hz, g.mm(g.WALL_Z[0]), delta=1)
        self.assertAlmostEqual(cz + hz, g.mm(g.WALL_Z[1]), delta=1)
        self.assertIn(rec, g.structures())

    def test_the_wall_stands_on_as_top_and_reaches_as_stopper_top(self):
        g = self.g
        a = next(p for p in g.PILLARS if p["name"] == "pillar_a")
        self.assertAlmostEqual(g.WALL_Z[0], g.TOP_Z)
        self.assertAlmostEqual(g.WALL_Z[1], g.TOP_Z + a["stopper_h"])


class GenTutorialLegETest(unittest.TestCase):
    """leg_e_orbs() against its docstring."""
    g = gen_tutorial

    def orb(self):
        orbs = self.g.leg_e_orbs()
        self.assertEqual(len(orbs), 1)
        return orbs[0]

    def d_centre(self):
        return next(p for p in self.g.PILLARS if p["name"] == "pillar_d")["center"]

    def test_one_sphere_of_orb_r_at_orb_xy_and_orb_z(self):
        g = self.g
        o = self.orb()
        self.assertEqual(o["kind"], "sphere")
        self.assertAlmostEqual(o["radius_mm"], g.mm(g.ORB_R), delta=1)
        for got, want in zip(o["center_mm"], (g.ORB_XY[0], g.ORB_XY[1], g.ORB_Z)):
            self.assertAlmostEqual(got, g.mm(want), delta=1)
        self.assertIn(o, g.structures())

    def test_the_orb_lies_four_metres_west_of_d_midway_to_the_roofs_south_edge(self):
        g = self.g
        dx, dy = self.d_centre()
        cx, cy, _ = self.orb()["center_mm"]
        self.assertAlmostEqual(cx, g.mm(dx - 4.0), delta=1)
        self.assertAlmostEqual(cy, g.mm((dy - g.ROOF_HALF_Y) / 2.0), delta=1)

    def test_the_orbs_surface_lies_orb_reach_from_the_hand_over_ds_centre(self):
        g = self.g
        dx, dy = self.d_centre()
        o = self.orb()
        hand = (g.mm(dx), g.mm(dy), g.mm(g.TOP_Z + g.ORB_HAND_H))
        self.assertAlmostEqual(math.dist(hand, o["center_mm"]) - o["radius_mm"],
                               g.mm(g.ORB_REACH), delta=1)
        self.assertGreater(o["center_mm"][2], g.mm(g.TOP_Z))


class GenTutorialSignTest(unittest.TestCase):
    """signs()' course letters against its docstring."""
    g = gen_tutorial

    def letter(self, text):
        found = [s for s in self.g.signs() if s.get("text") == text]
        self.assertEqual(len(found), 1, text)
        return found[0]

    def bottom(self, s):
        return s["position_mm"][2] - s["height_mm"] / 2

    def test_bs_letter_stands_above_its_tube(self):
        self.assertGreater(self.bottom(self.letter("B")), self.g.mm(self.g.TUBE_TOP))

    def test_as_letter_bottom_is_letter_a_bottom(self):
        self.assertAlmostEqual(self.bottom(self.letter("A")), self.g.mm(self.g.LETTER_A_BOTTOM),
                               delta=1)

    def test_c_and_d_letters_stand_above_their_stoppers(self):
        g = self.g
        by_name = {p["name"]: p for p in g.PILLARS}
        for text, name in (("C", "pillar_c"), ("D", "pillar_d")):
            self.assertGreater(self.bottom(self.letter(text)),
                               g.mm(g.TOP_Z + by_name[name]["stopper_h"]), text)


class GenTutorialPadTest(unittest.TestCase):
    """rubber_pads() against its docstring."""
    g = gen_tutorial

    def test_one_box_per_pad_topped_pad_lift_above_the_terrain_pad(self):
        g = self.g
        pads = g.rubber_pads()
        self.assertEqual(len(pads), len(g.PAD_XS))
        top_mm = g.mm(g.LOWLAND_Z + g.PAD_H + g.PAD_LIFT)
        for px, rec in zip(g.PAD_XS, pads):
            self.assertEqual(rec["kind"], "box")
            cx, cy, cz = rec["center_mm"]
            hx, hy, hz = rec["half_mm"]
            self.assertAlmostEqual(cx, g.mm(px), delta=1)
            self.assertAlmostEqual(cy, g.mm(-g.Y_N), delta=1)
            self.assertAlmostEqual(hx, g.mm(g.PAD_HALF_X), delta=1)
            self.assertAlmostEqual(hy, g.mm(g.PAD_HALF_Y), delta=1)
            self.assertAlmostEqual(cz + hz, top_mm, delta=1)
            self.assertLess(cz - hz, g.mm(g.LOWLAND_Z - g.BAND_RIPPLE))
            self.assertIn(rec, g.structures())
            steps = 12
            for i in range(steps + 1):
                for j in range(steps + 1):
                    x = (cx - hx + 2 * hx * i / steps) / 1000.0
                    y = (cy - hy + 2 * hy * j / steps) / 1000.0
                    self.assertGreater(cz + hz, g.mm(g.terrain_m(x, y)), (x, y))

    def test_the_terrain_pad_top_matches_the_box_top(self):
        g = self.g
        for px in g.PAD_XS:
            self.assertAlmostEqual(g.terrain_m(px, -g.Y_N), g.LOWLAND_Z + g.PAD_H)

    def test_pads_carry_no_style_and_draw_in_the_default_grey(self):
        for rec in self.g.rubber_pads():
            for key in ("fill_color", "grid_color", "outline_color"):
                self.assertNotIn(key, rec)


class GenTutorialSpawnOrderTest(unittest.TestCase):
    """spawn_zones() lists roof_edge before roof, whose polygon holds roof_edge's disc."""
    g = gen_tutorial

    def test_roof_edge_comes_before_the_roof_that_holds_it(self):
        g = self.g
        zones = g.zones()
        names = [z["name"] for z in zones]
        spawns = g.spawn_zones(zones)
        order = [names[s["zone"]] for s in spawns]
        self.assertLess(order.index("roof_edge"), order.index("roof"))
        roof = spawns[order.index("roof")]
        pts = [(p[0], p[1]) for p in roof["points_mm"]]
        ex, ey = g.ROOF_EDGE_SPAWN
        for dx, dy in ((0, 0), (g.SPAWN_RADIUS, 0), (-g.SPAWN_RADIUS, 0), (0, g.SPAWN_RADIUS),
                       (0, -g.SPAWN_RADIUS)):
            self.assertTrue(inside_polygon(pts, g.mm(ex + dx), g.mm(ey + dy)), (dx, dy))


class GenTutorialStyleTest(unittest.TestCase):
    """The tunnel's structures, the crater wall and the spiral platforms share one grid colour,
    brighter than the tunnel's fill."""
    g = gen_tutorial

    def test_tunnel_structures_and_crater_wall_share_one_grid_brighter_than_their_fill(self):
        g = self.g
        records = (g.tunnel_walls() + [g.tunnel_roof()] + g.half_pipe() + g.tunnel_floor()[1:]
                   + g.crater_wall())
        grids = {tuple(r["grid_color"]) for r in records}
        fills = {tuple(r["fill_color"]) for r in records}
        self.assertEqual(len(grids), 1)
        self.assertEqual(len(fills), 1)
        grid, fill = next(iter(grids)), next(iter(fills))
        self.assertGreater(sum(grid[:3]), sum(fill[:3]))
        for r in g.spiral_platforms():
            self.assertEqual(tuple(r["grid_color"]), grid)


class GenTutorialRiverCanyonTest(unittest.TestCase):
    """strip_edges in general, river_path, river_floor_m, river_z, canyon_z and the baked river
    against their docstrings."""

    # Points spread over the map and round the crater, fixed so a failure reproduces.
    POINTS = [(-254.0 + 18.0 * math.cos(math.radians(a)), 224.0 + 18.0 * math.sin(math.radians(a)))
              for a in range(0, 360, 15)] + \
        [(float(x), float(y)) for x in range(-270, 271, 17) for y in range(-240, 241, 19)]

    def test_strip_edges_start_at_zero_end_at_cap_and_keep_the_slack_for_any_bend(self):
        g = gen_tutorial
        for bend_r, cap in ((0.0, g.R_OUT), (g.BEND_R, g.TUNNEL_HALF_W), (1.0, 4.0)):
            e = g.strip_edges(bend_r, cap)
            self.assertEqual(e[0], 0.0)
            self.assertEqual(e[-1], cap)
            slack = (bend_r + g.R_OUT) ** 2 - (bend_r + g.HALF_PIPE_R) ** 2
            for a, b in zip(e, e[1:]):
                self.assertGreater(b, a)
                if b < cap:
                    self.assertAlmostEqual(b * b - a * a, slack, 9)
                else:
                    self.assertLessEqual(b * b - a * a, slack + 1e-9)

    def test_tunnel_bend_strip_edges_are_unchanged(self):
        """The walkway strips beside the S keep the edges the dedicated bend helper produced."""
        expected = [0.0, 1.7578395831246945, 2.4859605789312105, 3.0446674695276656,
                    3.515679166249389, 3.930648801406709, 4.305810028322197, 4.6508063816933936,
                    4.971921157862421, 5.0]
        got = gen_tutorial.strip_edges(gen_tutorial.BEND_R, gen_tutorial.TUNNEL_HALF_W)
        self.assertEqual(len(got), len(expected))
        for a, b in zip(got, expected):
            self.assertAlmostEqual(a, b, 9)

    def test_river_path_starts_at_r0_and_ends_at_the_last_knot(self):
        g = gen_tutorial
        p = g.river_path()
        x0, y0 = p[0]
        cx, cy = g.CRATER_C
        self.assertAlmostEqual(math.hypot(x0 - cx, y0 - cy), g.R_FLANK + g.CELL_M, 9)
        self.assertAlmostEqual(math.degrees(math.atan2(y0 - cy, x0 - cx)), g.RIVER_START_DEG, 9)
        self.assertEqual(tuple(p[-1]), tuple(g.RIVER_KNOTS[-1]))

    @staticmethod
    def _length():
        p = gen_tutorial.river_path()
        return sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(p, p[1:]))

    @staticmethod
    def _point_at(s):
        p = gen_tutorial.river_path()
        for a, b in zip(p, p[1:]):
            seg = math.hypot(b[0] - a[0], b[1] - a[1])
            if s <= seg:
                t = s / seg
                return a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])
            s -= seg
        return p[-1]

    def test_river_floor_never_rises_downstream_and_ends_on_the_valley_floor(self):
        g = gen_tutorial
        length = self._length()
        prev = None
        s = 0.0
        while s <= length:
            f = g.river_floor_m(s)
            if prev is not None:
                self.assertLessEqual(f, prev + 1e-9, msg="s=%g" % s)
            prev = f
            s += 0.37
        self.assertAlmostEqual(g.river_floor_m(length), g.VALLEY_FLOOR_Z, 9)
        self.assertAlmostEqual(g.river_floor_m(length + 50.0), g.VALLEY_FLOOR_Z, 9)

    def test_river_floor_lies_a_depth_below_the_ground_or_on_the_valley_floor(self):
        g = gen_tutorial
        for s, f in g.river_floor_samples():
            x, y = self._point_at(s)
            if f > g.VALLEY_FLOOR_Z + 1e-9:
                self.assertLessEqual(f, g.pre_river_m(x, y) - g.RIVER_DEPTH + 1e-9,
                                     msg="s=%g" % s)
            else:
                self.assertAlmostEqual(f, g.VALLEY_FLOOR_Z, 9)

    def test_river_and_canyon_never_raise_z(self):
        g = gen_tutorial
        for x, y in self.POINTS:
            for z in (-60.0, -49.0, 0.0, 1.0, 20.0, 80.0, 130.0):
                self.assertLessEqual(g.river_z(x, y, z), z, msg="river %g %g %g" % (x, y, z))
                self.assertLessEqual(g.canyon_z(x, y, z), z, msg="canyon %g %g %g" % (x, y, z))

    def test_river_leaves_z_alone_beyond_its_wall_and_inside_the_flank(self):
        g = gen_tutorial
        cx, cy = g.CRATER_C
        checked_far = checked_crater = 0
        for x, y in self.POINTS:
            d, _ = g.river_nearest(x, y)
            near_crater = math.hypot(x - cx, y - cy) <= g.R_FLANK + g.CELL_M
            if d >= g.RIVER_FLAT_HALF + g.RIVER_WALL or near_crater:
                self.assertEqual(g.river_z(x, y, 55.5), 55.5, msg="%g %g" % (x, y))
                checked_far += not near_crater
                checked_crater += near_crater
        self.assertGreater(checked_far, 0)
        self.assertGreater(checked_crater, 0)

    def test_canyon_leaves_z_alone_west_of_the_valley(self):
        g = gen_tutorial
        for x, y in self.POINTS:
            if x < g.VALLEY_X[0]:
                self.assertEqual(g.canyon_z(x, y, 12.25), 12.25, msg="%g %g" % (x, y))

    @staticmethod
    def _baked_rows():
        return gen_tutorial.read_png16(os.path.join(HERE, "ubd_tutorial_layer2.png"))

    @staticmethod
    def _node_z(rows, ix, iy):
        g = gen_tutorial
        return (g.Z_ZERO_MM + rows[iy][ix] * g.Z_STEP_MM) / 1000.0

    def test_the_baked_river_bed_never_rises_downstream_by_more_than_a_quantum(self):
        """The top layer, bilinearly sampled every CELL_M along the river from R0 to its last
        knot."""
        g = gen_tutorial
        rows = self._baked_rows()
        q = g.Z_STEP_MM / 1000.0

        def baked(x, y):
            fx = x / g.CELL_M + (g.NX - 1) / 2
            fy = y / g.CELL_M + (g.NY - 1) / 2
            ix, iy = min(int(fx), g.NX - 2), min(int(fy), g.NY - 2)
            tx, ty = fx - ix, fy - iy
            south = self._node_z(rows, ix, iy) * (1 - tx) + self._node_z(rows, ix + 1, iy) * tx
            north = (self._node_z(rows, ix, iy + 1) * (1 - tx) +
                     self._node_z(rows, ix + 1, iy + 1) * tx)
            return south * (1 - ty) + north * ty

        length = self._length()
        prev = None
        s = 0.0
        samples = 0
        while s <= length + 1e-9:
            z = baked(*self._point_at(s))
            if prev is not None:
                self.assertLessEqual(z, prev + q + 1e-9, msg="s=%g" % s)
            prev = z
            s += g.CELL_M
            samples += 1
        self.assertGreater(samples, 10)

    def test_every_baked_sample_on_the_river_bed_lies_on_or_below_the_river_floor(self):
        """river_z: within RIVER_FLAT_HALF of the path and clear of the crater the surface is at
        most the river floor at the nearest point (one quantum of rounding), and that floor lies
        RIVER_DEPTH under the uncut ground or on the valley floor (river_floor_m)."""
        g = gen_tutorial
        rows = self._baked_rows()
        q = g.Z_STEP_MM / 1000.0
        cx, cy = g.CRATER_C
        checked = 0
        for iy in range(g.NY):
            for ix in range(g.NX):
                x, y = g.sample_x(ix), g.sample_y(iy)
                if math.hypot(x - cx, y - cy) <= g.R_FLANK + g.CELL_M:
                    continue
                d, s = g.river_nearest(x, y)
                if d >= g.RIVER_FLAT_HALF:
                    continue
                self.assertLessEqual(self._node_z(rows, ix, iy), g.river_floor_m(s) + q + 1e-9,
                                     msg="x=%g y=%g" % (x, y))
                checked += 1
        self.assertGreater(checked, 50)


def grid_samples():
    g = gen_tutorial
    return [(g.sample_x(ix), g.sample_y(iy)) for iy in range(g.NY) for ix in range(g.NX)]


def cavity_columns():
    """The sample x of every column with a cavity sample, west to east."""
    g = gen_tutorial
    return [g.sample_x(ix) for ix in range(g.NX) if g.in_cavity(g.sample_x(ix), g.Y_MID)]


def layers_at(x, y):
    return tuple(gen_tutorial.layer_m(k, x, y) for k in range(3))


def without_tunnel_samples(fn):
    """fn() with TUNNEL_CEILING_MIN raised past any terrain, so no cavity sample is a tunnel
    sample (is_tunnel), then restored."""
    g = gen_tutorial
    saved = g.TUNNEL_CEILING_MIN
    try:
        g.TUNNEL_CEILING_MIN = 1.0e6
        return fn()
    finally:
        g.TUNNEL_CEILING_MIN = saved


class GenTutorialLayerTest(unittest.TestCase):
    """layer_m's table, its layer order and the cavity's boundaries against the docstrings of
    layer_m, in_cavity and is_tunnel."""
    g = gen_tutorial

    def floor_and_ceiling(self):
        g = self.g
        return g.TUNNEL_FLOOR_Z - g.PIPE_DEPTH, g.TUNNEL_FLOOR_Z + g.TUNNEL_H

    def test_a_tunnel_sample_is_floor_ceiling_and_terrain(self):
        g = self.g
        f, c = self.floor_and_ceiling()
        checked = 0
        for x in cavity_columns():
            y = g.TUNNEL_Y0 + g.CELL_M
            while y <= g.Y_END - g.CELL_M:
                self.assertTrue(g.is_tunnel(x, y), (x, y))
                self.assertEqual(layers_at(x, y), (f, c, g.terrain_m(x, y)), (x, y))
                checked += 1
                y += g.CELL_M
        self.assertGreater(checked, 0)

    def test_the_south_lip_carries_the_terrain_one_row_north_on_layer_two(self):
        g = self.g
        f, c = self.floor_and_ceiling()
        y = g.TUNNEL_Y0
        for x in cavity_columns():
            self.assertTrue(g.in_cavity(x, y))
            self.assertFalse(g.is_tunnel(x, y))
            self.assertEqual(layers_at(x, y), (f, c, g.terrain_m(x, y + g.CELL_M)), x)

    def test_the_row_past_the_north_end_drops_only_layer_zero(self):
        g = self.g
        f, _ = self.floor_and_ceiling()
        y = g.Y_END
        for x in cavity_columns():
            self.assertTrue(g.in_cavity(x, y))
            self.assertFalse(g.is_tunnel(x, y))
            s = g.terrain_m(x, y)
            self.assertEqual(layers_at(x, y), (f, s, s), x)

    def test_a_sample_one_cell_beside_the_cavity_or_far_away_is_the_terrain_three_times(self):
        g = self.g
        cols = cavity_columns()
        for x in (cols[0] - g.CELL_M, cols[-1] + g.CELL_M):
            for y in (g.TUNNEL_Y0, g.Y_MID, g.Y_END):
                self.assertFalse(g.in_cavity(x, y), (x, y))
                s = g.terrain_m(x, y)
                self.assertEqual(layers_at(x, y), (s, s, s), (x, y))
        for x, y in ((60.0, 5.0), (-200.0, 0.0), (g.TUNNEL_X, g.TUNNEL_Y0 - 20.0)):
            s = g.terrain_m(x, y)
            self.assertEqual(layers_at(x, y), (s, s, s), (x, y))

    def test_over_the_whole_grid_the_layers_are_ordered_and_the_terrain_outside_the_cavity(self):
        g = self.g
        for x, y in grid_samples():
            l0, l1, l2 = layers_at(x, y)
            self.assertLessEqual(l0, l1, (x, y))
            self.assertLessEqual(l1, l2, (x, y))
            if not g.in_cavity(x, y):
                s = g.terrain_m(x, y)
                self.assertEqual((l0, l1, l2), (s, s, s), (x, y))

    def test_the_cavity_reaches_one_cell_beside_the_tunnel_and_no_further(self):
        g = self.g
        w = g.TUNNEL_HALF_W + g.CELL_M
        for side in (-1.0, 1.0):
            self.assertTrue(g.in_cavity(g.TUNNEL_X + side * w, g.Y_MID), side)
            self.assertFalse(g.in_cavity(g.TUNNEL_X + side * (w + g.CELL_M), g.Y_MID), side)

    def test_the_first_and_last_cavity_rows_are_the_only_ones_without_tunnel(self):
        g = self.g
        ys = [g.sample_y(iy) for iy in range(g.NY)]
        for x in cavity_columns():
            rows = [y for y in ys if g.in_cavity(x, y)]
            plain = [y for y in rows if not g.is_tunnel(x, y)]
            self.assertEqual(plain, [g.TUNNEL_Y0, g.Y_END], x)


class GenTutorialRoofTest(unittest.TestCase):
    """tunnel_roof, regions, build, structures and layout_error against their docstrings."""
    g = gen_tutorial

    def test_the_roof_is_a_solid_layer_gap_rectangle_on_layer_one_from_the_named_constants(self):
        g = self.g
        r = g.tunnel_roof()
        self.assertEqual(r["shape"], "polygon")
        self.assertEqual(r["sign"], "solid")
        self.assertEqual(r["extent"], "layer_gap")
        self.assertEqual(r["base_layer"], 1)
        hw = g.TUNNEL_HALF_W + 2 * g.CELL_M - 1.0
        x0, x1 = g.mm(g.TUNNEL_X - hw), g.mm(g.TUNNEL_X + hw)
        y0, y1 = g.mm(g.TUNNEL_Y0), g.mm(g.Y_END - g.CELL_M)
        self.assertEqual([list(p) for p in r["points_mm"]],
                         [[x0, y0], [x1, y0], [x1, y1], [x0, y1]])
        for key, value in g.TUNNEL_STYLE.items():
            self.assertEqual(r[key], value, key)

    def test_regions_are_the_crater_wall_then_the_platforms_then_the_roof(self):
        g = self.g
        self.assertEqual(g.regions(), g.crater_wall() + g.spiral_platforms() + [g.tunnel_roof()])

    def roof_box(self):
        (x0, y0), _, (x1, y1), _ = self.g.tunnel_roof()["points_mm"]
        return x0, x1, y0, y1

    def test_every_tunnel_sample_lies_inside_or_on_the_roof(self):
        g = self.g
        x0, x1, y0, y1 = self.roof_box()
        found = 0
        for x, y in grid_samples():
            if g.is_tunnel(x, y):
                found += 1
                self.assertTrue(x0 <= g.mm(x) <= x1 and y0 <= g.mm(y) <= y1, (x, y))
        self.assertGreater(found, 0)

    def test_every_sample_strictly_inside_the_roof_is_cavity_or_one_cell_beside_it(self):
        g = self.g
        x0, x1, y0, y1 = self.roof_box()
        cols = cavity_columns()
        beside = {cols[0] - g.CELL_M, cols[-1] + g.CELL_M}
        inside = 0
        for x, y in grid_samples():
            if x0 < g.mm(x) < x1 and y0 < g.mm(y) < y1:
                inside += 1
                self.assertTrue(g.in_cavity(x, y) or x in beside, (x, y))
        self.assertGreater(inside, 0)

    def test_build_bounds_and_styles_layer_one_alone_and_has_no_kind_mask(self):
        g = self.g
        manifest = json.loads(g.build()["ubd_tutorial.json"])
        layers = manifest["layers"]
        self.assertEqual([layer["heightmap"] for layer in layers],
                         ["ubd_tutorial_layer0.png", "ubd_tutorial_layer1.png", "ubd_tutorial_layer2.png"])
        self.assertIs(layers[1].get("bounded"), True)
        self.assertEqual(layers[1]["fill_color"], g.TUNNEL_STYLE["fill_color"])
        self.assertEqual(layers[1]["grid_color"], g.TUNNEL_STYLE["grid_color"])
        for i in (0, 2):
            self.assertFalse(layers[i].get("bounded", False), i)
            self.assertNotEqual(layers[i].get("fill_color"), g.TUNNEL_STYLE["fill_color"], i)
            self.assertNotEqual(layers[i].get("grid_color"), g.TUNNEL_STYLE["grid_color"], i)
        self.assertNotIn("kind_mask", json.dumps(manifest))

    def test_no_box_spans_the_south_mouth_above_the_ceiling(self):
        g = self.g
        ceiling = g.mm(g.TUNNEL_FLOOR_Z + g.TUNNEL_H)
        mouth_x0, mouth_x1 = g.mm(g.TUNNEL_X - g.TUNNEL_HALF_W), g.mm(g.TUNNEL_X + g.TUNNEL_HALF_W)
        row_y0, row_y1 = g.mm(g.TUNNEL_Y0), g.mm(g.TUNNEL_Y0 + g.CELL_M)
        boxes = 0
        for b in g.structures():
            if b.get("kind") != "box":
                continue
            boxes += 1
            (cx, cy, cz), (hx, hy, hz) = b["center_mm"], b["half_mm"]
            spans = cx - hx <= mouth_x0 and cx + hx >= mouth_x1
            in_row = cy + hy > row_y0 and cy - hy < row_y1
            above = cz - hz >= ceiling - 1
            self.assertFalse(spans and in_row and above, b)
        self.assertGreater(boxes, 0)

    def test_layout_error_is_none_for_the_shipped_layout(self):
        self.assertIsNone(self.g.layout_error())

    def test_layout_error_names_a_cavity_column_without_its_tunnel_rows(self):
        error = without_tunnel_samples(self.g.layout_error)
        self.assertIsInstance(error, str)
        self.assertTrue(error)


DRIVER = """import sys
here = sys.argv[1]
sys.path.insert(0, here)
sys.argv = [here + '/gen_tutorial.py'] + sys.argv[2:]
import gen_tutorial
gen_tutorial.TUNNEL_CEILING_MIN = 1.0e6
sys.exit(gen_tutorial.main())
"""


class GenTutorialLayoutFaultTest(unittest.TestCase):
    """The module docstring: either way the script exits 1 without writing, naming the fault,
    when layout_error finds one."""

    def setUp(self):
        self.dir = tempfile.mkdtemp()
        shutil.copy(SCRIPT, os.path.join(self.dir, "gen_tutorial.py"))

    def tearDown(self):
        shutil.rmtree(self.dir)

    def faulty(self, *args):
        return subprocess.run([sys.executable, "-c", DRIVER, self.dir, *args],
                              capture_output=True, text=True, check=False)

    def expect_exit_one_naming_the_fault_without_writing(self, *args):
        result = self.faulty(*args)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(without_tunnel_samples(gen_tutorial.layout_error), result.stdout)
        for name in OUTPUTS:
            self.assertFalse(os.path.exists(os.path.join(self.dir, name)), name)

    def test_a_plain_run_exits_one_naming_the_fault_without_writing(self):
        self.expect_exit_one_naming_the_fault_without_writing()

    def test_check_exits_one_naming_the_fault_without_writing(self):
        self.expect_exit_one_naming_the_fault_without_writing("--check")


def clear_caches(g):
    for v in vars(g).values():
        if hasattr(v, "cache_clear"):
            v.cache_clear()


class GenTutorialSwSiteTest(unittest.TestCase):
    """pre_river_m's SW site clause and sw_building's carving roof against their docstrings."""

    @classmethod
    def setUpClass(cls):
        g = gen_tutorial
        cls.xs = [g.sample_x(i) for i in range(g.NX)]
        cls.ys = [g.sample_y(i) for i in range(g.NY)]
        samples = cls.line_and_beyond(g)
        saved = g.SW_SITE_X_MAX
        g.SW_SITE_X_MAX = -1e9
        clear_caches(g)
        try:
            cls.without = {(x, y): g.pre_river_m(x, y) for x, y in samples}
        finally:
            g.SW_SITE_X_MAX = saved
            clear_caches(g)

    @classmethod
    def line_and_beyond(cls, g):
        north = [(x, y) for x in cls.xs if x <= g.SW_SITE_X_MAX
                 for y in (g.SW_SITE_Y_MAX, g.SW_SITE_Y_MAX + g.CELL_M)]
        east = [(x, y) for y in cls.ys if y <= g.SW_SITE_Y_MAX
                for x in (g.SW_SITE_X_MAX, g.SW_SITE_X_MAX + g.CELL_M)]
        return north + east

    def test_interior_is_lowland_up_to_one_cell_inside_each_line_and_at_the_corner(self):
        g = gen_tutorial
        for x in self.xs:
            for y in self.ys:
                if x < g.SW_SITE_X_MAX and y < g.SW_SITE_Y_MAX:
                    self.assertEqual(g.pre_river_m(x, y), g.LOWLAND_Z, (x, y))
        inner_x = g.SW_SITE_X_MAX - g.CELL_M
        inner_y = g.SW_SITE_Y_MAX - g.CELL_M
        self.assertIn(inner_x, self.xs)
        self.assertIn(inner_y, self.ys)
        self.assertEqual(g.pre_river_m(self.xs[0], self.ys[0]), g.LOWLAND_Z)
        self.assertEqual(g.pre_river_m(inner_x, inner_y), g.LOWLAND_Z)

    def check_line(self, samples):
        g = gen_tutorial
        kept = raised = 0
        for x, y in samples:
            z = g.pre_river_m(x, y)
            self.assertGreaterEqual(z, g.LOWLAND_Z, (x, y))
            before = self.without[(x, y)]
            if before >= g.LOWLAND_Z:
                self.assertEqual(z, before, (x, y))
                kept += before > g.LOWLAND_Z
            else:
                self.assertEqual(z, g.LOWLAND_Z, (x, y))
                raised += 1
        self.assertGreater(kept, 0)
        self.assertGreater(raised, 0)

    def test_north_line_keeps_the_surface_so_far_raised_to_lowland(self):
        g = gen_tutorial
        self.assertIn(g.SW_SITE_Y_MAX, self.ys)
        self.check_line([(x, g.SW_SITE_Y_MAX) for x in self.xs if x <= g.SW_SITE_X_MAX])

    def test_east_line_keeps_the_surface_so_far_raised_to_lowland(self):
        g = gen_tutorial
        self.assertIn(g.SW_SITE_X_MAX, self.xs)
        self.check_line([(g.SW_SITE_X_MAX, y) for y in self.ys if y <= g.SW_SITE_Y_MAX])

    def test_one_cell_beyond_each_line_is_unchanged_by_the_site(self):
        g = gen_tutorial
        for x, y in self.without:
            if x > g.SW_SITE_X_MAX or y > g.SW_SITE_Y_MAX:
                self.assertEqual(g.pre_river_m(x, y), self.without[(x, y)], (x, y))

    def test_only_the_roof_carves_from_lowland_over_the_site(self):
        g = gen_tutorial
        carving = [p for p in g.sw_building() if p.get("carve_terrain")]
        self.assertEqual(len(carving), 1)
        roof = carving[0]
        self.assertEqual(roof["kind"], "box")
        c, h = roof["center_mm"], roof["half_mm"]
        self.assertEqual(c[0] - h[0], g.mm(self.xs[0]))
        self.assertEqual(c[0] + h[0], g.mm(g.SW_SITE_X_MAX))
        self.assertEqual(c[1] - h[1], g.mm(self.ys[0]))
        self.assertEqual(c[1] + h[1], g.mm(g.SW_SITE_Y_MAX))
        self.assertEqual(c[2] + h[2], g.mm(g.SW_ROOF_Z))
        self.assertEqual(c[2] - h[2] + roof["carve_bottom_mm"], g.mm(g.LOWLAND_Z))


class GenTutorialBeltTest(unittest.TestCase):
    """belt_z against its docstring: BELT_Z plus the undulation for x <= BELT_X_MAX and
    y <= BELT_HALF_Y with no fall to the south, falling to base_z over BELT_FALL to the north and
    to the east; and the bake on the SW site's north line."""

    def full(self, x, y):
        g = gen_tutorial
        return g.BELT_Z + g.undulation(x, y)

    def test_full_height_over_the_whole_plateau_including_far_south(self):
        g = gen_tutorial
        for x in (g.BELT_X_MAX - 60.0, g.BELT_X_MAX - 7.0, g.BELT_X_MAX):
            for y in (g.BELT_HALF_Y, 0.0, g.SW_SITE_Y_MAX, g.SW_SITE_Y_MAX - 1.0,
                      g.SW_SITE_Y_MAX - 40.0):
                self.assertAlmostEqual(g.belt_z(x, y), self.full(x, y), msg=(x, y))

    def assert_falls_between(self, x, y):
        g = gen_tutorial
        lo, hi = sorted((g.base_z(x, y), self.full(x, y)))
        z = g.belt_z(x, y)
        self.assertGreater(z, lo, (x, y))
        self.assertLess(z, hi, (x, y))

    def test_north_fall_band_lies_between_base_and_belt_and_descends_northward(self):
        g = gen_tutorial
        x = g.BELT_X_MAX - 10.0
        ys = [g.BELT_HALF_Y + g.BELT_FALL * f for f in (0.25, 0.5, 0.75)]
        for y in ys:
            self.assert_falls_between(x, y)
        ws = [(g.belt_z(x, y) - g.base_z(x, y)) / (self.full(x, y) - g.base_z(x, y)) for y in ys]
        self.assertGreater(ws[0], ws[1])
        self.assertGreater(ws[1], ws[2])

    def test_east_fall_band_lies_between_base_and_belt_and_descends_eastward(self):
        g = gen_tutorial
        y = 0.0
        xs = [g.BELT_X_MAX + g.BELT_FALL * f for f in (0.25, 0.5, 0.75)]
        for x in xs:
            self.assert_falls_between(x, y)
        ws = [(g.belt_z(x, y) - g.base_z(x, y)) / (self.full(x, y) - g.base_z(x, y)) for x in xs]
        self.assertGreater(ws[0], ws[1])
        self.assertGreater(ws[1], ws[2])

    def test_beyond_the_falls_it_is_base_z(self):
        g = gen_tutorial
        far_n = g.BELT_HALF_Y + g.BELT_FALL
        far_e = g.BELT_X_MAX + g.BELT_FALL
        for x, y in ((g.BELT_X_MAX - 10.0, far_n), (g.BELT_X_MAX - 10.0, far_n + 20.0),
                     (far_e, 0.0), (far_e + 20.0, g.SW_SITE_Y_MAX), (far_e, far_n),
                     (far_e + 5.0, far_n + 5.0)):
            self.assertAlmostEqual(g.belt_z(x, y), g.base_z(x, y), msg=(x, y))

    def test_bake_on_the_sw_north_line_keeps_the_belt_and_one_row_south_is_lowland(self):
        """Smoke: build() equals the files on disk; on the SW site's north line the surface for
        x <= BELT_X_MAX is at least BELT_Z minus the undulation's 3 m, one row south LOWLAND_Z."""
        g = gen_tutorial
        outputs = g.build()
        for name in OUTPUTS:
            with open(os.path.join(HERE, name), "rb") as f:
                self.assertEqual(outputs[name], f.read(), name)
        rows = g.read_png16(os.path.join(HERE, "ubd_tutorial_layer2.png"))
        iy = next(i for i in range(g.NY) if g.sample_y(i) == g.SW_SITE_Y_MAX)
        step_m = g.Z_STEP_MM / 1000.0
        checked = 0
        for ix in range(g.NX):
            x = g.sample_x(ix)
            if x > g.BELT_X_MAX:
                continue
            north = (g.Z_ZERO_MM + rows[iy][ix] * g.Z_STEP_MM) / 1000.0
            south = (g.Z_ZERO_MM + rows[iy - 1][ix] * g.Z_STEP_MM) / 1000.0
            self.assertGreaterEqual(north, g.BELT_Z - 3.0 - step_m, "x=%g" % x)
            self.assertAlmostEqual(south, g.LOWLAND_Z, delta=step_m, msg="x=%g" % x)
            checked += 1
        self.assertGreater(checked, 0)


if __name__ == "__main__":
    unittest.main()
