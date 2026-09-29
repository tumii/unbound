#!/usr/bin/env python3
"""Unit tests for scripts/unused_deps.py's pure core.

Not a bazel target (like depgraph_test.py, an sh_test can't run bazel-inside-bazel): run by
hand, `python3 scripts/unused_deps_test.py`.
"""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import unused_deps  # noqa: E402
from unused_deps import TargetInfo  # noqa: E402

HEADERS = {
    "//src/a:used": ["src/a/used.hpp"],
    "//src/a:unused": ["src/a/unused.hpp"],
    "//src/a:via_header": ["src/a/via_header.hpp"],
    "//src/a:headerless": [],
    "//src/b:same_name": ["src/b/util.hpp"],
}


def run(deps, includes, allow=frozenset(), files=("src/t/t.cpp", "src/t/t.hpp")):
    targets = {"//src/t:t": TargetInfo(files=list(files), deps=list(deps))}
    return unused_deps.unused_deps(targets, HEADERS, includes, set(allow))


class UnusedDepsTest(unittest.TestCase):
    def testUsedDepIsNotReported(self):
        self.assertEqual(run(["//src/a:used"], {"src/t/t.cpp": {"src/a/used.hpp"}}), [])

    def testUnusedDepIsReported(self):
        self.assertEqual(run(["//src/a:unused"], {}), [("//src/t:t", "//src/a:unused")])

    def testDepUsedOnlyByOwnHeaderIsNotReported(self):
        self.assertEqual(
            run(["//src/a:via_header"], {"src/t/t.hpp": {"src/a/via_header.hpp"}}), []
        )

    def testHeaderlessDepIsNotReported(self):
        self.assertEqual(run(["//src/a:headerless"], {}), [])

    def testExternalDepIsNotReported(self):
        self.assertEqual(run(["@googletest//:gtest"], {}), [])

    def testAllowlistedFindingIsOmitted(self):
        self.assertEqual(run(["//src/a:unused"], {}, {("//src/t:t", "//src/a:unused")}), [])

    def testSameNamedHeaderElsewhereDoesNotCount(self):
        self.assertEqual(
            run(["//src/b:same_name"], {"src/t/t.cpp": {"src/a/util.hpp", "util.hpp"}}),
            [("//src/t:t", "//src/b:same_name")],
        )

    def testFindingsSortedByTargetThenDep(self):
        targets = {
            "//src/z:z": TargetInfo(files=[], deps=["//src/a:unused"]),
            "//src/t:t": TargetInfo(files=[], deps=["//src/b:same_name", "//src/a:unused"]),
        }
        self.assertEqual(
            unused_deps.unused_deps(targets, HEADERS, {}, set()),
            [
                ("//src/t:t", "//src/a:unused"),
                ("//src/t:t", "//src/b:same_name"),
                ("//src/z:z", "//src/a:unused"),
            ],
        )


class CheckTest(unittest.TestCase):
    def testCheckExitsOneOnFindings(self):
        self.assertEqual(unused_deps.checkExitCode(run(["//src/a:unused"], {})), 1)

    def testCheckExitsZeroWithoutFindings(self):
        used = run(["//src/a:used"], {"src/t/t.cpp": {"src/a/used.hpp"}})
        self.assertEqual(unused_deps.checkExitCode(used), 0)

    def testAllowParsesPairsAndComments(self):
        text = "# header\n//a:b -> //c:d  # reason\n\n"
        self.assertEqual(unused_deps.parseAllow(text), {("//a:b", "//c:d")})

    def testParseIncludesIgnoresAngleIncludes(self):
        text = '#include "src/a/x.hpp"\n#include <vector>\n  #  include "y.h"\n'
        self.assertEqual(unused_deps.parseIncludes(text), {"src/a/x.hpp", "y.h"})


if __name__ == "__main__":
    unittest.main()
