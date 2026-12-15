# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for make_title.py, written from its module and function docstrings."""

import contextlib
import io
import math
import os
import shutil
import struct
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alphabet  # noqa: E402
import make_logo  # noqa: E402
import make_title as t  # noqa: E402

SVG = "{http://www.w3.org/2000/svg}"
TOL = 1e-6
SIZES = ((1920, 1080), (1280, 720), (1080, 1080))
TAGLINES = ("in unbound", "")
LONG = "grab a flag and shenanigans and grab a flag"
SERIES = ("grab a flag", "midair a friend", "... and shenanigans", "stop a capper",
          "lance a friend", "spot an enemy", "rail a friend", "protect yourself")
LONG_TAG = " ".join(["unbound"] * 12)


def visible(box):
    return box["right"] - box["left"]


class TitleLayoutTest(unittest.TestCase):
    def assertNear(self, a, b):
        self.assertLessEqual(abs(a - b), TOL, f"{a} != {b}")

    def test_relations(self):
        for width, height in SIZES:
            for tagline in TAGLINES:
                with self.subTest(size=(width, height), tagline=tagline):
                    lay = t.title_layout("grab a flag", tagline, width, height)
                    s = lay["scale"]
                    ti = lay["title"]
                    self.assertNear((ti["left"] + ti["right"]) / 2, width / 2)
                    top = -(make_logo.ASCENDER + make_logo.STROKE / 2)
                    bottom = alphabet.DESCENDER + make_logo.STROKE / 2
                    self.assertNear(ti["top"], ti["baseline"] + top * s)
                    self.assertNear(ti["bottom"], ti["baseline"] + bottom * s)
                    tg = lay["tagline"]
                    if tagline:
                        self.assertNear(tg["right"], ti["right"])
                        self.assertNear(tg["top"] - ti["bottom"], make_logo.STROKE * s)
                        block_bottom = tg["bottom"]
                    else:
                        self.assertIsNone(tg)
                        block_bottom = ti["bottom"]
                    self.assertNear((ti["top"] + block_bottom) / 2, height / 2)

    def test_series_titles_fit_with_the_relations(self):
        for title in SERIES:
            for width, height in ((1920, 1080), (1280, 720)):
                with self.subTest(title=title, size=(width, height)):
                    lay = t.title_layout(title, t.DEFAULT_TAGLINE, width, height)
                    ti, tg = lay["title"], lay["tagline"]
                    self.assertNear((ti["left"] + ti["right"]) / 2, width / 2)
                    self.assertNear(tg["right"], ti["right"])
                    self.assertNear(tg["top"] - ti["bottom"], make_logo.STROKE * lay["scale"])
                    self.assertNear((ti["top"] + tg["bottom"]) / 2, height / 2)
                    self.assertLessEqual(visible(ti), t.MAX_WIDTH_SHARE * width)
                    self.assertLessEqual(visible(tg), t.MAX_WIDTH_SHARE * width)
                    self.assertGreaterEqual(ti["top"], 0)
                    self.assertLessEqual(tg["bottom"], height)

    def test_size_is_checked_before_text(self):
        for args in (("Grab", "", 63, 1080), ("a", "in ;", 1920, 63), (LONG, "", 63, 63)):
            with self.subTest(args=args):
                with self.assertRaises(ValueError) as cm:
                    t.title_layout(*args)
                self.assertEqual(str(cm.exception), "size must be at least 64x64")
                with self.assertRaises(ValueError) as cm:
                    t.title_svg(*args)
                self.assertEqual(str(cm.exception), "size must be at least 64x64")
        self.assertIsNone(t.title_layout("a", "", 64, 64)["tagline"])

    def test_visible_span_is_centre_line_plus_stroke(self):
        lay = t.title_layout("grab a flag", "in unbound", 1920, 1080)
        s = lay["scale"]
        total = alphabet.layout("grab a flag", 0.0, 0.0)[1]
        self.assertNear(visible(lay["title"]), (total + make_logo.STROKE) * s)
        tg_total = alphabet.layout("in unbound", 0.0, 0.0)[1]
        self.assertNear(visible(lay["tagline"]),
                        (tg_total + make_logo.STROKE) * s * t.TAGLINE_SCALE)
        self.assertNear(lay["title"]["left"], lay["title"]["x"] - make_logo.STROKE / 2 * s)

    def test_scale_follows_height_only(self):
        for height in (720, 1080):
            scales = {t.title_layout("flag", "", w, height)["scale"] for w in (1080, 1920, 3000)}
            self.assertEqual(len(scales), 1)
            self.assertNear(scales.pop(), t.PX_PER_UNIT_AT_1080 * height / 1080)
        a = t.title_layout("flag", "", 1920, 720)
        b = t.title_layout("flag", "", 1920, 1080)
        self.assertNear(visible(b["title"]) / visible(a["title"]), 1080 / 720)

    def test_bad_title_message(self):
        with self.assertRaises(ValueError) as cm:
            t.title_layout("Grab", "in unbound", 1920, 1080)
        self.assertEqual(str(cm.exception), "unsupported character 'G'")

    def test_bad_tagline_message(self):
        with self.assertRaises(ValueError) as cm:
            t.title_layout("grab", "in ;", 1920, 1080)
        self.assertEqual(str(cm.exception), "tagline: unsupported character ';'")

    def test_title_too_wide_message(self):
        w = visible(t.title_layout(LONG, "", 8000, 1080)["title"])
        self.assertGreater(w, 0.9 * 1920)
        with self.assertRaises(ValueError) as cm:
            t.title_layout(LONG, "", 1920, 1080)
        self.assertEqual(str(cm.exception),
                         f"title is {round(w)} px wide, more than 90 % of the frame's 1920 px")

    def test_tagline_too_wide_message(self):
        w = visible(t.title_layout("a", LONG_TAG, 8000, 1080)["tagline"])
        self.assertGreater(w, 0.9 * 1920)
        with self.assertRaises(ValueError) as cm:
            t.title_layout("a", LONG_TAG, 1920, 1080)
        self.assertEqual(str(cm.exception),
                         f"tagline is {round(w)} px wide, more than 90 % of the frame's 1920 px")

    def test_check_order(self):
        cases = (
            (("Grab", "in ;", 1920, 1080), "unsupported character 'G'"),
            ((LONG, "in ;", 1920, 1080), "tagline: unsupported character ';'"),
            ((LONG, LONG_TAG, 1920, 1080), "title is "),
        )
        for args, prefix in cases:
            with self.subTest(args=args):
                with self.assertRaises(ValueError) as cm:
                    t.title_layout(*args)
                self.assertTrue(str(cm.exception).startswith(prefix), str(cm.exception))

    def test_ninety_percent_boundary(self):
        w = visible(t.title_layout(LONG, "", 8000, 1080)["title"])
        width = math.ceil(w / t.MAX_WIDTH_SHARE) - 1
        while w > t.MAX_WIDTH_SHARE * width:
            width += 1
        self.assertGreaterEqual(width, 64)
        lay = t.title_layout(LONG, "", width, 1080)
        self.assertNear(visible(lay["title"]), w)
        with self.assertRaises(ValueError):
            t.title_layout(LONG, "", width - 1, 1080)


class TitleSvgTest(unittest.TestCase):
    def test_smoke_grey_jelly_fish(self):
        doc = t.title_svg("grey jelly fish", "in unbound", 1920, 1080)
        self.assertEqual(ET.fromstring(doc).tag, SVG + "svg")
        lay = t.title_layout("grey jelly fish", "in unbound", 1920, 1080)
        s, ti, tg = lay["scale"], lay["title"], lay["tagline"]
        self.assertLessEqual(abs((ti["left"] + ti["right"]) / 2 - 960), TOL)
        self.assertLessEqual(abs(tg["right"] - ti["right"]), TOL)
        self.assertLessEqual(abs(ti["bottom"] - ti["baseline"]
                                 - (alphabet.DESCENDER + make_logo.STROKE / 2) * s), TOL)
        self.assertLessEqual(abs((ti["top"] + tg["bottom"]) / 2 - 540), TOL)

    def test_document(self):
        for tagline in TAGLINES:
            with self.subTest(tagline=tagline):
                doc = t.title_svg("grab a flag", tagline, 1280, 720)
                root = ET.fromstring(doc)
                self.assertEqual(root.tag, SVG + "svg")
                self.assertEqual(root.get("viewBox").split(), ["0", "0", "1280", "720"])
                self.assertEqual(float(root.get("width")), 1280)
                self.assertEqual(float(root.get("height")), 720)
                self.assertIn(make_logo.GLOW.lower(), doc.lower())
                ids = [e.get("id") for e in root.iter() if e.get("id") is not None]
                self.assertEqual(len(ids), len(set(ids)))

    def test_first_drawn_element_is_black_full_frame(self):
        root = ET.fromstring(t.title_svg("flag", "in unbound", 1920, 1080))
        skip = (SVG + "defs", SVG + "title", SVG + "desc", SVG + "style")
        rect = [e for e in root if e.tag not in skip][0]
        self.assertEqual(rect.tag, SVG + "rect")
        self.assertEqual(rect.get("fill").lower(), "#000000")
        self.assertEqual(float(rect.get("x", "0")), 0)
        self.assertEqual(float(rect.get("y", "0")), 0)
        self.assertIn(rect.get("width"), ("1920", "100%"))
        self.assertIn(rect.get("height"), ("1080", "100%"))

    def test_pure(self):
        self.assertEqual(t.title_svg("grab a flag", "in unbound", 1920, 1080),
                         t.title_svg("grab a flag", "in unbound", 1920, 1080))

    def test_same_errors_as_layout(self):
        with self.assertRaises(ValueError) as cm:
            t.title_svg("aGb", "", 1920, 1080)
        self.assertEqual(str(cm.exception), "unsupported character 'G'")


class LineHelpersTest(unittest.TestCase):
    def test_line_box_keys_and_edges(self):
        x, baseline, scale, total = 100.0, 500.0, 2.5, 40.0
        box = t.line_box(x, baseline, scale, total)
        self.assertEqual(set(box), {"x", "baseline", "left", "right", "top", "bottom"})
        self.assertAlmostEqual(box["x"], x)
        self.assertAlmostEqual(box["baseline"], baseline)
        self.assertAlmostEqual(box["left"], x - make_logo.STROKE / 2 * scale)
        self.assertAlmostEqual(box["right"], x + (total + make_logo.STROKE / 2) * scale)
        self.assertAlmostEqual(box["top"], baseline + t.BOX_TOP * scale)
        self.assertAlmostEqual(box["bottom"], baseline + t.BOX_BOTTOM * scale)


class DefaultTaglineTest(unittest.TestCase):
    def test_default_tagline_is_in_unbound_and_laid_out(self):
        self.assertEqual(t.DEFAULT_TAGLINE, "in Unbound")
        self.assertIsNotNone(t.title_layout("jetting", t.DEFAULT_TAGLINE, 1920, 1080)["tagline"])


class LineSvgColourTest(unittest.TestCase):
    BOX = t.line_box(100.0, 200.0, 2.0, alphabet.layout("in Unbound", 0.0, 0.0)[1])

    def line(self, *colour):
        return t.line_svg("in Unbound", "ln", self.BOX, 2.0, make_logo.SMALL_OUTLINE, *colour)

    def glow_rect_fills(self, body):
        root = ET.fromstring(f'<svg xmlns="http://www.w3.org/2000/svg">{body}</svg>')
        return [r.get("fill") for r in root.iter(SVG + "rect")]

    def ids(self, defs, body):
        doc = f'<svg xmlns="http://www.w3.org/2000/svg"><defs>{"".join(defs)}</defs>{body}</svg>'
        return sorted(e.get("id") for e in ET.fromstring(doc).iter() if e.get("id"))

    def test_default_colour_is_the_logo_glow(self):
        self.assertEqual(self.line(), self.line(make_logo.GLOW))

    def test_colour_fills_the_glow_rect(self):
        _, body = self.line("#ffffff")
        fills = self.glow_rect_fills(body)
        self.assertTrue(fills)
        self.assertEqual(set(fills), {"#ffffff"})

    def test_ids_do_not_depend_on_the_colour(self):
        ids = self.ids(*self.line())
        self.assertTrue(ids)
        self.assertTrue(all(i.startswith("ln") for i in ids))
        self.assertEqual(self.ids(*self.line("#ffffff")), ids)


class LineSvgExtraTest(unittest.TestCase):
    TEXTS = ("grab a flag", "in unbound", "in Unbound")
    PIECE = ("line", (0.0, 10.0), (40.0, 10.0))

    def line(self, text, *args, **kwargs):
        box = t.line_box(100.0, 200.0, 2.0, alphabet.layout(text, 0.0, 0.0)[1])
        return t.line_svg(text, "ln", box, 2.0, make_logo.SMALL_OUTLINE, *args, **kwargs)

    def mask_strokes(self, defs):
        doc = f'<svg xmlns="http://www.w3.org/2000/svg"><defs>{"".join(defs)}</defs></svg>'
        mask = next(ET.fromstring(doc).iter(SVG + "mask"))
        white = ("#fff", "#ffffff", "white")
        black = ("#000", "#000000", "black")
        out = []
        for e in mask.iter():
            stroke = (e.get("stroke") or "").lower()
            if stroke in white:
                out.append(("w", ET.tostring(e)))
            elif stroke in black:
                out.append(("b", ET.tostring(e)))
        return out

    def ids(self, defs, body):
        doc = f'<svg xmlns="http://www.w3.org/2000/svg"><defs>{"".join(defs)}</defs>{body}</svg>'
        return sorted(e.get("id") for e in ET.fromstring(doc).iter() if e.get("id"))

    def rects(self, body):
        root = ET.fromstring(f'<svg xmlns="http://www.w3.org/2000/svg">{body}</svg>')
        return [dict(r.attrib) for r in root.iter(SVG + "rect")]

    def test_empty_extra_equals_no_extra(self):
        for text in self.TEXTS:
            with self.subTest(text=text):
                self.assertEqual(self.line(text, extra=()), self.line(text))

    def test_one_extra_piece_adds_one_white_and_one_black_stroke_in_place(self):
        base = self.mask_strokes(self.line("grab a flag")[0])
        more = self.mask_strokes(self.line("grab a flag", extra=[self.PIECE])[0])
        self.assertEqual(len(more), len(base) + 2)
        self.assertEqual(sum(k == "w" for k, _ in more), sum(k == "w" for k, _ in base) + 1)
        self.assertEqual(sum(k == "b" for k, _ in more), sum(k == "b" for k, _ in base) + 1)
        first_black = [k for k, _ in more].index("b")
        new = [i for i, item in enumerate(more) if item not in base]
        self.assertEqual(len(new), 2)
        white_i, black_i = sorted(new, key=lambda i: more[i][0] != "w")
        self.assertEqual(more[white_i][0], "w")
        self.assertLess(white_i, first_black)
        self.assertEqual(more[black_i][0], "b")
        last_glyph_black = max(i for i, (k, _) in enumerate(more) if k == "b" and i != black_i)
        self.assertGreater(black_i, last_glyph_black)

    def test_extra_keeps_ids_and_glow_rect(self):
        for text in self.TEXTS:
            plain = self.line(text)
            more = self.line(text, extra=[self.PIECE])
            with self.subTest(text=text):
                self.assertEqual(self.ids(*more), self.ids(*plain))
                self.assertEqual(self.rects(more[1]), self.rects(plain[1]))


class MainTest(unittest.TestCase):
    def run_main(self, argv):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            code = t.main(argv)
        return code, err.getvalue()

    def test_bad_input_exits_2_and_writes_nothing(self):
        cases = (
            ["Grab"],
            ["grab", "--tagline", "X"],
            [LONG],
            ["grab", "--size", "63x1080"],
            ["grab", "--size", "1920x"],
            ["grab", "--size", "ax1080"],
            ["grab", "--bogus"],
        )
        for argv in cases:
            with self.subTest(argv=argv), tempfile.TemporaryDirectory() as tmp:
                out = os.path.join(tmp, "sub", "t.png")
                svg = os.path.join(tmp, "sub", "t.svg")
                code, err = self.run_main([argv[0], out, *argv[1:], "--svg", svg])
                self.assertEqual(code, 2)
                self.assertTrue(err.startswith("make_title: "), err)
                self.assertEqual(os.listdir(tmp), [])

    def test_size_error_reported_before_bad_text(self):
        with tempfile.TemporaryDirectory() as tmp:
            code, err = self.run_main(["Grab", os.path.join(tmp, "t.png"), "--size", "63x1080"])
            self.assertEqual(code, 2)
            self.assertEqual(err.strip(), "make_title: size must be at least 64x64")
            code, err = self.run_main(["Grab", os.path.join(tmp, "t.png"), "--size", "ax1080"])
            self.assertEqual(code, 2)
            self.assertNotIn("unsupported character", err)
            self.assertEqual(os.listdir(tmp), [])

    def test_missing_output_exits_2(self):
        code, err = self.run_main(["grab"])
        self.assertEqual(code, 2)
        self.assertTrue(err.startswith("make_title: "), err)

    @unittest.skipIf(shutil.which("rsvg-convert") is None, "rsvg-convert not installed")
    def test_smoke_writes_png_of_the_frame_size(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "new", "t.png")
            svg = os.path.join(tmp, "t.svg")
            code, err = self.run_main(["grab a flag", out, "--svg", svg])
            self.assertEqual(code, 0, err)
            with open(out, "rb") as fh:
                head = fh.read(24)
            self.assertEqual(head[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(head[12:16], b"IHDR")
            self.assertEqual(struct.unpack(">II", head[16:24]), (1920, 1080))
            with open(svg, encoding="utf-8") as fh:
                self.assertEqual(fh.read(),
                                 t.title_svg("grab a flag", t.DEFAULT_TAGLINE, 1920, 1080))


KICKER = "today we learn about"
LONG_KICKER = " ".join(["kicker"] * 20)


class KickerTest(unittest.TestCase):
    def assertNear(self, a, b):
        self.assertLessEqual(abs(a - b), TOL, f"{a} != {b}")

    def check_relations(self, title, kicker, width=1920, height=1080):
        lay = t.title_layout(title, "in unbound", width, height, kicker=kicker)
        s, ti, tg, ki = lay["scale"], lay["title"], lay["tagline"], lay["kicker"]
        self.assertNear((ki["left"] + ki["right"]) / 2, width / 2)
        self.assertNear(ti["top"] - ki["bottom"], t.LINE_GAP * s)
        self.assertNear((ki["top"] + tg["bottom"]) / 2, height / 2)
        self.assertNear((ti["left"] + ti["right"]) / 2, width / 2)
        self.assertNear(tg["right"], max(ti["right"], ki["right"]))
        self.assertNear(tg["top"] - ti["bottom"], make_logo.STROKE * s)
        # The kicker box is the line box at tagline scale.
        ks = s * t.TAGLINE_SCALE
        self.assertNear(ki["top"], ki["baseline"] + t.BOX_TOP * ks)
        self.assertNear(ki["bottom"], ki["baseline"] + t.BOX_BOTTOM * ks)
        return lay

    def test_relations_short_title_wider_kicker(self):
        lay = self.check_relations("jetting", KICKER)
        self.assertGreater(visible(lay["kicker"]), visible(lay["title"]))

    def test_relations_long_title_narrower_kicker(self):
        lay = self.check_relations("midair a friend", "today")
        self.assertLess(visible(lay["kicker"]), visible(lay["title"]))

    def test_relations_at_other_sizes(self):
        for width, height in SIZES:
            with self.subTest(size=(width, height)):
                self.check_relations("jetting", "today", width, height)

    def test_tagline_ends_under_the_wider_of_title_and_kicker_at_both_sizes(self):
        for title, kicker, kicker_wider in (("jetting", KICKER, True),
                                            ("midair a friend", "today", False)):
            for width, height in ((1920, 1080), (1280, 720)):
                with self.subTest(title=title, size=(width, height)):
                    lay = self.check_relations(title, kicker, width, height)
                    ti, ki, tg = lay["title"], lay["kicker"], lay["tagline"]
                    self.assertEqual(visible(ki) > visible(ti), kicker_wider)
                    self.assertNear(tg["right"], (ki if kicker_wider else ti)["right"])

    def test_no_kicker_tagline_ends_under_the_title_at_both_sizes(self):
        for width, height in ((1920, 1080), (1280, 720)):
            with self.subTest(size=(width, height)):
                lay = t.title_layout("jetting", t.DEFAULT_TAGLINE, width, height)
                self.assertNear(lay["tagline"]["right"], lay["title"]["right"])

    def test_kicker_without_tagline_centres_kicker_to_title(self):
        lay = t.title_layout("jetting", "", 1920, 1080, kicker=KICKER)
        self.assertIsNone(lay["tagline"])
        self.assertNear((lay["kicker"]["top"] + lay["title"]["bottom"]) / 2, 540)

    def test_empty_kicker_equals_old_result(self):
        for tagline in TAGLINES:
            with self.subTest(tagline=tagline):
                old = t.title_layout("grab a flag", tagline, 1920, 1080)
                self.assertEqual(t.title_layout("grab a flag", tagline, 1920, 1080, kicker=""),
                                 old)
                self.assertIsNone(old["kicker"])
                self.assertEqual(t.title_svg("grab a flag", tagline, 1920, 1080, kicker=""),
                                 t.title_svg("grab a flag", tagline, 1920, 1080))

    def test_bad_kicker_message(self):
        with self.assertRaises(ValueError) as cm:
            t.title_layout("grab", "in unbound", 1920, 1080, kicker="to;day")
        self.assertEqual(str(cm.exception), "kicker: unsupported character ';'")

    def test_kicker_too_wide_message(self):
        w = visible(t.title_layout("a", "", 8000, 1080, kicker=LONG_KICKER)["kicker"])
        self.assertGreater(w, 0.9 * 1920)
        with self.assertRaises(ValueError) as cm:
            t.title_layout("a", "", 1920, 1080, kicker=LONG_KICKER)
        self.assertEqual(str(cm.exception),
                         f"kicker is {round(w)} px wide, more than 90 % of the frame's 1920 px")

    def test_check_order_with_kicker(self):
        cases = (
            (("grab", "in unbound", 63, 1080, ";"), "size must be at least 64x64"),
            (("Grab", "in unbound", 1920, 1080, ";"), "unsupported character 'G'"),
            (("grab", "in ;", 1920, 1080, ";"), "tagline: unsupported character ';'"),
            ((LONG, "in unbound", 1920, 1080, ";"), "kicker: unsupported character ';'"),
            ((LONG, LONG_TAG, 1920, 1080, LONG_KICKER), "title is "),
            (("a", LONG_TAG, 1920, 1080, LONG_KICKER), "tagline is "),
        )
        for (title, tagline, w, h, kicker), prefix in cases:
            for fn in (t.title_layout, t.title_svg):
                with self.subTest(fn=fn.__name__, title=title, kicker=kicker):
                    with self.assertRaises(ValueError) as cm:
                        fn(title, tagline, w, h, kicker=kicker)
                    self.assertTrue(str(cm.exception).startswith(prefix), str(cm.exception))

    def test_svg_draws_kicker_group_only_with_a_kicker(self):
        with_k = ET.fromstring(t.title_svg("jetting", "in unbound", 1920, 1080, kicker=KICKER))
        without = ET.fromstring(t.title_svg("jetting", "in unbound", 1920, 1080))
        kick = [e for e in with_k.iter() if (e.get("id") or "").startswith("kicker")]
        self.assertTrue(kick)
        self.assertFalse([e for e in without.iter() if (e.get("id") or "").startswith("kicker")])
        ids = [e.get("id") for e in with_k.iter() if e.get("id") is not None]
        self.assertEqual(len(ids), len(set(ids)))

    @unittest.skipIf(shutil.which("rsvg-convert") is None, "rsvg-convert not installed")
    def test_cli_kicker_reaches_the_svg(self):
        with tempfile.TemporaryDirectory() as tmp:
            out, svg = os.path.join(tmp, "t.png"), os.path.join(tmp, "t.svg")
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = t.main(["jetting", out, "--kicker", KICKER, "--svg", svg])
            self.assertEqual(code, 0, err.getvalue())
            with open(svg, encoding="utf-8") as f:
                doc = f.read()
            self.assertEqual(doc,
                             t.title_svg("jetting", t.DEFAULT_TAGLINE, 1920, 1080, kicker=KICKER))
            self.assertTrue(
                [e for e in ET.fromstring(doc).iter() if (e.get("id") or "").startswith("kicker")]
            )

    def test_cli_bad_kicker_exits_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = t.main(["jetting", os.path.join(tmp, "t.png"), "--kicker", "X;"])
            self.assertEqual(code, 2)
            self.assertTrue(err.getvalue().startswith("make_title: kicker: "), err.getvalue())
            self.assertEqual(os.listdir(tmp), [])


if __name__ == "__main__":
    unittest.main()
