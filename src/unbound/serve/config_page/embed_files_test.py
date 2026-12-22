#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for config_page/embed_files.py, run as the genrule runs it."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

TOOL = Path(__file__).resolve().parent / "embed_files.py"


class EmbedFilesTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.dir = Path(temp.name)
        self.out = self.dir / "out.hpp"

    def write(self, name, data):
        path = self.dir / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def run_tool(self, *files):
        return subprocess.run(
            [sys.executable, str(TOOL), "--out", str(self.out), "--name", "k_table",
             *map(str, files)],
            capture_output=True, text=True, check=False,
        )

    def test_embeds_every_file_verbatim_sorted_by_base_name(self):
        late = self.write("a/z.js", b'say("hi\\n");\r\n// \xc2\xb7\n')
        early = self.write("z/b.html", b"<p>)\"</p>\n")
        result = self.run_tool(late, early)
        self.assertEqual(result.returncode, 0, result.stderr)
        header = self.out.read_bytes()
        self.assertIn(b"k_table", header)
        self.assertIn(late.read_bytes(), header)
        self.assertIn(early.read_bytes(), header)
        self.assertLess(header.index(b'"b.html"'), header.index(b'"z.js"'))

    def assert_refused(self, *files):
        result = self.run_tool(*files)
        self.assertEqual(result.returncode, 1)
        self.assertNotEqual(result.stderr, "")
        self.assertFalse(self.out.exists())

    def test_refuses_the_raw_string_terminator(self):
        self.assert_refused(self.write("a.js", b'x = ")EDFILE";\n'))

    def test_refuses_two_files_of_one_base_name(self):
        self.assert_refused(self.write("a/same.js", b"1"), self.write("b/same.js", b"2"))


if __name__ == "__main__":
    unittest.main()
