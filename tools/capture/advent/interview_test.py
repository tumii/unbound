# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests interview.py against its docstrings and INTERVIEW.md: load_interview, wav_ms,
answer_layout, point_colour, pop_state, strike_piece, answer_svg, the lengths, build_edit, main."""

import concurrent.futures
import contextlib
import io
import json
import pathlib
import re
import subprocess
import tempfile
import unittest
import unittest.mock
import wave
import xml.etree.ElementTree as ET

import alphabet
import assemble
import edit
import interview
import logo_anim
import make_logo
import make_message
import make_title

SVG = "{http://www.w3.org/2000/svg}"
COMMITTED = ("12", "13", "14")
PALETTE = {"MERC": (200, 40, 10), "CORE": (20, 220, 60), "DEEP": (30, 60, 240)}
TIMING = {"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000, "title_ms": 1500,
          "ad_ms": 4000, "fade_ms": 300}  # fmt: skip
ASSETS = {name: f"/abs/{name}.png" for name in ("logo_from", "logo", "question", "answer", "ad")}
EPS = 1e-6
WIDE = " ".join(["m"] * 16)  # wider than 85 % of 1920 px at both scales, cheap to lay out


def committed(nn):
    return interview.load_interview(interview.INTERVIEW_ROOT / nn / "interview.json")


def valid_interview():
    return {
        "logo_from": "merc.effect",
        "card": ["a question?"],
        "top": ["a question?"],
        "pulse_ms": 500,
        "points": [
            {"text": "one prompt", "at_ms": 100, "until_ms": 2000,
             "strike": {"from": 0, "to": 3, "at_ms": 500},
             "then": {"text": "two", "at_ms": 900}},
            {"text": "end", "at_ms": 2000, "until_ms": 3000},
        ],
    }  # fmt: skip


def pairs(data):
    return [(p["text"], p["then"]["text"] if "then" in p else None) for p in data["points"]]


def write_wav(path, frames, rate):
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(b"\0\0" * frames)


def hexrgb(rgb):
    return "#%02x%02x%02x" % tuple(rgb)


def rgb(hex_colour):
    return tuple(int(hex_colour[k : k + 2], 16) for k in (1, 3, 5))


class LoadInterviewTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def load(self, data):
        path = pathlib.Path(self.dir.name) / "interview.json"
        path.write_text(json.dumps(data))
        return interview.load_interview(path)

    def refused(self, data, message):
        with self.assertRaises(interview.InterviewError) as caught:
            self.load(data)
        self.assertIn(message, str(caught.exception))

    def test_committed_files_load(self):
        for nn in COMMITTED:
            with self.subTest(nn=nn):
                self.assertIsInstance(committed(nn), dict)

    def test_valid_fixture_loads(self):
        self.assertEqual(self.load(valid_interview()), valid_interview())

    def test_unknown_key_at_each_level(self):
        for where, mutate in (
            ("interview", lambda d: d.update(extra=1)),
            ("points[0]", lambda d: d["points"][0].update(extra=1)),
            ("points[0].strike", lambda d: d["points"][0]["strike"].update(extra=1)),
            ("points[0].then", lambda d: d["points"][0]["then"].update(extra=1)),
        ):
            with self.subTest(where=where):
                data = valid_interview()
                mutate(data)
                self.refused(data, f"{where}: unknown key 'extra'")

    def test_missing_key_at_each_level(self):
        for where, block, key in (("interview", lambda d: d, "pulse_ms"),
                                  ("points[1]", lambda d: d["points"][1], "until_ms"),
                                  ("points[0].strike", lambda d: d["points"][0]["strike"], "to"),
                                  ("points[0].then", lambda d: d["points"][0]["then"], "text")):  # fmt: skip
            with self.subTest(where=where):
                data = valid_interview()
                del block(data)[key]
                self.refused(data, f"{where}: {key} is required")

    def test_unknown_key_reported_before_missing_key(self):
        data = valid_interview()
        del data["card"]
        data["zzz"] = 1
        self.refused(data, "unknown key 'zzz'")

    def test_strike_and_then_are_optional(self):
        data = valid_interview()
        del data["points"][0]["strike"], data["points"][0]["then"]
        self.load(data)

    def test_pulse_ms_boundary(self):
        data = valid_interview()
        data["pulse_ms"] = 99
        self.refused(data, "interview: pulse_ms must be")
        data["pulse_ms"] = 100
        self.load(data)

    def test_until_equal_to_at_is_refused(self):
        data = valid_interview()
        data["points"][1]["until_ms"] = data["points"][1]["at_ms"]
        self.refused(data, "points[1]: until_ms must be")

    def test_equal_at_ms_of_consecutive_points_is_refused(self):
        data = valid_interview()
        data["points"][1]["at_ms"] = data["points"][0]["at_ms"]
        self.refused(data, "points[1]: at_ms must be above the previous point's")

    def test_strike_selecting_only_a_space_is_refused(self):
        data = valid_interview()
        data["points"][0]["strike"].update({"from": 3, "to": 4})  # "one prompt"[3] == " "
        self.refused(data, "points[0].strike: from/to must select a non-space char of the text")

    def test_strike_range_bounds(self):
        for lo, hi in ((-1, 2), (2, 2), (3, 11)):
            with self.subTest(lo=lo, hi=hi):
                data = valid_interview()
                data["points"][0]["strike"].update({"from": lo, "to": hi})
                self.refused(data, "points[0].strike: ")

    def test_strike_at_ms_boundaries(self):
        data = valid_interview()
        point = data["points"][0]
        point["strike"]["at_ms"] = point["until_ms"]
        self.refused(data, "points[0].strike: at_ms must be in [at_ms, until_ms)")
        point["strike"]["at_ms"] = point["at_ms"] - 1
        self.refused(data, "points[0].strike: at_ms must be in [at_ms, until_ms)")
        for ok in (point["until_ms"] - 1, point["at_ms"]):
            point["strike"]["at_ms"] = ok
            self.load(data)

    def test_then_at_ms_boundaries(self):
        data = valid_interview()
        point = data["points"][0]
        point["then"]["at_ms"] = point["at_ms"] - 1
        self.refused(data, "points[0].then: at_ms must be in [at_ms, until_ms)")
        point["then"]["at_ms"] = point["until_ms"]
        self.refused(data, "points[0].then: at_ms must be in [at_ms, until_ms)")
        point["then"]["at_ms"] = point["at_ms"]
        self.load(data)

    def test_bad_char_in_each_text_names_its_place(self):
        for where, mutate in (
            ("card[0]", lambda d: d["card"].__setitem__(0, "Q~")),
            ("top[0]", lambda d: d["top"].__setitem__(0, "Q~")),
            ("points[1]", lambda d: d["points"][1].__setitem__("text", "Q~")),
            ("points[0].then", lambda d: d["points"][0]["then"].__setitem__("text", "Q~")),
        ):
            with self.subTest(where=where):
                data = valid_interview()
                mutate(data)
                self.assertIsNotNone(alphabet.check_text("Q~"))
                self.refused(data, f"{where}: {alphabet.check_text('Q~')}")

    def test_bool_for_an_int_is_refused(self):
        data = valid_interview()
        data["points"][1]["at_ms"] = True
        self.refused(data, "points[1]: at_ms must be")
        data = valid_interview()
        data["pulse_ms"] = True
        self.refused(data, "interview: pulse_ms must be")

    def test_point_count_bounds(self):
        data = valid_interview()
        data["points"] = []
        self.refused(data, "interview: points must be 1 to 6 objects")
        data["points"] = [{"text": "a", "at_ms": k * 10, "until_ms": k * 10 + 5}
                          for k in range(interview.MAX_POINTS + 1)]  # fmt: skip
        self.refused(data, "interview: points must be 1 to 6 objects")
        data["points"] = data["points"][: interview.MAX_POINTS]
        self.load(data)

    def test_top_line_count_bounds(self):
        data = valid_interview()
        data["top"] = ["a"] * (interview.MAX_TOP + 1)
        self.refused(data, "interview: top must be")
        data["top"] = ["a"] * interview.MAX_TOP
        self.load(data)

    def test_card_line_count_bounds(self):
        data = valid_interview()
        data["card"] = ["a"] * 5
        self.refused(data, "interview: card must be 1 to 4 strings")
        data["card"] = ["a"] * 4
        self.load(data)

    def test_point_that_is_not_an_object(self):
        data = valid_interview()
        data["points"][1] = "end"
        self.refused(data, "points[1] must be an object")

    def test_root_not_an_object(self):
        self.refused([], "interview: must be an object")

    def test_unreadable_and_invalid_json(self):
        path = pathlib.Path(self.dir.name) / "missing.json"
        with self.assertRaisesRegex(interview.InterviewError, "cannot read"):
            interview.load_interview(path)
        path.write_text("{")
        with self.assertRaisesRegex(interview.InterviewError, "invalid JSON"):
            interview.load_interview(path)

    def test_errors_in_document_order(self):
        data = valid_interview()
        data["logo_from"] = "nobody"
        data["pulse_ms"] = 1
        self.refused(data, "interview: logo_from must be")
        data = valid_interview()
        data["card"] = []
        data["points"] = []
        self.refused(data, "interview: card must be")
        data = valid_interview()
        data["points"][0]["then"]["at_ms"] = 0
        data["points"][1]["at_ms"] = True
        self.refused(data, "points[0].then:")
        data = valid_interview()
        data["points"][0]["strike"]["at_ms"] = 0
        data["points"][0]["then"]["at_ms"] = 0
        self.refused(data, "points[0].strike:")
        data = valid_interview()
        data["points"][0]["until_ms"] = 0
        data["points"][0]["strike"]["at_ms"] = 10**9
        self.refused(data, "points[0]: until_ms must be")


class WavMsTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.root = pathlib.Path(self.dir.name)

    def test_exact_length(self):
        write_wav(self.root / "a.wav", 1000, 48000)
        self.assertEqual(interview.wav_ms(self.root / "a.wav"), 20)

    def test_length_is_floored(self):
        write_wav(self.root / "a.wav", 1001, 24000)
        self.assertEqual(interview.wav_ms(self.root / "a.wav"), 41)

    def test_non_wav_is_an_error(self):
        path = self.root / "a.wav"
        path.write_text("not a wav")
        with self.assertRaises(interview.InterviewError) as caught:
            interview.wav_ms(path)
        self.assertEqual(str(caught.exception), f"cannot read {path} as a WAV")


class AnswerLayoutTest(unittest.TestCase):
    SIZES = ((1920, 1080), (1280, 720))

    def check_relations(self, top, points, width, height):
        layout = interview.answer_layout(top, points, width, height)
        u = height / 1080
        st, sp, m = layout["top_scale"], layout["point_scale"], interview.MARGIN * u
        self.assertAlmostEqual(st, make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE * u,
                               delta=EPS)  # fmt: skip
        self.assertAlmostEqual(sp, interview.POINT_SCALE * u, delta=EPS)
        tops = layout["top"]
        self.assertEqual(len(tops), len(top))
        self.assertAlmostEqual(tops[0]["top"], m, delta=EPS)
        for a, b in zip(tops, tops[1:]):
            self.assertAlmostEqual(b["top"] - a["bottom"], make_title.LINE_GAP * st, delta=EPS)
        for box in tops:
            self.assertAlmostEqual(box["left"] + box["right"], width, delta=EPS)
        self.assertEqual(len(layout["points"]), len(points))
        boxes = []
        lefts = []
        for (text, then), entry in zip(points, layout["points"]):
            line, then_box = entry["line"], entry["then"]
            if boxes:
                self.assertAlmostEqual(line["top"] - boxes[-1]["bottom"],
                                       interview.POINT_GAP * sp, delta=EPS)  # fmt: skip
            boxes.append(line)
            lefts.append(line["left"])
            self.assertEqual(then_box is None, then is None)
            if then_box is not None:
                self.assertAlmostEqual(then_box["top"] - line["bottom"],
                                       make_title.LINE_GAP * sp, delta=EPS)  # fmt: skip
                self.assertAlmostEqual(then_box["left"], line["left"] + interview.INDENT * sp,
                                       delta=EPS)  # fmt: skip
                boxes.append(then_box)
        for left in lefts:
            self.assertAlmostEqual(left, lefts[0], delta=EPS)
        self.assertAlmostEqual(lefts[0] + max(b["right"] for b in boxes), width, delta=EPS)
        above = boxes[0]["top"] - (tops[-1]["bottom"] + m)
        below = (height - m) - boxes[-1]["bottom"]
        self.assertAlmostEqual(above, below, delta=EPS)

    def test_committed_files_satisfy_every_relation(self):
        for nn in COMMITTED:
            data = committed(nn)
            for width, height in self.SIZES:
                with self.subTest(nn=nn, size=(width, height)):
                    self.check_relations(data["top"], pairs(data), width, height)

    def test_scales_are_proportional_to_height(self):
        data = committed("13")
        a = interview.answer_layout(data["top"], pairs(data), 1920, 1080)
        b = interview.answer_layout(data["top"], pairs(data), 1280, 720)
        self.assertAlmostEqual(a["top_scale"] / a["point_scale"],
                               b["top_scale"] / b["point_scale"], delta=EPS)  # fmt: skip
        self.assertAlmostEqual(b["point_scale"], a["point_scale"] * 720 / 1080, delta=EPS)

    def test_size_below_minimum(self):
        with self.assertRaisesRegex(ValueError, "size must be at least 64x64"):
            interview.answer_layout(["a"], [("b", None)], 63, 1080)

    def test_bad_text_names_its_place_tops_first(self):
        bad = "Q~"
        with self.assertRaisesRegex(ValueError, r"^top\[1\]: "):
            interview.answer_layout(["a", bad], [(bad, None)], 1920, 1080)
        with self.assertRaisesRegex(ValueError, r"^points\[0\]\.then: "):
            interview.answer_layout(["a"], [("b", bad), (bad, None)], 1920, 1080)
        with self.assertRaisesRegex(ValueError, r"^points\[1\]: "):
            interview.answer_layout(["a"], [("b", None), (bad, None)], 1920, 1080)

    def test_top_line_too_wide(self):
        with self.assertRaisesRegex(ValueError, r"^top\[0\] is \d+ px wide, more than 85 % of "
                                                r"the frame's 1920 px$"):  # fmt: skip
            interview.answer_layout([WIDE], [("b", None)], 1920, 1080)

    def test_column_too_wide(self):
        with self.assertRaisesRegex(ValueError, r"^points are \d+ px wide, more than 85 % of the "
                                                r"frame's 1920 px$"):  # fmt: skip
            interview.answer_layout(["a"], [(WIDE, None)], 1920, 1080)

    def test_column_too_tall(self):
        with self.assertRaisesRegex(ValueError, r"^points need \d+ px, -?\d+ px are free below "
                                                r"the question$"):  # fmt: skip
            interview.answer_layout(["a", "b", "c"], [("x", "y")] * 6, 1920, 1080)

    def test_width_checked_before_height(self):
        with self.assertRaisesRegex(ValueError, r"^top\[0\] is"):
            interview.answer_layout([WIDE, "b", "c"], [(WIDE, "y")] * 6, 1920, 1080)
        with self.assertRaisesRegex(ValueError, r"^points are"):
            interview.answer_layout(["a", "b", "c"], [(WIDE, "y")] * 6, 1920, 1080)


class PointColourTest(unittest.TestCase):
    def point(self, at, until):
        return {"text": "a", "at_ms": at, "until_ms": until}

    def test_none_before_at(self):
        self.assertIsNone(interview.point_colour(self.point(1000, 4000), 999, 3000, PALETTE))

    def test_glow_at_start_at_end_and_after(self):
        point = self.point(1000, 4000)
        for tau in (1000, 4000, 4001, 10**6):
            with self.subTest(tau=tau):
                self.assertEqual(interview.point_colour(point, tau, 3000, PALETTE),
                                 make_logo.GLOW)  # fmt: skip

    def test_span_of_one_pulse_runs_the_colours_once(self):
        point = self.point(1000, 5000)
        colour = interview.point_colour(point, 1000 + 1000, 4000, PALETTE)
        self.assertEqual(colour, hexrgb(make_message.cycle_rgb(0.25, PALETTE)))
        self.assertEqual(colour, hexrgb(PALETTE["MERC"]))

    def test_span_of_2_6_pulses_runs_three_times(self):
        point = self.point(0, 2600 * 3)  # pulse 3000, span 7800 = 2.6 pulses -> n = 3
        colour = interview.point_colour(point, 7800 // 12, 3000, PALETTE)
        self.assertEqual(colour, hexrgb(PALETTE["MERC"]))

    def test_continuous_at_until(self):
        keys = [rgb(make_logo.GLOW)] + [PALETTE[f] for f in logo_anim.FACTION_ORDER]
        keys.append(rgb(make_logo.GLOW))
        largest = max(abs(a[c] - b[c]) for a, b in zip(keys, keys[1:]) for c in range(3))
        colour = rgb(interview.point_colour(self.point(0, 3000), 2999, 3000, PALETTE))
        for c in range(3):
            self.assertLessEqual(abs(colour[c] - rgb(make_logo.GLOW)[c]), 1 + largest / 750)


class PopStateTest(unittest.TestCase):
    def test_none_before(self):
        self.assertIsNone(interview.pop_state(100, 99))

    def test_starts_at_pop_from_transparent(self):
        scale, opacity = interview.pop_state(100, 100)
        self.assertAlmostEqual(scale, interview.POP_FROM)
        self.assertEqual(opacity, 0)

    def test_settled_at_and_after_pop_ms(self):
        for tau in (100 + interview.POP_MS, 100 + interview.POP_MS + 1, 10**6):
            self.assertEqual(interview.pop_state(100, tau), (1.0, 1.0))

    def test_scale_and_opacity_increase_in_between(self):
        states = [interview.pop_state(0, t) for t in range(0, interview.POP_MS + 1)]
        for a, b in zip(states, states[1:]):
            self.assertLess(a[0], b[0])
            self.assertLess(a[1], b[1])


def glyph_xs(text):
    items, _ = alphabet.layout(text, 0, 0)
    return [(ch, float(re.search(r"translate\(\s*(-?[0-9.]+)", tf).group(1))) for ch, tf in items]


class StrikePieceTest(unittest.TestCase):
    def test_none_at_strike_start_and_before(self):
        strike = {"from": 0, "to": 3, "at_ms": 500}
        self.assertIsNone(interview.strike_piece("one", strike, 500))
        self.assertIsNone(interview.strike_piece("one", strike, 0))

    def test_full_length_at_and_after_strike_ms(self):
        strike = {"from": 0, "to": 10, "at_ms": 500}
        full = interview.strike_piece("one prompt", strike, 500 + interview.STRIKE_MS)
        self.assertEqual(full, interview.strike_piece("one prompt", strike, 10**6))
        half = interview.strike_piece("one prompt", strike, 500 + interview.STRIKE_MS / 2)
        (x0, y0), (x1, _) = full[1], full[2]
        self.assertEqual(half[0], "line")
        self.assertEqual(half[1], (x0, y0))
        self.assertAlmostEqual(half[2][0], x0 + (x1 - x0) * 0.5, delta=EPS)
        self.assertEqual(half[2][1], y0)

    def test_heart_strike_is_a_rising_diagonal_past_the_heart(self):
        text = "t:a ♥"
        piece = interview.strike_piece(text, {"from": 4, "to": 5, "at_ms": 0}, 10**6)
        heart_x = dict(glyph_xs(text))["♥"]
        o = interview.HEART_STRIKE_OVERHANG
        self.assertEqual(piece[0], "line")
        self.assertAlmostEqual(piece[1][1], interview.HEART_STRIKE_LOW, delta=EPS)
        self.assertAlmostEqual(piece[2][1], interview.HEART_STRIKE_HIGH, delta=EPS)
        self.assertLess(piece[2][1], piece[1][1])
        self.assertAlmostEqual(piece[1][0], heart_x - o, delta=EPS)
        self.assertAlmostEqual(piece[2][0], heart_x + alphabet.glyph_width("♥") + o, delta=EPS)

    def test_heart_strike_grows_along_the_diagonal(self):
        strike = {"from": 4, "to": 5, "at_ms": 0}
        full = interview.strike_piece("t:a ♥", strike, 10**6)
        half = interview.strike_piece("t:a ♥", strike, interview.STRIKE_MS / 2)
        (x0, y0), (x1, y1) = full[1], full[2]
        self.assertEqual(half[1], (x0, y0))
        self.assertAlmostEqual(half[2][0], x0 + (x1 - x0) * 0.5, delta=EPS)
        self.assertAlmostEqual(half[2][1], y0 + (y1 - y0) * 0.5, delta=EPS)

    def test_heart_strike_runs_past_the_heart(self):
        self.assertGreater(interview.HEART_STRIKE_OVERHANG, 0)
        self.assertAlmostEqual(interview.HEART_STRIKE_LOW, -alphabet.W / 2, delta=EPS)
        self.assertAlmostEqual(interview.HEART_STRIKE_HIGH, -alphabet.ASCENDER, delta=EPS)

    def test_mixed_range_with_a_heart_stays_horizontal(self):
        piece = interview.strike_piece("t:a ♥", {"from": 2, "to": 5, "at_ms": 0}, 10**6)
        self.assertAlmostEqual(piece[1][1], -alphabet.W / 2, delta=EPS)
        self.assertAlmostEqual(piece[2][1], -alphabet.W / 2, delta=EPS)

    def test_word_strike_on_letter_middle(self):
        text = "one prompt"
        piece = interview.strike_piece(text, {"from": 0, "to": 10, "at_ms": 0}, 10**6)
        xs = glyph_xs(text)
        o = interview.STRIKE_OVERHANG
        self.assertAlmostEqual(piece[1][1], -alphabet.W / 2, delta=EPS)
        self.assertAlmostEqual(piece[1][0], -o, delta=EPS)
        last_ch, last_x = xs[-1]
        self.assertAlmostEqual(piece[2][0], last_x + alphabet.glyph_width(last_ch) + o, delta=EPS)

    def test_leading_space_starts_at_first_glyph(self):
        text = "one prompt"
        piece = interview.strike_piece(text, {"from": 3, "to": 10, "at_ms": 0}, 10**6)
        p_x = glyph_xs(text)[3][1]  # the "p" of "prompt"
        self.assertAlmostEqual(piece[1][0], p_x - interview.STRIKE_OVERHANG, delta=EPS)


class AnswerSvgTest(unittest.TestCase):
    def setUp(self):
        self.data = valid_interview()

    def svg(self, tau, data=None):
        return interview.answer_svg(data or self.data, tau, 1920, 1080, PALETTE)

    def ids(self, document):
        return [e.get("id") for e in ET.fromstring(document).iter() if e.get("id")]

    def group(self, document, gid):
        root = ET.fromstring(document)
        parents = {child: parent for parent in root.iter() for child in parent}
        for e in root.iter(SVG + "g"):
            if e.get("id") == gid:
                return e, parents[e]
        return None, None

    def test_frame_and_first_element(self):
        root = ET.fromstring(self.svg(1000))
        self.assertEqual(root.get("viewBox"), "0 0 1920 1080")
        self.assertEqual((root.get("width"), root.get("height")), ("1920", "1080"))
        drawn = [e for e in root if e.tag != SVG + "defs"]
        first = drawn[0]
        self.assertEqual(first.tag, SVG + "rect")
        self.assertEqual(first.get("fill"), "#000000")
        self.assertEqual((first.get("width"), first.get("height")), ("1920", "1080"))

    def test_ids_unique_at_every_stage(self):
        data = self.data
        for tau in (0, 600, 900, 2100, 10**6):
            with self.subTest(tau=tau):
                ids = self.ids(self.svg(tau, data))
                self.assertEqual(len(ids), len(set(ids)))
                self.assertIn("top0", ids)

    def test_committed_files_settle_with_unique_ids(self):
        for nn in COMMITTED:
            data = committed(nn)
            last = max(p["until_ms"] for p in data["points"]) + interview.STRIKE_MS
            with self.subTest(nn=nn):
                settled = self.svg(last + 1000, data)
                self.assertEqual(settled, self.svg(last + 5000, data))
                ids = self.ids(settled)
                self.assertEqual(len(ids), len(set(ids)))
                for j in range(len(data["top"])):
                    self.assertIn(f"top{j}", ids)
                for i in range(len(data["points"])):
                    self.assertIn(f"p{i}", ids)

    def test_point_absent_before_its_at_ms(self):
        ids = self.ids(self.svg(1999))
        self.assertIn("p0", ids)
        self.assertNotIn("p1", ids)
        self.assertIn("p1", self.ids(self.svg(2000)))

    def test_then_line_absent_before_its_at_ms(self):
        self.assertNotIn("p0t", self.ids(self.svg(899)))
        self.assertIn("p0t", self.ids(self.svg(900)))

    def wrappers(self, tau, gid):
        """The opacity groups that are direct children of g#gid, or None when gid is absent."""
        root = ET.fromstring(self.svg(tau))
        for g in root.iter(SVG + "g"):
            if g.get("id") == gid:
                return [c for c in g if c.tag == SVG + "g" and c.get("opacity") is not None]
        return None

    def test_popping_line_wrapped_inside_its_id_group_settled_not(self):
        popping = self.wrappers(2000 + interview.POP_MS // 2, "p1")
        self.assertEqual(len(popping), 1)
        self.assertIn("scale(", popping[0].get("transform"))
        self.assertEqual(self.wrappers(2000 + interview.POP_MS, "p1"), [])
        root = ET.fromstring(self.svg(2000 + interview.POP_MS // 2))
        parents = {child: parent for parent in root.iter() for child in parent}
        for g in root.iter(SVG + "g"):
            if g.get("id") == "p1":
                self.assertIsNone(parents[g].get("opacity"))

    def test_popping_then_line_wrapped_inside_its_id_group(self):
        self.assertEqual(len(self.wrappers(900 + interview.POP_MS // 2, "p0t")), 1)
        self.assertEqual(self.wrappers(900 + interview.POP_MS, "p0t"), [])

    def test_top_lines_never_pop(self):
        for tau in (0, 1, interview.POP_MS // 2, 100, 2000):
            with self.subTest(tau=tau):
                root = ET.fromstring(self.svg(tau))
                for g in root.iter(SVG + "g"):
                    if g.get("id") == "top0":
                        self.assertEqual([e for e in g.iter() if e.get("opacity")], [])

    def test_strike_adds_one_white_and_one_black_mask_stroke(self):
        data = valid_interview()
        data["points"][0]["until_ms"] = 600  # settle the colour before the strike is drawn
        data["points"][0]["strike"]["at_ms"] = 500
        del data["points"][0]["then"]
        data["points"][0]["strike"]["at_ms"] = 590
        before = self.svg(590, data)
        after = self.svg(600 + interview.STRIKE_MS, data)

        def strokes(doc, colours):
            return sum(1 for e in ET.fromstring(doc).iter() if e.get("stroke") in colours)

        white, black = ("#fff", "#ffffff"), ("#000", "#000000")
        self.assertEqual(strokes(after, white) - strokes(before, white), 1)
        self.assertEqual(strokes(after, black) - strokes(before, black), 1)


class LengthTest(unittest.TestCase):
    def test_ceil50_boundaries(self):
        for ms, expected in ((0, 0), (1, 50), (50, 50), (51, 100)):
            self.assertEqual(interview.ceil50(ms), expected)

    def test_question_length(self):
        base = interview.LEAD_MS + interview.QUESTION_HOLD_MS
        self.assertEqual(interview.question_length_ms(1000), interview.ceil50(base + 1000))
        self.assertEqual(interview.question_length_ms(1001), interview.ceil50(base + 1001))
        self.assertEqual(interview.question_length_ms(1001) % 50, 0)

    def test_answer_length_takes_the_later_of_recording_and_points(self):
        data = committed("12")
        last = max(p["until_ms"] for p in data["points"])
        base = interview.LEAD_MS + interview.ANSWER_HOLD_MS
        self.assertEqual(interview.answer_length_ms(data["points"], last - 500),
                         interview.ceil50(base + last))  # fmt: skip
        self.assertEqual(interview.answer_length_ms(data["points"], last + 501),
                         interview.ceil50(base + last + 501))  # fmt: skip

    def test_interview_length(self):
        self.assertEqual(interview.interview_length_ms(TIMING, 3000, 9000),
                         2000 + 3000 + 9000 + 4000 - 3 * 300)  # fmt: skip


class BuildEditTest(unittest.TestCase):
    def series(self, timing=TIMING):
        return {"timing": dict(timing), "ad": {"heading": "U", "lines": ["x"], "signature": "s"}}

    def edit_length(self, edit_list):
        with tempfile.TemporaryDirectory() as tmp:
            path = pathlib.Path(tmp) / "edit.json"
            path.write_text(json.dumps(edit_list))
            return edit.total_ms(edit.load_edit(path))

    def test_five_clips_with_documented_keys(self):
        result = interview.build_edit(self.series(), valid_interview(), 3000, 9000, ASSETS)
        self.assertEqual(result["output"], assemble.OUTPUT)
        clips = result["clips"]
        self.assertEqual(clips[0], {"image": ASSETS["logo_from"], "duration_ms": 1300})
        self.assertEqual(clips[1], {"image": ASSETS["logo"], "duration_ms": 1700,
                                    "xfade_ms": 1000, "transition": "fade"})  # fmt: skip
        self.assertEqual(clips[2], {"file": ASSETS["question"], "in_ms": 0, "out_ms": 3000,
                                    "audio": True, "xfade_ms": 300, "transition": "black"})  # fmt: skip
        self.assertEqual(clips[3], {"file": ASSETS["answer"], "in_ms": 0, "out_ms": 9000,
                                    "audio": True, "xfade_ms": 300, "transition": "black"})  # fmt: skip
        self.assertEqual(clips[4], {"image": ASSETS["ad"], "duration_ms": 4000, "xfade_ms": 300,
                                    "transition": "black"})  # fmt: skip
        self.assertEqual(len(clips), 5)

    def test_zero_fade_drops_transition(self):
        timing = dict(TIMING, fade_ms=0)
        clips = interview.build_edit(self.series(timing), None, 3000, 9000, ASSETS)["clips"]
        for clip in clips[2:]:
            self.assertEqual(clip["xfade_ms"], 0)
            self.assertNotIn("transition", clip)

    def test_edit_length_equals_interview_length(self):
        for timing in (TIMING, dict(TIMING, fade_ms=0)):
            with self.subTest(fade=timing["fade_ms"]):
                result = interview.build_edit(self.series(timing), None, 3050, 9100, ASSETS)
                self.assertEqual(self.edit_length(result),
                                 interview.interview_length_ms(timing, 3050, 9100))  # fmt: skip


LOUDNORM_JSON = ('[Parsed_loudnorm_0 @ 0x0]\n{\n "input_i" : "-20.00", "input_tp" : "-3.00",\n'
                 ' "input_lra" : "5.00", "input_thresh" : "-30.00", "target_offset" : "0.10"\n}\n')  # fmt: skip


class MainTest(unittest.TestCase):
    USAGE = "usage: interview.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]"

    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        root = pathlib.Path(self.dir.name)
        self.root = root / "interviews"
        self.sections = root / "sections"
        self.work = root / "work"
        self.out = root / "final" / "out.mp4"
        for d in (self.root / "07", self.sections):
            d.mkdir(parents=True)
        series = root / "series.json"
        series.write_text(json.dumps({
            "timing": TIMING,
            "ad": {"heading": "Unbound", "lines": ["more soon."], "signature": "- tumi"},
            "videos": {"02": {"logo_from": "core.effect", "titles": ["a", "b", "c"]}},
        }))  # fmt: skip
        data = valid_interview()
        data["points"] = [{"text": "a", "at_ms": 0, "until_ms": 100}]
        self.write_interview(data)
        write_wav(self.sections / "question.wav", 4800, 48000)
        write_wav(self.sections / "answer.wav", 4800, 48000)
        for obj, name, value in ((interview, "INTERVIEW_ROOT", self.root),
                                 (assemble, "SERIES_PATH", series),
                                 (concurrent.futures, "ProcessPoolExecutor",
                                  concurrent.futures.ThreadPoolExecutor)):  # fmt: skip
            patcher = unittest.mock.patch.object(obj, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def write_interview(self, data):
        (self.root / "07" / "interview.json").write_text(json.dumps(data))

    def argv(self, *extra):
        return ["07", "--sections", str(self.sections), "--work", str(self.work),
                "--out", str(self.out), *extra]  # fmt: skip

    def recorder(self, fail=None, measure=True):
        """A subprocess.run stand-in recording (name, argv); rsvg-convert writes its -o file, a
        loudnorm measuring ffmpeg prints the JSON on stderr; `fail` names a tool that fails."""
        calls = []

        def fake(command, *args, **kwargs):
            command = [str(part) for part in command]
            tool = len(command) > 1 and "/tools/" in command[1]
            name = pathlib.Path(command[1] if tool else command[0]).name
            measuring = name == "ffmpeg" and "print_format=json" in " ".join(command)
            calls.append(("ffmpeg-measure" if measuring else name, command))
            code = 1 if name == fail else 0
            if name == "rsvg-convert" and code == 0 and "-o" in command:
                pathlib.Path(command[command.index("-o") + 1]).write_bytes(b"png")
            stderr = LOUDNORM_JSON if measuring and measure else ""
            if not kwargs.get("text") and not kwargs.get("universal_newlines"):
                stderr = stderr.encode()
            result = subprocess.CompletedProcess(command, code, stdout=b"" if isinstance(
                stderr, bytes) else "", stderr=stderr)  # fmt: skip
            if kwargs.get("check"):
                result.check_returncode()
            return result

        return fake, calls

    def run_main(self, argv, fake=None):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.ExitStack() as stack:
            stack.enter_context(contextlib.redirect_stdout(out))
            stack.enter_context(contextlib.redirect_stderr(err))
            if fake is not None:
                stack.enter_context(unittest.mock.patch.object(interview.subprocess, "run", fake))
            code = interview.main(argv)
        return code, out.getvalue()

    def test_usage_errors_exit_2(self):
        for argv in ([], ["7"], ["007"], ["ab"], ["07", "08"], ["07", "--bogus"],
                     ["07", "--work"]):
            with self.subTest(argv=argv):
                code, out = self.run_main(argv)
                self.assertEqual(code, 2)
                self.assertIn(self.USAGE, out)

    def test_missing_interview_file_exits_2(self):
        argv = self.argv()
        argv[0] = "08"
        code, out = self.run_main(argv)
        self.assertEqual(code, 2)
        self.assertIn(f"interview: no interview file {self.root / '08' / 'interview.json'}", out)

    def test_bad_interview_exits_2(self):
        data = valid_interview()
        data["pulse_ms"] = 1
        self.write_interview(data)
        code, out = self.run_main(self.argv())
        self.assertEqual(code, 2)
        self.assertIn("interview: interview: pulse_ms must be", out)

    def test_layout_error_exits_2(self):
        data = valid_interview()
        data["top"] = [WIDE]
        self.write_interview(data)
        code, out = self.run_main(self.argv(), self.recorder()[0])
        self.assertEqual(code, 2)
        self.assertIn("interview: top[0] is", out)

    def test_missing_inputs_exit_3_question_first(self):
        (self.sections / "question.wav").unlink()
        (self.sections / "answer.wav").unlink()
        code, out = self.run_main(self.argv())
        self.assertEqual(code, 3)
        self.assertIn(f"interview: missing {self.sections / 'question.wav'}", out)
        self.assertLess(out.index("question.wav"), out.index("answer.wav"))
        write_wav(self.sections / "question.wav", 4800, 48000)
        code, out = self.run_main(self.argv())
        self.assertEqual(code, 3)
        self.assertIn(f"interview: missing {self.sections / 'answer.wav'}", out)

    def test_non_wav_input_exits_3(self):
        for name in ("question.wav", "answer.wav"):
            with self.subTest(name=name):
                write_wav(self.sections / "question.wav", 4800, 48000)
                write_wav(self.sections / "answer.wav", 4800, 48000)
                (self.sections / name).write_text("nope")
                code, out = self.run_main(self.argv())
                self.assertEqual(code, 3)
                self.assertIn(f"interview: cannot read {self.sections / name} as a WAV", out)

    def test_dry_run_prints_the_edit_and_writes_nothing(self):
        fake, calls = self.recorder()
        code, out = self.run_main(self.argv("--dry-run"), fake)
        self.assertEqual(code, 0)
        self.assertEqual(calls, [])
        self.assertFalse(self.work.exists())
        self.assertFalse(self.out.exists())
        printed = json.loads(out)
        self.assertEqual(len(printed["clips"]), 5)
        q = interview.question_length_ms(100)
        a = interview.answer_length_ms([{"until_ms": 100}], 100)
        self.assertEqual(printed["clips"][2]["out_ms"], q)
        self.assertEqual(printed["clips"][3]["out_ms"], a)

    def test_render_order_and_argv(self):
        fake, calls = self.recorder()
        # Two distinct documents (before and after 1 s of answer time) keep the frames cheap.
        docs = ['<svg xmlns="http://www.w3.org/2000/svg"/>', '<svg xmlns="http://www.w3.org/2000/svg" id="b"/>']
        stub = lambda data, tau, w, h, palette: docs[tau >= 1000]  # noqa: E731
        with unittest.mock.patch.object(interview, "answer_svg", stub):
            code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 0, out)
        names = [name for name, _ in calls]
        collapsed = [n for k, n in enumerate(names) if k == 0 or n != names[k - 1]]
        self.assertEqual(collapsed, ["make_logo_anim.py", "rsvg-convert", "ffmpeg-measure",
                                     "ffmpeg", "ffmpeg-measure", "rsvg-convert", "ffmpeg",
                                     "make_ad.py", "edit.py"])  # fmt: skip
        self.assertEqual(names[:2], ["make_logo_anim.py", "make_logo_anim.py"])
        argvs = [c for _, c in calls]
        self.assertIn(str(self.work / "logo_from.png"), argvs[0])
        self.assertIn("merc.effect", argvs[0])
        self.assertIn(str(self.work / "logo.png"), argvs[1])
        for _, command in calls:
            if command[0].endswith("python3") or "/tools/" in (command[1:2] or [""])[0]:
                self.assertEqual(command[0], interview.sys.executable)
        card = calls[2][1]
        self.assertIn(str(self.work / "card.png"), card)
        q_measure, question, a_measure = calls[3][1], calls[4][1], calls[5][1]
        self.assertIn(str(self.sections / "question.wav"), q_measure)
        self.assertIn(str(self.sections / "question.wav"), question)
        self.assertEqual(question[-1], str(self.work / "question.mp4"))
        self.assertIn("I=-16", " ".join(question))
        self.assertIn("TP=-1.5", " ".join(question))
        self.assertIn(str(self.sections / "answer.wav"), a_measure)
        frames = [c for n, c in calls[6:] if n == "rsvg-convert"]
        self.assertEqual(len(frames), 2)  # each distinct document rendered once
        for command in frames:
            self.assertTrue(command[-1].endswith(".svg"))
        answer = [c for n, c in calls if n == "ffmpeg"][-1]
        self.assertIn(str(self.sections / "answer.wav"), answer)
        self.assertEqual(answer[-1], str(self.work / "answer.mp4"))
        ad = calls[-2][1]
        self.assertIn(str(self.work / "ad.png"), ad)
        self.assertIn("Unbound", ad)
        self.assertEqual(calls[-1][1][2:], [str(self.work / "assembly.json"), str(self.out)])
        assembly = json.loads((self.work / "assembly.json").read_text())
        length = interview.interview_length_ms(TIMING, interview.question_length_ms(100),
                                               interview.answer_length_ms([{"until_ms": 100}],
                                                                          100))  # fmt: skip
        self.assertEqual(len(assembly["clips"]), 5)
        self.assertIn(f"interview: wrote {self.out} ({length} ms)", out)

    def test_failing_ffmpeg_exits_1(self):
        fake, calls = self.recorder(fail="ffmpeg")
        code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 1)
        self.assertIn("interview: ffmpeg failed", out)
        self.assertNotIn("edit.py", [n for n, _ in calls])

    def test_loudness_without_json_is_a_failure(self):
        fake, calls = self.recorder(measure=False)
        code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 1)
        self.assertIn("interview: ffmpeg failed", out)

    def test_failing_logo_stops_first(self):
        fake, calls = self.recorder(fail="make_logo_anim.py")
        code, out = self.run_main(self.argv(), fake)
        self.assertEqual(code, 1)
        self.assertIn("interview: make_logo_anim failed", out.replace(".py", ""))
        self.assertEqual(len(calls), 1)


if __name__ == "__main__":
    unittest.main()
