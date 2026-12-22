# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests lesson.py against its docstrings and LESSON.md: wrap_text, load_lesson, panel_svg,
design_svg, summary_svg, expected_length_ms, build_edit, main."""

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
        "narration": False,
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
        for key in (k for k in valid_lesson() if k != "narration"):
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
            self.assertEqual(self.error(data), "segments[0]: exactly one of split, grid, design, table")

    def test_grid_of_4_9_or_16_tiles_loads_and_other_counts_are_refused(self):
        tile = {"file": "a.mp4", "in_ms": 0}
        for count in (4, 9, 16):
            with self.subTest(count=count):
                data = valid_lesson()
                data["segments"].append(grid_segment(tiles=[dict(tile) for _ in range(count)]))
                self.assertEqual(len(self.load(data)["segments"][1]["grid"]), count)
        for count in (0, 3, 5, 8, 10, 15, 17):
            with self.subTest(count=count):
                data = valid_lesson()
                data["segments"].append(grid_segment(tiles=[dict(tile) for _ in range(count)]))
                self.assertEqual(self.error(data),
                                 "segments[1]: grid must be a list of 2, 4, 9 or 16 tiles")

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
        field_msg = "must be a text or a list of 1 to 6 lines, blank lines only between texts"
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


    FIELD = "must be a text or a list of 1 to 6 lines, blank lines only between texts"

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
        message = self.error(self.mutated(lambda d: d.update(title="a;b")))
        self.assertTrue(message.startswith("lesson: title: "), message)
        self.assertIn("';'", message)
        both = self.mutated(lambda d: d.update(kicker="a;b", title="c;d"))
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

    def test_group_carries_dark_rim_stroke(self):
        for kind in ("fast", "slow"):
            with self.subTest(kind=kind):
                (group,) = self.root(kind, "2x").iter(SVG + "g")
                self.assertEqual(group.get("stroke"), "#000000")
                self.assertEqual(float(group.get("stroke-width")), 4)
                self.assertEqual(group.get("stroke-linejoin"), "round")
                self.assertEqual(group.get("paint-order"), "stroke")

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



# Compose: pointers, boxes, design segments and the coda.

# valid_lesson's panel: one keyword line at 190, one body line 64 below it (panel_svg's layout).
PANEL_LAST = 190 + 64


def design_segment(lines=None, heading="why it works", duration_ms=1000):
    return {"design": {"heading": heading, "lines": lines or ["more lift near the floor"]},
            "left": {"file": "left.mp4", "in_ms": 0}, "right": {"file": "right.mp4", "in_ms": 0},
            "duration_ms": duration_ms}  # fmt: skip


def longest_run(ch, fits):
    """The most repetitions of `ch` for which fits(text) holds (fits(ch) must hold)."""
    n = 1
    while fits(ch * (n + 1)):
        n += 1
    return n


def box(**fields):
    b = {"x": 100, "y": 100, "w": 200, "h": 100, "from_ms": 0, "to_ms": 1000}
    b.update(fields)
    return b


class LoadLessonPointersTest(LoadLessonCase):
    def with_pointers(self, pointers):
        return self.mutated(lambda d: d["segments"][0].update(pointers=pointers))

    def test_one_and_two_pointers_load(self):
        one = [{"y": 600, "text": "flag"}]
        two = [{"y": 600, "text": "flag"}, {"y": 800, "text": ["slugs", "regenerate"]}]
        for pointers in (one, two):
            with self.subTest(n=len(pointers)):
                data = self.with_pointers(pointers)
                self.assertEqual(self.load(data), data)

    def test_text_as_string_and_as_two_lines(self):
        for text in ("one line", ["first", "second"]):
            with self.subTest(text=text):
                self.load(self.with_pointers([{"y": 600, "text": text}]))

    def test_three_lines_refused(self):
        self.assertEqual(self.error(self.with_pointers([{"y": 600, "text": ["a", "b", "c"]}])),
                         "segments[0].pointers[0]: text must be a text or a list of 1 to 2 lines")

    def test_line_width_boundary(self):
        n = longest_run("w", lambda t: lesson.text_width(t, 26, False) <= lesson.POINTER_TEXT_W)
        self.load(self.with_pointers([{"y": 600, "text": "w" * n}]))
        self.load(self.with_pointers([{"y": 600, "text": ["ok", "w" * n]}]))
        self.assertEqual(self.error(self.with_pointers([{"y": 600, "text": ["ok", "w" * (n + 1)]}])),
                         "segments[0].pointers[0]: text line 1 is wider than 328 px")

    def test_y_against_the_panel_text(self):
        m = PANEL_LAST + 41
        self.load(self.with_pointers([{"y": m, "text": "a"}]))
        self.assertEqual(self.error(self.with_pointers([{"y": m - 1, "text": "a"}])),
                         f"segments[0].pointers[0]: y must be at least {m}")

    def test_last_baseline_against_the_column_bottom(self):
        for text, extra in (("a", 0), (["a", "b"], 32)):
            with self.subTest(text=text):
                y = 1040 - 9 - extra
                self.load(self.with_pointers([{"y": y, "text": text}]))
                self.assertEqual(self.error(self.with_pointers([{"y": y + 1, "text": text}])),
                                 "segments[0].pointers[0]: text runs past the column's bottom")

    def test_second_pointer_spacing_and_order(self):
        # Two lines: the last baseline is 600 + 9 + 32.
        first = {"y": 600, "text": ["a", "b"]}
        m = 600 + 9 + 32 + 41
        self.load(self.with_pointers([first, {"y": m, "text": "c"}]))
        for y in (m - 1, 400):
            with self.subTest(y=y):
                self.assertEqual(self.error(self.with_pointers([first, {"y": y, "text": "c"}])),
                                 f"segments[0].pointers[1]: y must be at least {m}")

    def test_zero_or_three_pointers_refused(self):
        three = [{"y": 400 + 100 * k, "text": "a"} for k in range(3)]
        for pointers in ([], three, "x"):
            with self.subTest(pointers=pointers):
                self.assertEqual(self.error(self.with_pointers(pointers)),
                                 "segments[0]: pointers must be a list of 1 to 2 pointers")

    def test_bad_pointer_fields(self):
        for pointer, message in (("x", "must be an object"),
                                 ({"y": 600}, "text is required"),
                                 ({"y": 600, "text": "a", "z": 1}, "unknown key 'z'"),
                                 ({"y": 600.0, "text": "a"}, "y must be an integer"),
                                 ({"y": True, "text": "a"}, "y must be an integer")):
            with self.subTest(pointer=pointer):
                self.assertEqual(self.error(self.with_pointers([pointer])),
                                 f"segments[0].pointers[0]: {message}")

    def test_pointers_and_boxes_on_a_grid_refused(self):
        for key, value in (("pointers", [{"y": 600, "text": "a"}]), ("boxes", [box()])):
            with self.subTest(key=key):
                data = self.mutated(lambda d: d["segments"].append(dict(grid_segment(), **{key: value})))
                self.assertEqual(self.error(data), f"segments[1]: unknown key '{key}'")


class LoadLessonBoxesTest(LoadLessonCase):
    def with_boxes(self, boxes):
        return self.mutated(lambda d: d["segments"][0].update(boxes=boxes))

    def assertBoxError(self, b, message):
        self.assertEqual(self.error(self.with_boxes([b])), f"segments[0].boxes[0]: {message}")

    AREA = "must lie inside the 1536x1080 video area with w and h at least 8"
    SPAN = "from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"

    def test_video_area_edges(self):
        self.load(self.with_boxes([box(x=1336, w=200, y=980, h=100), box(x=0, y=0)]))
        self.assertBoxError(box(x=1337, w=200), self.AREA)
        self.assertBoxError(box(y=981, h=100), self.AREA)
        self.assertBoxError(box(x=-1), self.AREA)
        self.assertBoxError(box(y=-1), self.AREA)

    def test_minimum_size(self):
        self.load(self.with_boxes([box(w=8, h=8)]))
        self.assertBoxError(box(w=7), self.AREA)
        self.assertBoxError(box(h=7), self.AREA)

    def test_time_span(self):
        seg = valid_lesson()["segments"][0]
        self.load(self.with_boxes([box(from_ms=seg["in_ms"], to_ms=seg["out_ms"])]))
        for b in (box(from_ms=seg["in_ms"] - 1), box(to_ms=seg["out_ms"] + 1),
                  box(from_ms=500, to_ms=500), box(from_ms=600, to_ms=500)):
            with self.subTest(box=b):
                self.assertBoxError(b, self.SPAN)

    def test_span_relative_to_a_later_in_ms(self):
        data = self.mutated(lambda d: d["segments"][0].update(in_ms=200, out_ms=900))
        data["segments"][0]["boxes"] = [box(from_ms=100, to_ms=800)]
        self.assertEqual(self.error(data), f"segments[0].boxes[0]: {self.SPAN}")

    def test_overlapping_boxes_load(self):
        self.load(self.with_boxes([box(), box(x=150, from_ms=200, to_ms=700)]))

    def test_zero_or_nine_boxes_refused(self):
        for boxes in ([], [box()] * 9):
            with self.subTest(n=len(boxes)):
                self.assertEqual(self.error(self.with_boxes(boxes)),
                                 "segments[0]: boxes must be a list of 1 to 8 boxes")
        self.load(self.with_boxes([box()] * 8))

    def test_non_integer_field_refused(self):
        for name in ("x", "y", "w", "h", "from_ms", "to_ms"):
            for value in (1.5, "1", True):
                with self.subTest(name=name, value=value):
                    self.assertBoxError(box(**{name: value}), f"{name} must be an integer")

    def test_missing_field_and_not_an_object(self):
        b = box()
        del b["h"]
        self.assertBoxError(b, "h is required")
        self.assertBoxError([1], "must be an object")


def spotlight(**fields):
    s = {"x": 100, "y": 100, "w": 200, "h": 100, "from_ms": 0, "to_ms": 1000}
    s.update(fields)
    return s


class LoadLessonSpotlightsTest(LoadLessonCase):
    AREA = "must lie inside the 1536x1080 video area with w and h at least 8"
    SPAN = "from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"

    def with_spotlights(self, spotlights, **segment):
        def change(d):
            d["segments"][0].update(segment)
            d["segments"][0]["spotlights"] = spotlights
        return self.mutated(change)

    def assertSpotlightError(self, s, message, j=0, others=(), **segment):
        entries = list(others) + [s]
        self.assertEqual(self.error(self.with_spotlights(entries, **segment)),
                         f"segments[0].spotlights[{j}]: {message}")

    def test_one_and_four_spotlights_load(self):
        for spotlights in ([spotlight()],
                           [spotlight(from_ms=250 * k, to_ms=250 * k + 200) for k in range(4)]):
            with self.subTest(n=len(spotlights)):
                data = self.with_spotlights(spotlights)
                self.assertEqual(self.load(data), data)

    def test_touching_windows_load(self):
        self.load(self.with_spotlights([spotlight(from_ms=0, to_ms=400),
                                        spotlight(from_ms=400, to_ms=1000)]))

    def test_list_size_and_type_refused(self):
        for spotlights in ("x", {"x": 1}, [], [spotlight(from_ms=k * 100, to_ms=k * 100 + 50)
                                               for k in range(5)]):
            with self.subTest(spotlights=spotlights):
                self.assertEqual(self.error(self.with_spotlights(spotlights)),
                                 "segments[0]: spotlights must be a list of 1 to 4 spotlights")

    def test_entry_shape_refused(self):
        missing = spotlight()
        del missing["w"]
        for s, message in (([1], "must be an object"), ("x", "must be an object"),
                           (dict(spotlight(), z=1), "unknown key 'z'"),
                           (missing, "w is required")):
            with self.subTest(message=message):
                self.assertSpotlightError(s, message)

    def test_non_integer_field_refused(self):
        for name in ("x", "y", "w", "h", "from_ms", "to_ms"):
            for value in (1.5, "1", True):
                with self.subTest(name=name, value=value):
                    self.assertSpotlightError(spotlight(**{name: value}),
                                              f"{name} must be an integer")

    def test_rectangle_one_pixel_past_each_limit_refused(self):
        for s in (spotlight(x=-1), spotlight(y=-1), spotlight(w=7), spotlight(h=7),
                  spotlight(x=1337, w=200), spotlight(y=981, h=100)):
            with self.subTest(spotlight=s):
                self.assertSpotlightError(s, self.AREA)

    def test_rectangle_at_each_limit_loads(self):
        for s in (spotlight(x=0, y=0, w=8, h=8), spotlight(x=1336, w=200, y=980, h=100),
                  spotlight(x=0, w=1536, y=0, h=1080)):
            with self.subTest(spotlight=s):
                self.load(self.with_spotlights([s]))

    def test_time_window_refused(self):
        # The split runs from in_ms 200 to out_ms 900.
        self.load(self.with_spotlights([spotlight(from_ms=200, to_ms=900)], in_ms=200, out_ms=900))
        for s in (spotlight(from_ms=199, to_ms=900), spotlight(from_ms=500, to_ms=500),
                  spotlight(from_ms=200, to_ms=901)):
            with self.subTest(spotlight=s):
                self.assertSpotlightError(s, self.SPAN, in_ms=200, out_ms=900)

    def test_overlapping_windows_refused(self):
        self.assertSpotlightError(spotlight(from_ms=399, to_ms=800),
                                  "starts before the previous spotlight ends", j=1,
                                  others=[spotlight(from_ms=0, to_ms=400)])

    def test_spotlights_on_a_grid_or_design_segment_refused(self):
        for seg in (grid_segment(), design_segment()):
            with self.subTest(kind=next(iter(seg))):
                data = self.mutated(
                    lambda d: d["segments"].append(dict(seg, spotlights=[spotlight()])))
                self.assertEqual(self.error(data), "segments[1]: unknown key 'spotlights'")


class SegmentCommandSpotlightsTest(unittest.TestCase):
    """The filter graph of _segment_command for a split with spotlights."""

    def graph(self, segment):
        argv = lesson._segment_command(segment, pathlib.Path("/abs/sections"),
                                       pathlib.Path("/abs/panel.png"), pathlib.Path("/abs/u.png"),
                                       [], None, 0, pathlib.Path("/abs/out.mp4"))
        return " ".join(str(a) for a in argv)

    def split(self):
        return {"split": "a.mp4", "in_ms": 200, "out_ms": 1800, "point": 1, "body": "b",
                "boxes": [box(from_ms=300, to_ms=900)],
                "spotlights": [spotlight(x=10, y=20, w=30, h=40, from_ms=300, to_ms=700),
                               spotlight(x=500, y=600, w=64, h=48, from_ms=700, to_ms=1500)]}

    def test_each_spotlight_crops_its_rectangle_over_its_clock_window(self):
        graph = self.graph(self.split())
        for s in self.split()["spotlights"]:
            with self.subTest(spotlight=s):
                self.assertIn(f"crop=w={s['w']}:h={s['h']}:x={s['x']}:y={s['y']}", graph)
                windows = [(float(a), float(b)) for a, b in
                           re.findall(r"enable='gte\(t,([0-9.]+)\)\*lt\(t,([0-9.]+)\)'", graph)]
                start, end = (s["from_ms"] - 200) / 1000, (s["to_ms"] - 200) / 1000
                self.assertTrue(any(abs(a - start) < 1e-9 and abs(b - end) < 1e-9
                                    for a, b in windows), windows)

    def test_spotlights_come_before_the_first_drawbox(self):
        graph = self.graph(self.split())
        first_box = graph.index("drawbox")
        for s in self.split()["spotlights"]:
            with self.subTest(spotlight=s):
                crop = f"crop=w={s['w']}:h={s['h']}:x={s['x']}:y={s['y']}"
                self.assertLess(graph.index(crop), first_box)


class LoadLessonDesignTest(LoadLessonCase):
    def with_design(self, seg):
        return self.mutated(lambda d: d["segments"].append(seg))

    def design_error(self, seg):
        return self.error(self.with_design(seg))

    def test_valid_design_segments_load(self):
        lines = ["level zero", {"text": "level one", "level": 1},
                 {"text": "with", "level": 1, "accent": "accent"}, {"text": "plain"}]
        for seg in (design_segment(), design_segment(lines), dict(design_segment(), hold_ms=300)):
            with self.subTest(seg=seg):
                data = self.with_design(seg)
                self.assertEqual(self.load(data), data)

    def test_design_may_lead(self):
        self.load(self.mutated(lambda d: d["segments"].insert(0, design_segment())))

    def test_missing_keys_refused(self):
        for key in ("left", "right", "duration_ms"):
            with self.subTest(key=key):
                seg = design_segment()
                del seg[key]
                self.assertEqual(self.design_error(seg), f"segments[1]: {key} is required")
        for key in ("heading", "lines"):
            with self.subTest(key=key):
                seg = design_segment()
                del seg["design"][key]
                self.assertEqual(self.design_error(seg), f"segments[1].design: {key} is required")

    def test_split_grid_design_exclusive(self):
        seg = dict(design_segment(), split="a.mp4")
        self.assertEqual(self.design_error(seg),
                         "segments[1]: exactly one of split, grid, design, table")

    def test_line_count(self):
        for n in (0, 7):
            with self.subTest(n=n):
                seg = design_segment()
                seg["design"]["lines"] = ["a"] * n
                self.assertEqual(self.design_error(seg),
                                 "segments[1].design: lines must be a list of 1 to 6 lines")

    def test_six_level_zero_lines_load(self):
        self.load(self.with_design(design_segment(["a"] * 6)))
        self.load(self.with_design(design_segment([{"text": "a", "level": 1}] * 6)))

    def test_level_refused(self):
        for level in (2, -1, True, "1"):
            with self.subTest(level=level):
                seg = design_segment([{"text": "a", "level": level}])
                self.assertEqual(self.design_error(seg),
                                 "segments[1].design.lines[0]: level must be 0 or 1")

    def test_line_object_keys(self):
        self.assertEqual(self.design_error(design_segment([{"text": "a", "colour": "red"}])),
                         "segments[1].design.lines[0]: unknown key 'colour'")
        self.assertEqual(self.design_error(design_segment([{"level": 1}])),
                         "segments[1].design.lines[0]: text is required")
        self.assertEqual(self.design_error(design_segment(["a", 5])),
                         "segments[1].design.lines[1]: must be a text or an object")

    def test_non_ascii_text_and_accent_refused(self):
        seg = design_segment([{"text": "a", "accent": "café"}])
        self.assertEqual(self.design_error(seg), "segments[1].design.lines[0]: accent must be "
                                                 "a non-empty string of printable ASCII, not only spaces")
        message = self.design_error(design_segment(["ok", "café"]))
        self.assertTrue(message.startswith("segments[1].design: lines[1] must be "), message)
        message = self.design_error(design_segment(heading="   "))
        self.assertTrue(message.startswith("segments[1].design: heading must be "), message)

    def test_heading_width(self):
        n = longest_run("w", lambda t: lesson.text_width(t, 32, False) <= 1600)
        self.load(self.with_design(design_segment(heading="w" * n)))
        self.assertEqual(self.design_error(design_segment(heading="w" * (n + 1))),
                         "segments[1].design: heading is wider than 1600 px")

    def accent_end(self, text, accent):
        x = 240
        return (x + lesson.text_width(text, 38, False) + lesson.text_width(" ", 38, False)
                + lesson.text_width(accent, 38, False))

    def test_level_one_accent_end_boundary(self):
        text = "slugs"
        n = longest_run("m", lambda a: self.accent_end(text, a) <= 1760)
        ok = design_segment([{"text": text, "level": 1, "accent": "m" * n}])
        self.load(self.with_design(ok))
        bad = design_segment([{"text": text, "level": 1, "accent": "m" * (n + 1)}])
        self.assertEqual(self.design_error(bad), "segments[1].design.lines[0]: ends past x 1760")

    def test_level_zero_text_end_boundary(self):
        x = 160
        n = longest_run("m", lambda t: x + lesson.text_width(t, 48, True) <= 1760)
        self.load(self.with_design(design_segment(["a", "m" * n])))
        self.assertEqual(self.design_error(design_segment(["a", "m" * (n + 1)])),
                         "segments[1].design.lines[1]: ends past x 1760")

    def test_split_keys_on_a_design_segment_refused(self):
        for key, value in (("point", 1), ("body", "b"), ("note", "n"), ("marks", []),
                           ("pointers", [{"y": 600, "text": "a"}]), ("boxes", [box()])):
            with self.subTest(key=key):
                self.assertEqual(self.design_error(dict(design_segment(), **{key: value})),
                                 f"segments[1]: unknown key '{key}'")

    def test_sides_checked_as_tiles(self):
        seg = design_segment()
        seg["right"] = {"file": "a/b.mp4", "in_ms": 0}
        self.assertTrue(self.design_error(seg).startswith("segments[1].right: "))
        seg = design_segment()
        seg["left"] = {"file": "a.mp4", "in_ms": -1}
        self.assertTrue(self.design_error(seg).startswith("segments[1].left: "))

    def test_duration_must_be_positive(self):
        message = self.design_error(design_segment(duration_ms=0))
        self.assertTrue(message.startswith("segments[1]: duration_ms must be "), message)


class LoadLessonCodaTest(LoadLessonCase):
    def test_one_and_two_entries_load(self):
        for n in (1, 2):
            with self.subTest(n=n):
                data = self.mutated(lambda d: d.update(coda=[design_segment()] * n))
                self.assertEqual(self.load(data), data)

    def test_zero_three_or_not_a_list_refused(self):
        for coda in ([], [design_segment()] * 3, design_segment()):
            with self.subTest(coda=type(coda)):
                self.assertEqual(self.error(self.mutated(lambda d: d.update(coda=coda))),
                                 "lesson: coda must be a list of 1 to 2 design segments")

    def test_split_or_grid_inside_the_coda_refused(self):
        for key, value in (("split", "a.mp4"), ("grid", ["U"] * 9)):
            with self.subTest(key=key):
                entry = dict(design_segment(), **{key: value})
                self.assertEqual(self.error(self.mutated(lambda d: d.update(coda=[entry]))),
                                 f"coda[0]: unknown key '{key}'")
        split = valid_lesson()["segments"][0]
        self.assertTrue(self.error(self.mutated(lambda d: d.update(coda=[split])))
                        .startswith("coda[0]: "))

    def test_design_checks_apply_with_the_coda_where(self):
        entry = design_segment([{"text": "a", "level": 2}])
        self.assertEqual(self.error(self.mutated(lambda d: d.update(coda=[design_segment(), entry]))),
                         "coda[1].design.lines[0]: level must be 0 or 1")
        self.assertEqual(self.error(self.mutated(lambda d: d.update(coda=["x"]))),
                         "coda[0]: must be an object")

    def test_coda_with_outro_refused(self):
        data = with_outro()
        data["coda"] = [design_segment()]
        self.assertEqual(self.error(data), "lesson: outro and coda exclude each other")


class ShippedLessonsTest(EditCase):
    def test_lessons_06_and_07_load_and_a_missing_coda_changes_nothing(self):
        timing = dict(TIMING)
        for nn in ("06", "07"):
            with self.subTest(lesson=nn):
                data = lesson.load_lesson(lesson.LESSON_ROOT / nn / "lesson.json")
                spans = [(s.get("out_ms", 0) - s.get("in_ms", 0) if "split" in s
                          else s["duration_ms"]) + s.get("hold_ms", 0) for s in data["segments"]]
                assets = with_assets(len(spans))
                if "outro" in data:
                    assets.update(outro_assets(data))
                self.assertEqual(lesson.build_edit(timing, data, spans, assets, coda_ms=()),
                                 lesson.build_edit(timing, data, spans, assets))
                self.assertEqual(lesson.expected_length_ms(timing, data, spans, coda_ms=()),
                                 lesson.expected_length_ms(timing, data, spans))
                self.assertEqual(lesson.expected_length_ms(timing, data, spans),
                                 self.edit_length(lesson.build_edit(timing, data, spans, assets)))


def compose_lesson(coda=0):
    data = valid_lesson()
    data["segments"] += [design_segment(), dict(valid_lesson()["segments"][0])]
    if coda:
        data["coda"] = [design_segment(duration_ms=800 + 100 * j) for j in range(coda)]
    return data


def compose_ms(data):
    return [(s["out_ms"] - s["in_ms"] if "split" in s else s["duration_ms"]) + s.get("hold_ms", 0)
            for s in data["segments"]]


def coda_ms(data):
    return [e["duration_ms"] + e.get("hold_ms", 0) for e in data.get("coda", [])]


def coda_assets(data, count):
    assets = with_assets(count)
    assets.update({f"coda_{j}": f"/abs/coda_{j}.mp4" for j in range(1, len(coda_ms(data)) + 1)})
    return assets


class ComposeEditTest(EditCase):
    def test_split_design_split_of_one_point_is_three_runs(self):
        data = compose_lesson()
        self.assertEqual(lesson.expected_length_ms(TIMING, data, compose_ms(data)),
                         self.formula(TIMING, data, 3))

    def test_coda_grows_the_length_by_its_entries_minus_fades(self):
        base = compose_lesson()
        a, b = 900, 1400
        self.assertEqual(lesson.expected_length_ms(TIMING, base, compose_ms(base), coda_ms=[a, b]),
                         lesson.expected_length_ms(TIMING, base, compose_ms(base))
                         + a + b - 2 * TIMING["fade_ms"])

    def test_edit_length_equals_expected_length(self):
        two_points = valid_lesson()
        two_points["points"].append("fuel")
        two_points["segments"].append(dict(two_points["segments"][0], point=2))
        cases = {"plain": valid_lesson(), "two points": two_points, "design": compose_lesson(),
                 "design and coda": compose_lesson(coda=2), "one coda": compose_lesson(coda=1)}
        cases["leading design"] = compose_lesson()
        cases["leading design"]["segments"].insert(0, design_segment())
        for name, data in cases.items():
            for fade in (300, 0):
                with self.subTest(case=name, fade=fade):
                    timing = dict(TIMING, fade_ms=fade)
                    spans, codas = compose_ms(data), coda_ms(data)
                    result = lesson.build_edit(timing, data, spans, coda_assets(data, len(spans)),
                                               coda_ms=codas)
                    self.assertEqual(self.edit_length(result),
                                     lesson.expected_length_ms(timing, data, spans, coda_ms=codas))

    def test_design_starts_and_ends_a_run(self):
        data = compose_lesson()
        # A fourth segment of the same point after a split: joined by a cut.
        data["segments"].append(dict(valid_lesson()["segments"][0]))
        spans = compose_ms(data)
        clips = self.segment_clips(lesson.build_edit(TIMING, data, spans, with_assets(len(spans))),
                                   len(spans))
        for k in (0, 1, 2):
            with self.subTest(segment=k):
                self.assertEqual(clips[k]["xfade_ms"], TIMING["fade_ms"])
                self.assertEqual(clips[k]["transition"], "black")
        self.assertEqual(clips[3]["xfade_ms"], 0)
        self.assertNotIn("transition", clips[3])

    def test_coda_after_summary_before_ad_each_faded(self):
        data = compose_lesson(coda=2)
        spans, codas = compose_ms(data), coda_ms(data)
        result = lesson.build_edit(TIMING, data, spans, coda_assets(data, len(spans)),
                                   coda_ms=codas)
        names = [pathlib.Path(c.get("file") or c.get("image")).stem for c in result["clips"]]
        self.assertEqual(names[-4:], ["summary", "coda_1", "coda_2", "ad"])
        for j, clip in enumerate(result["clips"][-3:-1]):
            with self.subTest(coda=j + 1):
                self.assertEqual(clip["in_ms"], 0)
                self.assertEqual(clip["out_ms"], codas[j])
                self.assertTrue(clip["audio"])
                self.assertEqual(clip["xfade_ms"], TIMING["fade_ms"])
                self.assertEqual(clip["transition"], "black")


class PanelPointerTest(unittest.TestCase):
    def root(self, pointers):
        return ET.fromstring(lesson.panel_svg(1, 2, "ground effect", "higher", None, pointers=pointers))

    def test_pointer_polygon_line_and_text(self):
        y = 700
        root = self.root([{"y": y, "text": ["slugs", "regenerate"]}])
        polygons = root.iter(SVG + "polygon")
        firsts = [tuple(float(v) for v in re.findall(r"-?[\d.]+", p.get("points"))[:2])
                  for p in polygons]
        self.assertIn((0.0, float(y)), firsts)
        texts = {t.text: (float(t.get("x")), float(t.get("y"))) for t in root.iter(SVG + "text")}
        self.assertEqual(texts["slugs"][1], y + 9)
        self.assertEqual(texts["regenerate"][1], y + 9 + 32)
        self.assertEqual(texts["slugs"][0], texts["regenerate"][0])
        self.assertGreater(texts["slugs"][0], 0)

    def test_no_pointers_no_polygon(self):
        self.assertEqual(list(self.root(()).iter(SVG + "polygon")), [])
        self.assertEqual(lesson.panel_svg(1, 2, "k", "b", None),
                         lesson.panel_svg(1, 2, "k", "b", None, pointers=()))

    def test_two_pointers_in_order(self):
        root = self.root([{"y": 500, "text": "first"}, {"y": 800, "text": "second"}])
        self.assertEqual(len(list(root.iter(SVG + "polygon"))), 2)
        texts = {t.text: float(t.get("y")) for t in root.iter(SVG + "text")}
        self.assertEqual((texts["first"], texts["second"]), (509, 809))


class DesignSvgTest(unittest.TestCase):
    LINES = ["Zero A", {"text": "One B", "level": 1}, {"text": "One C", "level": 1, "accent": "acc"},
             {"text": "Zero D"}, {"text": "Zero E", "accent": "acc2"}]

    def texts(self, lines):
        root = ET.fromstring(lesson.design_svg({"heading": "Head", "lines": lines}))
        self.assertEqual(root.get("width"), "1920")
        self.assertEqual(root.get("height"), "540")
        return {t.text: (float(t.get("x")), float(t.get("y"))) for t in root.iter(SVG + "text")}

    def test_baselines_follow_the_pitch_rule(self):
        texts = self.texts(self.LINES)
        first = 170
        pitch0, pitch1 = 64, 54
        names = ["Zero A", "One B", "One C", "Zero D", "Zero E"]
        levels = [0, 1, 1, 0, 0]
        self.assertEqual(texts[names[0]][1], first)
        for k in range(1, len(names)):
            with self.subTest(line=names[k]):
                self.assertEqual(texts[names[k]][1] - texts[names[k - 1]][1],
                                 pitch1 if levels[k] else pitch0)
        self.assertLess(texts["Head"][1], first)

    def test_level_one_indented_after_its_dash_and_accent_after_text(self):
        texts = self.texts(self.LINES)
        self.assertGreater(texts["One B"][0], texts["Zero A"][0])
        self.assertEqual(texts["acc"][1], texts["One C"][1])
        self.assertAlmostEqual(texts["acc"][0], texts["One C"][0] + lesson.text_width("One C", 38, False)
                               + lesson.text_width(" ", 38, False), delta=0.01)
        self.assertAlmostEqual(texts["acc2"][0], texts["Zero E"][0] + lesson.text_width("Zero E", 48, True)
                               + lesson.text_width(" ", 48, True), delta=0.01)

    def test_pure(self):
        design = {"heading": "Head", "lines": self.LINES}
        self.assertEqual(lesson.design_svg(design), lesson.design_svg(design))


class MainCodaTest(MainCase):
    def coda_lesson(self):
        data = valid_lesson()
        data["coda"] = [design_segment()]
        data["coda"][0]["left"]["file"] = "coda_left.mp4"
        data["coda"][0]["right"]["file"] = "coda_right.mp4"
        self.write_lesson(data)
        return data

    def test_missing_coda_capture_exits_3_naming_it(self):
        self.coda_lesson()
        (self.sections / "hover.mp4").write_bytes(b"")
        (self.sections / "coda_left.mp4").write_bytes(b"")
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 3, out)
        missing = [line for line in out.splitlines() if line.startswith("lesson: missing ")]
        self.assertEqual(missing, [f"lesson: missing {self.sections / 'coda_right.mp4'}"])
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_lists_the_coda_after_the_summary_and_before_the_ad(self):
        for name in ("hover.mp4", "coda_left.mp4", "coda_right.mp4"):
            make_capture(self.sections / name, seconds=2)
        self.coda_lesson()
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 0, out)
        names = [pathlib.Path(c.get("file") or c.get("image")).stem
                 for c in json.loads(out)["clips"]]
        self.assertEqual(names[-3:], ["summary", "coda_1", "ad"])
        self.assertEqual(calls, [])
        self.assertEqual(list(self.work.iterdir()), [])

class GridTileRectsTest(unittest.TestCase):
    def test_count_boxes_row_major_of_one_size(self):
        for count, n in ((4, 2), (9, 3), (16, 4)):
            with self.subTest(count=count):
                rects = lesson.grid_tile_rects(count)
                self.assertEqual(len(rects), count)
                self.assertEqual(len({(w, h) for _, _, w, h in rects}), 1)
                for i, (x, y, _, _) in enumerate(rects):
                    self.assertEqual(x, rects[i % n][0])  # same column, same x
                    self.assertEqual(y, rects[(i // n) * n][1])  # same row, same y
                self.assertEqual(sorted({x for x, *_ in rects}), [r[0] for r in rects[:n]])
                self.assertEqual(sorted({y for _, y, *_ in rects}),
                                 [rects[k * n][1] for k in range(n)])

    def test_inside_the_video_area_and_no_overlap(self):
        for count in (4, 9, 16):
            rects = lesson.grid_tile_rects(count)
            for x, y, w, h in rects:
                self.assertTrue(x >= 0 and y >= 0 and x + w <= 1536 and y + h <= 1080)
                self.assertTrue(w > 0 and h > 0)
            for a in range(count):
                for b in range(a + 1, count):
                    ax, ay, aw, ah = rects[a]
                    bx, by, bw, bh = rects[b]
                    with self.subTest(count=count, a=a, b=b):
                        self.assertTrue(ax + aw <= bx or bx + bw <= ax or ay + ah <= by
                                        or by + bh <= ay)

    def test_neighbours_4_px_apart_in_a_row_and_a_column(self):
        for count, n in ((4, 2), (9, 3), (16, 4)):
            rects = lesson.grid_tile_rects(count)
            for i, (x, y, w, h) in enumerate(rects):
                with self.subTest(count=count, i=i):
                    if i % n < n - 1:
                        self.assertEqual(rects[i + 1][0] - (x + w), 4)
                    if i + n < count:
                        self.assertEqual(rects[i + n][1] - (y + h), 4)

    def test_nine_tiles_are_the_3_by_3_layout(self):
        self.assertEqual(lesson.grid_tile_rects(9),
                         [(512 * (i % 3) + 2, 360 * (i // 3) + 2, 508, 356) for i in range(9)])

    def test_other_counts_raise_value_error(self):
        for count in (0, 1, 3, 8, 10, 15, 17, 25, True):
            with self.subTest(count=count), self.assertRaises(ValueError):
                lesson.grid_tile_rects(count)


class GridOfTwoTest(unittest.TestCase):
    def test_two_boxes_side_by_side_inside_the_video_area(self):
        rects = lesson.grid_tile_rects(2)
        self.assertEqual(len(rects), 2)
        (ax, ay, aw, ah), (bx, by, bw, bh) = rects
        self.assertEqual(ay, by)
        self.assertLess(ax, bx)  # row-major: tile 0 on the left
        self.assertEqual(bx - (ax + aw), 4)
        for x, y, w, h in rects:
            self.assertTrue(x >= 0 and y >= 0 and x + w <= 1536 and y + h <= 1080)

    def test_two_boxes_are_full_height_and_half_width_minus_4(self):
        for _, _, w, h in lesson.grid_tile_rects(2):
            self.assertEqual(h, 1080 - 4)
            self.assertEqual(w, 1536 // 2 - 4)

    def test_five_raises_value_error(self):
        with self.assertRaises(ValueError):
            lesson.grid_tile_rects(5)


class LoadLessonPairGridTest(LoadLessonCase):
    GRID_MSG = "segments[1]: grid must be a list of 2, 4, 9 or 16 tiles"

    def with_tiles(self, tiles):
        return self.mutated(lambda d: d["segments"].append(grid_segment(tiles=tiles)))

    def test_grid_lengths_one_to_four(self):
        tile = {"file": "a.mp4", "in_ms": 0}
        for count in (2, 4):
            with self.subTest(count=count):
                loaded = self.load(self.with_tiles([dict(tile) for _ in range(count)]))
                self.assertEqual(len(loaded["segments"][1]["grid"]), count)
        for count in (1, 3):
            with self.subTest(count=count):
                self.assertEqual(self.error(self.with_tiles([dict(tile) for _ in range(count)])),
                                 self.GRID_MSG)

    def test_two_tiles_with_a_u_or_a_still(self):
        for tiles in (["U", {"file": "a.mp4", "in_ms": 0}],
                      [{"file": "a.mp4", "in_ms": 0, "still": True},
                       {"file": "b.mp4", "in_ms": 100}]):
            with self.subTest(tiles=tiles):
                self.assertEqual(self.load(self.with_tiles(tiles))["segments"][1]["grid"], tiles)


class BlankLineTest(LoadLessonCase):
    FIELD = "must be a text or a list of 1 to 6 lines, blank lines only between texts"

    def seg(self, **fields):
        return self.mutated(lambda d: d["segments"][0].update(**fields))

    def test_blank_in_the_middle_loads_as_given(self):
        for key in ("body", "note"):
            with self.subTest(key=key):
                lines = ["a", "", "b"]
                self.assertEqual(self.load(self.seg(**{key: lines}))["segments"][0][key], lines)

    def test_blank_first_last_all_or_spaces_only_refused(self):
        for key in ("body", "note"):
            for value in (["", "a"], ["a", ""], [""], ["", ""], ["a", " ", "b"]):
                with self.subTest(key=key, value=value):
                    self.assertEqual(self.error(self.seg(**{key: value})),
                                     f"segments[0]: {key} {self.FIELD}")

    def test_six_entries_with_a_blank_load_and_seven_refused(self):
        six = ["a", "b", "", "c", "d", "e"]
        for key in ("body", "note"):
            with self.subTest(key=key):
                self.assertEqual(self.load(self.seg(**{key: six}))["segments"][0][key], six)
                self.assertEqual(self.error(self.seg(**{key: six + ["f"]})),
                                 f"segments[0]: {key} {self.FIELD}")

    def test_blank_line_on_a_two_tile_grid(self):
        seg = dict(grid_segment(tiles=["U", "U"]), body=["a", "", "b"], note=["c", "", "d"])
        self.load(self.mutated(lambda d: d["segments"].append(seg)))

    def test_blank_never_trips_the_width_check(self):
        for key, px in (("body", 30), ("note", 26)):
            fits = "w" * longest("w", px, False)
            with self.subTest(key=key):
                self.load(self.seg(**{key: [fits, "", fits]}))
                self.assertEqual(self.error(self.seg(**{key: ["a", "", fits + "w"]})),
                                 f"segments[0]: {key} line 2 is wider than {PANEL_TEXT_W} px")


class PanelSvgBlankTest(unittest.TestCase):
    def test_blank_entry_draws_nothing_and_keeps_its_pitch(self):
        for key in ("body", "note"):
            with self.subTest(key=key):
                body = ["a", "", "b"] if key == "body" else "x"
                note = ["a", "", "b"] if key == "note" else None
                gapless = ["a", "b"]
                root = ET.fromstring(lesson.panel_svg(1, 1, "fuel", body, note))
                ref = ET.fromstring(lesson.panel_svg(
                    1, 1, "fuel", gapless if key == "body" else "x",
                    gapless if key == "note" else None))
                shown = [e for e in texts(root) if text_of(e) in ("a", "b")]
                ref_shown = [e for e in texts(ref) if text_of(e) in ("a", "b")]
                self.assertEqual([text_of(e) for e in shown], ["a", "b"])
                self.assertEqual(len(texts(root)), len(texts(ref)))
                pitch = baseline(ref_shown[1]) - baseline(ref_shown[0])
                self.assertGreater(pitch, 0)
                self.assertEqual(baseline(shown[0]), baseline(ref_shown[0]))
                self.assertEqual(baseline(shown[1]) - baseline(shown[0]), 2 * pitch)


class LoadLessonStillTest(LoadLessonCase):
    def with_tiles(self, tiles):
        return self.mutated(lambda d: d["segments"].append(grid_segment(tiles=tiles)))

    def tiles(self, count=4, **extra):
        return [{"file": "a.mp4", "in_ms": 0, **extra} for _ in range(count)]

    def test_still_true_and_false_load(self):
        for value in (True, False):
            with self.subTest(still=value):
                tiles = self.tiles()
                tiles[2]["still"] = value
                loaded = self.load(self.with_tiles(tiles))
                self.assertIs(loaded["segments"][1]["grid"][2]["still"], value)

    def test_non_bool_still_refused_naming_the_tile(self):
        for value in (1, 0, "true", None, []):
            with self.subTest(still=value):
                tiles = self.tiles()
                tiles[3]["still"] = value
                self.assertEqual(self.error(self.with_tiles(tiles)),
                                 "segments[1].grid[3]: still must be true or false")

    def test_unknown_key_next_to_still(self):
        tiles = self.tiles(still=True)
        tiles[1]["loop"] = True
        self.assertError(self.with_tiles(tiles), "segments[1].grid[1]", "unknown key 'loop'")

    def test_still_on_a_design_side_is_an_unknown_key(self):
        for side in ("left", "right"):
            with self.subTest(side=side):
                seg = design_segment()
                seg[side]["still"] = True
                self.assertEqual(self.error(self.mutated(lambda d: d["segments"].append(seg))),
                                 f"segments[1].{side}: unknown key 'still'")

    def test_grid_without_a_playing_tile_loads(self):
        self.load(self.with_tiles(["U"] * 16))
        self.load(self.with_tiles(self.tiles(still=True)))


class MainStillTest(MainCase):
    """The exit-3 short check of grid tiles: a still needs in_ms + 17, a playing tile
    in_ms + duration_ms."""

    def short_lines(self, tiles, duration_ms):
        data = valid_lesson()
        data["segments"][0]["out_ms"] = 500
        data["segments"].append(grid_segment(tiles=tiles, duration_ms=duration_ms))
        self.write_lesson(data)
        fake, _ = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        return code, out

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_still_tile_needs_in_ms_plus_17(self):
        make_capture(self.sections / "hover.mp4", seconds=1)
        make_capture(self.sections / "s.mp4", seconds=1)
        out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                              "-of", "csv=p=0", str(self.sections / "s.mp4")],
                             capture_output=True, text=True, check=True).stdout
        length = int(float(out) * 1000)  # floored to ms, as main measures
        path = re.escape(str(self.sections / "s.mp4"))
        for in_ms, short in ((length - 17, False), (length - 16, True)):
            with self.subTest(in_ms=in_ms):
                tiles = [{"file": "s.mp4", "in_ms": in_ms, "still": True} for _ in range(4)]
                code, printed = self.short_lines(tiles, duration_ms=5000)
                pattern = rf"lesson: {path} is {length} ms, shorter than {in_ms + 17} ms"
                if short:
                    self.assertEqual(code, 3, printed)
                    self.assertRegex(printed, pattern)
                else:
                    self.assertNotIn("shorter", printed)
                    self.assertEqual(code, 0, printed)

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_playing_tile_needs_in_ms_plus_duration(self):
        make_capture(self.sections / "hover.mp4", seconds=1)
        make_capture(self.sections / "p.mp4", seconds=1)
        tiles = [{"file": "p.mp4", "in_ms": 100, "still": True} for _ in range(4)]
        tiles[1] = {"file": "p.mp4", "in_ms": 100}
        code, printed = self.short_lines(tiles, duration_ms=2000)
        self.assertEqual(code, 3, printed)
        self.assertRegex(printed, rf"lesson: {re.escape(str(self.sections / 'p.mp4'))} is \d+ ms, "
                                  r"shorter than 2100 ms")


def narrated_lesson():
    data = valid_lesson()
    data["narration"] = True
    return data


DESIGN = {"design": {"heading": "why it works",
                     "lines": ["Ground effect",
                               {"text": "more lift", "level": 1, "accent": "near the floor"}]},
          "left": {"file": "b.mp4", "in_ms": 0}, "right": {"file": "c.mp4", "in_ms": 200},
          "duration_ms": 1500}  # fmt: skip


class SentenceTest(unittest.TestCase):
    def test_appends_a_period_unless_the_text_ends_in_punctuation(self):
        for text, want in (("a", "a."), ("a.", "a."), ("a?", "a?"), ("a!", "a!"),
                           ("a:", "a:"), ("a  ", "a.")):
            with self.subTest(text=text):
                self.assertEqual(lesson.sentence(text), want)


class SpokenTextsTest(LoadLessonCase):
    def texts(self, data):
        return dict(lesson.spoken_texts(self.load(data)))

    def seg(self, point, body, **extra):
        return dict({"split": "a.mp4", "in_ms": 0, "out_ms": 1000, "point": point,
                     "body": body}, **extra)

    def test_without_narration_nothing_is_spoken(self):
        self.assertEqual(lesson.spoken_texts(self.load(valid_lesson())), [])
        data = valid_lesson()
        data["narration"] = False
        self.assertEqual(lesson.spoken_texts(self.load(data)), [])

    def test_keys_in_timeline_order(self):
        data = narrated_lesson()
        data["segments"].append(dict(DESIGN))
        data["coda"] = [dict(DESIGN)]
        keys = [key for key, _ in lesson.spoken_texts(self.load(data))]
        self.assertEqual(keys, ["title", "segment_1", "segment_2", "coda_1", "summary"])

    def test_title_reads_kicker_and_title_unless_title_say(self):
        data = narrated_lesson()
        self.assertEqual(self.texts(data)["title"], "today we learn about jetting")
        data["title_say"] = "Let us jet"
        self.assertEqual(self.texts(data)["title"], "Let us jet")
        data["title_say"] = ""
        self.assertEqual(self.texts(data)["title"], "")

    def test_growing_list_bodies_read_only_the_new_lines(self):
        data = narrated_lesson()
        data["points"] = ["kw", "other"]
        data["segments"] = [self.seg(1, ["x"]), self.seg(1, ["x", "y"]),
                            self.seg(1, ["x", "y", "z"])]
        texts = self.texts(data)
        self.assertEqual([texts[f"segment_{k}"] for k in (1, 2, 3)], ["x.", "y.", "z."])

    def test_a_segment_of_another_point_reads_no_keyword(self):
        data = narrated_lesson()
        data["points"] = ["kw", "other"]
        data["segments"] = [self.seg(1, ["x"]), self.seg(2, ["x"]), self.seg(1, ["x", "y"])]
        texts = self.texts(data)
        self.assertEqual(texts["segment_2"], "x.")
        self.assertEqual(texts["segment_3"], "x. y.")

    def test_a_repeated_text_body_is_skipped(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, "same"), self.seg(1, "same"), self.seg(1, "new")]
        texts = self.texts(data)
        self.assertEqual(texts["segment_1"], "same.")
        self.assertEqual(texts["segment_2"], "")
        self.assertEqual(texts["segment_3"], "new.")

    def test_a_note_is_never_read(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, "b", note="n1"), self.seg(1, "b", note="n1"),
                            self.seg(1, "b", note="n2")]
        texts = self.texts(data)
        self.assertEqual(texts["segment_1"], "b.")
        self.assertEqual(texts["segment_2"], "")
        self.assertEqual(texts["segment_3"], "")

    def test_blank_lines_are_skipped(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, ["x", "", "y"])]
        self.assertEqual(self.texts(data)["segment_1"], "x. y.")

    def test_a_first_list_segment_reads_neither_keyword_nor_note(self):
        data = narrated_lesson()
        data["points"] = ["kw", "other"]
        data["segments"] = [self.seg(1, ["x", "y"], note="careful")]
        text = self.texts(data)["segment_1"]
        self.assertEqual(text, "x. y.")
        self.assertNotIn("kw", text)
        self.assertNotIn("careful", text)

    def test_a_list_that_does_not_extend_the_previous_reads_all_entries(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, ["x", "y"]), self.seg(1, ["x", "z", "w"]),
                            self.seg(1, ["x"])]
        texts = self.texts(data)
        self.assertEqual(texts["segment_2"], "x. z. w.")
        self.assertEqual(texts["segment_3"], "x.")

    def test_a_design_segment_in_between_breaks_the_continuation(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, ["x"]), dict(DESIGN), self.seg(1, ["x", "y"]),
                            self.seg(1, "t"), dict(DESIGN), self.seg(1, "t")]
        texts = self.texts(data)
        self.assertEqual(texts["segment_3"], "x. y.")
        self.assertEqual(texts["segment_6"], "t.")

    def test_say_replaces_the_segment_text_and_empty_say_is_silent(self):
        data = narrated_lesson()
        data["segments"] = [self.seg(1, "b", say="Look here!"), self.seg(1, "c", say="")]
        texts = self.texts(data)
        self.assertEqual(texts["segment_1"], "Look here!")
        self.assertEqual(texts["segment_2"], "")

    def test_design_card_reads_its_level_0_lines_only(self):
        data = narrated_lesson()
        data["segments"].append(dict(DESIGN))
        data["coda"] = [dict(DESIGN)]
        texts = self.texts(data)
        want = "Ground effect."
        self.assertEqual(texts["segment_2"], want)
        self.assertEqual(texts["coda_1"], want)
        data["coda"] = [dict(DESIGN, say="")]
        self.assertEqual(self.texts(data)["coda_1"], "")

    def test_summary_reads_key_and_body_per_row_and_a_row_say_replaces_it(self):
        data = narrated_lesson()
        data["summary"] = [{"key": "lift", "body": "near the floor"},
                           {"key": "fuel", "body": "drains"}]
        self.assertEqual(self.texts(data)["summary"], "lift: near the floor. fuel: drains.")
        data["summary"][0]["say"] = "Lift is free"
        self.assertEqual(self.texts(data)["summary"], "Lift is free. fuel: drains.")
        data["summary"][0]["say"] = ""
        self.assertEqual(self.texts(data)["summary"], "fuel: drains.")


class NarratedTimingTest(unittest.TestCase):
    def test_narrated_card_ms(self):
        pad = lesson.NARRATION_LEAD_MS + lesson.NARRATION_TAIL_MS
        self.assertEqual(lesson.narrated_card_ms(1500, 0), 1500)
        self.assertEqual(lesson.narrated_card_ms(1500, 1500 - pad - 100), 1500)
        self.assertEqual(lesson.narrated_card_ms(1500, 1500 - pad), 1500)
        self.assertEqual(lesson.narrated_card_ms(1500, 1500 - pad + 1), 1501)
        self.assertEqual(lesson.narrated_card_ms(1500, 1000), pad + 1000)
        self.assertEqual(lesson.narrated_card_ms(0, 0), 0)

    def data(self):
        data = narrated_lesson()
        data["segments"] = [
            {"split": "a.mp4", "in_ms": 0, "out_ms": 4000, "point": 1, "body": "a"},
            {"split": "a.mp4", "in_ms": 0, "out_ms": 1000, "point": 1, "body": "b",
             "hold_ms": 50},
            dict(DESIGN, hold_ms=200)]
        data["coda"] = [dict(DESIGN)]
        return data

    def test_cards_are_extended_and_inputs_unchanged(self):
        pad = lesson.NARRATION_LEAD_MS + lesson.NARRATION_TAIL_MS
        timing, data = dict(TIMING), self.data()
        before = (copy.deepcopy(timing), copy.deepcopy(data))
        voice = {"title": 5000, "summary": 6000, "segment_1": 3500, "coda_1": 3000}
        new_timing, new_data = lesson.narrated_timing(timing, data, voice)
        self.assertEqual((timing, data), before)
        self.assertEqual(new_timing["title_ms"], 5000 + pad)
        self.assertEqual(new_data["summary_ms"], 6000 + pad)
        self.assertEqual(new_data["segments"][0]["hold_ms"], 3500 + pad - 4000)
        self.assertEqual(new_data["segments"][0]["out_ms"], 4000)
        # Missing voice keys count as 0: those segments keep their hold as it was.
        self.assertEqual(new_data["segments"][1]["hold_ms"], 50)
        self.assertEqual(new_data["segments"][2]["hold_ms"], 200)
        self.assertEqual(new_data["coda"][0]["hold_ms"], 3000 + pad - 1500)
        self.assertEqual(new_data["coda"][0]["duration_ms"], 1500)
        for key in TIMING:
            if key != "title_ms":
                self.assertEqual(new_timing[key], TIMING[key])

    def test_short_voice_changes_nothing(self):
        timing, data = dict(TIMING), self.data()
        new_timing, new_data = lesson.narrated_timing(
            timing, data, {"title": 10, "summary": 10, "segment_1": 10})
        self.assertEqual((new_timing, new_data), (timing, data))
        self.assertNotIn("hold_ms", new_data["segments"][0])


class NarrationPathTest(unittest.TestCase):
    def test_paths_follow_the_text_under_the_narration_dir(self):
        work = pathlib.Path("/w")
        a = pathlib.Path(lesson.narration_path(work, "hello."))
        self.assertEqual(a, pathlib.Path(lesson.narration_path(work, "hello.")))
        self.assertNotEqual(a, pathlib.Path(lesson.narration_path(work, "hello!")))
        self.assertEqual(a.parent, work / "narration")
        self.assertEqual(a.suffix, ".wav")
        self.assertRegex(a.stem, r"^[0-9a-f]{16}$")

    def test_the_key_ignores_the_language(self):
        work = pathlib.Path("/w")
        before = lesson.narration_path(work, "hello.")
        with unittest.mock.patch.object(lesson, "NARRATION_LANG", "en-gb"):
            self.assertEqual(lesson.narration_path(work, "hello."), before)


class LoadLessonNarrationTest(LoadLessonCase):
    def test_narrated_lesson_with_every_say_loads(self):
        data = narrated_lesson()
        data["title_say"] = ""
        data["segments"][0]["say"] = "hello"
        data["segments"].append(dict(DESIGN, say=""))
        data["summary"][0]["say"] = "bye"
        data["coda"] = [dict(DESIGN, say="end")]
        self.assertEqual(self.load(data), data)

    def test_narration_must_be_a_bool(self):
        for value in ("yes", 1, None):
            with self.subTest(value=value):
                data = valid_lesson()
                data["narration"] = value
                self.assertEqual(self.error(data), "lesson: narration must be true or false")

    def test_say_values_must_be_a_text_or_empty(self):
        cases = (("lesson", lambda d: d.__setitem__("title_say", 5), "title_say"),
                 ("segments[0]", lambda d: d["segments"][0].__setitem__("say", " "), "say"),
                 ("summary[0]", lambda d: d["summary"][0].__setitem__("say", ["x"]), "say"),
                 ("coda[0]", lambda d: d.__setitem__("coda", [dict(DESIGN, say=3)]), "say"),
                 ("segments[1]", lambda d: d["segments"].append(dict(DESIGN, say=3)), "say"))
        for where, fn, key in cases:
            with self.subTest(where=where):
                data = narrated_lesson()
                fn(data)
                self.assertEqual(self.error(data), f'{where}: {key} must be a text or ""')

    def test_say_without_narration_is_refused(self):
        cases = (lambda d: d.__setitem__("title_say", "x"),
                 lambda d: d["segments"][0].__setitem__("say", 5),
                 lambda d: d["summary"][0].__setitem__("say", ""),
                 lambda d: d.__setitem__("coda", [dict(DESIGN, say="x")]))
        for j, fn in enumerate(cases):
            for narration in (None, False):
                with self.subTest(case=j, narration=narration):
                    data = valid_lesson()
                    if narration is not None:
                        data["narration"] = narration
                    fn(data)
                    self.assertEqual(self.error(data), "lesson: say needs narration")


class NarratedEditTest(EditCase):
    def test_narrated_cards_become_audio_clips_with_the_same_join(self):
        data = valid_lesson()
        assets = with_assets(1)
        plain = lesson.build_edit(TIMING, data, segment_ms(data), assets)
        self.assertEqual(plain, lesson.build_edit(TIMING, data, segment_ms(data), assets,
                                                  narrated_cards=frozenset()))
        assets = dict(assets, title="/abs/title.mp4", summary="/abs/summary.mp4")
        narrated = lesson.build_edit(TIMING, data, segment_ms(data), assets,
                                     narrated_cards=frozenset({"title", "summary"}))
        clips, before = narrated["clips"], plain["clips"]
        self.assertEqual(len(clips), len(before))
        cards = {2: ("title", TIMING["title_ms"]), 4: ("summary", data["summary_ms"])}
        for k, (old, new) in enumerate(zip(before, clips)):
            with self.subTest(clip=k):
                if k not in cards:
                    self.assertEqual(new, old)
                    continue
                key, ms = cards[k]
                self.assertEqual({f: new[f] for f in ("file", "in_ms", "out_ms", "audio")},
                                 {"file": assets[key], "in_ms": 0, "out_ms": ms, "audio": True})
                for join in ("xfade_ms", "transition"):
                    self.assertEqual(new.get(join), old.get(join))
        self.assertEqual(self.edit_length(narrated), self.edit_length(plain))


class MainNarrationTest(MainCase, EditCase):
    def test_lesson_and_kokoro_flags_need_a_value(self):
        for flag in ("--lesson", "--kokoro"):
            with self.subTest(flag=flag):
                self.assertIsNotNone(lesson._parse_args(["07", flag, "x"]))
                self.assertIsNone(lesson._parse_args(["07", flag]))
                code, out = self.run_main(self.argv(flag))
                self.assertEqual(code, 2)
                self.assertIn("usage: lesson.py", out)

    def test_malformed_command_lines_parse_to_none(self):
        for argv in (["07", "--bogus"], ["07", "08"], ["7"], ["ab"], ["007"]):
            with self.subTest(argv=argv):
                self.assertIsNone(lesson._parse_args(argv))

    def test_parsed_options_hold_the_flag_values_or_none(self):
        video, options, dry_run = lesson._parse_args(
            ["07", "--lesson", "l.json", "--kokoro", "k", "--dry-run"])
        self.assertEqual((video, dry_run), ("07", True))
        self.assertEqual((options["lesson"], options["kokoro"]), ("l.json", "k"))
        video, options, dry_run = lesson._parse_args(["07"])
        self.assertFalse(dry_run)
        self.assertEqual(options, dict.fromkeys(("sections", "work", "out", "lesson", "kokoro")))

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_prints_the_list_stretched_by_cached_voices(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        data = narrated_lesson()
        self.write_lesson(data)
        texts = dict(lesson.spoken_texts(data))
        cached = {"title": 3, "segment_1": 2}  # seconds; the summary has no cached voice
        for key, seconds in cached.items():
            wav = pathlib.Path(lesson.narration_path(self.work, texts[key]))
            wav.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi",
                            "-i", f"sine=frequency=440:sample_rate=24000:duration={seconds}",
                            str(wav)], check=True)  # fmt: skip
        voices = {key: int(float(subprocess.run(
            ["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of",
             "default=noprint_wrappers=1:nokey=1",
             str(lesson.narration_path(self.work, texts[key]))],
            capture_output=True, text=True, check=True).stdout) * 1000)
            for key in cached}  # fmt: skip
        fake, calls = self.recorder()
        with unittest.mock.patch.object(lesson, "synthesize") as synth:
            code, out = self.run_main(
                self.argv("--kokoro", str(pathlib.Path(self.dir.name) / "k"), "--dry-run"), fake)
        self.assertEqual(code, 0, out)
        synth.assert_not_called()
        printed, _ = json.JSONDecoder().raw_decode(out[out.index("{"):])
        timing, stretched = lesson.narrated_timing(series_fixture()["timing"], data, voices)
        self.assertGreater(timing["title_ms"], series_fixture()["timing"]["title_ms"])
        self.assertIn("hold_ms", stretched["segments"][0])
        seg = stretched["segments"][0]
        lengths = [c["out_ms"] - c.get("in_ms", 0) for c in printed["clips"]
                   if "out_ms" in c]
        played = seg["out_ms"] - seg["in_ms"] + seg["hold_ms"]
        self.assertIn(played, lengths)
        self.assertNotIn(seg["out_ms"] - seg["in_ms"], lengths)
        self.assertEqual(self.edit_length(printed), lesson.expected_length_ms(
            timing, stretched, [played]))

    def test_lesson_flag_loads_that_file(self):
        missing = pathlib.Path(self.dir.name) / "elsewhere" / "lesson.json"
        code, out = self.run_main(self.argv("--lesson", str(missing)))
        self.assertEqual(code, 2)
        self.assertIn(f"lesson: no lesson file {missing}", out)
        bad = pathlib.Path(self.dir.name) / "bad.json"
        data = valid_lesson()
        data["title_say"] = "x"
        bad.write_text(json.dumps(data))
        self.write_lesson(valid_lesson())
        code, out = self.run_main(self.argv("--lesson", str(bad), "--dry-run"))
        self.assertEqual(code, 2)
        self.assertIn("lesson: lesson: say needs narration", out)

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_narrated_render_without_the_kokoro_python_exits_3(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        self.write_lesson(narrated_lesson())
        kokoro = pathlib.Path(self.dir.name) / "kokoro"
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--kokoro", str(kokoro)), fake)
        self.assertEqual(code, 3, out)
        self.assertIn(f"lesson: missing {kokoro / 'venv' / 'bin' / 'python'}", out)

    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_without_cached_voices_prints_the_unstretched_list(self):
        make_capture(self.sections / "hover.mp4", seconds=2)
        kokoro = pathlib.Path(self.dir.name) / "kokoro"
        outputs = []
        for data in (valid_lesson(), narrated_lesson()):
            self.write_lesson(data)
            fake, calls = self.recorder()
            with unittest.mock.patch.object(lesson, "synthesize") as synth:
                code, out = self.run_main(self.argv("--kokoro", str(kokoro), "--dry-run"), fake)
            self.assertEqual(code, 0, out)
            synth.assert_not_called()
            outputs.append(out)
        self.assertEqual(outputs[0], outputs[1])
        self.assertFalse((self.work / "narration").exists() and
                         any((self.work / "narration").iterdir()))


def callout(text="+2700", from_ms=100, to_ms=400):
    return {"text": text, "from_ms": from_ms, "to_ms": to_ms}


def table_segment(rows=None, header=None, **extra):
    table = {"rows": rows if rows is not None else [["ground", "lift", "+2700"]]}
    if header is not None:
        table["header"] = header
    return dict({"table": table, "duration_ms": 1000, "point": 1, "body": "the numbers"},
                **extra)


class LoadLessonCalloutsTest(LoadLessonCase):
    """Callouts on a split: in_ms 0, out_ms 1000 (valid_lesson)."""

    SPAN = "from_ms and to_ms must be integers with in_ms <= from_ms < to_ms <= out_ms"

    def with_callouts(self, callouts, **segment):
        def change(d):
            d["segments"][0].update(segment)
            d["segments"][0]["callouts"] = callouts
        return self.mutated(change)

    def test_one_and_eight_callouts_load(self):
        for callouts in ([callout()],
                         [callout(from_ms=100 * k, to_ms=100 * k + 100) for k in range(8)]):
            with self.subTest(n=len(callouts)):
                data = self.with_callouts(callouts)
                self.assertEqual(self.load(data), data)

    def test_zero_nine_or_not_a_list_refused(self):
        nine = [callout(from_ms=100 * k, to_ms=100 * k + 100) for k in range(9)]
        for callouts in ([], nine, callout()):
            with self.subTest(callouts=callouts):
                self.assertEqual(self.error(self.with_callouts(callouts)),
                                 "segments[0]: callouts must be a list of 1 to 8 callouts")

    def test_touching_windows_load_and_overlapping_refused(self):
        data = self.with_callouts([callout(from_ms=0, to_ms=500), callout(from_ms=500, to_ms=900)])
        self.assertEqual(self.load(data), data)
        self.assertEqual(
            self.error(self.with_callouts([callout(from_ms=0, to_ms=500),
                                           callout(from_ms=499, to_ms=900)])),
            "segments[0].callouts[1]: starts before the previous callout ends")

    def test_window_at_the_split_edges_loads_and_one_ms_outside_refused(self):
        edges = {"in_ms": 200, "out_ms": 1000}
        data = self.with_callouts([callout(from_ms=200, to_ms=1000)], **edges)
        self.assertEqual(self.load(data), data)
        for c in (callout(from_ms=199, to_ms=1000), callout(from_ms=200, to_ms=1001),
                  callout(from_ms=500, to_ms=500), callout(from_ms="200", to_ms=1000)):
            with self.subTest(callout=c):
                self.assertEqual(self.error(self.with_callouts([c], **edges)),
                                 f"segments[0].callouts[0]: {self.SPAN}")

    def test_text_width_boundary_at_1400_px(self):
        n = longest("m", 72, True, width=1400)
        data = self.with_callouts([callout(text="m" * n)])
        self.assertEqual(self.load(data), data)
        message = self.error(self.with_callouts([callout(text="m" * (n + 1))]))
        self.assertTrue(message.startswith("segments[0].callouts[0]: text is "), message)
        self.assertTrue(message.endswith(" px wide, over 1400"), message)

    def test_bad_text_and_shape_refused(self):
        for c, needle in ((dict(callout(), text="  "), "text must be a non-empty string of "
                           "printable ASCII, not only spaces"),
                          ("x", "must be an object"),
                          (dict(callout(), size=3), "unknown key 'size'")):
            with self.subTest(callout=c):
                self.assertEqual(self.error(self.with_callouts([c])),
                                 f"segments[0].callouts[0]: {needle}")
        missing = callout()
        missing.pop("text")
        self.assertEqual(self.error(self.with_callouts([missing])),
                         "segments[0].callouts[0]: text is required")


class LoadLessonBlackoutTest(LoadLessonCase):
    """A blackout on a split with in_ms 200, out_ms 1000."""

    RULE = ("segments[0].blackout: to_ms and fade_ms must be integers with in_ms < to_ms and "
            "to_ms + fade_ms <= out_ms, fade_ms >= 0")

    def with_blackout(self, blackout):
        return self.mutated(lambda d: d["segments"][0].update(in_ms=200, blackout=blackout))

    def test_accepted_values(self):
        for blackout in ({"to_ms": 500, "fade_ms": 0}, {"to_ms": 600, "fade_ms": 400},
                         {"to_ms": 201, "fade_ms": 0}):
            with self.subTest(blackout=blackout):
                data = self.with_blackout(blackout)
                self.assertEqual(self.load(data), data)

    def test_refused_values(self):
        for blackout in ({"to_ms": 200, "fade_ms": 0}, {"to_ms": 600, "fade_ms": 401},
                         {"to_ms": 600, "fade_ms": -1}, {"to_ms": 600.0, "fade_ms": 0},
                         {"to_ms": 600, "fade_ms": True}):
            with self.subTest(blackout=blackout):
                self.assertEqual(self.error(self.with_blackout(blackout)), self.RULE)

    def test_shape_refused(self):
        self.assertEqual(self.error(self.with_blackout([500, 0])),
                         "segments[0].blackout: must be an object")
        self.assertEqual(self.error(self.with_blackout({"to_ms": 500})),
                         "segments[0].blackout: fade_ms is required")
        self.assertEqual(self.error(self.with_blackout({"to_ms": 500, "fade_ms": 0, "x": 1})),
                         "segments[0].blackout: unknown key 'x'")

    def test_callouts_and_blackout_on_a_grid_or_design_segment_are_unknown_keys(self):
        for key, value in (("callouts", [callout()]), ("blackout", {"to_ms": 500, "fade_ms": 0})):
            for seg in (grid_segment(), dict(DESIGN)):
                with self.subTest(key=key, kind=next(iter(seg))):
                    data = self.mutated(lambda d: d["segments"].append(dict(seg, **{key: value})))
                    self.assertEqual(self.error(data), f"segments[1]: unknown key '{key}'")


class LoadLessonTableTest(LoadLessonCase):
    ROWS = "segments[1].table: rows must be a list of 1 to 9 rows of 2 or 3 texts"
    SAME = "segments[1].table: every row and the header must have the same number of cells"
    LIMITS = {2: (1000, 300), 3: (620, 440, 300)}

    def with_table(self, seg):
        return self.mutated(lambda d: d["segments"].append(seg))

    def table_error(self, seg):
        return self.error(self.with_table(seg))

    def test_one_and_nine_rows_of_two_or_three_cells_load(self):
        for cols in (2, 3):
            for n in (1, 9):
                with self.subTest(cols=cols, rows=n):
                    seg = table_segment(rows=[["a"] * cols] * n, header=["h"] * cols)
                    data = self.with_table(seg)
                    self.assertEqual(self.load(data), data)

    def test_row_and_column_counts_refused(self):
        for rows in ([], [["a", "b"]] * 10, [["a"]], [["a"] * 4], "rows", [["a", ""]],
                     [["a", 1]]):
            with self.subTest(rows=rows):
                self.assertEqual(self.table_error(table_segment(rows=rows)), self.ROWS)

    def test_mixed_counts_and_a_mismatched_header_refused(self):
        self.assertEqual(self.table_error(table_segment(rows=[["a", "b"], ["a", "b", "c"]])),
                         self.SAME)
        self.assertEqual(self.table_error(table_segment(rows=[["a", "b"]], header=["x", "y", "z"])),
                         self.SAME)

    def test_header_must_be_a_list_of_texts(self):
        for header in ("h", [1, 2], ["a", " "]):
            with self.subTest(header=header):
                self.assertEqual(self.table_error(table_segment(rows=[["a", "b"]], header=header)),
                                 "segments[1].table: header must be a list of texts")

    def test_each_column_width_limit(self):
        for cols, limits in self.LIMITS.items():
            for c, limit in enumerate(limits):
                bold = c == cols - 1
                n = longest("m", 38, bold, width=limit)
                with self.subTest(cols=cols, column=c):
                    rows = [["a"] * cols]
                    rows[0][c] = "m" * n
                    data = self.with_table(table_segment(rows=rows))
                    self.assertEqual(self.load(data), data)
                    rows[0][c] = "m" * (n + 1)
                    message = self.table_error(table_segment(rows=rows))
                    self.assertTrue(message.startswith(f"segments[1].table.rows[0][{c}]: "
                                                       f"{'m' * (n + 1)} is "), message)
                    self.assertTrue(message.endswith(f" px wide, over {limit}"), message)

    def test_header_cells_measured_at_26_px_regular(self):
        limit = self.LIMITS[2][1]
        n = longest("m", 26, False, width=limit)
        ok = table_segment(rows=[["a", "b"]], header=["k", "m" * n])
        self.assertEqual(self.load(self.with_table(ok)), self.with_table(ok))
        message = self.table_error(table_segment(rows=[["a", "b"]], header=["k", "m" * (n + 1)]))
        self.assertTrue(message.startswith("segments[1].table.header[1]: "), message)
        self.assertTrue(message.endswith(f" px wide, over {limit}"), message)

    def test_duration_must_be_positive(self):
        for value in (0, -1, 1.5, True):
            with self.subTest(duration_ms=value):
                self.assertEqual(self.table_error(table_segment(duration_ms=value)),
                                 "segments[1]: duration_ms must be a positive integer")

    def test_split_only_keys_on_a_table_are_unknown_keys(self):
        for key, value in (("marks", []), ("callouts", [callout()]),
                           ("blackout", {"to_ms": 500, "fade_ms": 0}),
                           ("pointers", [{"y": 900, "text": "x"}]), ("boxes", [box()]),
                           ("spotlights", [spotlight()])):
            with self.subTest(key=key):
                self.assertEqual(self.table_error(table_segment(**{key: value})),
                                 f"segments[1]: unknown key '{key}'")

    def test_table_with_another_kind_refused(self):
        self.assertEqual(self.table_error(table_segment(split="a.mp4")),
                         "segments[1]: exactly one of split, grid, design, table")

    def test_table_not_an_object(self):
        self.assertEqual(self.table_error(dict(table_segment(), table=[["a", "b"]])),
                         "segments[1].table: must be an object")


class CalloutSvgTest(unittest.TestCase):
    def test_documented_frame_and_text(self):
        root = ET.fromstring(lesson.callout_svg("+2700 (900 x 3)"))
        self.assertEqual(float(root.get("width")), 1536)
        self.assertEqual(float(root.get("height")), 200)
        self.assertEqual(list(root.iter(SVG + "rect")), [])
        (t,) = texts(root)
        self.assertEqual(text_of(t), "+2700 (900 x 3)")
        self.assertEqual(t.get("text-anchor"), "middle")
        self.assertEqual(float(t.get("x")), 768)
        self.assertEqual(baseline(t), 160)
        self.assertEqual(float(t.get("font-size")), 72)
        self.assertEqual(t.get("font-weight"), "bold")
        self.assertEqual(t.get("fill").lower(), "#ffffff")
        self.assertEqual(t.get("stroke").lower(), "#000000")
        self.assertEqual(float(t.get("stroke-width")), 6)
        self.assertEqual(t.get("paint-order"), "stroke")

    def test_pure(self):
        self.assertEqual(lesson.callout_svg("a"), lesson.callout_svg("a"))


class TableSvgTest(unittest.TestCase):
    def table(self, cols=3, rows=6, header=True):
        t = {"rows": [[f"r{r}c{c}" for c in range(cols)] for r in range(rows)]}
        if header:
            t["header"] = [f"h{c}" for c in range(cols)]
        return t

    def cells(self, table):
        root = ET.fromstring(lesson.table_svg(table))
        return root, {text_of(t): t for t in texts(root)}

    def test_black_1536_by_1080_frame(self):
        root, _ = self.cells(self.table())
        self.assertEqual(float(root.get("width")), 1536)
        self.assertEqual(float(root.get("height")), 1080)
        self.assertTrue(any(float(r.get("width")) >= 1536 and float(r.get("height")) >= 1080
                            and r.get("fill").lower() in ("#000000", "#000", "black")
                            for r in root.iter(SVG + "rect")))

    def test_row_baselines_follow_the_pitch(self):
        _, cells = self.cells(self.table())
        for r in range(6):
            with self.subTest(row=r):
                self.assertEqual(baseline(cells[f"r{r}c0"]), 260 + 80 * r)
        self.assertEqual(baseline(cells["r5c0"]), 660)

    def test_three_column_positions_colours_and_weights(self):
        _, cells = self.cells(self.table())
        for r in range(6):
            first, middle, last = (cells[f"r{r}c{c}"] for c in range(3))
            with self.subTest(row=r):
                self.assertEqual((float(first.get("x")), first.get("text-anchor", "start")),
                                 (96, "start"))
                self.assertEqual(first.get("fill").lower(), "#ffffff")
                self.assertEqual((float(middle.get("x")), middle.get("text-anchor", "start")),
                                 (760, "start"))
                self.assertEqual(middle.get("fill").lower(), "#b0b8c0")
                self.assertEqual((float(last.get("x")), last.get("text-anchor")), (1440, "end"))
                self.assertEqual(last.get("fill").lower(), GREEN)
                self.assertEqual(last.get("font-weight"), "bold")
                self.assertNotEqual(first.get("font-weight"), "bold")
                for t in (first, middle, last):
                    self.assertEqual(float(t.get("font-size")), 38)

    def test_two_columns_first_left_last_right(self):
        _, cells = self.cells(self.table(cols=2, rows=2))
        self.assertEqual(float(cells["r0c0"].get("x")), 96)
        self.assertEqual((float(cells["r0c1"].get("x")), cells["r0c1"].get("text-anchor")),
                         (1440, "end"))

    def test_header_takes_its_columns_position_at_26_px(self):
        _, cells = self.cells(self.table())
        for c, (x, anchor) in enumerate(((96, "start"), (760, "start"), (1440, "end"))):
            h = cells[f"h{c}"]
            with self.subTest(column=c):
                self.assertEqual(baseline(h), 190)
                self.assertEqual(float(h.get("font-size")), 26)
                self.assertEqual(h.get("fill").lower(), "#808890")
                self.assertEqual((float(h.get("x")), h.get("text-anchor", "start")), (x, anchor))

    def test_no_header_draws_no_header(self):
        _, cells = self.cells(self.table(header=False))
        self.assertFalse(any(baseline(t) == 190 for t in cells.values()))

    def test_a_rule_above_every_row(self):
        root, _ = self.cells(self.table())
        rules = [r for r in root.iter(SVG + "rect") if r.get("fill").lower() == "#303840"]
        tops = sorted(float(r.get("y")) for r in rules)
        self.assertEqual(tops, [260 + 80 * r - 52 for r in range(6)])
        for r in rules:
            self.assertEqual((float(r.get("x")), float(r.get("width")), float(r.get("height"))),
                             (96, 1344, 2))

    def test_pure(self):
        self.assertEqual(lesson.table_svg(self.table()), lesson.table_svg(self.table()))


class SegmentCommandCalloutsTableTest(unittest.TestCase):
    """The ffmpeg argv of _segment_command with a blackout, callouts and a table."""

    def argv(self, segment, marks=(), callouts=(), table=None):
        argv = lesson._segment_command(segment, pathlib.Path("/abs/sections"),
                                       pathlib.Path("/abs/panel.png"), pathlib.Path("/abs/u.png"),
                                       list(marks), None, 0, pathlib.Path("/abs/out.mp4"),
                                       callouts=list(callouts), table=table)
        return [str(a) for a in argv]

    def split(self, **extra):
        return dict({"split": "a.mp4", "in_ms": 200, "out_ms": 5000, "point": 1, "body": "b"},
                    **extra)

    def test_blackout_fades_in_from_to_ms_over_fade_ms(self):
        graph = " ".join(self.argv(self.split(blackout={"to_ms": 3200, "fade_ms": 500})))
        self.assertIn("fade=t=in:st=3.0:d=0.5", graph)

    def test_blackout_with_fade_ms_zero_is_a_one_frame_cut_at_to_ms(self):
        graph = " ".join(self.argv(self.split(blackout={"to_ms": 3200, "fade_ms": 0})))
        self.assertIn("fade=t=in:st=3.0:nb_frames=1", graph)
        self.assertNotIn(":d=0", graph)

    def test_no_blackout_no_fade(self):
        self.assertNotIn("fade=t=in", " ".join(self.argv(self.split())))

    def test_one_callout_overlay_per_callout_after_marks_before_panel(self):
        seg = self.split(
            marks=[{"from_ms": 300, "to_ms": 900, "kind": "fast", "label": "2x"}],
            callouts=[callout(from_ms=300, to_ms=900), callout(from_ms=900, to_ms=1500)])
        graph = " ".join(self.argv(seg, marks=["/abs/m.png"],
                                   callouts=["/abs/c0.png", "/abs/c1.png"]))
        overlays = [m.start() for m in re.finditer(r"overlay=x=0:y=300", graph)]
        self.assertEqual(len(overlays), 2)
        mark = graph.index("overlay=x=1208:y=24")
        panel = graph.index("overlay=x=1536")
        for pos, c in zip(overlays, seg["callouts"]):
            with self.subTest(callout=c):
                self.assertLess(mark, pos)
                self.assertLess(pos, panel)
                start, end = (c["from_ms"] - 200) / 1000, (c["to_ms"] - 200) / 1000
                window = re.match(r"overlay=x=0:y=300[^;\[]*enable='gte\(t,([0-9.]+)\)\*lt"
                                  r"\(t,([0-9.]+)\)'", graph[pos:])
                self.assertIsNotNone(window, graph[pos:pos + 120])
                self.assertAlmostEqual(float(window.group(1)), start)
                self.assertAlmostEqual(float(window.group(2)), end)
        for png in ("/abs/c0.png", "/abs/c1.png"):
            self.assertIn(png, self.argv(seg, marks=["/abs/m.png"],
                                         callouts=["/abs/c0.png", "/abs/c1.png"]))

    def test_no_callouts_no_callout_overlay(self):
        self.assertNotIn("overlay=x=0:y=300", " ".join(self.argv(self.split())))

    def test_table_is_a_looped_image_with_the_panel_and_silence(self):
        argv = self.argv(table_segment(hold_ms=300), table=pathlib.Path("/abs/table_2.png"))
        inputs = [argv[k + 1] for k, a in enumerate(argv) if a == "-i"]
        self.assertIn("/abs/table_2.png", inputs)
        self.assertIn("/abs/panel.png", inputs)
        self.assertTrue(any(i.startswith("anullsrc") for i in inputs), inputs)
        self.assertEqual(len(inputs), 3, inputs)
        k = argv.index("/abs/table_2.png")
        self.assertIn("-loop", argv[max(0, k - 5):k])
        self.assertFalse(any(i.endswith(".mp4") for i in inputs), inputs)
        self.assertAlmostEqual(float(argv[argv.index("-t", argv.index("-filter_complex")) + 1]), 1.3)


class SegmentKindsTableTest(unittest.TestCase):
    def test_a_table_uses_no_capture_and_plays_its_duration(self):
        seg = table_segment(duration_ms=1700, hold_ms=300)
        self.assertEqual(list(lesson._segment_uses(seg)), [])
        self.assertEqual(lesson._played_ms(seg), 1700)


class SpokenTextsTableAndDefaultTest(LoadLessonCase):
    def test_a_lesson_without_narration_reads_title_segments_and_summary(self):
        data = valid_lesson()
        del data["narration"]
        spoken = lesson.spoken_texts(self.load(data))
        self.assertEqual([k for k, _ in spoken], ["title", "segment_1", "summary"])
        self.assertTrue(all(text for _, text in spoken), spoken)

    def test_narration_false_reads_nothing(self):
        data = valid_lesson()
        data["segments"].append(table_segment())
        self.assertEqual(lesson.spoken_texts(self.load(data)), [])

    def test_a_table_body_is_read_and_its_say_overrides(self):
        data = narrated_lesson()
        data["points"].append("numbers")
        data["segments"].append(table_segment(point=2, body="the score adds up"))
        texts = dict(lesson.spoken_texts(self.load(data)))
        self.assertEqual(texts["segment_2"], lesson.sentence("the score adds up"))
        data["segments"][1]["say"] = "three kills"
        texts = dict(lesson.spoken_texts(self.load(data)))
        self.assertEqual(texts["segment_2"], "three kills")

    def test_say_on_a_table_needs_narration(self):
        data = valid_lesson()
        data["segments"].append(table_segment(say="x"))
        self.assertEqual(self.error(data), "lesson: say needs narration")


class MainTableTest(MainCase):
    @unittest.skipUnless(HAS_FFMPEG, "needs ffmpeg and ffprobe")
    def test_dry_run_lists_a_table_segment_of_duration_plus_hold(self):
        data = valid_lesson()
        data["segments"][0].update(
            callouts=[callout(from_ms=100, to_ms=400), callout(from_ms=400, to_ms=700)],
            blackout={"to_ms": 300, "fade_ms": 200})
        data["segments"].append(table_segment(duration_ms=1200, hold_ms=400))
        self.write_lesson(data)
        make_capture(self.sections / "hover.mp4")
        code, out = self.run_main(self.argv("--dry-run"))
        self.assertEqual(code, 0, out)
        clips = json.loads(out[out.index("{"):])["clips"]
        table = [c for c in clips if str(c.get("file", "")).endswith("segment_2.mp4")]
        self.assertEqual([c["out_ms"] - c.get("in_ms", 0) for c in table], [1600])
        self.assertEqual(list(self.work.iterdir()), [])


if __name__ == "__main__":
    unittest.main()


def card(text="a few moments later...", duration_ms=1500, **extra):
    return dict({"card": text, "duration_ms": duration_ms}, **extra)


class HeldOverlayWindowTest(unittest.TestCase):
    """_segment_command: a spotlight, box or callout whose to_ms is the split's out_ms stays on
    through the hold; one ending earlier, and every mark, keeps its bounded window."""

    IN, OUT = 200, 1800

    def enables(self, segment, marks=(), callouts=()):
        argv = lesson._segment_command(segment, pathlib.Path("/abs/sections"),
                                       pathlib.Path("/abs/panel.png"), pathlib.Path("/abs/u.png"),
                                       list(marks), None, 0, pathlib.Path("/abs/out.mp4"),
                                       callouts=list(callouts))
        return re.findall(r"enable='([^']*)'", " ".join(str(a) for a in argv))

    def split(self, **extra):
        return dict({"split": "a.mp4", "in_ms": self.IN, "out_ms": self.OUT, "point": 1,
                     "body": "b", "hold_ms": 500}, **extra)

    def cases(self, to_ms):
        item = {"from_ms": 300, "to_ms": to_ms}
        return {"spotlight": (self.split(spotlights=[spotlight(**item)]), ()),
                "box": (self.split(boxes=[box(**item)]), ()),
                "callout": (self.split(callouts=[callout(**item)]), ["/abs/c0.png"])}

    def unbounded(self, enables):
        return [e for e in enables if re.fullmatch(r"gte\(t,[0-9.]+\)", e)]

    def bounded_ends(self, enables):
        return [float(m.group(1)) for e in enables
                for m in [re.fullmatch(r"gte\(t,[0-9.]+\)\*lt\(t,([0-9.]+)\)", e)] if m]

    def test_to_ms_at_out_ms_is_unbounded(self):
        for kind, (segment, callouts) in self.cases(self.OUT).items():
            with self.subTest(kind=kind):
                enables = self.enables(segment, callouts=callouts)
                self.assertEqual(len(self.unbounded(enables)), 1, enables)
                start = float(self.unbounded(enables)[0][len("gte(t,"):-1])
                self.assertAlmostEqual(start, (300 - self.IN) / 1000)

    def test_to_ms_just_before_out_ms_is_bounded(self):
        for kind, (segment, callouts) in self.cases(self.OUT - 10).items():
            with self.subTest(kind=kind):
                enables = self.enables(segment, callouts=callouts)
                self.assertEqual(self.unbounded(enables), [], enables)
                ends = self.bounded_ends(enables)
                self.assertTrue(any(abs(e - (self.OUT - 10 - self.IN) / 1000) < 1e-9
                                    for e in ends), enables)

    def test_a_mark_at_out_ms_stays_bounded(self):
        segment = self.split(marks=[{"from_ms": 300, "to_ms": self.OUT, "kind": "fast",
                                     "label": "2x"}])
        enables = self.enables(segment, marks=["/abs/m.png"])
        self.assertEqual(self.unbounded(enables), [], enables)
        self.assertTrue(any(abs(e - (self.OUT - self.IN) / 1000) < 1e-9
                            for e in self.bounded_ends(enables)), enables)


class LoadLessonCardTest(LoadLessonCase):
    def with_card(self, segment):
        data = valid_lesson()
        data["segments"].append(segment)
        return data

    def test_valid_card_loads(self):
        loaded = self.load(self.with_card(card(hold_ms=200)))
        self.assertEqual(loaded["segments"][1]["card"], "a few moments later...")

    def test_text_outside_the_alphabet_is_refused(self):
        self.assertError(self.with_card(card("a few moments lAter")), "segments[1].card")

    def test_text_wider_than_1600_px_is_refused(self):
        n = 1
        while True:
            try:
                self.load(self.with_card(card("w" * n)))
            except lesson.LessonError as e:
                self.assertIn("1600", str(e))
                break
            n += 1
            self.assertLess(n, 500, "no width limit reached")
        self.assertGreater(n, 1)

    def test_each_forbidden_key_is_refused(self):
        extras = {"point": 1, "body": "b", "say": "hi", "callouts": [callout()]}
        for key, value in extras.items():
            with self.subTest(key=key):
                self.error(self.with_card(card(**{key: value})))

    def test_missing_duration_is_refused(self):
        segment = card()
        del segment["duration_ms"]
        self.error(self.with_card(segment))

    def test_zero_duration_is_refused(self):
        self.assertIn("duration_ms", self.error(self.with_card(card(duration_ms=0))))


class CardRunsTest(EditCase):
    """Card segments start a run and the segment after one starts a run too."""

    def check(self, data, runs):
        ms = [m + s.get("hold_ms", 0) for m, s in zip(segment_ms(data), data["segments"])]
        n = len(data["segments"])
        self.assertEqual(lesson.expected_length_ms(TIMING, data, ms),
                         self.formula(TIMING, data, runs))
        result = lesson.build_edit(TIMING, data, ms, with_assets(n))
        self.assertEqual(self.edit_length(result), lesson.expected_length_ms(TIMING, data, ms))
        starts = [lesson._starts_run(data["segments"], k) for k in range(n)]
        self.assertEqual(sum(starts), runs)
        for clip, start in zip(self.segment_clips(result, n), starts):
            if start:
                self.assertEqual((clip["xfade_ms"], clip["transition"]),
                                 (TIMING["fade_ms"], "black"))
            else:
                self.assertEqual(clip.get("xfade_ms", 0), 0)
                self.assertNotIn("transition", clip)
        return starts

    def split(self):
        return dict(valid_lesson()["segments"][0])

    def test_card_first(self):
        data = valid_lesson()
        data["segments"] = [card(), self.split(), self.split()]
        self.assertEqual(self.check(data, 2), [True, True, False])

    def test_card_last(self):
        data = valid_lesson()
        data["segments"] = [self.split(), self.split(), card()]
        self.assertEqual(self.check(data, 2), [True, False, True])

    def test_card_between_splits_of_the_same_point(self):
        data = valid_lesson()
        data["segments"] = [self.split(), card(), self.split()]
        self.assertEqual(self.check(data, 3), [True, True, True])

    def test_two_cards_in_a_row(self):
        data = valid_lesson()
        data["segments"] = [self.split(), card(), card("then"), self.split()]
        self.assertEqual(self.check(data, 4), [True, True, True, True])


class SpokenTextsCardTest(LoadLessonCase):
    def texts(self, segments):
        data = narrated_lesson()
        data["points"] = ["ground effect", "fuel"]
        data["segments"] = segments
        return dict(lesson.spoken_texts(self.load(data)))

    def seg(self, body, point=1):
        return {"split": "a.mp4", "in_ms": 0, "out_ms": 1000, "point": point, "body": body}

    def test_a_card_is_silent(self):
        self.assertEqual(self.texts([self.seg("lift"), card()])["segment_2"], "")

    def test_same_text_body_after_a_card_reads_nothing(self):
        texts = self.texts([self.seg("lift"), card(), self.seg("lift")])
        self.assertEqual(texts["segment_1"], "lift.")
        self.assertEqual(texts["segment_3"], "")

    def test_extending_list_after_a_card_reads_only_the_new_entries(self):
        texts = self.texts([self.seg(["one"]), card(), self.seg(["one", "two"])])
        self.assertEqual(texts["segment_3"], "two.")

    def test_split_after_a_card_after_a_design_reads_its_whole_body(self):
        texts = self.texts([self.seg(["one"]), dict(DESIGN, say=""), card(),
                            self.seg(["one", "two"])])
        self.assertEqual(texts["segment_4"], "one. two.")


class DesignSentencesTest(unittest.TestCase):
    def said(self, lines):
        return lesson._design_sentences({"heading": "Head", "lines": lines})

    def test_level_0_only(self):
        self.assertEqual(self.said([{"text": "a"}, {"text": "b", "accent": "c"}]), "a. b. c.")

    def test_mixed_levels_read_level_0_in_order(self):
        lines = [{"text": "a"}, {"text": "x", "level": 1}, {"text": "b", "level": 0}]
        self.assertEqual(self.said(lines), "a. b.")

    def test_only_level_1_is_silent(self):
        self.assertEqual(self.said([{"text": "x", "level": 1}, {"text": "y", "level": 1}]), "")

    def test_accent_on_level_1_is_not_read(self):
        lines = [{"text": "a"}, {"text": "x", "level": 1, "accent": "hidden"}]
        self.assertEqual(self.said(lines), "a.")

    def test_string_entry_is_level_0(self):
        self.assertEqual(self.said(["a", {"text": "x", "level": 1}]), "a.")


class CardSvgTest(unittest.TestCase):
    def test_full_frame_svg_without_text_elements(self):
        root = ET.fromstring(lesson.card_svg("a few moments later..."))
        self.assertEqual((root.get("width"), root.get("height")), ("1920", "1080"))
        self.assertEqual(texts(root), [])
