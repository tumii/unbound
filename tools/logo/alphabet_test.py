# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for alphabet.py, written from its module and function docstrings."""

import math
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alphabet as a  # noqa: E402
import make_logo  # noqa: E402

EPS = 1e-9
GLYPHS = [c for c in a.CHARS if c != " "]
ASCENDING = "bdfhkl"
DESCENDING = "gjpqy"
X_HEIGHT = "acemnorsuvwxz"
UNSUPPORTED = ("G", "A", "1", ",", "", "ab")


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
        for ch in "il.":
            self.assertEqual(a.glyph_width(ch), 0.0, ch)
        for ch in "jrs":
            self.assertAlmostEqual(a.glyph_width(ch), a.R, msg=ch)
        self.assertAlmostEqual(a.glyph_width("t"), 0.75 * a.W)
        for ch in "mw":
            self.assertAlmostEqual(a.glyph_width(ch), 2 * a.W, msg=ch)
        special = set("il.jrstmw ")
        for ch in a.CHARS:
            if ch not in special:
                self.assertAlmostEqual(a.glyph_width(ch), a.W, msg=ch)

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

    def test_logo_letters_equal_make_logo(self):
        for ch in a.LOGO_LETTERS:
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
        self.assertEqual(a.check_text("a1,"), "unsupported character '1'")


class LayoutTest(unittest.TestCase):
    def test_items_are_the_non_space_chars_in_order(self):
        items, _ = a.layout("grab a flag", 0.0, 0.0)
        self.assertEqual([ch for ch, _ in items], list("grabaflag"))

    def test_first_item_starts_at_origin(self):
        items, _ = a.layout("unbound", 12.5, 40.0)
        self.assertEqual(items[0][1], make_logo.transform(12.5, 40.0, 0))

    def test_positions_advance_by_width_and_gap(self):
        text = "a b.il"
        items, _ = a.layout(text, 3.0, 7.0)
        x = 3.0
        expected = []
        for ch in text:
            if ch != " ":
                expected.append((ch, make_logo.transform(x, 7.0, 0)))
            x += a.glyph_width(ch) + a.LETTER_GAP
        self.assertEqual(items, expected)

    def test_total_without_and_with_spaces(self):
        for text in ("unbound", "grab a flag", "... and shenanigans"):
            _, total = a.layout(text, 0.0, 0.0)
            want = sum(a.glyph_width(c) for c in text) + a.LETTER_GAP * (len(text) - 1)
            self.assertAlmostEqual(total, want, msg=text)

    def test_total_is_independent_of_origin(self):
        self.assertAlmostEqual(a.layout("flag", 0.0, 0.0)[1], a.layout("flag", 99.0, -5.0)[1])

    def test_bad_text_raises_value_error_with_check_text_message(self):
        for text in ("", " a", "aGb"):
            with self.subTest(text=text):
                with self.assertRaises(ValueError) as cm:
                    a.layout(text, 0.0, 0.0)
                self.assertEqual(str(cm.exception), a.check_text(text))

    def test_neighbour_gap_over_all_pairs(self):
        for l in GLYPHS:
            for r in GLYPHS:
                items, _ = a.layout(l + r, 0.0, 0.0)
                gap = min_gap(placed_points(*items[0]), placed_points(*items[1]))
                with self.subTest(pair=l + r):
                    self.assertGreaterEqual(gap, a.LETTER_GAP - EPS)


if __name__ == "__main__":
    unittest.main()
