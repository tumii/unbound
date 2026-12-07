# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for alphabet.py, written from its module and function docstrings."""

import math
import os
import sys
import unittest
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alphabet as a  # noqa: E402
import make_logo  # noqa: E402

EPS = 1e-9
GLYPHS = [c for c in a.CHARS if c != " "]
ASCENDING = "bdfhkl"
DESCENDING = "gjpqy"
X_HEIGHT = "acemnorsuvwxz"
UNSUPPORTED = ("G", "A", ";", ",", "", "ab")
REFINED = "efgjlrsy"
DIGITS = "0123456789"
def placed_points(ch, tf):
    return make_logo.apply_transform(a.glyph_points(ch), tf)


def min_gap(left, right):
    """Smallest distance between two point sets; points farther apart in x than any
    candidate cannot be closer, so each side is trimmed to the facing band first."""
    best = math.inf
    lmax = max(p[0] for p in left)
    rmin = min(p[0] for p in right)
    band = a.LETTER_GAP * 4
    ls = [p for p in left if p[0] >= rmin - band]
    rs = [p for p in right if p[0] <= lmax + band]
    for p in ls:
        for q in rs:
            d = math.hypot(p[0] - q[0], p[1] - q[1])
            if d < best:
                best = d
    if best > band:
        best = min(math.hypot(p[0] - q[0], p[1] - q[1]) for p in left for q in right)
    return best


def raw_layout(text, ox=0.0, by=0.0):
    """layout() with make_logo.transform swapped for a tuple, so positions stay unrounded
    (layout's items are documented as make_logo.transform(x, baseline_y, 0))."""
    with mock.patch.object(make_logo, "transform", lambda x, y, deg: (x, y, deg)):
        return a.layout(text, ox, by)


def raw_points(ch, x, y=0.0):
    return [(px + x, py + y) for px, py in a.glyph_points(ch)]


def arcs(ch):
    return [p for p in a.glyph_pieces(ch) if p[0] == "arc"]


def arc_point(arc, angle):
    _, (cx, cy), r, _, _ = arc
    return cx + r * math.cos(angle), cy + r * math.sin(angle)


def is_dot(piece):
    return piece[0] == "line" and piece[1] == piece[2]


class GlyphTest(unittest.TestCase):
    def test_every_char_has_pieces_width_and_points(self):
        for ch in a.CHARS:
            with self.subTest(ch=ch):
                self.assertIsInstance(a.glyph_pieces(ch), list)
                self.assertGreaterEqual(a.glyph_width(ch), 0.0)
                self.assertIsInstance(a.glyph_points(ch), list)

    def test_space_is_empty(self):
        self.assertEqual(a.glyph_pieces(" "), [])
        self.assertEqual(a.glyph_points(" "), [])
        self.assertEqual(a.glyph_width(" "), a.SPACE)

    def test_non_space_glyphs_have_samples(self):
        for ch in GLYPHS:
            with self.subTest(ch=ch):
                self.assertTrue(a.glyph_points(ch))

    def test_widths_follow_the_documented_classes(self):
        for ch in "i.":
            self.assertEqual(a.glyph_width(ch), 0.0, ch)
        for ch in "jl":
            self.assertAlmostEqual(a.glyph_width(ch), a.SMALL_R, msg=ch)
        self.assertAlmostEqual(a.glyph_width("s"), 2 * a.SMALL_R)
        for ch in "frt":
            self.assertAlmostEqual(a.glyph_width(ch), 0.75 * a.W, msg=ch)
        for ch in "mw":
            self.assertAlmostEqual(a.glyph_width(ch), 2 * a.W, msg=ch)
        self.assertAlmostEqual(a.glyph_width("-"), 0.6 * a.W)
        self.assertGreaterEqual(a.glyph_width("1"), 0.0)
        self.assertLessEqual(a.glyph_width("1"), a.W)
        special = set("i.jlsfrtmw -1")
        for ch in a.CHARS:
            if ch not in special:
                with self.subTest(ch=ch):
                    self.assertAlmostEqual(a.glyph_width(ch), a.W)

    def test_every_arc_has_one_of_two_radii(self):
        used = set()
        for ch in GLYPHS:
            for arc in arcs(ch):
                with self.subTest(ch=ch):
                    r = arc[2]
                    self.assertTrue(abs(r - a.R) < EPS or abs(r - a.SMALL_R) < EPS, r)
                    used.add("R" if abs(r - a.R) < EPS else "SMALL_R")
        self.assertEqual(used, {"R", "SMALL_R"})
        for ch in "jls":
            self.assertTrue(any(abs(arc[2] - a.SMALL_R) < EPS for arc in arcs(ch)), ch)

    def test_j_and_l_end_in_a_small_quarter_arc(self):
        for ch, end in (("j", (0.0, a.DESCENDER)), ("l", (a.SMALL_R, 0.0))):
            with self.subTest(ch=ch):
                last = arcs(ch)[-1]
                self.assertAlmostEqual(last[2], a.SMALL_R, delta=EPS)
                self.assertAlmostEqual(abs(last[4] - last[3]), math.pi / 2, delta=EPS)
                x, y = arc_point(last, last[4])
                self.assertAlmostEqual(x, end[0], delta=1e-6)
                self.assertAlmostEqual(y, end[1], delta=1e-6)

    def test_l_ends_in_its_arc_and_j_in_its_dot(self):
        self.assertEqual(a.glyph_pieces("l")[-1][0], "arc")
        self.assertTrue(is_dot(a.glyph_pieces("j")[-1]))

    def test_s_uses_small_arcs_and_axis_lines(self):
        pieces = a.glyph_pieces("s")
        self.assertTrue(arcs("s"))
        for p in pieces:
            if p[0] == "arc":
                self.assertAlmostEqual(p[2], a.SMALL_R, delta=EPS)
            else:
                (x0, y0), (x1, y1) = p[1], p[2]
                self.assertTrue(abs(x0 - x1) < EPS or abs(y0 - y1) < EPS, p)

    def test_g_and_y_end_in_a_half_arc_below_the_baseline(self):
        for ch in "gy":
            with self.subTest(ch=ch):
                last = arcs(ch)[-1]
                self.assertAlmostEqual(last[1][0], a.R, delta=EPS)
                self.assertAlmostEqual(last[1][1], a.DESCENDER - a.R, delta=EPS)
                self.assertAlmostEqual(last[2], a.R, delta=EPS)
                self.assertAlmostEqual(last[3], 0.0, delta=EPS)
                self.assertAlmostEqual(last[4], math.pi, delta=EPS)

    def test_f_and_r_carry_an_arc_from_pi_to_five_thirds_pi(self):
        for ch in "fr":
            with self.subTest(ch=ch):
                self.assertTrue(any(
                    abs(arc[2] - a.R) < EPS and abs(arc[3] - math.pi) < EPS
                    and abs(arc[4] - 5 * math.pi / 3) < EPS for arc in arcs(ch)))

    def test_f_crossbar_at_x_height(self):
        bars = [p for p in a.glyph_pieces("f") if p[0] == "line"
                and {(round(p[1][0], 9), round(p[1][1], 9)), (round(p[2][0], 9), round(p[2][1], 9))}
                == {(0.0, -a.W), (a.R, -a.W)}]
        self.assertTrue(bars)

    def test_e_is_c_plus_a_line_into_the_bowl(self):
        c_arcs = arcs("c")
        self.assertEqual(len(c_arcs), 1)
        e = a.glyph_pieces("e")
        self.assertEqual(arcs("e"), c_arcs)
        lines = [p for p in e if p[0] == "line"]
        self.assertEqual(len(lines), 1)
        arc = c_arcs[0]
        ends = [arc_point(arc, arc[3]), arc_point(arc, arc[4])]
        upper = min(ends, key=lambda p: p[1])
        start, end = lines[0][1], lines[0][2]
        self.assertAlmostEqual(start[0], upper[0], delta=1e-9)
        self.assertAlmostEqual(start[1], upper[1], delta=1e-9)
        self.assertAlmostEqual(math.hypot(end[0] - a.R, end[1] + a.R), a.R, delta=1e-9)
        self.assertAlmostEqual(end[1], -a.W / 3, delta=1e-9)
        self.assertLess(end[0], a.R)

    def test_unchanged_letters_keep_their_classes(self):
        # Every glyph outside the logo and refined sets still meets the glyph rules
        # (covered by the box, band and radius tests); here: it has pieces.
        for ch in GLYPHS:
            if ch not in a.LOGO_LETTERS + REFINED + ".":
                with self.subTest(ch=ch):
                    self.assertTrue(a.glyph_pieces(ch))

    def test_box_rule(self):
        for ch in GLYPHS:
            with self.subTest(ch=ch):
                w = a.glyph_width(ch)
                for x, _ in a.glyph_points(ch):
                    self.assertGreaterEqual(x, -EPS)
                    self.assertLessEqual(x, w + EPS)

    def test_vertical_band(self):
        for ch in GLYPHS:
            top = -make_logo.CAP_LEFT if ch == "U" else -a.ASCENDER
            with self.subTest(ch=ch):
                for _, y in a.glyph_points(ch):
                    self.assertGreaterEqual(y, top - EPS)
                    self.assertLessEqual(y, a.DESCENDER + EPS)

    def test_logo_u_rises_to_its_cap_height(self):
        ys = [y for _, y in a.glyph_points("U")]
        self.assertLess(min(ys), -a.ASCENDER)
        self.assertLessEqual(min(ys) - (-make_logo.CAP_LEFT), make_logo.SAMPLE_STEP)

    def test_ascenders_reach_the_ascender_line(self):
        for ch in ASCENDING:
            ys = [y for _, y in a.glyph_points(ch)]
            self.assertLessEqual(min(ys), -a.ASCENDER + make_logo.SAMPLE_STEP, ch)

    def test_descenders_reach_the_descender_line(self):
        for ch in DESCENDING:
            ys = [y for _, y in a.glyph_points(ch)]
            self.assertGreaterEqual(max(ys), a.DESCENDER - make_logo.SAMPLE_STEP, ch)

    def test_x_height_letters_stay_in_the_band(self):
        for ch in X_HEIGHT:
            with self.subTest(ch=ch):
                for _, y in a.glyph_points(ch):
                    self.assertGreaterEqual(y, -a.W - EPS)
                    self.assertLessEqual(y, EPS)

    def test_i_and_j_carry_a_dot(self):
        for ch in "ij":
            dots = [p for p in a.glyph_pieces(ch) if is_dot(p)]
            self.assertTrue(dots, ch)
            self.assertTrue(any(abs(p[1][1] - (-1.5 * a.W)) < EPS for p in dots), ch)

    def test_period_is_one_dot_at_origin(self):
        pieces = a.glyph_pieces(".")
        self.assertEqual(len(pieces), 1)
        self.assertTrue(is_dot(pieces[0]))
        self.assertAlmostEqual(pieces[0][1][0], 0.0)
        self.assertAlmostEqual(pieces[0][1][1], 0.0)

    def test_digits_stay_on_or_above_the_baseline(self):
        for ch in DIGITS:
            with self.subTest(ch=ch):
                for _, y in a.glyph_points(ch):
                    self.assertGreaterEqual(y, -a.ASCENDER - EPS)
                    self.assertLessEqual(y, EPS)

    def test_digits_reach_the_ascender_line_and_the_baseline(self):
        for ch in DIGITS:
            ys = [y for _, y in a.glyph_points(ch)]
            with self.subTest(ch=ch):
                self.assertTrue(any(abs(y + a.ASCENDER) <= make_logo.SAMPLE_STEP for y in ys))
                self.assertTrue(any(abs(y) <= make_logo.SAMPLE_STEP for y in ys))

    def test_digits_use_only_the_two_radii(self):
        for ch in DIGITS:
            for arc in arcs(ch):
                with self.subTest(ch=ch):
                    self.assertTrue(
                        abs(arc[2] - a.R) < EPS or abs(arc[2] - a.SMALL_R) < EPS, arc[2]
                    )

    def test_digit_widths(self):
        for ch in "023456789":
            self.assertAlmostEqual(a.glyph_width(ch), a.W, msg=ch)
        self.assertAlmostEqual(a.glyph_width("1"), a.ONE_WIDTH)

    def test_dash_is_one_line_at_half_x_height(self):
        pieces = a.glyph_pieces("-")
        self.assertEqual(len(pieces), 1)
        kind, start, end = pieces[0]
        self.assertEqual(kind, "line")
        self.assertAlmostEqual(start[0], 0.0)
        self.assertAlmostEqual(start[1], -a.W / 2)
        self.assertAlmostEqual(end[0], 0.6 * a.W)
        self.assertAlmostEqual(end[1], -a.W / 2)
        self.assertAlmostEqual(a.glyph_width("-"), 0.6 * a.W)
        self.assertAlmostEqual(a.DASH_WIDTH, 0.6 * a.W)

    def test_logo_letters_equal_make_logo(self):
        for ch in "onubdU":
            self.assertEqual(a.glyph_pieces(ch), make_logo.glyph_pieces(ch), ch)

    def test_points_sample_pieces_in_turn(self):
        for ch in GLYPHS:
            expected = [p for piece in a.glyph_pieces(ch) for p in make_logo.sample_piece(piece)]
            self.assertEqual(a.glyph_points(ch), expected, ch)

    def test_unsupported_input_raises_key_error(self):
        for fn in (a.glyph_pieces, a.glyph_width, a.glyph_points):
            for ch in UNSUPPORTED:
                with self.subTest(fn=fn.__name__, ch=ch):
                    with self.assertRaises(KeyError):
                        fn(ch)


class CheckTextTest(unittest.TestCase):
    def test_supported_texts(self):
        for text in ("unbound U", "grab a flag", "... and shenanigans", "U", "."):
            self.assertIsNone(a.check_text(text), text)

    def test_digits_and_dash_are_supported(self):
        for text in ("2013", "- tumi", "0123456789", "in 2013."):
            self.assertIsNone(a.check_text(text), text)

    def test_empty(self):
        self.assertEqual(a.check_text(""), "empty text")

    def test_leading_or_trailing_space(self):
        self.assertEqual(a.check_text(" a"), "leading or trailing space")
        self.assertEqual(a.check_text("a "), "leading or trailing space")

    def test_space_message_comes_before_unsupported(self):
        self.assertEqual(a.check_text(" G"), "leading or trailing space")

    def test_unsupported_names_the_first_offender(self):
        self.assertEqual(a.check_text("aGb"), "unsupported character 'G'")
        self.assertEqual(a.check_text("Grab"), "unsupported character 'G'")
        self.assertEqual(a.check_text("a,b"), "unsupported character ','")


class LayoutTest(unittest.TestCase):
    def test_items_are_the_non_space_chars_in_order(self):
        items, _ = a.layout("grab a flag", 0.0, 0.0)
        self.assertEqual([ch for ch, _ in items], list("grabaflag"))

    def test_first_item_starts_at_origin(self):
        items, _ = a.layout("unbound", 12.5, 40.0)
        self.assertEqual(items[0][1], make_logo.transform(12.5, 40.0, 0))

    def test_unbound_is_evenly_spaced(self):
        ox = 3.0
        items, _ = raw_layout("unbound", ox, 7.0)
        for i, (_, (x, y, deg)) in enumerate(items):
            self.assertAlmostEqual(x, ox + i * (a.W + a.LETTER_GAP),
                                   delta=i * 0.005 + 0.005)
            self.assertEqual((y, deg), (7.0, 0))

    def test_unbound_transform_strings(self):
        items, _ = a.layout("unbound", 3.0, 7.0)
        for i, (_, tf) in enumerate(items):
            x = float(tf.split("(")[1].split()[0])
            self.assertAlmostEqual(x, 3.0 + i * (a.W + a.LETTER_GAP),
                                   delta=i * 0.005 + 0.005)

    def test_unbound_total(self):
        _, total = raw_layout("unbound", 3.0, 7.0)
        self.assertAlmostEqual(total, 7 * a.W + 6 * a.LETTER_GAP, delta=0.035)

    def test_spaces_advance_past_the_rightmost_glyph(self):
        ox = 2.0
        for k in (1, 2):
            items, _ = raw_layout("a" + " " * k + "b", ox)
            want = ox + a.glyph_width("a") + k * a.SPACE + (k + 1) * a.LETTER_GAP
            with self.subTest(k=k):
                self.assertAlmostEqual(items[1][1][0], want, delta=1e-6)

    def test_total_is_rightmost_extent(self):
        for text in ("unbound", "grab a flag", "... and shenanigans", "grey jelly fish"):
            items, total = raw_layout(text, 5.0)
            right = max(x + a.glyph_width(ch) for ch, (x, _, _) in items)
            self.assertAlmostEqual(total, right - 5.0, delta=1e-6, msg=text)

    def test_total_is_independent_of_origin(self):
        for text in ("flag", "grey jelly fish"):
            self.assertAlmostEqual(raw_layout(text, 0.0, 0.0)[1], raw_layout(text, 99.0, -5.0)[1],
                                   delta=1e-6, msg=text)

    def test_bad_text_raises_value_error_with_check_text_message(self):
        for text in ("", " a", "a ", "aGb"):
            with self.subTest(text=text):
                with self.assertRaises(ValueError) as cm:
                    a.layout(text, 0.0, 0.0)
                self.assertEqual(str(cm.exception), a.check_text(text))

    def test_every_pair_is_exactly_letter_gap_apart(self):
        for l in GLYPHS:
            for r in GLYPHS:
                items, _ = raw_layout(l + r)
                gap = min_gap(raw_points(l, items[0][1][0]), raw_points(r, items[1][1][0]))
                with self.subTest(pair=l + r):
                    if l + r in (".-", "-."):
                        self.assertGreater(gap, a.LETTER_GAP)
                    else:
                        self.assertAlmostEqual(gap, a.LETTER_GAP, delta=1e-6)

    def test_third_glyph_keeps_the_gap_to_both_earlier_glyphs(self):
        for text in ("f.i", "rri", "ljl", "r.l", "f.j", "yjy", "eli"):
            items, _ = raw_layout(text)
            pts = [raw_points(ch, x) for ch, (x, _, _) in items]
            with self.subTest(text=text):
                g0, g1 = min_gap(pts[0], pts[2]), min_gap(pts[1], pts[2])
                self.assertGreaterEqual(g0, a.LETTER_GAP - EPS)
                self.assertGreaterEqual(g1, a.LETTER_GAP - EPS)
                self.assertAlmostEqual(min(g0, g1), a.LETTER_GAP, delta=1e-6)

    def test_each_digit_of_2013_is_letter_gap_from_the_earlier_digits(self):
        items, _ = raw_layout("2013")
        pts = [raw_points(ch, x) for ch, (x, _, _) in items]
        self.assertEqual([ch for ch, _ in items], list("2013"))
        for i in range(1, len(pts)):
            with self.subTest(index=i):
                gaps = [min_gap(pts[j], pts[i]) for j in range(i)]
                for g in gaps:
                    self.assertGreaterEqual(g, a.LETTER_GAP - EPS)
                self.assertAlmostEqual(min(gaps), a.LETTER_GAP, delta=1e-6)


if __name__ == "__main__":
    unittest.main()
