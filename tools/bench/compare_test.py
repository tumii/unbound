# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""compare.py against its docstring: identical summaries exit 0; a p99 rise past the threshold and
the floor exits 1 with REGRESSED, one below the floor exits 0; a mean-only rise exits 1; rows only
in NEW or only in BASE are marked `new` and `gone` but never REGRESSED; a missing file exits 2; a
directory holding summary.json and the file path itself are both accepted; `--stats mean` judges
the mean only, `--stats p99+mean` equals the default and an unknown `--stats` value exits 2."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "compare.py")


def stats(mean, p99):
    return {"mean": mean, "p99": p99}


def summary(scopes, frame=(1000.0, 2000.0), thread="main"):
    """A one-thread summary; `scopes` maps scope name to (mean, p99) of per_frame_us."""
    return {
        "threads": [{
            "name": thread,
            "frame_us": stats(*frame),
            "scopes": [{"name": name, "per_frame_us": stats(*values)} for name, values in scopes.items()],
        }]
    }


class CompareTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.dir)

    def write(self, name, data):
        """Writes `data` as <dir>/<name>/summary.json; returns that directory."""
        directory = os.path.join(self.dir, name)
        os.makedirs(directory)
        with open(os.path.join(directory, "summary.json"), "w", encoding="utf-8") as handle:
            json.dump(data, handle)
        return directory

    def run_compare(self, base, new, *args):
        return subprocess.run([sys.executable, SCRIPT, base, new, *args], capture_output=True,
                              text=True, check=False)

    def row_line(self, stdout, row):
        lines = [line for line in stdout.splitlines() if line.split() and line.split()[0] == row]
        self.assertEqual(len(lines), 1, stdout)
        return lines[0]

    def test_identical_files_exit_0(self):
        data = summary({"step": (300.0, 600.0)})
        result = self.run_compare(self.write("base", data), self.write("new", data))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("REGRESSED", result.stdout)

    def test_p99_doubling_above_floor_exits_1_with_regressed(self):
        base = self.write("base", summary({"step": (300.0, 600.0)}))
        new = self.write("new", summary({"step": (300.0, 1200.0)}))
        result = self.run_compare(base, new)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("REGRESSED", self.row_line(result.stdout, "step"))
        self.assertNotIn("REGRESSED", self.row_line(result.stdout, "frame"))

    def test_p99_doubling_below_floor_exits_0(self):
        base = self.write("base", summary({"step": (10.0, 20.0)}))
        new = self.write("new", summary({"step": (10.0, 40.0)}))
        result = self.run_compare(base, new)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("REGRESSED", result.stdout)

    def test_mean_only_regression_exits_1(self):
        base = self.write("base", summary({"step": (300.0, 2000.0)}))
        new = self.write("new", summary({"step": (600.0, 2000.0)}))
        result = self.run_compare(base, new)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("REGRESSED", self.row_line(result.stdout, "step"))

    def test_new_and_gone_rows_are_marked_not_flagged(self):
        base = self.write("base", summary({"step": (300.0, 600.0), "old_scope": (100.0, 200.0)}))
        new = self.write("new", summary({"step": (300.0, 600.0), "new_scope": (9000.0, 9000.0)}))
        result = self.run_compare(base, new)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        new_line = self.row_line(result.stdout, "new_scope")
        gone_line = self.row_line(result.stdout, "old_scope")
        self.assertEqual(new_line.split()[-1], "new")
        self.assertEqual(gone_line.split()[-1], "gone")
        self.assertNotIn("REGRESSED", result.stdout)

    def test_missing_file_exits_2(self):
        base = self.write("base", summary({"step": (300.0, 600.0)}))
        result = self.run_compare(base, os.path.join(self.dir, "absent", "summary.json"))
        self.assertEqual(result.returncode, 2)

    def test_directory_and_file_paths_are_both_accepted(self):
        base_dir = self.write("base", summary({"step": (300.0, 600.0)}))
        new_dir = self.write("new", summary({"step": (300.0, 1200.0)}))
        new_file = os.path.join(new_dir, "summary.json")
        base_file = os.path.join(base_dir, "summary.json")
        for base, new in ((base_dir, new_file), (base_file, new_dir), (base_file, new_file)):
            result = self.run_compare(base, new)
            self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
            self.assertIn("REGRESSED", self.row_line(result.stdout, "step"))

    def test_stats_mean_ignores_p99_only_rise(self):
        base = self.write("base", summary({"step": (300.0, 600.0)}))
        new = self.write("new", summary({"step": (300.0, 1200.0)}))
        result = self.run_compare(base, new, "--stats", "mean")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("REGRESSED", result.stdout)

    def test_stats_mean_flags_mean_rise_past_threshold_and_floor(self):
        base = self.write("base", summary({"step": (300.0, 2000.0)}))
        new = self.write("new", summary({"step": (600.0, 2000.0)}))
        result = self.run_compare(base, new, "--stats", "mean")
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn("REGRESSED", self.row_line(result.stdout, "step"))

    def test_stats_mean_passes_mean_rise_past_threshold_under_floor(self):
        base = self.write("base", summary({"step": (10.0, 2000.0)}))
        new = self.write("new", summary({"step": (20.0, 2000.0)}))
        result = self.run_compare(base, new, "--stats", "mean")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("REGRESSED", result.stdout)

    def test_stats_p99_plus_mean_equals_default(self):
        cases = (((300.0, 600.0), (300.0, 1200.0)), ((300.0, 2000.0), (600.0, 2000.0)),
                 ((300.0, 600.0), (300.0, 600.0)))
        for index, (old, rise) in enumerate(cases):
            base = self.write(f"base{index}", summary({"step": old}))
            new = self.write(f"new{index}", summary({"step": rise}))
            default = self.run_compare(base, new)
            explicit = self.run_compare(base, new, "--stats", "p99+mean")
            self.assertEqual((explicit.returncode, explicit.stdout), (default.returncode, default.stdout))

    def test_unknown_stats_value_exits_2(self):
        data = summary({"step": (300.0, 600.0)})
        result = self.run_compare(self.write("base", data), self.write("new", data), "--stats", "p50")
        self.assertEqual(result.returncode, 2)


if __name__ == "__main__":
    unittest.main()
