# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for make_logo.py, written from its module and function docstrings."""

import math
import os
import re
import subprocess
import sys
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_logo as m  # noqa: E402

SVG = "{http://www.w3.org/2000/svg}"

LETTERS = "onubdU"
PIECES = {"o": 1, "b": 2, "d": 2, "n": 3, "u": 3, "U": 3}
PAIRS = (("o", "b"), ("o", "u"), ("b", "n1"), ("u", "n2"), ("n1", "U"), ("n2", "d"))


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def min_dist(a, b):
    return min(dist(p, q) for p in a for q in b)


def placed():
    """Centre-line samples of each placed shield letter, keyed by LETTER_NAMES."""
    return {name: m.glyph_points(letter, tf)
            for name, (letter, tf) in zip(m.LETTER_NAMES, m.shield_layout())}


def inside(pt, poly):
    """Even-odd ray cast: whether pt lies inside the closed polygon poly."""
    x, y = pt
    hit = False
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
            hit = not hit
    return hit


def ids(text):
    return [e.get("id") for e in ET.fromstring(text).iter() if e.get("id") is not None]


def all_svgs():
    out = {"logo-": m.svg(True), "mark-": m.svg(False), "word-": m.word_svg()}
    for n in m.ICON_NAMES:
        out[f"icon-{n}-"] = m.icon_svg(n)
    return out


class LetterCentresTest(unittest.TestCase):
    def test_keys_are_the_letter_names(self):
        self.assertEqual(set(m.letter_centres()), set(m.LETTER_NAMES))

    def test_mirror_pairs_share_y_and_are_symmetric_about_the_axis(self):
        c = m.letter_centres()
        cx = m.shield_geometry()["cx"]
        for a, b in (("b", "u"), ("n1", "n2"), ("U", "d")):
            self.assertAlmostEqual(c[a][1], c[b][1], delta=1e-9, msg=(a, b))
            self.assertAlmostEqual(cx - c[a][0], c[b][0] - cx, delta=1e-9, msg=(a, b))

    def test_u_turn_is_minus_b_turn(self):
        c = m.letter_centres()
        self.assertAlmostEqual(c["u"][2], -c["b"][2], delta=1e-9)

    def test_o_is_the_lowest_centre(self):
        c = m.letter_centres()
        for name in m.LETTER_NAMES:
            if name != "o":
                self.assertGreater(c["o"][1], c[name][1], name)

    def test_capital_u_and_d_bowls_are_level_and_equal(self):
        c = m.letter_centres()
        self.assertEqual(c["U"][1], c["d"][1])
        self.assertEqual(m.CAP_W, m.W)


class SpacingTest(unittest.TestCase):
    def test_spacing_contract(self):
        pts = placed()
        gaps = {p: min_dist(pts[p[0]], pts[p[1]]) - m.STROKE for p in PAIRS}
        for p, g in gaps.items():
            self.assertGreaterEqual(g, 5.5, p)
        vals = list(gaps.values())
        self.assertLessEqual((max(vals) - min(vals)) / (sum(vals) / len(vals)), 0.40)
        self.assertGreaterEqual(gaps[("o", "u")] / gaps[("o", "b")], 0.72)


class GlyphPointsTest(unittest.TestCase):
    def test_every_letter_is_sampled_densely(self):
        for letter in LETTERS:
            pts = m.glyph_points(letter, "translate(10 20) rotate(30)")
            self.assertTrue(pts, letter)
            steps = [dist(a, b) for a, b in zip(pts, pts[1:])]
            jumps = sum(1 for s in steps if s > 0.5 + 1e-9)
            # Only the jumps between pieces may exceed the sample spacing.
            self.assertLessEqual(jumps, PIECES[letter] - 1, letter)

    def test_malformed_transform_raises_value_error(self):
        with self.assertRaises(ValueError):
            m.glyph_points("o", "rotate(30) translate(1 2)")

    def test_unknown_letter_raises_key_error(self):
        with self.assertRaises(KeyError):
            m.glyph_points("x", "translate(0 0) rotate(0)")

    def test_identity_o_is_a_circle_of_radius_r(self):
        for p in m.glyph_points("o", "translate(0 0) rotate(0)"):
            self.assertAlmostEqual(dist(p, (m.R, -m.R)), m.R, delta=1e-6)


class CapUSpikesTest(unittest.TestCase):
    def setUp(self):
        self.s = m.cap_u_spikes()
        c = m.letter_centres()
        self.db = (c["b"][0] - c["d"][0], c["b"][1] - c["d"][1])
        self.D = math.hypot(*self.db)

    def angle_to_db(self, v):
        a = math.degrees(math.atan2(v[1], v[0]) - math.atan2(self.db[1], self.db[0]))
        return abs((a + 90) % 180 - 90)  # between lines, either direction

    def test_axis_is_parallel_to_d_to_b(self):
        s = self.s
        # The documented base centre: the midpoint of base_l_low and base_l_high.
        base = ((s["base_l_low"][0] + s["base_l_high"][0]) / 2,
                (s["base_l_low"][1] + s["base_l_high"][1]) / 2)
        axis = (base[0] - s["corner"][0], base[1] - s["corner"][1])
        self.assertLess(self.angle_to_db(axis), 0.5)

    def test_documented_points(self):
        self.assertAlmostEqual(self.s["base_l_low"][0], m.STROKE / 2, delta=1e-9)
        self.assertAlmostEqual(self.s["base_l_low"][1], -m.CAP_W / 2, delta=1e-9)
        self.assertAlmostEqual(self.s["corner"][0], m.CAP_W + m.STROKE / 2, delta=1e-9)

    def test_apex_gap_fraction_matches_stem_tip_fraction(self):
        s = self.s
        cos = math.cos(math.radians(self.angle_to_db((1, 0))))
        axis_len = (m.CAP_W - m.STROKE) / cos
        frac = dist(s["apex_r"], s["apex_l"]) / axis_len
        want = (self.D - 2 * (m.ASCENDER - m.R + m.STROKE / 2)) / self.D
        self.assertAlmostEqual(frac, want, delta=0.01)

    def test_apexes_lie_between_the_inner_sides(self):
        for key in ("apex_l", "apex_r"):
            self.assertGreater(self.s[key][0], m.STROKE / 2, key)
            self.assertLess(self.s[key][0], m.CAP_W - m.STROKE / 2, key)

    def test_right_leg_ends_below_the_left_leg_top(self):
        self.assertGreater(self.s["corner"][1], -m.CAP_LEFT)


class ShieldTest(unittest.TestCase):
    def setUp(self):
        self.g = m.shield_geometry()
        self.outline = m.shield_outline_points()
        self.letters = [p for pts in placed().values() for p in pts]

    def clearance(self, tag):
        part = [(x, y) for x, y, t in self.outline if t == tag]
        self.assertTrue(part, tag)
        return min_dist(part, self.letters) - m.STROKE / 2

    def test_ordering(self):
        g = self.g
        self.assertLess(g["left"], g["right"])
        self.assertLess(g["top_left"], g["side_end"])
        self.assertLess(g["side_end"], g["tip"])

    def test_outline_is_one_dense_closed_walk(self):
        self.assertLessEqual({t for *_, t in self.outline}, {"top", "side", "bottom"})
        pts = [(x, y) for x, y, _ in self.outline]
        for a, b in zip(pts, pts[1:] + pts[:1]):
            self.assertLessEqual(dist(a, b), 0.5 + 1e-9, (a, b))

    def test_sides_end_at_the_letter_path_circle_centre(self):
        centre_y = m.PATH_BOTTOM_Y - (m.PATH_RIGHT_X - m.PATH_LEFT_X) / 2
        self.assertAlmostEqual(self.g["side_end"], centre_y, delta=1e-9)

    def test_side_margin(self):
        self.assertAlmostEqual(self.clearance("side"), m.SHIELD_MARGIN, delta=0.25)

    def test_bottom_clearance(self):
        self.assertAlmostEqual(self.clearance("bottom"), m.SHIELD_MARGIN, delta=0.25)

    def test_lettering_is_inside_the_outline(self):
        poly = [(x, y) for x, y, _ in self.outline]
        for p in self.letters:
            self.assertTrue(inside(p, poly), p)

    def test_top_edge_gap_above_capital_u_left_leg(self):
        # U is upright with its bowl centre on its letter centre; in letter space the left
        # leg's centre line is x = 0, the bowl centre (CAP_W/2, -CAP_W/2), the leg top -CAP_LEFT.
        ux, uy, _ = m.letter_centres()["U"]
        lx, ly = ux - m.CAP_W / 2, uy + m.CAP_W / 2 - m.CAP_LEFT
        top = min((p for p in self.outline if p[2] == "top"), key=lambda p: abs(p[0] - lx))
        self.assertAlmostEqual(ly - top[1], m.SHIELD_TOP_GAP, delta=0.5)


class SvgTest(unittest.TestCase):
    def test_word_and_icons_are_hidden_from_assistive_tech(self):
        for text in [m.word_svg()] + [m.icon_svg(n) for n in m.ICON_NAMES]:
            root = ET.fromstring(text)
            self.assertEqual(root.get("aria-hidden"), "true")
            self.assertIsNone(root.get("aria-label"))

    def test_logo_and_mark_are_labelled_images(self):
        for with_word in (True, False):
            root = ET.fromstring(m.svg(with_word))
            self.assertEqual(root.get("role"), "img")
            self.assertEqual(root.get("aria-label"), "unbound")

    def test_ids_unique_prefixed_and_disjoint(self):
        seen = set()
        for prefix, text in all_svgs().items():
            got = ids(text)
            self.assertEqual(len(got), len(set(got)), prefix)
            for i in got:
                self.assertTrue(i.startswith(prefix), (prefix, i))
            self.assertFalse(seen & set(got), prefix)
            seen |= set(got)

    def test_icons_use_current_color_and_their_viewbox(self):
        for n in m.ICON_NAMES:
            text = m.icon_svg(n)
            self.assertIn("currentColor", text, n)
            self.assertEqual(ET.fromstring(text).get("viewBox"), "-24 -24 48 48", n)

    def test_record_ring_is_current_color_and_dot_is_accent_through_its_own_mask(self):
        root = ET.fromstring(m.icon_svg("record"))
        fills = {r.get("mask"): r.get("fill") for r in root.iter(f"{SVG}rect")}
        self.assertEqual(fills.get("url(#icon-record-m)"), "currentColor")
        self.assertEqual(fills.get("url(#icon-record-am)"), m.ICON_ACCENT_FILL)
        self.assertEqual(m.ICON_ACCENT_FILL, "#e05555")
        # Mask ids "icon-<name>-m" and "icon-<name>-am" are documented in icon_svg.
        mask_ids = {k.get("id") for k in root.iter(f"{SVG}mask")}
        self.assertIn("icon-record-am", mask_ids)
        self.assertIn("icon-record-m", mask_ids)

    def test_record_dot_is_round_at_the_origin_with_the_ring_stroke_widths(self):
        root = ET.fromstring(m.icon_svg("record"))
        masks = {k.get("id"): list(k.iter(f"{SVG}path")) for k in root.iter(f"{SVG}mask")}
        dot, ring = masks["icon-record-am"], masks["icon-record-m"]
        self.assertTrue(dot)
        for path in dot:
            self.assertEqual(path.get("stroke-linecap"), "round")
            for v in re.findall(r"-?[0-9.]+", path.get("d")):
                self.assertAlmostEqual(float(v), 0.0, delta=0.1, msg=path.get("d"))
        widths = lambda ps: {float(p.get("stroke-width")) for p in ps}  # noqa: E731
        self.assertEqual(widths(dot), widths(ring))

    def test_only_record_has_an_accent_fill(self):
        for n in m.ICON_NAMES:
            text = m.icon_svg(n)
            has = m.ICON_ACCENT_FILL in text or f"icon-{n}-am" in text
            self.assertEqual(has, n == "record", n)

    def _loadouts_centre_line(self):
        """Sampled points of the one loadouts path in the mask and its end direction."""
        root = ET.fromstring(m.icon_svg("loadouts"))
        mask = next(k for k in root.iter(f"{SVG}mask") if k.get("id") == "icon-loadouts-m")
        paths = list(mask.iter(f"{SVG}path"))
        self.assertTrue(paths)
        ds = {p.get("d") for p in paths}
        self.assertEqual(len(ds), 1, "one centre line, drawn as outline and inner stroke")
        for path in paths:
            self.assertEqual(path.get("stroke-linecap"), "round")
        tokens = re.findall(r"[MLHVA]|-?\d+(?:\.\d+)?", ds.pop())
        self.assertEqual(tokens.count("M"), 1, "one subpath")
        points, cur, direction, i = [], None, None, 0
        while i < len(tokens):
            cmd = tokens[i]
            args = tokens[i + 1:]
            if cmd == "M":
                cur = (float(args[0]), float(args[1]))
                points.append(cur)
                i += 3
            elif cmd == "L":
                nxt = (float(args[0]), float(args[1]))
                direction = (nxt[0] - cur[0], nxt[1] - cur[1])
                cur = nxt
                points.append(cur)
                i += 3
            elif cmd == "A":
                rx, ry = float(args[0]), float(args[1])
                self.assertAlmostEqual(rx, ry, msg="circular arc")
                large, sweep = int(float(args[3])), int(float(args[4]))
                nxt = (float(args[5]), float(args[6]))
                mx, my = (cur[0] + nxt[0]) / 2, (cur[1] + nxt[1]) / 2
                dx, dy = nxt[0] - cur[0], nxt[1] - cur[1]
                half = math.hypot(dx, dy) / 2
                h = math.sqrt(max(rx * rx - half * half, 0.0))
                ux, uy = -dy / (2 * half), dx / (2 * half)
                sign = 1 if large != sweep else -1
                cx, cy = mx + sign * h * ux, my + sign * h * uy
                a0 = math.atan2(cur[1] - cy, cur[0] - cx)
                a1 = math.atan2(nxt[1] - cy, nxt[0] - cx)
                delta = a1 - a0
                if sweep and delta < 0:
                    delta += 2 * math.pi
                if not sweep and delta > 0:
                    delta -= 2 * math.pi
                for k in range(1, 65):
                    a = a0 + delta * k / 64
                    points.append((cx + rx * math.cos(a), cy + rx * math.sin(a)))
                s = 1 if sweep else -1
                direction = (-s * math.sin(a1), s * math.cos(a1))
                cur = nxt
                i += 8
            else:
                self.fail(f"unexpected path command {cmd}")
        return points, direction

    def test_loadouts_is_one_round_capped_path_from_top_to_bottom(self):
        points, _ = self._loadouts_centre_line()
        self.assertAlmostEqual(points[0][1], -15, places=6)
        self.assertAlmostEqual(min(y for _, y in points), -15, places=6)
        self.assertAlmostEqual(max(y for _, y in points), 15, places=6)

    def test_loadouts_starts_with_a_vertical_stem(self):
        points, _ = self._loadouts_centre_line()
        self.assertAlmostEqual(points[1][0], points[0][0], places=6)
        self.assertGreater(points[1][1], points[0][1])

    def test_loadouts_foot_ends_at_the_bottom_pointing_right(self):
        points, direction = self._loadouts_centre_line()
        self.assertAlmostEqual(points[-1][1], 15, places=6)
        self.assertGreater(direction[0], 0)
        self.assertAlmostEqual(direction[1] / math.hypot(*direction), 0, places=6)

    def test_loadouts_centre_line_bbox_is_centred_on_x_zero(self):
        points, _ = self._loadouts_centre_line()
        xs = [x for x, _ in points]
        self.assertAlmostEqual(min(xs) + max(xs), 0, places=6)

    def _map_centre_lines(self):
        """The map icon's mask paths, each drawn once as outline and once as inner stroke, as
        distinct lists of absolute points."""
        root = ET.fromstring(m.icon_svg("map"))
        mask = next(k for k in root.iter(f"{SVG}mask") if k.get("id") == "icon-map-m")
        lines = []
        for d in dict.fromkeys(p.get("d") for p in mask.iter(f"{SVG}path")):
            self.assertRegex(d, r"^[ML\d\s.,-]+Z?$", "absolute straight lines only")
            v = [float(x) for x in re.findall(r"-?\d+(?:\.\d+)?", d)]
            lines.append(list(zip(v[::2], v[1::2])))
        self.assertTrue(lines)
        return lines

    def test_map_strokes_stay_inside_the_view_box(self):
        x0, y0, w, h = map(float, ET.fromstring(m.icon_svg("map")).get("viewBox").split())
        half = m.STROKE / 2
        for x, y in (p for line in self._map_centre_lines() for p in line):
            self.assertGreaterEqual(x, x0 + half)
            self.assertLessEqual(x, x0 + w - half)
            self.assertGreaterEqual(y, y0 + half)
            self.assertLessEqual(y, y0 + h - half)

    def test_map_is_a_centred_square_split_by_a_vertical_and_a_horizontal_line(self):
        lines = self._map_centre_lines()
        points = [p for line in lines for p in line]
        side = max(x for x, _ in points)
        self.assertGreater(side, 0)
        corners = {(sx * side, sy * side) for sx in (-1, 1) for sy in (-1, 1)}
        self.assertTrue(any(corners <= set(line) for line in lines), "square outline")
        ends = [set(line) for line in lines]
        self.assertIn({(0, -side), (0, side)}, ends, "vertical line through the origin")
        self.assertIn({(-side, 0), (side, 0)}, ends, "horizontal line through the origin")

    def test_unknown_icon_raises_key_error(self):
        with self.assertRaises(KeyError):
            m.icon_svg("home")


class OutputsTest(unittest.TestCase):
    def test_four_outputs_and_header_constants_in_order(self):
        out = m.outputs()
        self.assertEqual(len(out), 4)
        hpp = [t for p, t in out.items() if str(p).endswith("logo_svg.hpp")]
        self.assertEqual(len(hpp), 1)
        text = hpp[0]
        want = [("k_logo_svg", m.svg(True)), ("k_logo_mark_svg", m.svg(False)),
                ("k_logo_word_svg", m.word_svg())]
        want += [(f"k_icon_{n}_svg", m.icon_svg(n)) for n in m.ICON_NAMES]
        positions = [text.find(name) for name, _ in want]
        for (name, _), pos in zip(want, positions):
            self.assertGreaterEqual(pos, 0, name)
        self.assertEqual(positions, sorted(positions))
        for i, (name, body) in enumerate(want):
            end = positions[i + 1] if i + 1 < len(want) else len(text)
            self.assertIn(body.strip(), text[positions[i]:end], name)


def _inside(pt, poly):
    """Even-odd point-in-polygon test."""
    x, y = pt
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < x1 + (y - y1) * (x2 - x1) / (y2 - y1):
            inside = not inside
    return inside


class IconTest(unittest.TestCase):
    def test_cap_u_outline_is_closed_with_steps_within_sample_step(self):
        pts = m.cap_u_outline_points()
        for a, b in zip(pts, pts[1:] + pts[:1]):
            self.assertLessEqual(dist(a, b), m.SAMPLE_STEP + 1e-9)

    def test_cap_u_outline_bounding_box_as_documented(self):
        pts = m.cap_u_outline_points()
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        self.assertAlmostEqual(min(xs), -m.STROKE / 2, places=3)
        self.assertAlmostEqual(max(xs), m.CAP_W + m.STROKE / 2, places=3)
        self.assertAlmostEqual(min(ys), -m.CAP_LEFT - m.SHIELD_SLOPE * m.STROKE / 2, places=3)
        self.assertAlmostEqual(max(ys), m.STROKE / 2, places=3)

    def test_icon_layout_balances_and_keeps_clearances(self):
        lay = m.icon_layout()
        self.assertEqual(lay["scale"], m.ICON_U_SCALE)
        self.assertIn("baseline_y", lay)
        self.assertLessEqual(abs(lay["top_clear"] - lay["bottom_clear"]), 0.2)
        for k in ("top_clear", "bottom_clear", "side_clear"):
            self.assertGreaterEqual(lay[k], m.ICON_OUTLINE + m.ICON_GAP, k)

    def _icon_layout_with_gap(self, gap):
        # A fresh interpreter: the module caches derived geometry.
        code = ("import make_logo as m\n"
                "m.ICON_GAP = %r\n"
                "m.icon_layout()\n" % gap)
        here = os.path.dirname(os.path.abspath(__file__))
        env = dict(os.environ, PYTHONPATH=here)
        return subprocess.run([sys.executable, "-c", code], cwd=here, env=env,
                              capture_output=True, text=True)

    def test_icon_layout_exits_naming_icon_gap_when_no_placement_fits(self):
        res = self._icon_layout_with_gap(100.0)
        self.assertNotEqual(res.returncode, 0)
        self.assertNotIn("Traceback", res.stderr)
        self.assertIn("ICON_GAP", res.stdout + res.stderr)

    def test_icon_layout_gap_boundary_is_the_least_clearance_minus_outline(self):
        lay = m.icon_layout()
        least = min(lay["top_clear"], lay["bottom_clear"], lay["side_clear"]) - m.ICON_OUTLINE
        above = self._icon_layout_with_gap(least + 0.01)
        self.assertNotEqual(above.returncode, 0)
        self.assertIn("ICON_GAP", above.stdout + above.stderr)
        below = self._icon_layout_with_gap(least - 0.01)
        self.assertEqual(below.returncode, 0, below.stderr)

    def test_icon_layout_exits_when_the_stroke_is_too_thin_for_the_outline(self):
        # A fresh interpreter: the module caches derived geometry.
        code = ("import make_logo as m\n"
                "m.ICON_OUTLINE = m.STROKE * m.ICON_U_SCALE / 2\n"
                "m.icon_layout()\n")
        here = os.path.dirname(os.path.abspath(__file__))
        env = dict(os.environ, PYTHONPATH=here)
        res = subprocess.run([sys.executable, "-c", code], cwd=here, env=env,
                             capture_output=True, text=True)
        self.assertNotEqual(res.returncode, 0)
        self.assertNotIn("Traceback", res.stderr)

    def test_icon_u_points_lie_inside_the_shield_and_are_centred(self):
        shield = [(p[0], p[1]) for p in m.shield_outline_points()]
        pts = m.icon_u_points()
        for p in pts:
            self.assertTrue(_inside(p, shield), p)
        xs = [p[0] for p in pts]
        self.assertAlmostEqual((min(xs) + max(xs)) / 2, m.shield_geometry()["cx"], delta=0.01)

    def test_icon_u_points_closed_with_scaled_step(self):
        pts = m.icon_u_points()
        for a, b in zip(pts, pts[1:] + pts[:1]):
            self.assertLessEqual(dist(a, b), m.SAMPLE_STEP * m.ICON_U_SCALE + 1e-9)

    def test_icon_view_box_is_padded_and_centred_on_the_shield(self):
        x0, y0, side = m.icon_view_box()
        shield = [(p[0], p[1]) for p in m.shield_outline_points()]
        for x, y in shield + list(m.icon_u_points()):
            self.assertGreaterEqual(x - x0, m.ICON_PAD - 0.01)
            self.assertGreaterEqual(x0 + side - x, m.ICON_PAD - 0.01)
            self.assertGreaterEqual(y - y0, m.ICON_PAD - 0.01)
            self.assertGreaterEqual(y0 + side - y, m.ICON_PAD - 0.01)
        sx = [p[0] for p in shield]
        sy = [p[1] for p in shield]
        self.assertAlmostEqual(x0 + side / 2, (min(sx) + max(sx)) / 2, delta=0.01)
        self.assertAlmostEqual(y0 + side / 2, (min(sy) + max(sy)) / 2, delta=0.01)

    def test_icon_header_declares_every_constant(self):
        text = m.icon_header()
        for name in ("k_icon_view_x0", "k_icon_view_y0", "k_icon_view_side", "k_icon_outline",
                     "k_icon_glow_sigma", "k_icon_glow_rgb", "k_icon_shield_outline",
                     "k_icon_u_outline", "IconPoint", "namespace unbound::app"):
            self.assertIn(name, text)

    def test_icon_header_array_lengths_match_listed_points(self):
        text = m.icon_header()
        for name in ("k_icon_shield_outline", "k_icon_u_outline"):
            mt = re.search(r"std::array<IconPoint,\s*(\d+)>\s*" + name + r"\s*\{\{(.*?)\}\};",
                           text, re.S)
            self.assertIsNotNone(mt, name)
            listed = len(re.findall(r"\{\s*-?[\d.]+f?\s*,\s*-?[\d.]+f?\s*\}", mt.group(2)))
            self.assertEqual(int(mt.group(1)), listed, name)

    def test_outputs_contain_the_icon_header(self):
        out = m.outputs()
        hits = [t for p, t in out.items() if str(p).endswith("src/unbound/app/app_icon_shape.hpp")]
        self.assertEqual(hits, [m.icon_header()])


if __name__ == "__main__":
    unittest.main()
