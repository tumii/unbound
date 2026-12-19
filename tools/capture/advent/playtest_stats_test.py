# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for playtest_stats.py against its docstrings: parse_facts, percent, family_label,
stats_rows, check_rows, reveal, brag_share, stats_svg, frame_times and the CLI's exit codes."""

import contextlib
import io
import json
import pathlib
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET
from unittest import mock

import alphabet
import lesson
import make_logo
import make_title
import playtest_stats as ps


def _run_main(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = ps.main(argv)
    return code, out.getvalue(), err.getvalue()


def kill(family, killer="ada", midair=False, flight_mm=0):
    return {"fact": "kill", "time_ms": 0, "killer": killer, "victim": "bo", "family": family,
            "midair": midair, "flight_mm": flight_mm}


def spawn(suit, agent="ada"):
    return {"fact": "spawn", "time_ms": 0, "agent": agent, "suit": suit}


def grab(speed, agent="ada"):
    return {"fact": "grab", "time_ms": 0, "agent": agent, "speed_mm_s": speed}


def pass_(throw_ms, catch_ms, thrower="ada", catcher="bo"):
    return {"fact": "pass", "throw_ms": throw_ms, "catch_ms": catch_ms, "thrower": thrower,
            "catcher": catcher}


def fires(weapon, family, count):
    return {"fact": "fires", "weapon": weapon, "family": family, "count": count}


def body(facts, key):
    rows = ps.stats_rows(facts)
    return next(r["body"] for r in rows if r["key"] == key)


SAMPLE = [kill("x", midair=True, flight_mm=12_300), kill("y"), spawn("light"), spawn("heavy"),
          grab(64_100), pass_(100, 2350), fires("chaingun_m", "chaingun", 1234)]

PALETTE = {"MERC": (255, 0, 0), "CORE": (0, 255, 0), "DEEP": (0, 0, 255)}


class ParseFactsTest(unittest.TestCase):
    def test_lines_in_order_and_blank_lines_skipped(self):
        text = '{"fact":"grab","speed_mm_s":1}\n\n   \n{"fact":"kill"}\n'
        self.assertEqual(ps.parse_facts(text, "f"),
                         [{"fact": "grab", "speed_mm_s": 1}, {"fact": "kill"}])

    def test_bad_lines_raise_with_their_line_number(self):
        for bad in ("not json", "[1, 2]", '{"time_ms": 3}', '{"fact": 7}'):
            with self.subTest(bad=bad):
                text = '{"fact":"grab"}\n\n' + bad + "\n"
                with self.assertRaises(ps.StatsError) as cm:
                    ps.parse_facts(text, "a.facts")
                self.assertEqual(str(cm.exception), "a.facts:3: not a fact line")


class PercentTest(unittest.TestCase):
    def test_exact_half_rounds_up(self):
        self.assertEqual(ps.percent(1, 8), 13)  # 12.5
        self.assertEqual(ps.percent(1, 200), 1)  # 0.5

    def test_bounds(self):
        self.assertEqual(ps.percent(0, 7), 0)
        self.assertEqual(ps.percent(7, 7), 100)

    def test_below_half_rounds_down(self):
        self.assertEqual(ps.percent(1, 3), 33)


class FamilyLabelTest(unittest.TestCase):
    def test_table_entry_and_underscore_fallback(self):
        self.assertEqual(ps.family_label("disc_launcher"), ps.FAMILY_LABELS["disc_launcher"])
        self.assertEqual(ps.family_label("speed_lance"), "speed lance")


class StatsRowsTest(unittest.TestCase):
    def test_six_rows_in_keys_order(self):
        rows = ps.stats_rows(SAMPLE)
        self.assertEqual([r["key"] for r in rows], list(ps.KEYS))

    def test_no_facts(self):
        bodies = {r["key"]: r["body"] for r in ps.stats_rows([])}
        self.assertEqual(bodies["top weapons"], "none")
        self.assertEqual(bodies["top suits"], "none")
        self.assertEqual(bodies["chaingun rounds"], "0 fired")
        self.assertEqual(bodies["longest midair"], "none")
        self.assertEqual(bodies["fastest grab"], "none")
        self.assertEqual(bodies["longest pass"], "none")

    def test_weapons_tie_at_third_lists_every_tied_family(self):
        facts = [kill("x")] * 3 + [kill("y")] * 2 + [kill("z"), kill("w")]
        self.assertEqual(body(facts, "top weapons"), "x/y/w/z (43%/29%/14%/14%)")

    def test_weapons_tie_above_third_orders_by_token(self):
        facts = [kill("b"), kill("b"), kill("a"), kill("a"), kill("c")]
        self.assertEqual(body(facts, "top weapons"), "a/b/c (40%/40%/20%)")

    def test_weapons_below_a_strict_third_left_out(self):
        facts = [kill("a")] * 4 + [kill("b")] * 3 + [kill("c")] * 2 + [kill("d")]
        self.assertEqual(body(facts, "top weapons"), "a/b/c (40%/30%/20%)")

    def test_weapons_ignore_non_weapon_families(self):
        facts = [kill("a")] + [kill(f) for f in ps.NON_WEAPON] * 3
        self.assertEqual(body(facts, "top weapons"), "a (100%)")
        self.assertEqual(body([kill(f) for f in ps.NON_WEAPON], "top weapons"), "none")

    def test_weapons_fewer_than_three_families(self):
        self.assertEqual(body([kill("a"), kill("b")], "top weapons"), "a/b (50%/50%)")

    def test_weapons_use_family_label(self):
        self.assertEqual(body([kill("disc_launcher")], "top weapons"),
                         ps.family_label("disc_launcher") + " (100%)")

    def test_suits_tie_in_suit_order_and_missing_suit_omitted(self):
        facts = [spawn("medium"), spawn("light")]
        self.assertEqual(body(facts, "top suits"), "light/medium (50%/50%)")

    def test_suits_largest_first(self):
        facts = [spawn("light"), spawn("heavy"), spawn("heavy"), spawn("medium")]
        self.assertEqual(body(facts, "top suits"), "heavy/light/medium (50%/25%/25%)")

    def test_chaingun_sums_sizes_with_thousands_separator(self):
        facts = [fires("chaingun_s", "chaingun", 1000), fires("chaingun_l", "chaingun", 18_151),
                 fires("railgun", "railgun", 5)]
        self.assertEqual(body(facts, "chaingun rounds"), "19,151 fired")
        self.assertEqual(body([fires("railgun", "railgun", 5)], "chaingun rounds"), "0 fired")

    def test_midair_ignores_non_midair_and_zero_flight_and_keeps_first_on_ties(self):
        facts = [kill("x", "a", False, 90_000), kill("x", "b", True, 0),
                 kill("x", "c", True, 12_300), kill("x", "d", True, 12_300)]
        self.assertEqual(body(facts, "longest midair"), "12.3 m, c")
        self.assertEqual(body([kill("x", "a", False, 9000), kill("x", "b", True, 0)],
                              "longest midair"), "none")

    def test_grab_body(self):
        self.assertEqual(body([grab(64_100, "ada")], "fastest grab"),
                         "64.1 m/s (231 km/h, 143 mph), ada")

    def test_grab_km_h_on_a_half_rounds_up(self):
        # 1250 mm/s * 3.6 / 1000 = 4.5 km/h.
        self.assertIn("(5 km/h, ", body([grab(1250)], "fastest grab"))

    def test_grab_tie_keeps_first(self):
        b = body([grab(500, "a"), grab(900, "b"), grab(900, "c")], "fastest grab")
        self.assertTrue(b.endswith(", b"), b)

    def test_pass_body_two_decimals_and_tie_keeps_first(self):
        facts = [pass_(0, 1000, "a", "b"), pass_(100, 2350, "c", "d"), pass_(0, 2250, "e", "f")]
        self.assertEqual(body(facts, "longest pass"), "2.25 s, c -> d")

    def test_no_body_carries_brag(self):
        for r in ps.stats_rows(SAMPLE) + ps.stats_rows([]):
            self.assertNotIn(ps.BRAG, r["body"])


class CheckRowsTest(unittest.TestCase):
    def rows(self, key=None, text=None):
        rows = ps.stats_rows(SAMPLE)
        if key is not None:
            rows[2] = {"key": key, "body": rows[2]["body"]}
        if text is not None:
            rows[2] = {"key": rows[2]["key"], "body": text}
        return rows

    def test_fitting_rows_give_none(self):
        self.assertIsNone(ps.check_rows(self.rows()))
        self.assertIsNone(ps.check_rows(self.rows(text="i" * 52)))

    def test_long_body(self):
        self.assertEqual(ps.check_rows(self.rows(text="a" * 53)),
                         f"{ps.KEYS[2]}: body is longer than 52 characters")

    def test_wide_body(self):
        wide = "W" * 52
        self.assertGreater(lesson.text_width(wide, lesson.SUMMARY_BODY["px"], False), 1000)
        self.assertEqual(ps.check_rows(self.rows(text=wide)),
                         f"{ps.KEYS[2]}: body is wider than 1000 px")

    def test_long_key(self):
        key = "k" * 20
        msg = ps.check_rows(self.rows(key=key))
        self.assertIsNotNone(msg)
        self.assertTrue(msg.startswith(f"{key}: key is "), msg)

    def test_non_ascii_body(self):
        self.assertEqual(ps.check_rows(self.rows(text="Jürgen")),
                         f"{ps.KEYS[2]}: body is not printable ASCII")


class RevealTest(unittest.TestCase):
    def test_reveal_ramp(self):
        start = ps.REVEAL_START_MS
        self.assertEqual(ps.reveal(start - 1, 0), 0)
        self.assertEqual(ps.reveal(start, 0), 0)
        self.assertAlmostEqual(ps.reveal(start + ps.REVEAL_FADE_MS / 2, 0), 0.5)
        self.assertEqual(ps.reveal(start + ps.REVEAL_FADE_MS, 0), 1)
        self.assertEqual(ps.reveal(ps.STATS_MS, 0), 1)

    def test_j_shifts_by_the_step(self):
        for j in (1, 2):
            shift = j * ps.REVEAL_STEP_MS
            for t in (0, ps.REVEAL_START_MS + 100, ps.REVEAL_START_MS + 400, 8000):
                self.assertAlmostEqual(ps.reveal(t + shift, j), ps.reveal(t, 0))

    def test_brag_share(self):
        end = ps.REVEAL_START_MS + 2 * ps.REVEAL_STEP_MS + ps.REVEAL_FADE_MS
        self.assertEqual(ps.brag_share(0), 0)
        self.assertEqual(ps.brag_share(ps.REVEAL_START_MS), 0)
        self.assertAlmostEqual(ps.brag_share((ps.REVEAL_START_MS + end) / 2), 0.5)
        self.assertEqual(ps.brag_share(end), 1)
        self.assertEqual(ps.brag_share(ps.STATS_MS), 1)


def _opacity_of_text(doc, text):
    r"""The opacity attributes of the groups around the <text> element(s) whose text is `text`."""
    root = ET.fromstring(doc)
    parent = {c: p for p in root.iter() for c in p}
    found = []
    for el in root.iter():
        if el.tag.endswith("text") and (el.text or "") == text:
            ops = []
            node = el
            while node in parent:
                node = parent[node]
                if "opacity" in node.attrib and node.tag.endswith("g"):
                    ops.append(node.attrib["opacity"])
            found.append(ops)
    return found


def _hex(rgb):
    return "#{:02x}{:02x}{:02x}".format(*rgb)


class StatsSvgTest(unittest.TestCase):
    def setUp(self):
        self.rows = ps.stats_rows(SAMPLE)

    def test_revealed_rows_hidden_at_start_shown_at_end(self):
        for t, want in ((0, "0.000"), (ps.STATS_MS, "1.000")):
            doc = ps.stats_svg(self.rows, t, PALETTE)
            for k, row in enumerate(self.rows):
                with self.subTest(t=t, k=k):
                    found = _opacity_of_text(doc, row["body"])
                    self.assertEqual(len(found), 1)
                    self.assertEqual(found[0], [] if k < 3 else [want])

    def test_brag_colour_run(self):
        merc = _hex(PALETTE["MERC"])
        quarter = ps.REVEAL_START_MS + (2 * ps.REVEAL_STEP_MS + ps.REVEAL_FADE_MS) / 4
        self.assertNotIn(merc, ps.stats_svg(self.rows, 0, PALETTE))
        self.assertNotIn(merc, ps.stats_svg(self.rows, ps.STATS_MS, PALETTE))
        self.assertIn(merc, ps.stats_svg(self.rows, quarter, PALETTE))

    def test_glow_colour_at_both_ends(self):
        for t in (0, ps.STATS_MS):
            doc = ps.stats_svg(self.rows, t, {"MERC": (1, 1, 1), "CORE": (2, 2, 2),
                                              "DEEP": (3, 3, 3)})
            self.assertIn(make_logo.GLOW, doc)
            self.assertNotIn("#010101", doc)

    def test_equal_opacities_and_colour_give_equal_documents(self):
        self.assertEqual(ps.stats_svg(self.rows, 0, PALETTE),
                         ps.stats_svg(self.rows, ps.REVEAL_START_MS, PALETTE))
        end = ps.REVEAL_START_MS + 2 * ps.REVEAL_STEP_MS + ps.REVEAL_FADE_MS
        self.assertEqual(ps.stats_svg(self.rows, end, PALETTE),
                         ps.stats_svg(self.rows, ps.STATS_MS, PALETTE))

    def test_heading_as_summary_svg_draws_it(self):
        heading = f"{ps.TITLE} in Unbound"
        scale = make_title.PX_PER_UNIT_AT_1080 * make_title.TAGLINE_SCALE
        total = alphabet.layout(heading, 0.0, 0.0)[1]
        x = lesson.SUMMARY_HEADING["x"] - total * scale / 2
        box = make_title.line_box(x, lesson.SUMMARY_HEADING["baseline"], scale, total)
        _, line = make_title.line_svg(heading, "heading", box, scale, make_logo.SMALL_OUTLINE,
                                      "#ffffff")
        self.assertIn(line, lesson.summary_svg(ps.TITLE, self.rows))
        self.assertIn(line, ps.stats_svg(self.rows, 0, PALETTE))

    def test_is_a_1920x1080_svg_document(self):
        root = ET.fromstring(ps.stats_svg(self.rows, 4000, PALETTE))
        self.assertTrue(root.tag.endswith("svg"))
        self.assertEqual(root.attrib.get("width"), "1920")
        self.assertEqual(root.attrib.get("height"), "1080")


class FrameTimesTest(unittest.TestCase):
    def test_defaults(self):
        times = ps.frame_times()
        self.assertEqual(len(times), 540)
        self.assertEqual(times[0], 0)
        for a, b in zip(times, times[1:]):
            self.assertAlmostEqual(b - a, 1000 / 60)

    def test_other_rate(self):
        self.assertEqual(ps.frame_times(1000, 10), [k * 100 for k in range(10)])


class MainTest(unittest.TestCase):
    # main renders stats_svg for every frame_times entry (its docstring); two frames keep the
    # stubbed runs fast.
    def setUp(self):
        patcher = mock.patch.object(ps, "frame_times", lambda *a, **kw: [0.0, 5000.0])
        patcher.start()
        self.addCleanup(patcher.stop)

    def facts_file(self, tmp, lines):
        p = pathlib.Path(tmp) / "a.facts"
        p.write_text("\n".join(json.dumps(x) for x in lines) + "\n", encoding="utf-8")
        return str(p)

    def test_usage(self):
        boom = mock.Mock(side_effect=AssertionError("subprocess called"))
        with tempfile.TemporaryDirectory() as tmp:
            facts = self.facts_file(tmp, SAMPLE)
            for argv in ([], ["out.mp4"], [str(pathlib.Path(tmp) / "out.mov"), facts]):
                with self.subTest(argv=argv), mock.patch.object(subprocess, "run", boom):
                    code, _, err = _run_main(argv)
                    self.assertEqual(code, 2)
                    self.assertIn(ps.USAGE, err)

    def test_bad_facts_file_exits_2_before_rendering(self):
        boom = mock.Mock(side_effect=AssertionError("subprocess called"))
        with tempfile.TemporaryDirectory() as tmp:
            bad = pathlib.Path(tmp) / "bad.facts"
            bad.write_text('{"fact":"grab","speed_mm_s":1}\nnope\n', encoding="utf-8")
            out = str(pathlib.Path(tmp) / "o.mp4")
            with mock.patch.object(subprocess, "run", boom):
                code, _, err = _run_main([out, str(bad)])
                self.assertEqual(code, 2)
                self.assertIn(f"playtest_stats: {bad}:2: not a fact line", err)
                code, _, err = _run_main([out, str(pathlib.Path(tmp) / "missing.facts")])
                self.assertEqual(code, 2)
                self.assertIn("cannot read", err)
            self.assertFalse(pathlib.Path(out).exists())

    def test_missing_tool_exits_1(self):
        with tempfile.TemporaryDirectory() as tmp:
            facts = self.facts_file(tmp, SAMPLE)
            with mock.patch.object(subprocess, "run",
                                   mock.Mock(side_effect=FileNotFoundError("rsvg-convert"))):
                code, _, err = _run_main([str(pathlib.Path(tmp) / "o.mp4"), facts])
        self.assertEqual(code, 1)
        self.assertIn("playtest_stats: rsvg-convert not found", err)

    def test_failing_tool_exits_1(self):
        def run(argv, *a, **kw):
            return subprocess.CompletedProcess(argv, 3, b"", b"")

        with tempfile.TemporaryDirectory() as tmp:
            facts = self.facts_file(tmp, SAMPLE)
            with mock.patch.object(subprocess, "run", run):
                code, _, err = _run_main([str(pathlib.Path(tmp) / "o.mp4"), facts])
        self.assertEqual(code, 1)
        self.assertIn("playtest_stats: rsvg-convert failed (3)", err)


if __name__ == "__main__":
    unittest.main()
