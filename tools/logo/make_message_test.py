# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for make_message.py, written from its module and function docstrings."""

import contextlib
import io
import os
import re
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alphabet  # noqa: E402
import logo_anim  # noqa: E402
import make_logo  # noqa: E402
import make_message as mm  # noqa: E402
import make_title  # noqa: E402

TOL = 1e-6
SIZES = ((1920, 1080), (1280, 720), (64, 64))
ONE = ["come play with us"]
THREE = ["come play with us", "1-2-3 21:00 cet", "Unbound discord"]
FOUR = THREE + ["stay tuned."]
LONG = ["m" * 60]
COUNT = "1 to 4 lines"


def palette():
    return logo_anim.faction_effect_rgb(logo_anim.PALETTE_HEADER.read_text())


def rgb(hex_text):
    return tuple(int(hex_text[i : i + 2], 16) for i in (1, 3, 5))


def visible(box):
    return box["right"] - box["left"]


class MessageLayoutTest(unittest.TestCase):
    def assertNear(self, a, b):
        self.assertLessEqual(abs(a - b), TOL, f"{a} != {b}")

    def error(self, lines, width, height):
        with self.assertRaises(ValueError) as cm:
            mm.message_layout(lines, width, height)
        return str(cm.exception)

    def check_relations(self, lines, width, height):
        lay = mm.message_layout(lines, width, height)
        b, boxes = lay["scale"], lay["lines"]
        self.assertEqual(len(boxes), len(lines))
        keys = set(make_title.line_box(0.0, 0.0, 1.0, 1.0))
        for box in boxes:
            self.assertEqual(set(box), keys)
            self.assertNear(box["left"] + box["right"], width)
            self.assertLessEqual(visible(box), mm.BODY_MAX_SHARE * width + TOL)
        for upper, lower in zip(boxes, boxes[1:]):
            self.assertNear(lower["top"] - upper["bottom"], make_title.LINE_GAP * b)
        self.assertNear(boxes[0]["top"] + boxes[-1]["bottom"], height)
        s = make_title.PX_PER_UNIT_AT_1080 * height / 1080
        self.assertLessEqual(b, s + TOL)
        widest = max(alphabet.layout(t, 0, 0)[1] for t in lines)
        if (widest + make_logo.STROKE) * s <= mm.BODY_MAX_SHARE * width:
            self.assertNear(b, s)
        return lay, s

    def test_relations_for_one_three_and_four_lines_at_each_size(self):
        for width, height in SIZES[:2]:
            for lines in (ONE, THREE, FOUR):
                with self.subTest(size=(width, height), n=len(lines)):
                    self.check_relations(lines, width, height)

    def test_short_lines_keep_the_title_size(self):
        for width, height in SIZES[:2]:
            lay, s = self.check_relations(["a"], width, height)
            self.assertNear(lay["scale"], s)

    def test_a_long_line_is_capped_at_the_width_share(self):
        for width, height in SIZES[:2]:
            with self.subTest(size=(width, height)):
                lay, s = self.check_relations(LONG, width, height)
                self.assertLess(lay["scale"], s)
                self.assertNear(visible(lay["lines"][0]), mm.BODY_MAX_SHARE * width)

    def test_64_square_is_accepted(self):
        self.check_relations(["a"], 64, 64)

    def test_size_below_64_is_rejected(self):
        for size in ((63, 1080), (1920, 63), (64, 63), (63, 64)):
            with self.subTest(size=size):
                self.assertEqual(self.error(ONE, *size), "size must be at least 64x64")

    def test_line_count_outside_1_to_4_is_rejected(self):
        self.assertEqual(self.error([], 1920, 1080), "1 to 4 lines, got 0")
        self.assertEqual(self.error(FOUR + ["a"], 1920, 1080), "1 to 4 lines, got 5")

    def test_bad_text_names_its_line(self):
        self.assertEqual(
            self.error(["ok", "a;b", "C"], 1920, 1080), "line 2: unsupported character ';'"
        )
        self.assertEqual(self.error(["Grab"], 1920, 1080), "line 1: unsupported character 'G'")
        self.assertEqual(self.error(["ok", ""], 1920, 1080), "line 2: empty text")

    def test_errors_in_documented_order(self):
        self.assertEqual(self.error(["a;b"] * 5, 63, 1080), "size must be at least 64x64")
        self.assertEqual(self.error(["a;b"] * 5, 1920, 1080), "1 to 4 lines, got 5")
        self.assertEqual(self.error(["a;b", "C"], 1920, 1080), "line 1: unsupported character ';'")

    def test_four_lines_fit_a_frame_of_any_aspect(self):
        for size in ((1920, 64), (64, 1080), (64, 64)):
            with self.subTest(size=size):
                self.check_relations(FOUR, *size)

    def test_pure(self):
        lines = list(THREE)
        self.assertEqual(mm.message_layout(lines, 1920, 1080), mm.message_layout(lines, 1920, 1080))
        self.assertEqual(lines, THREE)


class MessageSvgTest(unittest.TestCase):
    def test_first_drawn_element_is_black_full_frame(self):
        doc = mm.message_svg(THREE, 1920, 1080, make_logo.GLOW)
        self.assertIn('viewBox="0 0 1920 1080"', doc)
        self.assertRegex(doc, r'<svg[^>]*\swidth="1920"')
        self.assertRegex(doc, r'<svg[^>]*\sheight="1080"')
        first = re.search(r"<svg[^>]*>\s*<(\w+)([^>]*)>", doc)
        self.assertEqual(first.group(1), "rect")
        for want in ('width="1920"', 'height="1080"', 'fill="#000000"'):
            self.assertIn(want, first.group(2))

    def test_ids_unique_and_one_per_line(self):
        doc = mm.message_svg(FOUR, 1280, 720, make_logo.GLOW)
        ids = re.findall(r'\bid="([^"]+)"', doc)
        self.assertEqual(len(ids), len(set(ids)))
        for i in range(1, len(FOUR) + 1):
            self.assertTrue(any(x.startswith(f"line{i}") for x in ids), i)
        self.assertFalse(any(x.startswith(f"line{len(FOUR) + 1}") for x in ids))

    def test_two_colours_differ_only_in_the_fill(self):
        one = mm.message_svg(THREE, 1920, 1080, "#8FD6A0")
        two = mm.message_svg(THREE, 1920, 1080, "#123abc")
        self.assertNotEqual(one, two)
        self.assertEqual(one.replace("#8FD6A0", "X"), two.replace("#123abc", "X"))

    def test_bad_colour_is_rejected(self):
        for colour in ("8fd6a0", "#8fd6a", "#8fd6ag"):
            with self.subTest(colour=colour), self.assertRaises(ValueError) as cm:
                mm.message_svg(ONE, 1920, 1080, colour)
            self.assertEqual(str(cm.exception), f"colour must be #rrggbb, got '{colour}'")

    def test_layout_errors_come_before_the_colour(self):
        for args in ((ONE, 63, 1080), ([], 1920, 1080), (["a;b"], 1920, 1080)):
            with self.subTest(args=args):
                with self.assertRaises(ValueError) as l_cm:
                    mm.message_layout(*args)
                with self.assertRaises(ValueError) as s_cm:
                    mm.message_svg(*args, "bad")
                self.assertEqual(str(s_cm.exception), str(l_cm.exception))


class CycleRgbTest(unittest.TestCase):
    def test_keys(self):
        p = palette()
        glow = rgb(make_logo.GLOW)
        self.assertEqual(mm.cycle_rgb(0, p), glow)
        self.assertEqual(mm.cycle_rgb(1, p), glow)
        for share, name in zip((0.25, 0.5, 0.75), logo_anim.FACTION_ORDER):
            self.assertEqual(tuple(mm.cycle_rgb(share, p)), tuple(p[name]))

    def test_midpoint_is_the_rounded_mean(self):
        p = palette()
        keys = [rgb(make_logo.GLOW)] + [tuple(p[n]) for n in logo_anim.FACTION_ORDER]
        keys.append(rgb(make_logo.GLOW))
        for k in range(4):
            got = mm.cycle_rgb(0.125 + 0.25 * k, p)
            for c in range(3):
                mean = (keys[k][c] + keys[k + 1][c]) / 2
                self.assertLessEqual(abs(got[c] - mean), 0.5, (k, c))
                self.assertIsInstance(got[c], int)

    def test_share_outside_0_1_is_rejected(self):
        for share in (-1e-9, 1 + 1e-9):
            with self.subTest(share=share), self.assertRaises(ValueError) as cm:
                mm.cycle_rgb(share, palette())
            self.assertTrue(str(cm.exception).startswith("share must be in [0, 1], got "))

    def test_palette_entries_may_be_any_3_sequence(self):
        p = palette()
        as_lists = {k: list(v) for k, v in p.items()}
        for share in (0.1, 0.25, 0.6, 0.75):
            self.assertEqual(tuple(mm.cycle_rgb(share, as_lists)), tuple(mm.cycle_rgb(share, p)))

    def test_missing_faction_raises_key_error(self):
        p = dict(palette())
        del p["CORE"]
        with self.assertRaises(KeyError):
            mm.cycle_rgb(0.5, p)

    def test_follows_the_logo_pulse(self):
        p = palette()
        pulse = logo_anim.beat("pulse")
        n = 40
        for i in range(n + 1):
            t = pulse.start + (pulse.end - pulse.start) * i / n
            share = (t - pulse.start) / (pulse.end - pulse.start)
            got, want = mm.cycle_rgb(share, p), logo_anim.glow_rgb(t)
            for c in range(3):
                self.assertLessEqual(abs(got[c] - want[c]), 1, (t, c))


class FrameColoursTest(unittest.TestCase):
    def test_count_and_ends(self):
        p = palette()
        for ms, fps, n in ((5000, 60, 300), (1000, 60, 60), (1000, 2, 2)):
            with self.subTest(ms=ms, fps=fps):
                colours = mm.frame_colours(ms, fps, p)
                self.assertEqual(len(colours), n)
                self.assertEqual(colours[0], make_logo.GLOW.lower())
                self.assertEqual(colours[-1], make_logo.GLOW.lower())
                for c in colours:
                    self.assertRegex(c, r"^#[0-9a-f]{6}$")

    def test_entries_follow_cycle_rgb(self):
        p = palette()
        colours = mm.frame_colours(1000, 60, p)
        for k in (0, 15, 30, 59):
            self.assertEqual(rgb(colours[k]), tuple(mm.cycle_rgb(k / 59, p)))

    def test_bad_frame_counts_are_rejected(self):
        message = "duration_ms * fps / 1000 must be a whole number of at least 2 frames"
        for args in ((33, 30), (16, 60), (500, 2), (0, 60), (1000, 0), (-1000, 60), (1000, -2)):
            with self.subTest(args=args), self.assertRaises(ValueError) as cm:
                mm.frame_colours(*args, palette())
            self.assertEqual(str(cm.exception), message)


class MainTest(unittest.TestCase):
    def run_main(self, argv, path=None):
        err = io.StringIO()
        env = {"PATH": path} if path is not None else {}
        with unittest.mock.patch.dict(os.environ, env), contextlib.redirect_stderr(err):
            code = mm.main(argv)
        return code, err.getvalue()

    def test_bad_input_exits_2_and_writes_nothing(self):
        cases = (
            ("a.png", []),
            ("a.png", ["--line", "Grab"]),
            ("a.png", ["--line", "a"] * 5),
            ("a.png", ["--line", "a", "--size", "63x1080"]),
            ("a.png", ["--line", "a", "--size", "1920x"]),
            ("a.png", ["--line", "a", "--bogus"]),
            ("a.png", ["--line", "a", "--duration-ms", "1000"]),
            ("a.mp4", ["--line", "a", "--duration-ms", "1000", "--size", "1921x1080"]),
            ("a.mp4", ["--line", "a", "--duration-ms", "1000", "--size", "1920x1079"]),
            ("a.mp4", ["--line", "a", "--duration-ms", "33", "--fps", "30"]),
            ("a.mp4", ["--line", "a", "--duration-ms", "500", "--fps", "2"]),
        )
        for name, argv in cases:
            with self.subTest(argv=argv), tempfile.TemporaryDirectory() as tmp:
                empty = os.path.join(tmp, "bin")
                os.mkdir(empty)
                out = os.path.join(tmp, "sub", name)
                code, err = self.run_main([out, *argv], path=empty)
                self.assertEqual(code, 2, err)
                self.assertTrue(err.startswith("make_message: "), err)
                self.assertNotIn("not found", err)
                self.assertEqual(os.listdir(tmp), ["bin"])

    def test_a_video_needs_an_mp4_out(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "a.png")
            code, err = self.run_main([out, "--line", "a", "--duration-ms", "1000"])
            self.assertEqual(code, 2)
            self.assertEqual(err.strip(), "make_message: a video needs an .mp4 OUT")

    def test_missing_rsvg_convert_exits_1(self):
        for name, extra in (("a.png", []), ("a.mp4", ["--duration-ms", "1000"])):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as tmp:
                empty = os.path.join(tmp, "bin")
                os.mkdir(empty)
                out = os.path.join(tmp, name)
                code, err = self.run_main([out, "--line", "a", *extra], path=empty)
                self.assertEqual(code, 1)
                self.assertIn("make_message: rsvg-convert not found", err)
                self.assertNotIn("ffmpeg", err)
                self.assertFalse(os.path.exists(out))


if __name__ == "__main__":
    unittest.main()
