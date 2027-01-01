# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""model_viewer_timing.py against its docstrings: the percentile, the request lists of orbit, switch
and change, limits to verdict and exit code, the two parsers, the per-body rows, main's usage
errors and refusals before any build, and how a run ends that fails, is interrupted or has to kill
its viewer. No viewer starts."""
import contextlib
import io
import json
import math
import os
import re
import subprocess
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import model_viewer_timing as timing  # noqa: E402


class PercentileTest(unittest.TestCase):
    def test_nearest_rank(self):
        values = [40, 10, 30, 20]
        self.assertEqual(timing.percentile(values, 25), 10)
        self.assertEqual(timing.percentile(values, 26), 20)
        self.assertEqual(timing.percentile(values, 50), 20)
        self.assertEqual(timing.percentile(values, 95), 40)
        self.assertEqual(timing.percentile(values, 100), 40)

    def test_smallest_value_that_enough_values_do_not_exceed(self):
        values = [7, 3, 3, 9, 1, 12, 5, 5, 8, 2, 6]
        for percent in (1, 10, 50, 90, 95, 99, 100):
            with self.subTest(percent=percent):
                expected = min(v for v in values
                               if sum(w <= v for w in values) * 100 >= percent * len(values))
                self.assertEqual(timing.percentile(values, percent), expected)

    def test_one_value_is_every_percentile(self):
        self.assertEqual(timing.percentile([5.5], 1), 5.5)
        self.assertEqual(timing.percentile([5.5], 95), 5.5)

    def test_the_input_is_unchanged(self):
        values = [3, 1, 2]
        timing.percentile(values, 50)
        self.assertEqual(values, [3, 1, 2])


class RequestTest(unittest.TestCase):
    def test_spec_text_is_a_line_per_key_in_order(self):
        self.assertEqual(timing.spec_text({"suit": "heavy", "flag": "core"}),
                         "suit = heavy\nflag = core\n")
        self.assertEqual(timing.spec_text({}), "")

    def test_bodies_are_the_nine_pairs_teams_outermost(self):
        self.assertEqual(timing.bodies(), [(suit, team) for team in ("merc", "core", "deep")
                                           for suit in ("light", "medium", "heavy")])

    def test_the_orbit_keeps_its_distance_and_height_and_turns_by_the_step(self):
        points = [tuple(float(part) for part in timing.orbit_camera(step).split(","))
                  for step in range(360 // timing.ORBIT_STEP_DEG + 1)]
        self.assertEqual(points[0], points[-1])
        self.assertAlmostEqual(points[0][0], 0.0)
        self.assertGreater(points[0][1], 0.0)
        self.assertEqual(len(set(points[:-1])), len(points) - 1)
        for right, forward, up in points:
            self.assertAlmostEqual((right**2 + forward**2)**0.5, timing.ORBIT_DISTANCE_MM, places=2)
            self.assertEqual(up, timing.CAMERA_HEIGHT_MM)

    def test_orbit_requests_turn_the_camera_round_one_body(self):
        requests = timing.orbit_requests("light", "deep", 5)
        self.assertEqual([r["camera_at"] for r in requests],
                         [timing.orbit_camera(step) for step in range(5)])
        for request in requests:
            self.assertEqual((request["suit"], request["team"]), ("light", "deep"))

    def test_switch_requests_alternate_in_blocks_on_the_medium_merc(self):
        requests = timing.switch_requests()
        self.assertEqual(len(requests), timing.SWITCH_FRAMES)
        for frame, request in enumerate(requests):
            self.assertEqual((request["suit"], request["team"]), ("medium", "merc"))
            block = frame // timing.SWITCH_EVERY_FRAMES
            self.assertEqual(request["in_hand"], "default" if block % 2 else "melee")


class ChangeRequestsTest(unittest.TestCase):
    def setUp(self):
        self.requests = timing.change_requests()

    def test_every_combination_once(self):
        self.assertEqual(len(self.requests), timing.CHANGES)
        self.assertEqual(len(self.requests), 27)
        self.assertEqual(len({timing.spec_text(r) for r in self.requests}), 27)

    def test_variants_outermost_then_teams_then_suits(self):
        for index, request in enumerate(self.requests):
            self.assertEqual(request["suit"], ("light", "medium", "heavy")[index % 3])
            self.assertEqual(request["team"], ("merc", "core", "deep")[index // 3 % 3])
            self.assertEqual((request["gender"], request["flag"]),
                             (("male", "none"), ("female", "none"), ("male", "core"))[index // 9])

    def test_each_changes_the_suit_also_when_repeated(self):
        for before, after in zip(self.requests, self.requests[1:] + self.requests[:1]):
            self.assertNotEqual(before["suit"], after["suit"])


def limits():
    """{measure: its limit}, every measure exactly on its limit."""
    return {name: limit for name, (limit, _) in timing.LIMITS.items()}


class VerdictTest(unittest.TestCase):
    def test_the_measures_are_the_documented_five(self):
        self.assertEqual(set(timing.LIMITS), {"boot", "orbit", "switch", "change", "memory"})

    def test_the_line_has_name_value_unit_limit_and_word(self):
        for name, (limit, unit) in timing.LIMITS.items():
            with self.subTest(name=name):
                line, held = timing.verdict(name, limit / 2)
                self.assertTrue(held)
                self.assertRegex(line, rf"^{name} \S+ {unit} limit \S+ PASS$")
                line, held = timing.verdict(name, limit * 2)
                self.assertFalse(held)
                self.assertRegex(line, rf"^{name} \S+ {unit} limit \S+ FAIL$")

    def test_a_value_on_the_limit_holds_it(self):
        for name, limit in limits().items():
            self.assertTrue(timing.verdict(name, limit)[1], name)

    def test_the_value_is_printed_with_two_decimals(self):
        self.assertEqual(timing.verdict("orbit", 12.3456)[0].split()[1], "12.35")
        self.assertEqual(timing.verdict("boot", 7)[0].split()[1], "7.00")

    def test_a_near_miss_is_printed_above_the_limit(self):
        for name, limit in limits().items():
            for value in (limit + 0.04, limit + 0.001, limit + 1e-6,
                          math.nextafter(limit, math.inf)):
                with self.subTest(name=name, value=value):
                    line, held = timing.verdict(name, value)
                    _, printed, _, _, printed_limit, word = line.split()
                    self.assertFalse(held)
                    self.assertEqual(word, "FAIL")
                    self.assertGreater(float(printed), float(printed_limit))
                    self.assertEqual(timing.exit_code({**limits(), name: value}), 1)

    def test_a_miss_has_no_more_decimals_than_it_needs(self):
        limit = limits()["change"]
        self.assertEqual(timing.verdict("change", limit + 0.04)[0].split()[1], f"{limit + 0.04:.2f}")
        self.assertEqual(timing.verdict("change", limit + 0.001)[0].split()[1],
                         f"{limit + 0.001:.3f}")

    def test_a_value_that_holds_keeps_two_decimals(self):
        for name, limit in limits().items():
            for value in (limit, limit - 0.001, limit / 3):
                with self.subTest(name=name, value=value):
                    line, held = timing.verdict(name, value)
                    self.assertTrue(held)
                    self.assertEqual(line.split()[1], f"{value:.2f}")


class ExitCodeTest(unittest.TestCase):
    def test_every_limit_held_is_zero(self):
        self.assertEqual(timing.exit_code(limits()), 0)

    def test_one_missed_limit_is_one(self):
        for name in timing.LIMITS:
            self.assertEqual(timing.exit_code({**limits(), name: limits()[name] * 2}), 1, name)

    def test_a_missing_measure_is_one(self):
        for name in timing.LIMITS:
            values = limits()
            del values[name]
            self.assertEqual(timing.exit_code(values), 1, name)


class ParserTest(unittest.TestCase):
    def test_parse_micros(self):
        self.assertEqual(timing.parse_micros("120,4500"), (120, 4500))
        for text in ("", "12", "1,2,3", "a,b", "1,"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                timing.parse_micros(text)

    def test_rss_mb(self):
        text = "Name:\tmain\nVmHWM:\t  999999 kB\nVmRSS:\t  204800 kB\nThreads:\t3\n"
        self.assertEqual(timing.rss_mb(text), 200.0)
        with self.assertRaises(ValueError):
            timing.rss_mb("Name:\tmain\n")


class RowsTest(unittest.TestCase):
    def test_body_rows_keep_order_and_summarise_each_column(self):
        rows = timing.body_rows({
            ("light", "deep"): [(float(ms), ms * 10, ms * 100) for ms in range(1, 21)],
            ("heavy", "core"): [(5.0, 1, 2)],
        })
        self.assertEqual(list(rows), ["light deep", "heavy core"])
        times = list(range(1, 21))
        self.assertEqual(rows["light deep"]["p50"], timing.percentile(times, 50))
        self.assertEqual(rows["light deep"]["p95"], timing.percentile(times, 95))
        self.assertEqual(rows["light deep"]["update_us"], 105)
        self.assertEqual(rows["light deep"]["draw_us"], 1050)
        self.assertEqual(rows["heavy core"], {"p50": 5.0, "p95": 5.0, "update_us": 1, "draw_us": 2})

    def test_report_prints_the_rows_of_a_measure_before_its_verdict(self):
        row = {"p50": 1.0, "p95": 2.0, "update_us": 3, "draw_us": 4}
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            timing.report({"values": limits(), "orbit": {"light merc": row},
                           "switch": {"medium merc": row}, "change": {"heavy deep": row}})
        lines = out.getvalue().splitlines()
        verdicts = {line.split()[0]: index for index, line in enumerate(lines)
                    if re.search(r"(PASS|FAIL)$", line)}
        self.assertEqual(set(verdicts), set(timing.LIMITS))
        for name, body in (("orbit", "light merc"), ("change", "heavy deep")):
            self.assertIn(f"{name} {body}", lines[verdicts[name] - 1])


class MainTest(unittest.TestCase):
    def run_main(self, arguments):
        """(exit status, stderr) of main(arguments), with every build forbidden."""
        err = io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()), \
                unittest.mock.patch.object(timing.subprocess, "run",
                                           side_effect=AssertionError("a build ran")), \
                unittest.mock.patch.object(timing.subprocess, "Popen",
                                           side_effect=AssertionError("a viewer started")):
            try:
                return timing.main(arguments), err.getvalue()
            except SystemExit as stop:
                return stop.code, err.getvalue()

    def test_usage_errors_exit_two(self):
        for arguments in ([], ["--gpu", "other"], ["--gpu"], ["--gpu", "igpu", "--frames", "3"]):
            with self.subTest(arguments=arguments):
                self.assertEqual(self.run_main(arguments)[0], 2)

    def test_a_busy_machine_is_refused_before_any_build(self):
        with unittest.mock.patch.object(timing, "environment_refusal", return_value="too busy"):
            status, err = self.run_main(["--gpu", "igpu"])
        self.assertEqual(status, 3)
        self.assertIn("too busy", err)

    def test_a_machine_without_dri_is_refused_before_any_build(self):
        with unittest.mock.patch.object(timing, "environment_refusal", return_value=None), \
                unittest.mock.patch.object(timing.os.path, "isdir", return_value=False):
            status, err = self.run_main(["--gpu", "dgpu"])
        self.assertEqual(status, 3)
        self.assertIn("/dev/dri", err)

    def assert_one_line(self, err, text):
        self.assertEqual(len(err.splitlines()), 1, err)
        self.assertIn(text, err)

    def test_an_unexpected_error_is_one_line_and_exit_four(self):
        with unittest.mock.patch.object(timing, "run", side_effect=RuntimeError("odd\nthing")):
            status, err = self.run_main(["--gpu", "igpu"])
        self.assertEqual(status, 4)
        self.assert_one_line(err, "odd")

    def test_ctrl_c_exits_130(self):
        with unittest.mock.patch.object(timing, "run", side_effect=KeyboardInterrupt):
            status, err = self.run_main(["--gpu", "igpu"])
        self.assertEqual(status, 130)
        self.assertNotIn("Traceback", err)

    def run_with_fakes(self, process, frames):
        """(exit status, stderr, the timing.json or None) of a run whose last viewer is `process`
        and whose measure_frames does `frames`, a mock's side_effect."""
        real_isdir = os.path.isdir
        viewer = timing.Viewer("igpu", "unused", "unused.log")
        viewer.process = process
        with tempfile.TemporaryDirectory() as out, \
                unittest.mock.patch.object(timing, "environment_refusal", return_value=None), \
                unittest.mock.patch.object(timing.os.path, "isdir",
                                           side_effect=lambda p: p == "/dev/dri" or real_isdir(p)), \
                unittest.mock.patch.object(timing, "measure_boot",
                                           return_value=(viewer, "a GPU", [1.0, 2.0, 3.0])), \
                unittest.mock.patch.object(timing, "measure_frames", side_effect=frames):
            status, err = self.run_main(["--gpu", "igpu", "--no-build", "--out", out])
            path = os.path.join(out, "timing.json")
            if not os.path.exists(path):
                return status, err, None
            with open(path, encoding="utf-8") as handle:
                return status, err, json.load(handle)

    def good_frames(self, _viewer):
        row = {"p50": 1.0, "p95": 2.0, "update_us": 3, "draw_us": 4}
        return {"values": {name: limit for name, limit in limits().items() if name != "boot"},
                "orbit": {"light merc": row}, "switch": {"medium merc": row},
                "change": {"heavy deep": row}, "memory": {}}

    def test_a_run_whose_viewer_ends_by_itself_exits_zero(self):
        process = unittest.mock.Mock()
        status, err, result = self.run_with_fakes(process, self.good_frames)
        self.assertEqual((status, err), (0, ""))
        self.assertEqual(result["values"]["boot"], 2.0)
        process.terminate.assert_called()
        process.kill.assert_not_called()

    def test_a_last_viewer_that_had_to_be_killed_exits_four(self):
        process = unittest.mock.Mock()
        process.wait.side_effect = [subprocess.TimeoutExpired("viewer", 1), 0]
        status, err, _ = self.run_with_fakes(process, self.good_frames)
        self.assertEqual(status, 4)
        self.assert_one_line(err, "SIGTERM")
        process.kill.assert_called()

    def test_a_failed_or_interrupted_measurement_ends_the_viewer(self):
        for error, code in ((ValueError("odd"), 4), (KeyboardInterrupt(), 130)):
            with self.subTest(code=code):
                process = unittest.mock.Mock()
                status, _, result = self.run_with_fakes(process, error)
                self.assertEqual(status, code)
                self.assertIsNone(result)
                process.terminate.assert_called()


if __name__ == "__main__":
    unittest.main()
