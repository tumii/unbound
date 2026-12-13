# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests lesson.py against its docstrings and LESSON.md: wrap_text, load_lesson, panel_svg,
summary_svg, expected_length_ms, build_edit, main."""

import contextlib
import copy
import io
import json
import os
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest
import unittest.mock
import xml.etree.ElementTree as ET

import alphabet
import assemble
import edit
import lesson
import make_logo
import make_title

SVG = "{http://www.w3.org/2000/svg}"
GREEN = "#8fd6a0"
PANEL_TEXT_W = 328  # documented text width of the info panel
HAS_FFMPEG = bool(shutil.which("ffmpeg") and shutil.which("ffprobe"))
TIMING = {"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000, "title_ms": 1500,
          "ad_ms": 4000, "fade_ms": 300}  # fmt: skip
ASSETS = {name: f"/abs/{name}.png" for name in ("logo_from", "logo", "title", "summary", "ad")}


def longest(ch, px, bold, width=PANEL_TEXT_W):
    """The most repetitions of `ch` whose text_width stays within `width`."""
    n = 1
    while lesson.text_width(ch * (n + 1), px, bold) <= width:
        n += 1
    return n


def valid_lesson():
    return {
        "logo_from": "core.effect",
        "kicker": "today we learn about",
        "title": "jetting",
        "points": ["ground effect"],
        "segments": [{"split": "hover.mp4", "in_ms": 0, "out_ms": 1000, "point": 1,
                      "body": "higher near the floor"}],
        "summary_ms": 2000,
        "summary": [{"key": "ground effect", "body": "more lift near the floor"}],
    }  # fmt: skip


def grid_segment(point=1, tiles=None, duration_ms=1000):
    if tiles is None:
        tiles = ["U"] + [{"file": f"t{k}.mp4", "in_ms": 0} for k in range(8)]
    return {"grid": tiles, "duration_ms": duration_ms, "point": point, "body": "everyone"}


def segment_ms(data):
    return [s["out_ms"] - s["in_ms"] if "split" in s else s["duration_ms"]
            for s in data["segments"]]


def with_assets(count):
    assets = dict(ASSETS)
    assets.update({f"segment_{k}": f"/abs/segment_{k}.mp4" for k in range(1, count + 1)})
    return assets


class TextWidthTest(unittest.TestCase):
    def test_width_is_additive_and_scales_with_px(self):
        for bold in (False, True):
            with self.subTest(bold=bold):
                a, b = lesson.text_width("ab", 30, bold), lesson.text_width("cd e", 30, bold)
                self.assertAlmostEqual(lesson.text_width("abcd e", 30, bold), a + b)
                self.assertAlmostEqual(lesson.text_width("abcd e", 60, bold), 2 * (a + b))
                self.assertEqual(lesson.text_width("", 30, bold), 0)

    def test_width_uses_the_advance_tables(self):
        for bold, table in ((False, lesson.ADVANCE_REGULAR), (True, lesson.ADVANCE_BOLD)):
            with self.subTest(bold=bold):
                self.assertEqual(len(table), 95)  # one advance per printable-ASCII glyph
                for ch in " AmW~":
                    self.assertAlmostEqual(lesson.text_width(ch, 10, bold),
                                           table[ord(ch) - 32] * 10)

    def test_wide_letters_are_wider_than_narrow_ones(self):
        self.assertGreater(lesson.text_width("mmmm", 30, False),
                           lesson.text_width("iiii", 30, False))
        self.assertGreater(lesson.text_width("abc", 30, True), lesson.text_width("abc", 30, False))


class WrapTextTest(unittest.TestCase):
    def wrap(self, text, px=30, width=PANEL_TEXT_W, bold=False):
        return lesson.wrap_text(text, px, width, bold, "here")

    def test_fitting_text_is_one_line(self):
        self.assertEqual(self.wrap("more lift"), ["more lift"])

    def test_line_at_the_width_stays_and_one_more_word_wraps(self):
        for px, bold, ch in ((40, True, "m"), (30, False, "w"), (26, False, "a")):
            with self.subTest(px=px, bold=bold):
                n = longest(ch, px, bold)
                head = ch * (n - 2) + " " + ch
                if lesson.text_width(head, px, bold) <= PANEL_TEXT_W:
                    self.assertEqual(self.wrap(head, px=px, bold=bold), [head])
                self.assertEqual(self.wrap(ch * n, px=px, bold=bold), [ch * n])
                self.assertEqual(self.wrap(ch * n + " " + ch, px=px, bold=bold), [ch * n, ch])

    def test_every_line_within_the_width_and_greedy(self):
        text = " ".join(["ab", "cdefg", "hij", "klmnopq", "r", "stuvwx", "yz", "MWm"] * 6)
        lines = self.wrap(text)
        self.assertGreater(len(lines), 1)
        self.assertEqual(" ".join(lines), text)
        for k, line in enumerate(lines):
            self.assertLessEqual(lesson.text_width(line, 30, False), PANEL_TEXT_W)
            if k + 1 < len(lines):  # greedy: the next word would not have fitted
                nxt = line + " " + lines[k + 1].split(" ")[0]
                self.assertGreater(lesson.text_width(nxt, 30, False), PANEL_TEXT_W)

    def test_repeated_spaces_collapse_and_never_lead_or_trail(self):
        n = longest("z", 30, False)
        lines = self.wrap("  more   lift  " + "z" * n + "   near ")
        self.assertEqual(lines, ["more lift", "z" * n, "near"])

    def test_empty_and_spaces_only_give_no_lines(self):
        self.assertEqual(self.wrap(""), [])
        self.assertEqual(self.wrap("    "), [])

    def test_too_wide_word_raises_with_the_message(self):
        word = "w" * (longest("w", 30, False) + 1)
        with self.assertRaises(lesson.LessonError) as cm:
            self.wrap("ok " + word)
        self.assertEqual(str(cm.exception), f"here: word '{word}' is wider than {PANEL_TEXT_W} px")


class LoadLessonCase(unittest.TestCase):
    """A temp lesson file and its load and error helpers."""

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.path = pathlib.Path(self.dir.name) / "lesson.json"

    def write(self, data):
        self.path.write_text(data if isinstance(data, str) else json.dumps(data))
        return self.path

    def load(self, data):
        return lesson.load_lesson(self.write(data))

    def mutated(self, fn):
        data = valid_lesson()
        fn(data)
        return data

    def error(self, data):
        with self.assertRaises(lesson.LessonError) as cm:
            self.load(data)
        return str(cm.exception)

    def assertError(self, data, where, *needles):
        message = self.error(data)
        self.assertTrue(message.startswith(where + ": "), message)
        for needle in needles:
            self.assertIn(needle, message)


class LoadLessonTest(LoadLessonCase):
    def test_minimal_valid_lesson_loads(self):
        self.assertEqual(self.load(valid_lesson()), valid_lesson())

    def test_grid_segment_with_note_loads(self):
        data = valid_lesson()
        data["segments"].append(dict(grid_segment(), note="watch the fuel"))
        self.assertEqual(self.load(data), data)

    def test_each_required_key_missing(self):
        for key in valid_lesson():
            with self.subTest(key=key):
                self.assertError(self.mutated(lambda d: d.pop(key)), "lesson",
                                 f"{key} is required")
        for key in ("in_ms", "out_ms", "point", "body"):
            with self.subTest(segment_key=key):
                self.assertError(self.mutated(lambda d: d["segments"][0].pop(key)),
                                 "segments[0]", f"{key} is required")
        for key in ("duration_ms", "point", "body"):
            with self.subTest(grid_key=key):
                def drop(d):
                    seg = grid_segment()
                    seg.pop(key)
                    d["segments"].append(seg)
                self.assertError(self.mutated(drop), "segments[1]", f"{key} is required")
        for key in ("key", "body"):
            with self.subTest(summary_key=key):
                self.assertError(self.mutated(lambda d: d["summary"][0].pop(key)),
                                 "summary[0]", f"{key} is required")
        with self.subTest(tile_key="in_ms"):
            def drop_tile(d):
                d["segments"].append(grid_segment())
                d["segments"][1]["grid"][1].pop("in_ms")
            self.assertError(self.mutated(drop_tile), "segments[1].grid[1]", "in_ms is required")

    def test_unknown_key_at_each_level(self):
        def tile(d):
            d["segments"].append(grid_segment())
            d["segments"][1]["grid"][2]["x"] = 1
        cases = (
            (lambda d: d.update(x=1), "lesson"),
            (lambda d: d["segments"][0].update(x=1), "segments[0]"),
            (tile, "segments[1].grid[2]"),
            (lambda d: d["summary"][0].update(x=1), "summary[0]"),
        )
        for fn, where in cases:
            with self.subTest(where=where):
                self.assertError(self.mutated(fn), where, "unknown key 'x'")

    def test_unknown_key_reported_before_missing_key(self):
        self.assertError(self.mutated(lambda d: (d.pop("title"), d.update(x=1))), "lesson",
                         "unknown key 'x'")

    def test_both_and_neither_split_and_grid(self):
        both = self.mutated(lambda d: d["segments"][0].update(grid=grid_segment()["grid"]))
        neither = self.mutated(lambda d: d["segments"][0].pop("split"))
        for data in (both, neither):
            self.assertEqual(self.error(data), "segments[0]: exactly one of split, grid, design")

    def test_grid_must_have_exactly_nine_tiles(self):
        tile = {"file": "a.mp4", "in_ms": 0}
        for count in (8, 10):
            with self.subTest(count=count):
                data = valid_lesson()
                data["segments"] = [grid_segment(tiles=[dict(tile) for _ in range(count)])]
                self.assertError(data, "segments[0]", "grid")

    def test_tile_neither_u_nor_object(self):
        for bad in ("u", "X", 3, None, ["a.mp4"]):
            with self.subTest(tile=bad):
                data = valid_lesson()
                seg = grid_segment()
                seg["grid"][4] = bad
                data["segments"] = [seg]
                self.assertEqual(self.error(data),
                                 'segments[0].grid[4]: must be "U" or an object')

    def test_bad_file_names(self):
        for bad in ("dir/a.mp4", "dir\\a.mp4", "a.mov", "a.mp4.txt", "", 5):
            with self.subTest(split=bad):
                self.assertError(self.mutated(lambda d: d["segments"][0].update(split=bad)),
                                 "segments[0]", "split must be")
            with self.subTest(tile=bad):
                data = valid_lesson()
                seg = grid_segment()
                seg["grid"][1]["file"] = bad
                data["segments"] = [seg]
                self.assertError(data, "segments[0].grid[1]", "file must be")

    def test_point_out_of_range(self):
        for point in (0, 2):  # one point: 0 and len(points) + 1
            with self.subTest(point=point):
                self.assertError(self.mutated(lambda d: d["segments"][0].update(point=point)),
                                 "segments[0]", "point must be")
        data = self.mutated(lambda d: d["points"].append("fuel"))
        data["segments"][0]["point"] = 2
        self.assertEqual(self.load(data)["segments"][0]["point"], 2)

    def test_out_ms_equal_to_in_ms_refused(self):
        data = self.mutated(lambda d: d["segments"][0].update(in_ms=500, out_ms=500))
        self.assertError(data, "segments[0]", "out_ms must be")
        data["segments"][0]["out_ms"] = 501
        self.load(data)

    def test_bool_is_not_an_int(self):
        cases = (
            (lambda d: d["segments"][0].update(in_ms=False), "segments[0]", "in_ms must be"),
            (lambda d: d["segments"][0].update(point=True), "segments[0]", "point must be"),
            (lambda d: d.update(summary_ms=True), "lesson", "summary_ms must be"),
        )
        for fn, where, needle in cases:
            with self.subTest(needle=needle):
                self.assertError(self.mutated(fn), where, needle)

    def test_points_limit(self):
        data = self.mutated(lambda d: d.update(points=[f"p{k}" for k in range(6)]))
        self.load(data)
        data["points"].append("p6")
        self.assertError(data, "lesson", "points must be")

    def test_summary_rows_limit(self):
        row = {"key": "k", "body": "b"}
        data = self.mutated(lambda d: d.update(summary=[dict(row) for _ in range(6)]))
        self.load(data)
        data["summary"].append(dict(row))
        self.assertError(data, "lesson", "summary must be")

    def test_summary_key_and_body_length_boundaries(self):
        key19, key20 = "abcd efgh ijkl mnop"[:19], "abcd efgh ijkl mnopq"
        body52 = "more lift near the floor and less fuel when you hover"[:52]
        body53 = body52 + "z"
        self.assertEqual((len(key19), len(key20), len(body52), len(body53)), (19, 20, 52, 53))
        ok = self.mutated(lambda d: d["summary"][0].update(key=key19, body=body52))
        self.load(ok)
        self.assertEqual(
            self.error(self.mutated(lambda d: d["summary"][0].update(key=key20))),
            "summary[0]: key is longer than 19 characters",
        )
        self.assertEqual(
            self.error(self.mutated(lambda d: d["summary"][0].update(body=body53))),
            "summary[0]: body is longer than 52 characters",
        )

    def test_panel_past_the_bottom_refused_one_line_shorter_accepted(self):
        # One keyword line, no note: the last body baseline is 190 + 64 + 42 * (lines - 1).
        lines = (1040 - 190 - 64) // 42 + 1
        word = "w" * longest("w", 30, False)  # one word per line
        fits = self.mutated(lambda d: d["segments"][0].update(body=" ".join([word] * lines)))
        self.load(fits)
        over = self.mutated(
            lambda d: d["segments"][0].update(body=" ".join([word] * (lines + 1)))
        )
        self.assertEqual(self.error(over), "segments[0]: panel text runs past the column's bottom")

    def test_too_long_word_in_a_body_gives_the_wrap_message(self):
        word = "w" * (longest("w", 30, False) + 1)
        message = self.error(self.mutated(lambda d: d["segments"][0].update(body=word)))
        self.assertEqual(message, f"segments[0]: word '{word}' is wider than {PANEL_TEXT_W} px")

    def test_widest_keyword_loads_and_one_wide_letter_more_is_refused(self):
        widest = "m" * longest("m", 40, True)
        self.load(self.mutated(lambda d: d.update(points=[widest])))
        over = widest + "m"
        message = self.error(self.mutated(lambda d: d.update(points=[over])))
        self.assertEqual(message, f"segments[0]: word '{over}' is wider than {PANEL_TEXT_W} px")

    def test_worst_case_wide_letter_keyword_refused(self):
        self.assertTrue(self.error(self.mutated(lambda d: d.update(points=["mmwwmmwwmmwwmm"])))
                        .startswith("segments[0]: word 'mmwwmmwwmmwwmm' is wider than"))

    def test_summary_key_and_body_wider_than_their_columns(self):
        key, body = "W" * 19, "W" * 52
        self.assertGreater(lesson.text_width(key, 48, True), 520)
        self.assertGreater(lesson.text_width(body, 38, False), 1000)
        self.assertEqual(self.error(self.mutated(lambda d: d["summary"][0].update(key=key))),
                         "summary[0]: key is wider than 520 px")
        self.assertEqual(self.error(self.mutated(lambda d: d["summary"][0].update(body=body))),
                         "summary[0]: body is wider than 1000 px")

    def test_length_is_checked_before_width(self):
        self.assertEqual(self.error(self.mutated(lambda d: d["summary"][0].update(key="W" * 20))),
                         "summary[0]: key is longer than 19 characters")

    def test_texts_must_be_printable_ascii_and_not_only_spaces(self):
        msg = "must be a non-empty string of printable ASCII, not only spaces"
        field_msg = "must be a text or a list of 1 to 6 lines"
        cases = (
            (lambda d: d.update(title="   "), "lesson: title", msg),
            (lambda d: d.update(kicker="caf\u00e9"), "lesson: kicker", msg),
            (lambda d: d.update(title="a\tb"), "lesson: title", msg),
            (lambda d: d["segments"][0].update(body="  "), "segments[0]: body", field_msg),
            (lambda d: d["segments"][0].update(note="\u2014"), "segments[0]: note", field_msg),
            (lambda d: d["summary"][0].update(key=" "), "summary[0]: key", msg),
            (lambda d: d["summary"][0].update(body="na\u00efve"), "summary[0]: body", msg),
        )
        for fn, prefix, expected in cases:
            with self.subTest(prefix=prefix):
                self.assertEqual(self.error(self.mutated(fn)), f"{prefix} {expected}")
        for points in (["  "], ["caf\u00e9"]):
            with self.subTest(points=points):
                self.assertEqual(self.error(self.mutated(lambda d: d.update(points=points))),
                                 "lesson: points must be a list of 1 to 6 texts")

    def test_first_violation_in_document_order_wins(self):
        data = self.mutated(lambda d: (d.update(kicker=""), d["summary"][0].update(key="")))
        self.assertError(data, "lesson", "kicker")

    def test_bad_logo_from_and_empty_texts(self):
        cases = (
            (lambda d: d.update(logo_from="core"), "logo_from"),
            (lambda d: d.update(title=""), "title"),
            (lambda d: d.update(points=[]), "points"),
            (lambda d: d.update(points=[""]), "points"),
            (lambda d: d.update(segments=[]), "segments"),
            (lambda d: d.update(summary_ms=0), "summary_ms"),
        )
        for fn, key in cases:
            with self.subTest(key=key):
                self.assertError(self.mutated(fn), "lesson", f"{key} must be")

    def test_unreadable_and_invalid_json(self):
        message = self.error("{not json")
        self.assertTrue(message.startswith(f"{self.path}: invalid JSON ("), message)
        with self.assertRaises(lesson.LessonError) as cm:
            lesson.load_lesson(pathlib.Path(self.dir.name) / "absent.json")
        self.assertIn(": cannot read (", str(cm.exception))

    def test_level_not_an_object(self):
        self.assertEqual(self.error([1]), "lesson: must be an object")
        self.assertEqual(
            self.error(self.mutated(lambda d: d["segments"].__setitem__(0, 3))),
            "segments[0]: must be an object",
        )
        self.assertEqual(
            self.error(self.mutated(lambda d: d["summary"].__setitem__(0, "x"))),
            "summary[0]: must be an object",
        )


    FIELD = "must be a text or a list of 1 to 6 lines"

    def seg(self, **fields):
        return self.mutated(lambda d: d["segments"][0].update(**fields))

    def test_text_body_and_note_still_wrap(self):
        long = " ".join(["word"] * 40)
        self.load(self.seg(body=long, note=long))

    def test_line_lists_of_one_and_six_load_as_given(self):
        for key in ("body", "note"):
            for n in (1, 6):
                with self.subTest(key=key, n=n):
                    lines = [f"line {k}" for k in range(n)]
                    data = self.seg(**{key: lines})
                    self.assertEqual(self.load(data)["segments"][0][key], lines)

    def test_line_lists_of_zero_seven_or_bad_entries_refused(self):
        for key in ("body", "note"):
            for value in ([], [f"l{k}" for k in range(7)], ["ok", 3], ["ok", "   "], 5):
                with self.subTest(key=key, value=value):
                    self.assertEqual(self.error(self.seg(**{key: value})),
                                     f"segments[0]: {key} {self.FIELD}")

    def test_line_list_on_a_grid(self):
        data = valid_lesson()
        data["segments"].append(dict(grid_segment(), body=["a", "b"], note=["c"]))
        self.load(data)

    def test_line_wider_than_the_column_names_its_index(self):
        for key, px in (("body", 30), ("note", 26)):
            fits = "w" * longest("w", px, False)
            over = fits + "w"
            with self.subTest(key=key):
                self.assertLessEqual(lesson.text_width(fits, px, False), PANEL_TEXT_W)
                self.assertGreater(lesson.text_width(over, px, False), PANEL_TEXT_W)
                self.load(self.seg(**{key: ["a", fits]}))
                self.assertEqual(self.error(self.seg(**{key: ["a", over]})),
                                 f"segments[0]: {key} line 1 is wider than {PANEL_TEXT_W} px")

    def test_list_panel_past_the_bottom_refused(self):
        # Keyword lines of one word each, then a six-line body and a six-line note; the last
        # baseline is 190 + 50 (k - 1) + 64 + 42 * 5 + 72 + 36 * 5.
        word = "m" * longest("m", 40, True)
        fit_k = (1040 - 190 - 64 - 42 * 5 - 72 - 36 * 5) // 50 + 1
        six = [f"line {k}" for k in range(6)]

        def data(k):
            d = self.seg(body=six, note=six)
            d["points"] = [" ".join([word] * k)]
            return d

        self.load(data(fit_k))
        self.assertEqual(self.error(data(fit_k + 1)),
                         "segments[0]: panel text runs past the column's bottom")

    def test_hold_ms_accepted_values(self):
        self.load(valid_lesson())
        for hold in (0, 1, 500):
            with self.subTest(hold=hold):
                self.assertEqual(self.load(self.seg(hold_ms=hold))["segments"][0]["hold_ms"],
                                 hold)
        grid = valid_lesson()
        grid["segments"].append(dict(grid_segment(), hold_ms=500))
        self.load(grid)

    def test_hold_ms_refused_values(self):
        for hold in (-1, 0.5, True, "500"):
            with self.subTest(hold=hold):
                self.assertEqual(self.error(self.seg(hold_ms=hold)),
                                 "segments[0]: hold_ms must be a non-negative integer")

    def test_kicker_and_title_alphabet_checks(self):
        self.load(self.mutated(lambda d: d.update(title="midair Unbound")))
        self.load(self.mutated(lambda d: d.update(kicker="today in Unbound")))
        message = self.error(self.mutated(lambda d: d.update(title="a,b")))
        self.assertTrue(message.startswith("lesson: title: "), message)
        self.assertIn("','", message)
        both = self.mutated(lambda d: d.update(kicker="a,b", title="c,d"))
        message = self.error(both)
        self.assertTrue(message.startswith("lesson: kicker: "), message)

    # Marks on the split of valid_lesson (in_ms 0, out_ms 1000).
    def mark(self, from_ms, to_ms, kind="fast", label="2x"):
        return {"from_ms": from_ms, "to_ms": to_ms, "kind": kind, "label": label}

    def test_marks_accepted(self):
        for marks in ([], [self.mark(0, 1000)], [self.mark(0, 400), self.mark(400, 1000, "slow")],
                      [self.mark(0, 10, label="abcdef")]):
            with self.subTest(marks=marks):
                self.assertEqual(self.load(self.seg(marks=marks))["segments"][0]["marks"], marks)

    def test_marks_with_in_ms_offset_span_in_to_out(self):
        data = self.seg(in_ms=200, out_ms=900, marks=[self.mark(200, 900)])
        self.load(data)
        span = "from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"
        for marks in ([self.mark(199, 900)], [self.mark(200, 901)]):
            with self.subTest(marks=marks):
                self.assertEqual(
                    self.error(self.seg(in_ms=200, out_ms=900, marks=marks)),
                    f"segments[0].marks[0]: {span}")

    def test_marks_refused_with_their_messages(self):
        span = "from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"
        cases = (
            ("x", "segments[0]: marks must be a list"),
            ([5], "segments[0].marks[0]: must be an object"),
            ([self.mark(300, 300)], f"segments[0].marks[0]: {span}"),
            ([self.mark(0, 1001)], f"segments[0].marks[0]: {span}"),
            ([self.mark(0, 400), self.mark(399, 600)],
             "segments[0].marks[1]: starts before the previous mark ends"),
            ([self.mark(0, 400, kind="rewind")], "segments[0].marks[0]: kind must be fast or slow"),
            ([self.mark(0, 400, label="abcdefg")],
             "segments[0].marks[0]: label must be a text of at most 6 characters"),
            ([dict(self.mark(0, 400), extra=1)], "segments[0].marks[0]: unknown key 'extra'"),
        )
        for marks, expected in cases:
            with self.subTest(expected=expected):
                self.assertEqual(self.error(self.seg(marks=marks)), expected)

    def test_marks_on_a_grid_are_an_unknown_key(self):
        data = valid_lesson()
        data["segments"].append(dict(grid_segment(), marks=[]))
        self.assertEqual(self.error(data), "segments[1]: unknown key 'marks'")


def texts(root):
    return [e for e in root.iter(SVG + "text")]


def text_of(element):
    return "".join(element.itertext()).strip()


def baseline(element):
    return float(element.get("y"))


class PanelSvgTest(unittest.TestCase):
    BODY = "higher for the same thrust near the floor and then some more words follow"
    NOTE = "watch the fuel gauge while hovering low"

    def expected_lines(self, keyword, body, note):
        lines = lesson.wrap_text(keyword, 40, PANEL_TEXT_W, True, "k")
        lines += lesson.wrap_text(body, 30, PANEL_TEXT_W, False, "b")
        if note is not None:
            lines += lesson.wrap_text(note, 26, PANEL_TEXT_W, False, "n")
        return lines

    def test_frame_text_order_and_green_keyword(self):
        keyword = "ground effect and fuel"
        doc = lesson.panel_svg(2, 3, keyword, self.BODY, self.NOTE)
        root = ET.fromstring(doc)
        self.assertEqual(float(root.get("width")), 384)
        self.assertEqual(float(root.get("height")), 1080)
        elements = texts(root)
        self.assertEqual(text_of(elements[0]), "2 / 3")
        shown = [text_of(e) for e in elements[1:]]
        self.assertEqual(shown, self.expected_lines(keyword, self.BODY, self.NOTE))
        ys = [baseline(e) for e in elements]
        self.assertEqual(ys, sorted(ys))
        self.assertEqual(len(set(ys)), len(ys))
        keyword_lines = lesson.wrap_text(keyword, 40, PANEL_TEXT_W, True, "k")
        self.assertGreater(len(keyword_lines), 1)
        for e in elements[1:1 + len(keyword_lines)]:
            self.assertEqual((e.get("fill") or "").lower(), GREEN)
        for e in elements[1 + len(keyword_lines):]:
            self.assertNotEqual((e.get("fill") or "").lower(), GREEN)

    def test_no_note_draws_no_note_line(self):
        root = ET.fromstring(lesson.panel_svg(1, 1, "fuel", self.BODY, None))
        shown = [text_of(e) for e in texts(root)[1:]]
        self.assertEqual(shown, self.expected_lines("fuel", self.BODY, None))
        with_note = ET.fromstring(lesson.panel_svg(1, 1, "fuel", self.BODY, self.NOTE))
        self.assertGreater(len(texts(with_note)), len(texts(root)))

    def test_pure(self):
        self.assertEqual(lesson.panel_svg(1, 2, "fuel", "b", "n"),
                         lesson.panel_svg(1, 2, "fuel", "b", "n"))


class SummarySvgTest(unittest.TestCase):
    def rows(self, n):
        return [{"key": f"key {k}", "body": f"body number {k}"} for k in range(n)]

    def test_frame_heading_and_rows_in_increasing_y(self):
        for n in (1, 4, 5, 6):
            with self.subTest(rows=n):
                root = ET.fromstring(lesson.summary_svg("jetting", self.rows(n)))
                self.assertEqual(float(root.get("width")), 1920)
                self.assertEqual(float(root.get("height")), 1080)
                elements = texts(root)
                self.assertEqual(text_of(elements[0]), "key 0")
                keys = [e for e in elements if text_of(e).startswith("key ")]
                bodies = [e for e in elements if text_of(e).startswith("body number ")]
                self.assertEqual([text_of(e) for e in keys], [f"key {k}" for k in range(n)])
                self.assertEqual([text_of(e) for e in bodies],
                                 [f"body number {k}" for k in range(n)])
                ys = [baseline(e) for e in keys]
                self.assertEqual(ys, sorted(set(ys)))
                self.assertLessEqual(ys[-1], 960)
                for e in keys:
                    self.assertEqual((e.get("fill") or "").lower(), GREEN)
                for e in bodies:
                    self.assertNotEqual((e.get("fill") or "").lower(), GREEN)


class EditCase(unittest.TestCase):
    """Helpers to read an edit list."""

    def formula(self, timing, data, runs):
        return (timing["logo_ms"] + timing["title_ms"] + sum(segment_ms(data))
                + data["summary_ms"] + timing["ad_ms"] - (runs + 3) * timing["fade_ms"])

    def edit_length(self, edit_list):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "e.json"
            path.write_text(json.dumps(edit_list))
            return edit.total_ms(edit.load_edit(path))

    def segment_clips(self, edit_list, count):
        clips = edit_list["clips"]
        files = [c.get("file") for c in clips]
        return [clips[files.index(f"/abs/segment_{k}.mp4")] for k in range(1, count + 1)]


class ExpectedLengthAndBuildEditTest(EditCase):
    def test_split_then_grid_of_the_same_point_is_one_run_joined_by_a_cut(self):
        data = valid_lesson()
        data["segments"].append(grid_segment())
        ms = segment_ms(data)
        self.assertEqual(lesson.expected_length_ms(TIMING, data, ms), self.formula(TIMING, data, 1))
        result = lesson.build_edit(TIMING, data, ms, with_assets(2))
        first, second = self.segment_clips(result, 2)
        self.assertEqual(first["xfade_ms"], TIMING["fade_ms"])
        self.assertEqual(first["transition"], "black")
        self.assertEqual(second.get("xfade_ms", 0), 0)
        self.assertNotIn("transition", second)
        self.assertEqual(self.edit_length(result), lesson.expected_length_ms(TIMING, data, ms))

    def test_alternating_points_over_three_segments_are_three_runs(self):
        data = valid_lesson()
        data["points"].append("fuel")
        data["segments"].append(grid_segment(point=2))
        data["segments"].append(dict(data["segments"][0], out_ms=1500))
        ms = segment_ms(data)
        self.assertEqual(lesson.expected_length_ms(TIMING, data, ms), self.formula(TIMING, data, 3))
        result = lesson.build_edit(TIMING, data, ms, with_assets(3))
        for clip in self.segment_clips(result, 3):
            self.assertEqual(clip["transition"], "black")
            self.assertEqual(clip["xfade_ms"], TIMING["fade_ms"])
        self.assertEqual(self.edit_length(result), lesson.expected_length_ms(TIMING, data, ms))

    def test_clip_order_and_segment_spans(self):
        data = valid_lesson()
        data["segments"].append(grid_segment())
        ms = segment_ms(data)
        result = lesson.build_edit(TIMING, data, ms, with_assets(2))
        self.assertEqual(result["output"], assemble.OUTPUT)
        names = [pathlib.Path(c.get("file") or c.get("image")).stem for c in result["clips"]]
        self.assertEqual(names, ["logo_from", "logo", "title", "segment_1", "segment_2",
                                 "summary", "ad"])
        for clip, length in zip(self.segment_clips(result, 2), ms):
            self.assertEqual((clip["in_ms"], clip["out_ms"], clip["audio"]), (0, length, True))
        for clip in result["clips"][-2:]:
            self.assertEqual((clip["xfade_ms"], clip["transition"]),
                             (TIMING["fade_ms"], "black"))

    def test_fade_ms_zero_has_no_transition_after_the_logo(self):
        timing = dict(TIMING, fade_ms=0)
        data = valid_lesson()
        data["points"].append("fuel")
        data["segments"] += [grid_segment(point=2), grid_segment(point=2)]
        ms = segment_ms(data)
        result = lesson.build_edit(timing, data, ms, with_assets(3))
        for clip in result["clips"][2:]:
            self.assertNotIn("transition", clip)
        self.assertEqual(self.edit_length(result), lesson.expected_length_ms(timing, data, ms))

    def test_growing_a_segment_by_d_grows_the_length_by_d(self):
        data = valid_lesson()
        ms = segment_ms(data)
        base = lesson.expected_length_ms(TIMING, data, ms)
        self.assertEqual(lesson.expected_length_ms(TIMING, data, [ms[0] + 250]), base + 250)

    def test_pure(self):
        data = valid_lesson()
        before = copy.deepcopy(data)
        a = lesson.build_edit(TIMING, data, segment_ms(data), with_assets(1))
        self.assertEqual(a, lesson.build_edit(TIMING, data, segment_ms(data), with_assets(1)))
        self.assertEqual(data, before)

    def test_holds_on_a_split_and_a_grid_lengthen_the_clips_and_the_total(self):
        data = valid_lesson()
        data["segments"][0]["hold_ms"] = 500
        data["segments"].append(dict(grid_segment(), hold_ms=700))
        played = segment_ms(data)
        full = [p + s.get("hold_ms", 0) for p, s in zip(played, data["segments"])]
        edit_list = lesson.build_edit(TIMING, data, full, with_assets(2))
        clips = self.segment_clips(edit_list, 2)
        self.assertEqual([c["out_ms"] for c in clips], [played[0] + 500, played[1] + 700])
        expected = lesson.expected_length_ms(TIMING, data, full)
        self.assertEqual(expected, lesson.expected_length_ms(TIMING, data, played) + 1200)
        self.assertEqual(self.edit_length(edit_list), expected)


def make_capture(path, seconds=1, size="320x180"):
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
         "-f", "lavfi", "-i", f"testsrc=size={size}:rate=30:duration={seconds}",
         "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", str(seconds),
         "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", "-shortest", str(path)],
        check=True,
    )  # fmt: skip


def series_fixture():
    return {
        "timing": {"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000,
                   "title_ms": 1500, "ad_ms": 4000, "fade_ms": 300},
        "ad": {"heading": "Unbound", "lines": ["more soon."], "signature": "- tumi"},
        "videos": {"02": {"logo_from": "core.effect", "titles": ["a", "b", "c"]}},
    }  # fmt: skip


class MainCase(unittest.TestCase):
    """Temp LESSON_ROOT, sections, work and series, and a subprocess.run recorder."""

    USAGE = "usage: lesson.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]"

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.lessons = root / "lessons"
        self.sections = root / "sections"
        self.work = root / "work"
        self.out = root / "final" / "out.mp4"
        for d in (self.lessons / "07", self.sections, self.work):
            d.mkdir(parents=True)
        series = root / "series.json"
        series.write_text(json.dumps(series_fixture()))
        for obj, name, value in ((lesson, "LESSON_ROOT", self.lessons),
                                 (assemble, "SERIES_PATH", series)):
            patcher = unittest.mock.patch.object(obj, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def write_lesson(self, data):
        (self.lessons / "07" / "lesson.json").write_text(json.dumps(data))

    def argv(self, *extra):
        return ["07", "--sections", str(self.sections), "--work", str(self.work),
                "--out", str(self.out), *extra]  # fmt: skip

    def run_main(self, argv, fake=None):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.ExitStack() as stack:
            stack.enter_context(contextlib.redirect_stdout(out))
            stack.enter_context(contextlib.redirect_stderr(err))
            if fake is not None:
                stack.enter_context(unittest.mock.patch.object(lesson.subprocess, "run", fake))
            code = lesson.main(argv)
        return code, out.getvalue()

    def recorder(self, fail=None):
        """A subprocess.run stand-in: ffprobe runs for real, every other tool (git included) is
        recorded and succeeds (or fails when its name equals `fail`)."""
        real_run = subprocess.run
        calls = []

        def fake(command, *args, **kwargs):
            command = [str(part) for part in command]
            tool = len(command) > 1 and "/tools/" in command[1]
            name = pathlib.Path(command[1] if tool else command[0]).name
            if name == "ffprobe":
                return real_run(command, *args, **kwargs)
            calls.append((name, command))
            code = 1 if name == fail else 0
            result = subprocess.CompletedProcess(
                command, code, stdout="", stderr="fatal: not a git repository" if code else "")
            if kwargs.get("check"):  # as the real run: check=True raises on a failure
                result.check_returncode()
            return result

        return fake, calls

    def two_point_lesson(self, with_u=True):
        data = valid_lesson()
        data["points"].append("fuel")
        tiles = [{"file": "hover.mp4", "in_ms": 0} for _ in range(9)]
        if with_u:
            tiles[0] = "U"
        data["segments"] += [grid_segment(tiles=tiles, duration_ms=500),
                             dict(data["segments"][0], point=2, split="fuel.mp4")]
        return data


class MainTest(MainCase):
    def test_usage_errors_exit_2(self):
        for argv in ([], ["7"], ["007"], ["ab"], ["07", "08"], ["07", "--bogus"],
                     ["07", "--work"]):
            with self.subTest(argv=argv):
                code, out = self.run_main(argv)
                self.assertEqual(code, 2)
                self.assertIn(self.USAGE, out)

    def test_missing_lesson_file_exits_2(self):
        code, out = self.run_main(["08", "--sections", str(self.sections), "--work",
                                   str(self.work), "--out", str(self.out)])
        self.assertEqual(code, 2)
        self.assertIn(f"lesson: no lesson file {self.lessons / '08' / 'lesson.json'}", out)

    def test_git_failing_for_a_missing_default_exits_2(self):
        self.write_lesson(valid_lesson())
        for drop in ("--work", "--sections", "--out"):
            with self.subTest(missing=drop):
                argv = self.argv()
                k = argv.index(drop)
                del argv[k:k + 2]
                fake, calls = self.recorder(fail="git")
                code, out = self.run_main(argv, fake)
                self.assertEqual(code, 2)
                self.assertIn("lesson: cannot find the checkout for the default directories (",
                              out)
                # hover.mp4 is missing too: the defaults resolve before any capture check.
                self.assertNotIn("lesson: missing ", out)
                self.assertEqual([n for n, _ in calls], ["git"])
                self.assertEqual(list(self.work.iterdir()), [])

    def test_bad_lesson_file_exits_2(self):
        data = valid_lesson()
        data["x"] = 1
        self.write_lesson(data)
        code, out = self.run_main(self.argv())
        self.assertEqual(code, 2)
        self.assertIn("lesson: lesson: unknown key 'x'", out)

    def test_missing_captures_exit_3_in_order_and_render_nothing(self):
        data = valid_lesson()
        tiles = ["U", {"file": "b.mp4", "in_ms": 0}, {"file": "hover.mp4", "in_ms": 0},
                 {"file": "a.mp4", "in_ms": 0}, {"file": "b.mp4", "in_ms": 0}] + \
                [{"file": "c.mp4", "in_ms": 0}] * 4
        data["segments"].append(grid_segment(tiles=tiles))
        self.write_lesson(data)
        (self.sections / "a.mp4").write_bytes(b"")
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 3)
        missing = [line for line in out.splitlines() if line.startswith("lesson: missing ")]
        self.assertEqual(missing, [f"lesson: missing {self.sections / n}"
                                   for n in ("hover.mp4", "b.mp4", "c.mp4")])
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_capture_shorter_than_out_ms_exits_3(self):
        data = valid_lesson()
        data["segments"][0]["out_ms"] = 1500
        self.write_lesson(data)
        make_capture(self.sections / "hover.mp4", seconds=1)
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 3)
        self.assertTrue(re.search(rf"lesson: {re.escape(str(self.sections / 'hover.mp4'))} is "
                                  r"\d+ ms, shorter than 1500 ms", out), out)
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_prints_the_list_and_writes_nothing(self):
        data = self.two_point_lesson()
        self.write_lesson(data)
        make_capture(self.sections / "hover.mp4")
        make_capture(self.sections / "fuel.mp4")
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 0, out)
        printed = json.loads(out)
        self.assertEqual(set(printed), {"output", "clips"})
        self.assertEqual(len(printed["clips"]), 2 + 1 + 3 + 2)
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])
        self.assertFalse(self.out.exists())

    def rendered(self, data, fail=None):
        self.write_lesson(data)
        make_capture(self.sections / "hover.mp4")
        make_capture(self.sections / "fuel.mp4")
        fake, calls = self.recorder(fail)
        code, out = self.run_main(self.argv(), fake)
        return code, out, calls

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_render_order_with_a_u_tile(self):
        code, out, calls = self.rendered(self.two_point_lesson())
        self.assertEqual(code, 0, out)
        names = [name for name, _ in calls]
        self.assertEqual(names, ["make_logo_anim.py", "make_logo_anim.py", "make_title.py",
                                 "make_title.py"] + ["rsvg-convert"] * 4
                         + ["make_ad.py"] + ["ffmpeg"] * 3 + ["edit.py"])
        first, second = calls[0][1], calls[1][1]
        self.assertIn("--color", first)
        self.assertIn("core.effect", first)
        self.assertNotIn("--color", second)
        title = calls[2][1]
        self.assertIn("jetting", title)
        self.assertEqual(title[title.index("--kicker") + 1], "today we learn about")
        self.assertIn("U", calls[3][1])
        u_tile = calls[3][1]
        self.assertEqual(u_tile[u_tile.index("--size") + 1], "4096x2880")
        self.assertTrue(any(part.endswith("u_tile.png") for part in calls[3][1]))
        self.assertTrue(any(part.endswith("summary.png") for part in calls[7][1]))
        for k, (_, command) in enumerate(calls[9:12], start=1):
            self.assertTrue(any(part.endswith(f"segment_{k}.mp4") for part in command))
        self.assertIn(str(self.out), " ".join(calls[-1][1]) + " " + out)
        self.assertIn(f"lesson: wrote {self.out} (", out)

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_no_u_tile_renders_no_u_tile(self):
        code, out, calls = self.rendered(self.two_point_lesson(with_u=False))
        self.assertEqual(code, 0, out)
        self.assertEqual([n for n, _ in calls].count("make_title.py"), 1)
        self.assertFalse(any(p.endswith("u_tile.png") for _, c in calls for p in c))

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_failing_tool_exits_1_and_stops_the_renders(self):
        code, out, calls = self.rendered(self.two_point_lesson(), fail="make_title.py")
        self.assertEqual(code, 1)
        self.assertIn("lesson: make_title failed", out)
        self.assertEqual([n for n, _ in calls],
                         ["make_logo_anim.py", "make_logo_anim.py", "make_title.py"])
        self.assertFalse(self.out.exists())

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_segment_spans_include_the_hold_and_need_no_extra_capture(self):
        data = valid_lesson()
        data["segments"][0].update(hold_ms=500)  # the capture is 1 s, out_ms 1000
        self.write_lesson(data)
        make_capture(self.sections / "hover.mp4")
        code, out = self.run_main(self.argv("--dry-run"))
        self.assertEqual(code, 0, out)
        clips = json.loads(out[out.index("{"):])["clips"]
        segments = [c for c in clips if str(c.get("file", "")).endswith("segment_1.mp4")]
        self.assertEqual([c["out_ms"] for c in segments], [1500])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_each_mark_renders_a_png(self):
        data = self.two_point_lesson(with_u=False)
        data["segments"][0]["marks"] = [
            {"from_ms": 0, "to_ms": 300, "kind": "fast", "label": "2x"},
            {"from_ms": 300, "to_ms": 600, "kind": "slow", "label": "1/2"}]
        code, out, calls = self.rendered(data)
        self.assertEqual(code, 0, out)
        rendered = " ".join(" ".join(c) for _, c in calls)
        self.assertIn("mark_1_0.png", rendered)
        self.assertIn("mark_1_1.png", rendered)
        self.assertNotIn("mark_3_", rendered)
        self.assertEqual([n for n, _ in calls].count("rsvg-convert"), 3 + 2 + 1)


class PanelLinesTest(unittest.TestCase):
    def test_list_body_one_text_per_entry_at_the_wrapped_places(self):
        lines = ["first line", "second", "third one here"]
        wrapped = ET.fromstring(lesson.panel_svg(1, 1, "fuel", "one", None))
        listed = ET.fromstring(lesson.panel_svg(1, 1, "fuel", lines, None))
        body = texts(listed)[2:]
        self.assertEqual([text_of(e) for e in body], lines)
        self.assertEqual(baseline(body[0]), baseline(texts(wrapped)[2]))
        for a, b in zip(body, body[1:]):
            self.assertEqual(baseline(b) - baseline(a), 42)
        for e in body:
            self.assertEqual(float(e.get("x")), 28)

    def test_list_note_one_text_per_entry_at_the_wrapped_places(self):
        lines = ["note a", "note b"]
        wrapped = ET.fromstring(lesson.panel_svg(1, 1, "fuel", ["b1", "b2"], "one"))
        listed = ET.fromstring(lesson.panel_svg(1, 1, "fuel", ["b1", "b2"], lines))
        note = texts(listed)[4:]
        self.assertEqual([text_of(e) for e in note], lines)
        self.assertEqual(baseline(note[0]), baseline(texts(wrapped)[4]))
        self.assertEqual(baseline(note[1]) - baseline(note[0]), 36)
        for e in note:
            self.assertEqual(float(e.get("x")), 28)

    def test_list_lines_are_never_wrapped(self):
        line = " ".join(["ab"] * 3)
        root = ET.fromstring(lesson.panel_svg(1, 1, "fuel", [line], None))
        self.assertEqual([text_of(e) for e in texts(root)[2:]], [line])


class SummaryHeadingTest(unittest.TestCase):
    ROWS = [{"key": "fuel", "body": "drains while you fly"}]

    def root(self):
        return ET.fromstring(lesson.summary_svg("jetting", self.ROWS))

    def test_no_text_carries_the_heading(self):
        for e in texts(self.root()):
            self.assertNotIn("jetting", text_of(e))
            self.assertNotIn("Unbound", text_of(e))

    def test_title_glow_is_defined(self):
        ids = [e.get("id") for e in self.root().iter() if e.get("id")]
        self.assertIn("title-glow", ids)

    def test_heading_line_box_centred_on_960_at_baseline_150(self):
        scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
        total = alphabet.layout("jetting in Unbound", 0.0, 0.0)[1]
        pattern = re.compile(
            r"translate\(\s*([-\d.]+)[ ,]+([-\d.]+)\s*\)\s*scale\(\s*([-\d.]+)\s*\)")
        placed = [tuple(map(float, m.groups())) for g in self.root().iter(SVG + "g")
                  if (m := pattern.fullmatch((g.get("transform") or "").strip()))]
        self.assertEqual(len(placed), 1, placed)
        x, y, s = placed[0]
        self.assertAlmostEqual(s, scale, places=4)
        self.assertAlmostEqual(y, 150, places=3)
        box = make_title.line_box(x, y, s, total)
        self.assertAlmostEqual((box["left"] + box["right"]) / 2, 960, delta=0.01)
        self.assertGreaterEqual(box["top"], 81)
        self.assertLessEqual(box["bottom"], 187)


class MarkSvgTest(unittest.TestCase):
    def root(self, kind, label):
        return ET.fromstring(lesson.mark_svg(kind, label))

    def test_size_and_no_background(self):
        for kind in ("fast", "slow"):
            with self.subTest(kind=kind):
                root = self.root(kind, "2x")
                self.assertEqual(float(root.get("width")), 320)
                self.assertEqual(float(root.get("height")), 80)
                for r in root.iter(SVG + "rect"):
                    self.assertFalse(float(r.get("width")) >= 320 and float(r.get("height")) >= 80)

    def test_fast_is_two_triangles_and_slow_a_triangle_and_a_bar(self):
        fast, slow = self.root("fast", "2x"), self.root("slow", "1/2")
        self.assertEqual(len(list(fast.iter(SVG + "path"))), 2)
        self.assertEqual(len(list(fast.iter(SVG + "rect"))), 0)
        self.assertEqual(len(list(slow.iter(SVG + "path"))), 1)
        self.assertEqual(len(list(slow.iter(SVG + "rect"))), 1)

    def test_label_ends_at_300(self):
        for label in ("2x", "slow", "abcdef"):
            with self.subTest(label=label):
                (text,) = texts(self.root("fast", label))
                self.assertEqual(text_of(text), label)
                x = float(text.get("x"))
                if text.get("text-anchor") == "end":
                    self.assertEqual(x, 300)
                else:
                    self.assertAlmostEqual(x + lesson.text_width(label, 40, True), 300, delta=1)

    def test_pure(self):
        self.assertEqual(lesson.mark_svg("slow", "2x"), lesson.mark_svg("slow", "2x"))


def outro(n=2, title="... and shenanigans"):
    return {"title": title,
            "clips": [{"file": f"finale_{j}.mp4", "in_ms": 100, "out_ms": 1100 + 100 * j}
                      for j in range(1, n + 1)]}  # fmt: skip


def with_outro(data=None, n=2):
    data = valid_lesson() if data is None else data
    data["outro"] = outro(n)
    return data


def outro_assets(data):
    assets = with_assets(len(data["segments"]))
    assets["outro_title"] = "/abs/outro_title.png"
    assets.update({f"outro_{j}": f"/abs/outro_{j}.mp4"
                   for j in range(1, len(data["outro"]["clips"]) + 1)})
    return assets


class LoadLessonOutroTest(LoadLessonCase):
    """The optional outro block of load_lesson."""

    def outro_with(self, fn):
        data = with_outro()
        fn(data["outro"])
        return data

    def assertOutroError(self, fn, message):
        self.assertEqual(self.error(self.outro_with(fn)), message)

    def test_valid_outros_load_as_given(self):
        for n in (1, lesson.OUTRO_CLIP_LIMIT):
            with self.subTest(clips=n):
                data = with_outro(n=n)
                self.assertEqual(self.load(data), data)
        self.assertEqual(lesson.OUTRO_CLIP_LIMIT, 4)  # the documented 1..4 range

    def test_title_with_dots_and_spaces_loads(self):
        data = with_outro()
        self.assertEqual(self.load(data)["outro"]["title"], "... and shenanigans")

    def test_outro_not_an_object(self):
        for value in ([], "x", 3):
            with self.subTest(value=value):
                self.assertEqual(self.error(self.mutated(lambda d: d.update(outro=value))),
                                 "outro: must be an object")

    def test_unknown_key_in_the_block_and_in_a_clip(self):
        self.assertOutroError(lambda o: o.update(bogus=1), "outro: unknown key 'bogus'")
        self.assertOutroError(lambda o: o["clips"][1].update(bogus=1),
                              "outro.clips[1]: unknown key 'bogus'")

    def test_missing_title_or_clips(self):
        for key in ("title", "clips"):
            with self.subTest(key=key):
                self.assertOutroError(lambda o: o.pop(key), f"outro: {key} is required")
        self.assertOutroError(lambda o: o["clips"][0].pop("out_ms"),
                              "outro.clips[0]: out_ms is required")

    def test_title_only_spaces_or_non_ascii(self):
        for title in ("   ", "caf\u00e9", ""):
            with self.subTest(title=title):
                self.assertOutroError(
                    lambda o: o.update(title=title),
                    "outro: title must be a non-empty string of printable ASCII, not only spaces")

    def test_title_the_logo_alphabet_refuses(self):
        message = alphabet.check_text("and Shenanigans")
        self.assertIsNotNone(message)
        self.assertOutroError(lambda o: o.update(title="and Shenanigans"),
                              f"outro: title: {message}")
        data = self.outro_with(lambda o: o.update(title="U and more"))
        self.assertEqual(self.load(data), data)

    def test_clips_empty_too_many_or_not_a_list(self):
        too_many = outro(lesson.OUTRO_CLIP_LIMIT + 1)["clips"]
        for clips in ([], too_many, "finale.mp4", {"file": "finale.mp4"}):
            with self.subTest(clips=clips):
                self.assertOutroError(lambda o: o.update(clips=clips),
                                      "outro: clips must be a list of 1 to 4 clips")

    def test_clip_not_an_object(self):
        self.assertOutroError(lambda o: o["clips"].__setitem__(1, "finale.mp4"),
                              "outro.clips[1]: must be an object")

    def test_bad_file_names(self):
        for name in ("dir/finale.mp4", "finale.mkv", "finale", ""):
            with self.subTest(name=name):
                self.assertOutroError(lambda o: o["clips"][0].update(file=name),
                                      "outro.clips[0]: file must be a file name ending in .mp4")

    def test_bad_in_ms(self):
        for value in (-1, True, 1.5, "0"):
            with self.subTest(value=value):
                self.assertOutroError(lambda o: o["clips"][0].update(in_ms=value),
                                      "outro.clips[0]: in_ms must be a non-negative integer")

    def test_out_ms_equal_to_in_ms_refused(self):
        self.assertOutroError(lambda o: o["clips"][0].update(in_ms=500, out_ms=500),
                              "outro.clips[0]: out_ms must be an integer above in_ms")
        self.assertOutroError(lambda o: o["clips"][0].update(out_ms=True),
                              "outro.clips[0]: out_ms must be an integer above in_ms")

    def test_boundaries_in_ms_zero_and_out_ms_one_above(self):
        data = self.outro_with(lambda o: o["clips"][0].update(in_ms=0, out_ms=1))
        self.assertEqual(self.load(data), data)

    def test_outro_checked_after_summary(self):
        data = with_outro()
        data["summary"] = []
        data["outro"] = []
        self.assertFalse(self.error(data).startswith("outro"))


class OutroEditTest(EditCase):
    """expected_length_ms and build_edit with an outro."""

    def outro_index(self, result):
        files = [c.get("file") or c.get("image") for c in result["clips"]]
        return files.index("/abs/outro_title.png")

    def test_length_equals_the_edit_list_length(self):
        for fade in (0, TIMING["fade_ms"]):
            for n in (1, 3):
                with self.subTest(fade=fade, clips=n):
                    timing = dict(TIMING, fade_ms=fade)
                    data = with_outro(n=n)
                    ms = segment_ms(data)
                    result = lesson.build_edit(timing, data, ms, outro_assets(data))
                    self.assertEqual(self.edit_length(result),
                                     lesson.expected_length_ms(timing, data, ms))

    def test_outro_adds_title_clips_minus_two_fades(self):
        data = with_outro(n=3)
        ms = segment_ms(data)
        plain = valid_lesson()
        clips = sum(c["out_ms"] - c["in_ms"] for c in data["outro"]["clips"])
        self.assertEqual(lesson.expected_length_ms(TIMING, data, ms),
                         lesson.expected_length_ms(TIMING, plain, ms)
                         + TIMING["title_ms"] + clips - 2 * TIMING["fade_ms"])

    def test_clip_order_spans_and_joins(self):
        data = with_outro(n=2)
        ms = segment_ms(data)
        result = lesson.build_edit(TIMING, data, ms, outro_assets(data))
        names = [pathlib.Path(c.get("file") or c.get("image")).stem for c in result["clips"]]
        self.assertEqual(names, ["logo_from", "logo", "title", "segment_1", "summary",
                                 "outro_title", "outro_1", "outro_2", "ad"])
        i = self.outro_index(result)
        title, first, second, ad = result["clips"][i:i + 4]
        self.assertIn("image", title)
        for clip in (title, first, ad):
            self.assertEqual((clip["xfade_ms"], clip["transition"]),
                             (TIMING["fade_ms"], "black"))
        self.assertEqual(second.get("xfade_ms", 0), 0)
        self.assertNotIn("transition", second)
        for clip, spec in zip((first, second), data["outro"]["clips"]):
            self.assertEqual((clip["in_ms"], clip["out_ms"], clip["audio"]),
                             (0, spec["out_ms"] - spec["in_ms"], True))

    def test_fade_ms_zero_has_no_transition_after_the_logo(self):
        timing = dict(TIMING, fade_ms=0)
        data = with_outro(n=2)
        result = lesson.build_edit(timing, data, segment_ms(data), outro_assets(data))
        for clip in result["clips"][2:]:
            self.assertNotIn("transition", clip)


class MainOutroTest(MainCase):
    """main's capture checks and dry run with an outro."""

    def outro_lesson(self, clips):
        data = valid_lesson()
        data["outro"] = {"title": "... and shenanigans", "clips": clips}
        self.write_lesson(data)
        return data

    def test_missing_outro_capture_exits_3_and_a_shared_file_is_listed_once(self):
        self.outro_lesson([{"file": "finale.mp4", "in_ms": 0, "out_ms": 900},
                           {"file": "hover.mp4", "in_ms": 0, "out_ms": 900}])
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 3)
        missing = [line for line in out.splitlines() if line.startswith("lesson: missing ")]
        self.assertEqual(missing, [f"lesson: missing {self.sections / n}"
                                   for n in ("hover.mp4", "finale.mp4")])
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_outro_capture_shorter_than_out_ms_exits_3(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        make_capture(self.sections / "finale.mp4", seconds=1)
        self.outro_lesson([{"file": "finale.mp4", "in_ms": 0, "out_ms": 1500}])
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 3, out)
        self.assertTrue(re.search(rf"lesson: {re.escape(str(self.sections / 'finale.mp4'))} is "
                                  r"\d+ ms, shorter than 1500 ms", out), out)
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_outro_clip_of_fade_ms_exits_3(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        fade = series_fixture()["timing"]["fade_ms"]
        self.outro_lesson([{"file": "hover.mp4", "in_ms": 0, "out_ms": 1000},
                           {"file": "hover.mp4", "in_ms": 100, "out_ms": 100 + fade}])
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 3, out)
        self.assertIn(f"lesson: outro.clips[1] is {fade} ms, not longer than fade_ms", out)
        self.assertNotIn("outro.clips[0]", out)
        self.assertEqual(calls, [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_lists_the_outro_clips(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        make_capture(self.sections / "finale.mp4", seconds=2)
        self.outro_lesson([{"file": "finale.mp4", "in_ms": 200, "out_ms": 1700},
                           {"file": "hover.mp4", "in_ms": 0, "out_ms": 800}])
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 0, out)
        names = [pathlib.Path(c.get("file") or c.get("image")).stem
                 for c in json.loads(out)["clips"]]
        self.assertEqual(names[-4:], ["outro_title", "outro_1", "outro_2", "ad"])
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_a_file_shared_by_a_segment_and_a_clip_is_measured_once(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        self.outro_lesson([{"file": "hover.mp4", "in_ms": 0, "out_ms": 900}])
        fake, _ = self.recorder()
        probed = []

        def counting(command, *args, **kwargs):
            command = [str(part) for part in command]
            if pathlib.Path(command[0]).name == "ffprobe":
                probed.append(command[-1])
            return fake(command, *args, **kwargs)

        code, out = self.run_main(self.argv("--dry-run"), counting)
        self.assertEqual(code, 0, out)
        self.assertEqual(sum(str(self.sections / "hover.mp4") in p for p in probed), 1, probed)


if __name__ == "__main__":
    unittest.main()
