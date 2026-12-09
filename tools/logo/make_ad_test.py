# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for make_ad.py, written from its module and function docstrings."""

import contextlib
import io
import os
import re
import shutil
import struct
import sys
import tempfile
import unittest
import unittest.mock
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alphabet  # noqa: E402
import make_ad as ad  # noqa: E402
import make_logo  # noqa: E402
import make_title  # noqa: E402

TOL = 1e-6
SIZES = ((1920, 1080), (1280, 720))
HEADING = "Unbound"
LINES = ["is a prototype based on my 2013 design docs.",
         "playtests will happen regularly in december.",
         "stay tuned."]  # fmt: skip
SIGNATURE = "- tumi"
BOX_HEIGHT = make_title.BOX_BOTTOM - make_title.BOX_TOP
LONG_HEADING = "m" * 40


def visible(box):
    return box["right"] - box["left"]


class AdLayoutTest(unittest.TestCase):
    def assertNear(self, a, b):
        self.assertLessEqual(abs(a - b), TOL, f"{a} != {b}")

    def check_relations(self, lay, lines, signature, width, height):
        b = lay["body_scale"]
        he = lay["heading"]
        boxes = lay["lines"]
        sig = lay["signature"]
        self.assertEqual(len(boxes), len(lines))
        keys = set(make_title.line_box(0.0, 0.0, 1.0, 1.0))
        for box in [he, *boxes] + ([sig] if sig else []):
            self.assertEqual(set(box), keys)
        self.assertNear(he["left"] + he["right"], width)
        for box in boxes:
            self.assertNear(box["x"], boxes[0]["x"])
        self.assertNear(min(x["left"] for x in boxes) + max(x["right"] for x in boxes), width)
        self.assertNear(boxes[0]["top"] - he["bottom"], BOX_HEIGHT * b)
        for upper, lower in zip(boxes, boxes[1:]):
            self.assertNear(lower["top"] - upper["bottom"], make_title.LINE_GAP * b)
        if signature:
            self.assertIsNotNone(sig)
            self.assertNear(sig["right"], max(x["right"] for x in boxes))
            self.assertNear(sig["top"] - boxes[-1]["bottom"], make_title.LINE_GAP * b)
            bottom = sig["bottom"]
        else:
            self.assertIsNone(sig)
            bottom = boxes[-1]["bottom"]
        self.assertNear(he["top"] + bottom, height)
        for box in boxes + ([sig] if sig else []):
            self.assertLessEqual(visible(box), ad.BODY_MAX_SHARE * width + TOL)
        self.assertNear(lay["scale"], make_title.PX_PER_UNIT_AT_1080 * height / 1080)

    def test_relations_committed_text_with_and_without_signature_and_one_line(self):
        for width, height in SIZES:
            for lines in (LINES, LINES[:1], ["stay tuned."]):
                for signature in (SIGNATURE, ""):
                    with self.subTest(size=(width, height), lines=lines, signature=signature):
                        lay = ad.ad_layout(HEADING, lines, signature, width, height)
                        self.check_relations(lay, lines, signature, width, height)

    def test_body_scale_is_tagline_scale_when_lines_are_short(self):
        for width, height in SIZES:
            lay = ad.ad_layout(HEADING, ["stay tuned."], "", width, height)
            self.assertNear(lay["body_scale"], make_title.TAGLINE_SCALE * lay["scale"])

    def test_body_scale_shrinks_for_a_wide_line(self):
        for width, height in SIZES:
            lay = ad.ad_layout(HEADING, LINES, SIGNATURE, width, height)
            self.assertLess(lay["body_scale"], make_title.TAGLINE_SCALE * lay["scale"])
            widest = max(visible(x) for x in lay["lines"])
            self.assertNear(widest, ad.BODY_MAX_SHARE * width)

    def test_wide_signature_also_shrinks_the_body(self):
        line, signature = LINES[1], LINES[0]
        short = ad.ad_layout(HEADING, [line], "", 1920, 1080)
        wide = ad.ad_layout(HEADING, [line], signature, 1920, 1080)
        self.assertLess(wide["body_scale"], short["body_scale"])
        self.assertGreater(visible(wide["signature"]), max(visible(x) for x in wide["lines"]))
        self.assertNear(visible(wide["signature"]), ad.BODY_MAX_SHARE * 1920)
        self.assertGreaterEqual(wide["signature"]["left"], 0.0)

    def test_a_signature_reaching_left_of_the_frame_is_an_error(self):
        self.assertRegex(
            self.error(HEADING, ["a"], LINES[0], 1920, 1080),
            r"^signature's left edge is at -\d+ px, left of the frame$",
        )

    def test_a_stack_taller_than_the_frame_is_an_error(self):
        for signature in ("", SIGNATURE):
            with self.subTest(signature=signature):
                self.assertRegex(
                    self.error(HEADING, ["stay tuned."] * 40, signature, 1920, 1080),
                    r"^card is \d+ px tall, more than the frame's 1080 px$",
                )

    def test_heading_is_drawn_at_scale(self):
        lay = ad.ad_layout(HEADING, ["stay tuned."], "", 1920, 1080)
        total = alphabet.layout(HEADING, 0.0, 0.0)[1]
        self.assertNear(visible(lay["heading"]), (total + make_logo.STROKE) * lay["scale"])

    def error(self, *args):
        with self.assertRaises(ValueError) as cm:
            ad.ad_layout(*args)
        return str(cm.exception)

    def test_errors_in_documented_order(self):
        size = "size must be at least 64x64"
        self.assertEqual(self.error("Grab", ["a"], "", 63, 1080), size)
        self.assertEqual(self.error("grab", [], "", 1920, 63), size)
        self.assertEqual(self.error("Grab", [], "x,", 1920, 1080), "no body line")
        self.assertEqual(
            self.error("Grab", ["a,b"], "x,", 1920, 1080), "heading: unsupported character 'G'"
        )
        self.assertEqual(
            self.error("grab", ["ok", "a,b", "c;"], "x,", 1920, 1080),
            "line 2: unsupported character ','",
        )
        self.assertEqual(
            self.error(LONG_HEADING, ["ok"], "x,", 1920, 1080),
            "signature: unsupported character ','",
        )
        self.assertRegex(
            self.error(LONG_HEADING, ["ok"], "", 1920, 1080),
            r"^heading is \d+ px wide, more than 90 % of the frame's 1920 px$",
        )

    def test_size_boundary(self):
        ad.ad_layout("a", ["b"], "", 64, 64)
        self.assertEqual(self.error("a", ["b"], "", 64, 63), "size must be at least 64x64")
        self.assertEqual(self.error("a", ["b"], "", 63, 64), "size must be at least 64x64")

    def test_over_width_message_rounds_the_visible_width(self):
        wide = ad.ad_layout(LONG_HEADING, ["ok"], "", 100000, 1080)
        w = round(visible(wide["heading"]))
        self.assertEqual(
            self.error(LONG_HEADING, ["ok"], "", 1920, 1080),
            f"heading is {w} px wide, more than 90 % of the frame's 1920 px",
        )

    def test_pure(self):
        lines = list(LINES)
        args = (HEADING, lines, SIGNATURE, 1920, 1080)
        self.assertEqual(ad.ad_layout(*args), ad.ad_layout(*args))
        self.assertEqual(lines, LINES)


class AdSvgTest(unittest.TestCase):
    def test_document_ids_and_one_group_per_text(self):
        for signature in (SIGNATURE, ""):
            with self.subTest(signature=signature):
                doc = ad.ad_svg(HEADING, LINES, signature, 1280, 720)
                self.assertIn('viewBox="0 0 1280 720"', doc)
                self.assertRegex(doc, r'<svg[^>]*\swidth="1280"')
                self.assertRegex(doc, r'<svg[^>]*\sheight="720"')
                ids = re.findall(r'\bid="([^"]+)"', doc)
                self.assertEqual(len(ids), len(set(ids)))
                expected = ["heading"] + [f"line{i}" for i in range(1, len(LINES) + 1)]
                for uid in expected:
                    self.assertTrue(any(i.startswith(uid) for i in ids), uid)
                has_signature = any(i.startswith("signature") for i in ids)
                self.assertEqual(has_signature, bool(signature))
                self.assertFalse(any(i.startswith(f"line{len(LINES) + 1}") for i in ids))

    def test_first_drawn_element_is_black_full_frame(self):
        doc = ad.ad_svg(HEADING, LINES, SIGNATURE, 1920, 1080)
        first = re.search(r"<svg[^>]*>\s*<(\w+)([^>]*)>", doc)
        self.assertEqual(first.group(1), "rect")
        for want in ('width="1920"', 'height="1080"', 'fill="#000000"'):
            self.assertIn(want, first.group(2))

    def test_same_errors_as_layout(self):
        for args in (("Grab", ["a"], "", 63, 1080), ("grab", [], "", 1920, 1080),
                     ("grab", ["a,b"], "", 1920, 1080), ("grab", ["a"], "x,", 1920, 1080)):
            with self.subTest(args=args):
                with self.assertRaises(ValueError) as l_cm:
                    ad.ad_layout(*args)
                with self.assertRaises(ValueError) as s_cm:
                    ad.ad_svg(*args)
                self.assertEqual(str(s_cm.exception), str(l_cm.exception))

    def test_pure(self):
        args = (HEADING, LINES, SIGNATURE, 1920, 1080)
        self.assertEqual(ad.ad_svg(*args), ad.ad_svg(*args))


def png_is_opaque(data):
    """True when the PNG has no alpha (and no tRNS), or is 8-bit RGBA with every alpha 255."""
    bit_depth, color_type, interlace = data[24], data[25], data[28]
    if color_type in (0, 2, 3):
        return b"tRNS" not in data
    if color_type != 6 or bit_depth != 8 or interlace != 0:
        return False
    width, height = struct.unpack(">II", data[16:24])
    pos, idat = 8, b""
    while pos < len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        if data[pos + 4 : pos + 8] == b"IDAT":
            idat += data[pos + 8 : pos + 8 + length]
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 4 + 1
    prev = bytearray(width * 4)
    for row in range(height):
        kind = raw[row * stride]
        line = bytearray(raw[row * stride + 1 : (row + 1) * stride])
        for i in range(len(line)):
            left = line[i - 4] if i >= 4 else 0
            up = prev[i]
            corner = prev[i - 4] if i >= 4 else 0
            if kind == 1:
                pred = left
            elif kind == 2:
                pred = up
            elif kind == 3:
                pred = (left + up) // 2
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                pred = left if pa <= pb and pa <= pc else (up if pb <= pc else corner)
            else:
                pred = 0
            line[i] = (line[i] + pred) & 255
        if any(line[i] != 255 for i in range(3, len(line), 4)):
            return False
        prev = line
    return True


class MainTest(unittest.TestCase):
    def run_main(self, argv, path=None):
        err = io.StringIO()
        env = {"PATH": path} if path is not None else {}
        with unittest.mock.patch.dict(os.environ, env), contextlib.redirect_stderr(err):
            code = ad.main(argv)
        return code, err.getvalue()

    def test_bad_input_exits_2_and_writes_nothing(self):
        good = ["--heading", "a", "--line", "b"]
        cases = (
            ["--heading", "unbound"],
            ["--line", "a"],
            ["--heading", "Grab", "--line", "a"],
            ["--heading", "a", "--line", "a,b"],
            good + ["--signature", "x,"],
            ["--heading", LONG_HEADING, "--line", "a"],
            good + ["--size", "63x1080"],
            good + ["--size", "1920x"],
            good + ["--size", "ax1080"],
            good + ["--bogus"],
        )
        for argv in cases:
            with self.subTest(argv=argv), tempfile.TemporaryDirectory() as tmp:
                out = os.path.join(tmp, "sub", "a.png")
                svg = os.path.join(tmp, "sub", "a.svg")
                code, err = self.run_main([out, *argv, "--svg", svg])
                self.assertEqual(code, 2)
                self.assertTrue(err.startswith("make_ad: "), err)
                self.assertEqual(os.listdir(tmp), [])

    def test_missing_output_exits_2(self):
        code, err = self.run_main(["--heading", "a", "--line", "b"])
        self.assertEqual(code, 2)
        self.assertTrue(err.startswith("make_ad: "), err)

    def test_size_error_reported_before_bad_text(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "a.png")
            code, err = self.run_main([out, "--heading", "Grab", "--line", "a", "--size", "63x1080"])
            self.assertEqual(code, 2)
            self.assertEqual(err.strip(), "make_ad: size must be at least 64x64")

    def test_bad_input_is_reported_before_rsvg_convert_is_looked_up(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "a.png")
            code, err = self.run_main([out, "--heading", "Grab", "--line", "a"], path=tmp)
            self.assertEqual(code, 2)
            self.assertEqual(err.strip(), "make_ad: heading: unsupported character 'G'")

    def test_missing_rsvg_convert_exits_1(self):
        with tempfile.TemporaryDirectory() as tmp:
            empty = os.path.join(tmp, "bin")
            os.mkdir(empty)
            out = os.path.join(tmp, "a.png")
            code, err = self.run_main(
                [out, "--heading", "unbound", "--line", "stay tuned."], path=empty
            )
            self.assertEqual(code, 1)
            self.assertIn("make_ad: rsvg-convert not found", err)
            self.assertFalse(os.path.exists(out))

    @unittest.skipIf(shutil.which("rsvg-convert") is None, "rsvg-convert not installed")
    def test_smoke_writes_an_opaque_png_of_the_given_size(self):
        for size, extra in (((1920, 1080), []), ((1280, 720), ["--size", "1280x720"])):
            with self.subTest(size=size), tempfile.TemporaryDirectory() as tmp:
                out = os.path.join(tmp, "new", "a.png")
                svg = os.path.join(tmp, "a.svg")
                argv = [out, "--heading", HEADING]
                for line in LINES:
                    argv += ["--line", line]
                code, err = self.run_main(argv + ["--signature", SIGNATURE, "--svg", svg, *extra])
                self.assertEqual(code, 0, err)
                with open(out, "rb") as fh:
                    data = fh.read()
                self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
                self.assertEqual(data[12:16], b"IHDR")
                self.assertEqual(struct.unpack(">II", data[16:24]), size)
                self.assertTrue(png_is_opaque(data))
                with open(svg, encoding="utf-8") as fh:
                    self.assertEqual(fh.read(), ad.ad_svg(HEADING, LINES, SIGNATURE, *size))


if __name__ == "__main__":
    unittest.main()
