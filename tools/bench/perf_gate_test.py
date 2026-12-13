# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""perf_gate.py against its docstrings: median_summary's per-field median in the first summary's
shape, machine_identity's cpuinfo parsing, the busy rule, and main's refusals before any build
(bad machine name, missing or invalid baseline, other CPU, existing --keep, unknown subcommand),
with --keep not created by a refused check."""
import contextlib
import copy
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import perf_gate  # noqa: E402

KEYS = ("mean", "p50", "p95", "p99", "max")


def stats(base):
    """Five distinct statistics derived from `base`."""
    return {key: base + offset for offset, key in enumerate(KEYS)}


def summary(frame, scopes, thread="main", extra=None):
    """A one-thread summary; `scopes` is a list of (name, base) pairs."""
    data = {"threads": [{
        "name": thread,
        "frame_us": stats(frame),
        "scopes": [{"name": name, "per_frame_us": stats(base)} for name, base in scopes],
    }]}
    if extra:
        data.update(extra)
    return data


class MedianSummaryTest(unittest.TestCase):
    def test_one_summary_returns_an_equal_copy(self):
        data = summary(100.0, [("step", 10.0)], extra={"label": "x"})
        result = perf_gate.median_summary([data])
        self.assertEqual(result, data)
        self.assertIsNot(result, data)

    def test_three_summaries_give_per_field_median_of_frame_and_scope(self):
        inputs = [summary(300.0, [("step", 30.0)]), summary(100.0, [("step", 50.0)]),
                  summary(200.0, [("step", 10.0)])]
        result = perf_gate.median_summary(inputs)
        thread = result["threads"][0]
        self.assertEqual(thread["frame_us"], stats(200.0))
        self.assertEqual(thread["scopes"][0]["per_frame_us"], stats(30.0))

    def test_scope_missing_from_one_summary_takes_median_of_the_others(self):
        inputs = [summary(100.0, [("step", 10.0), ("draw", 40.0)]), summary(100.0, [("step", 10.0)]),
                  summary(100.0, [("step", 10.0), ("draw", 60.0)])]
        result = perf_gate.median_summary(inputs)
        draw = [s for s in result["threads"][0]["scopes"] if s["name"] == "draw"]
        self.assertEqual(len(draw), 1)
        self.assertEqual(draw[0]["per_frame_us"], stats(50.0))

    def test_thread_or_scope_absent_from_first_summary_is_absent(self):
        first = summary(100.0, [("step", 10.0)])
        second = summary(100.0, [("step", 10.0), ("extra", 5.0)])
        second["threads"].append(summary(1.0, [], thread="worker")["threads"][0])
        result = perf_gate.median_summary([first, second, copy.deepcopy(second)])
        self.assertEqual([t["name"] for t in result["threads"]], ["main"])
        self.assertEqual([s["name"] for s in result["threads"][0]["scopes"]], ["step"])

    def test_same_scope_name_twice_is_matched_by_occurrence(self):
        inputs = [summary(100.0, [("tick", 10.0), ("tick", 1000.0)]),
                  summary(100.0, [("tick", 20.0), ("tick", 2000.0)]),
                  summary(100.0, [("tick", 30.0), ("tick", 3000.0)])]
        scopes = perf_gate.median_summary(inputs)["threads"][0]["scopes"]
        self.assertEqual([s["per_frame_us"] for s in scopes], [stats(20.0), stats(2000.0)])

    def test_empty_list_raises_value_error(self):
        with self.assertRaises(ValueError):
            perf_gate.median_summary([])

    def test_inputs_are_unchanged(self):
        inputs = [summary(300.0, [("step", 30.0)]), summary(100.0, [("step", 50.0)]),
                  summary(200.0, [("step", 10.0)])]
        before = copy.deepcopy(inputs)
        perf_gate.median_summary(inputs)
        self.assertEqual(inputs, before)


class MachineIdentityTest(unittest.TestCase):
    def test_first_model_name_line_stripped(self):
        text = ("processor\t: 0\nmodel name\t:  Alpha CPU 9000  \nprocessor\t: 1\n"
                "model name\t: Beta CPU\n")
        self.assertEqual(perf_gate.machine_identity(text, 8)["cpu"], "Alpha CPU 9000")

    def test_without_model_name_is_unknown(self):
        self.assertEqual(perf_gate.machine_identity("processor\t: 0\n", 4)["cpu"], "unknown")

    def test_nproc_passes_through(self):
        self.assertEqual(perf_gate.machine_identity("", 12)["nproc"], 12)


class BusyTest(unittest.TestCase):
    def test_load_at_half_nproc_is_not_busy(self):
        self.assertFalse(perf_gate.busy(4.0, 8))

    def test_load_just_above_half_nproc_is_busy(self):
        self.assertTrue(perf_gate.busy(4.01, 8))

    def test_zero_load_is_not_busy(self):
        self.assertFalse(perf_gate.busy(0.0, 8))


class MainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.dir)

    def run_main(self, *argv):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = perf_gate.main(list(argv))
        return status, out.getvalue() + err.getvalue()

    def test_bad_machine_names_exit_2(self):
        for name in ("Dev", "a/b", ""):
            with self.subTest(name=name):
                status, _ = self.run_main("check", name, "--baselines", self.dir)
                self.assertEqual(status, 2)

    def test_check_without_baseline_exits_2_naming_machine_json(self):
        status, output = self.run_main("check", "dev", "--baselines", self.dir)
        self.assertEqual(status, 2)
        self.assertIn(os.path.join(self.dir, "dev", "machine.json"), output)

    def write_baseline(self, cpu_suffix=" (another CPU)"):
        """A complete baseline for machine `dev` recorded on another CPU; returns its directory."""
        root = os.path.join(self.dir, "dev")
        os.makedirs(root)
        here = perf_gate.this_machine()
        with open(os.path.join(root, "machine.json"), "w", encoding="utf-8") as handle:
            json.dump({"cpu": here["cpu"] + cpu_suffix, "nproc": here["nproc"]}, handle)
        for scenario in perf_gate.SCENARIOS:
            os.makedirs(os.path.join(root, scenario))
            with open(os.path.join(root, scenario, "summary.json"), "w", encoding="utf-8") as handle:
                json.dump(summary(100.0, [("step", 10.0)]), handle)
        return root

    def test_check_against_other_cpu_exits_3(self):
        self.write_baseline()
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 3, output)

    def test_invalid_machine_json_exits_2_naming_it(self):
        path = os.path.join(self.write_baseline(), "machine.json")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("{not json")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 2, output)
        self.assertIn(path, output)

    def test_invalid_summary_json_exits_2_naming_it(self):
        path = os.path.join(self.write_baseline(), perf_gate.SCENARIOS[0], "summary.json")
        with open(path, "w", encoding="utf-8") as handle:
            handle.write("{not json")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build")
        self.assertEqual(status, 2, output)
        self.assertIn(path, output)

    def test_keep_directory_not_created_when_check_refuses(self):
        self.write_baseline()
        keep = os.path.join(self.dir, "keep")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--no-build",
                                       "--keep", keep)
        self.assertEqual(status, 3, output)
        self.assertFalse(os.path.exists(keep))

    def test_keep_directory_not_created_when_baseline_missing(self):
        keep = os.path.join(self.dir, "keep")
        status, output = self.run_main("check", "dev", "--baselines", self.dir, "--keep", keep)
        self.assertEqual(status, 2, output)
        self.assertFalse(os.path.exists(keep))

    def test_keep_on_existing_directory_exits_2(self):
        status, _ = self.run_main("check", "dev", "--baselines", self.dir, "--keep", self.dir)
        self.assertEqual(status, 2)

    def test_unknown_subcommand_exits_2(self):
        status, _ = self.run_main("measure", "dev", "--baselines", self.dir)
        self.assertEqual(status, 2)


if __name__ == "__main__":
    unittest.main()
