#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Unit tests for check_docs_refs.playtest_errors, written against its docstring.

The catalogue is replaced through playtest_check.load_catalog, so no git and no repo files are
read. Runs as `bazel test //scripts:check_docs_refs_test`, or by hand,
`python3 scripts/check_docs_refs_test.py`.
"""

import re
import sys
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import check_docs_refs  # noqa: E402
import playtest_check  # noqa: E402
from playtest_check import Catalog, CommandWord  # noqa: E402

CATALOG = Catalog(
    issue_ids=frozenset(),
    tracked_files=frozenset({"tools/a/x.sh"}),
    map_stems=("ubd_cave",),
    internal_maps=frozenset(),
    input_keys=frozenset({"bind_jet"}),
    function_keys=frozenset({"F5"}),
    commands={"help": CommandWord(name="help", forcible=False, votable=False)},
)

TEXT = "## X Area\n- P-X-1 Press F8 and `/nope`.\n  than before\n  see P-X-9\n"
KINDS = {"heading", "step", "layout", "reference", "issue", "path", "map", "command", "key",
         "relative"}
LINE = re.compile(r"^(?P<label>[^:]+):(?P<line>\d+): (?P<kind>[a-z]+): .+$")


def run(text, load=None, side_effect=None):
    with mock.patch.object(
        playtest_check, "load_catalog", return_value=load, side_effect=side_effect
    ):
        return check_docs_refs.playtest_errors(text, "doc.md", ["tools/a/x.sh"], [])


class PlaytestErrorsTest(unittest.TestCase):
    def test_line_shape(self):
        out = run(TEXT, load=CATALOG)
        self.assertEqual(len(out), 4, out)
        for entry in out:
            m = LINE.match(entry)
            self.assertIsNotNone(m, entry)
            self.assertEqual(m["label"], "doc.md")
            self.assertIn(m["kind"], KINDS)

    def test_same_findings_as_check_playtest_in_order(self):
        out = run(TEXT, load=CATALOG)
        expected = [
            f"doc.md:{f.line}: {f.kind}: {f.message}"
            for f in playtest_check.check_playtest(TEXT, CATALOG)
        ]
        self.assertEqual(out, expected)
        keys = [(int(LINE.match(e)["line"]), LINE.match(e)["kind"]) for e in out]
        self.assertEqual(keys, sorted(keys))

    def test_clean_text_gives_nothing(self):
        self.assertEqual(run("## X Area\n- P-X-1 Press F5.\n", load=CATALOG), [])

    def test_unbuildable_catalogue_single_line(self):
        for error in [ValueError("k_command_words: 3 rows, declared 4"),
                      FileNotFoundError("docs/KEYS.md missing")]:
            with self.subTest(error=type(error).__name__):
                self.assertEqual(run(TEXT, side_effect=error), [str(error)])


if __name__ == "__main__":
    unittest.main()
