# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Runs the path_project binary as a subprocess: its usage, size and read errors and a valid run."""

import pathlib
import subprocess
import tempfile
import unittest

BINARY = pathlib.Path("tools/path_project/path_project")
TRACK = pathlib.Path("tools/path_project/examples/roof_top.track.ubd")
USAGE = "usage: path_project --trace FILE --track FILE --size WxH"
TRACE = "tick 0\nagent 1 a -169000 -436000 113036 x\nagent 2 a -168000 -436000 113036 x\n" \
        "tick 1\nagent 1 a -169000 -436000 113036 x\nagent 2 a -167000 -436000 113036 x\n"


def run(*args):
    return subprocess.run([str(BINARY), *args], capture_output=True, text=True)


class PathProjectCliTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.trace = pathlib.Path(self.dir.name) / "run.trace"
        self.trace.write_text(TRACE)

    def tearDown(self):
        self.dir.cleanup()

    def output(self, result):
        return result.stdout + result.stderr

    def test_usage_errors_exit_2(self):
        for args in ([],
                     ["--trace", str(self.trace), "--track", str(TRACK)],
                     ["--trace", str(self.trace), "--track", str(TRACK), "--size"],
                     ["--trace", str(self.trace), "--track", str(TRACK), "--size", "64x48",
                      "--bogus", "1"]):
            with self.subTest(args=args):
                result = run(*args)
                self.assertEqual(result.returncode, 2)
                self.assertIn(USAGE, self.output(result))

    def test_invalid_size_exits_2(self):
        for size in ("0x48", "64x0", "8193x48", "64", "64x48x2", "ax48", "-64x48"):
            with self.subTest(size=size):
                result = run("--trace", str(self.trace), "--track", str(TRACK), "--size", size)
                self.assertEqual(result.returncode, 2)
                self.assertIn(f"path_project: invalid --size '{size}'", self.output(result))

    def test_size_bounds_are_accepted(self):
        for size in ("1x1", "8192x8192"):
            with self.subTest(size=size):
                result = run("--trace", str(self.trace), "--track", str(TRACK), "--size", size)
                self.assertEqual(result.returncode, 0, self.output(result))

    def test_unreadable_files_exit_2(self):
        missing = pathlib.Path(self.dir.name) / "missing"
        for args in (["--trace", str(missing), "--track", str(TRACK)],
                     ["--trace", str(self.trace), "--track", str(missing)]):
            with self.subTest(args=args):
                result = run(*args, "--size", "64x48")
                self.assertEqual(result.returncode, 2)
                self.assertIn(f"path_project: cannot read {missing}", self.output(result))

    def test_valid_run_prints_size_line_first_and_one_point_per_sample(self):
        result = run("--size", "1536x1080", "--track", str(TRACK), "--trace", str(self.trace))
        self.assertEqual(result.returncode, 0, self.output(result))
        lines = result.stdout.splitlines()
        self.assertEqual(lines[0], "size 1536 1080")
        self.assertEqual(len(lines), 5)
        self.assertEqual([line.split()[:3] for line in lines[1:]],
                         [["p", "0", "1"], ["p", "0", "2"], ["p", "10", "1"], ["p", "10", "2"]])

    def test_last_occurrence_of_a_flag_wins(self):
        result = run("--trace", str(self.trace), "--track", str(TRACK), "--size", "0x0",
                     "--size", "64x48")
        self.assertEqual(result.returncode, 0, self.output(result))
        self.assertEqual(result.stdout.splitlines()[0], "size 64 48")


if __name__ == "__main__":
    unittest.main()
