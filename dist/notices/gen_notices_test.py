#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests for gen_notices.py, run as a subprocess against its documented command line."""
import pathlib
import subprocess
import sys
import tempfile
import unittest

TOOL = pathlib.Path(__file__).with_name("gen_notices.py")
RULE = b"=" * 80


def _heading(title):
    return RULE + b"\n" + title.encode("utf-8") + b"\n" + RULE + b"\n"


class GenNoticesTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)
        self.out = self.folder / "out.txt"

    def _file(self, name, content):
        path = self.folder / name
        path.write_bytes(content)
        return path

    def _run(self, *components):
        command = [sys.executable, str(TOOL), "--out", str(self.out)]
        for title, *files in components:
            command += ["--component", title, *map(str, files)]
        return subprocess.run(command, capture_output=True, text=True, check=False)

    def _generate(self, *components):
        result = self._run(*components)
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.out.read_bytes()

    def _assert_refused(self, *components):
        result = self._run(*components)
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertTrue(result.stderr.strip(), "the reason is on stderr")
        self.assertFalse(self.out.exists())

    def test_one_component_has_its_title_and_text(self):
        out = self._generate(("Lib One", self._file("a", b"Licence A\n")))
        intro, body = out.split(_heading("Lib One"))
        self.assertIn(b"Lib One", intro)
        self.assertIn(b"\nLicence A\n", body)

    def test_components_and_their_files_keep_the_given_order(self):
        # Neither the titles nor the file names are in alphabetical order.
        out = self._generate(
            ("Zeta lib", self._file("z2", b"zeta first\n"), self._file("z1", b"zeta second\n")),
            ("Alpha lib", self._file("a", b"alpha text\n")),
            ("Mid lib", self._file("m", b"mid text\n")),
        )
        parts = [_heading("Zeta lib"), b"zeta first\n", b"zeta second\n", _heading("Alpha lib"), b"alpha text\n",
                 _heading("Mid lib"), b"mid text\n"]
        self.assertEqual([out.count(part) for part in parts], [1] * len(parts))
        places = [out.index(part) for part in parts]
        self.assertEqual(places, sorted(places))

        intro = out[:places[0]]
        titles = [intro.index(title) for title in (b"Zeta lib", b"Alpha lib", b"Mid lib")]
        self.assertEqual(titles, sorted(titles))

    def test_file_contents_appear_unchanged(self):
        # Blanks at line ends, blank lines, tabs, a lone CR, a form feed and non-ASCII text.
        content = "  Bj\u00f6rn  \n\n\n\ttab \u00a9\t\na\rb\n\fpage\n".encode("utf-8")
        self.assertIn(b"\n\n" + content, self._generate(("Lib", self._file("a", content))))

    def test_crlf_becomes_lf(self):
        out = self._generate(("Lib", self._file("a", b"one\r\ntwo \r\n\r\nthree\r\n")))
        self.assertIn(b"\none\ntwo \n\nthree\n", out)
        self.assertNotIn(b"\r", out)

    def test_a_blank_line_separates_files_even_without_a_final_line_end(self):
        out = self._generate(("Lib", self._file("a", b"no line end"), self._file("b", b"second\n")),
                             ("Next", self._file("c", b"third\n")))
        self.assertIn(_heading("Lib") + b"\nno line end\n\n", out)
        self.assertIn(b"\n\nsecond\n\n", out)

    def test_non_ascii_title_is_written_as_utf8(self):
        title = "Bj\u00f6rn's lib"
        self.assertIn(_heading(title), self._generate((title, self._file("a", b"text\n"))))

    def test_component_without_a_file_is_refused(self):
        self._assert_refused(("Good", self._file("a", b"text\n")), ("Lib",))

    def test_missing_file_is_refused(self):
        self._assert_refused(("Good", self._file("a", b"text\n")), ("Lib", self.folder / "absent"))

    def test_empty_file_is_refused(self):
        self._assert_refused(("Lib", self._file("a", b"text\n"), self._file("empty", b"")))

    def test_file_that_is_not_utf8_is_refused(self):
        self._assert_refused(("Lib", self._file("latin1", "Bj\u00f6rn\n".encode("latin-1"))))

    def test_title_given_twice_is_refused(self):
        self._assert_refused(("Lib", self._file("a", b"one\n")), ("Lib", self._file("b", b"two\n")))


if __name__ == "__main__":
    unittest.main()
