# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for speed_mark.py against its docstrings: mark_command and the CLI's exit codes and
messages."""

import contextlib
import io
import pathlib
import subprocess
import tempfile
import unittest
from unittest import mock

import lesson
import speed_mark


def _run_main(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = speed_mark.main(argv)
    return code, out.getvalue(), err.getvalue()


class MarkCommandTest(unittest.TestCase):
    def test_argv_and_svg(self):
        out = pathlib.Path("/x/y/mark.png")
        argv, svg = speed_mark.mark_command(out, "x0.25")
        self.assertEqual(argv, ["rsvg-convert", "-w", "320", "-h", "80", "-o", str(out)])
        self.assertEqual(svg, lesson.mark_svg("fast", "x0.25"))

    def test_pure(self):
        self.assertEqual(speed_mark.mark_command("a.png", "2x"),
                         speed_mark.mark_command("a.png", "2x"))


class MainTest(unittest.TestCase):
    def test_wrong_argument_count(self):
        boom = mock.Mock(side_effect=AssertionError("subprocess called"))
        for argv in ([], ["a.png"], ["a.png", "2x", "extra"]):
            with self.subTest(argv=argv), mock.patch.object(subprocess, "run", boom):
                code, _, err = _run_main(argv)
                self.assertEqual(code, 2)
                self.assertIn("usage: speed_mark.py OUT.png LABEL", err)

    def test_bad_labels(self):
        limit = lesson.MARK["label_chars"]
        boom = mock.Mock(side_effect=AssertionError("subprocess called"))
        with tempfile.TemporaryDirectory() as tmp:
            for label in ("", "   ", "a" * (limit + 1), "x0.2µ", "×2", "a\tb"):
                with self.subTest(label=label), mock.patch.object(subprocess, "run", boom):
                    code, _, err = _run_main([str(pathlib.Path(tmp) / "m.png"), label])
                    self.assertEqual(code, 2)
                    self.assertIn(
                        f"speed_mark: label must be 1 to {limit} printable characters", err)

    def test_label_at_limit_is_accepted(self):
        limit = lesson.MARK["label_chars"]
        calls = []

        def run(argv, *a, **kw):
            calls.append((argv, kw))
            return subprocess.CompletedProcess(argv, 0, b"", b"")

        with tempfile.TemporaryDirectory() as tmp:
            out = pathlib.Path(tmp) / "sub" / "m.png"
            with mock.patch.object(subprocess, "run", run):
                code, _, _ = _run_main([str(out), "a" * limit])
            self.assertEqual(code, 0)
            self.assertTrue(out.parent.is_dir())
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0][0], speed_mark.mark_command(out, "a" * limit)[0])

    def test_rsvg_convert_failure_exits_1(self):
        def run(argv, *a, **kw):
            return subprocess.CompletedProcess(argv, 3, b"", b"")

        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(subprocess, "run", run):
            code, _, err = _run_main([str(pathlib.Path(tmp) / "m.png"), "2x"])
        self.assertEqual(code, 1)
        self.assertIn("speed_mark: rsvg-convert failed (3)", err)

    def test_rsvg_convert_missing_exits_1(self):
        boom = mock.Mock(side_effect=FileNotFoundError("rsvg-convert"))
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(subprocess, "run", boom):
            code, _, err = _run_main([str(pathlib.Path(tmp) / "m.png"), "2x"])
        self.assertEqual(code, 1)
        self.assertIn("speed_mark: rsvg-convert not found", err)


if __name__ == "__main__":
    unittest.main()
