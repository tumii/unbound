#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Unit tests for scripts/unused_deps.py's pure core.

Runs as `bazel test //scripts:unused_deps_test` (no bazel query is made), or by hand,
`python3 scripts/unused_deps_test.py`.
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
        self.assertEqual(set(unused_deps.parseIncludes(text)), {"src/a/x.hpp", "y.h"})

    def testAllowIgnoresLinesWithoutArrow(self):
        text = "//a:b //c:d\n//e:f  # -> //g:h\n"
        self.assertEqual(unused_deps.parseAllow(text), set())

    def testParsedAllowClearsCheck(self):
        allow = unused_deps.parseAllow("//src/t:t -> //src/a:unused  # reason\n")
        self.assertEqual(unused_deps.checkExitCode(run(["//src/a:unused"], {}, allow)), 0)

    def testFormatFindingsOneLinePerFindingInOrder(self):
        findings = [("//z:z", "//a:a"), ("//b:b", "//c:c")]
        self.assertEqual(unused_deps.formatFindings(findings), "//z:z -> //a:a\n//b:b -> //c:c")

    def testFormatFindingsEmpty(self):
        self.assertEqual(unused_deps.formatFindings([]), "")

    def testAllowPairMatchingNoFindingIsStale(self):
        allow = {("//src/t:t", "//src/a:used"), ("//src/t:t", "//src/a:unused")}
        findings = run(["//src/a:used", "//src/a:unused"], {"src/t/t.cpp": {"src/a/used.hpp"}})
        self.assertEqual(unused_deps.staleAllow(allow, findings), [("//src/t:t", "//src/a:used")])

    def testStaleAllowSortedAndEmptyWhenAllMatch(self):
        allow = {("//z:z", "//a:a"), ("//b:b", "//c:c"), ("//b:b", "//a:a")}
        self.assertEqual(
            unused_deps.staleAllow(allow, []), [("//b:b", "//a:a"), ("//b:b", "//c:c"), ("//z:z", "//a:a")]
        )
        self.assertEqual(unused_deps.staleAllow({("//b:b", "//c:c")}, [("//b:b", "//c:c")]), [])

    def testStaleAllowFailsCheck(self):
        self.assertEqual(unused_deps.checkExitCode([], [("//b:b", "//c:c")]), 1)
        self.assertEqual(unused_deps.checkExitCode([], []), 0)

    def testFormatStaleOneLinePerPair(self):
        stale = [("//z:z", "//a:a"), ("//b:b", "//c:c")]
        self.assertEqual(
            unused_deps.formatStale(stale),
            "stale allowlist line: //z:z -> //a:a\nstale allowlist line: //b:b -> //c:c",
        )
        self.assertEqual(unused_deps.formatStale([]), "")


class CoreEdgeTest(unittest.TestCase):
    def testDepListedTwiceReportedOnce(self):
        self.assertEqual(
            run(["//src/a:unused", "//src/a:unused"], {}), [("//src/t:t", "//src/a:unused")]
        )

    def testIncludeFromFileOutsideTargetDoesNotCount(self):
        self.assertEqual(
            run(["//src/a:used"], {"src/other/o.cpp": {"src/a/used.hpp"}}),
            [("//src/t:t", "//src/a:used")],
        )

    def testThirdPartyDepIsFirstPartyAndReported(self):
        targets = {"//src/t:t": TargetInfo(files=[], deps=["//third_party/x:x"])}
        headers = {"//third_party/x:x": ["third_party/x/x.h"]}
        self.assertEqual(
            unused_deps.unused_deps(targets, headers, {}, set()),
            [("//src/t:t", "//third_party/x:x")],
        )

    def testIsFirstParty(self):
        for label in ("//src/a:b", "//unbound/a:b", "//tools/a:b", "//third_party/a:b"):
            self.assertTrue(unused_deps.isFirstParty(label), label)
        for label in ("@repo//a:b", "//scripts:x"):
            self.assertFalse(unused_deps.isFirstParty(label), label)

    def testLabelToPath(self):
        self.assertEqual(unused_deps.labelToPath("//src/a/b:c/d.hpp"), "src/a/b/c/d.hpp")
        self.assertEqual(unused_deps.labelToPath("//:x"), "x")


QUERY_XML = """<?xml version="1.1" encoding="UTF-8" standalone="no"?>
<query version="2">
  <rule class="cc_library" name="//src/app:app">
    <list name="srcs"><label value="//src/app:app.cpp"/></list>
    <list name="hdrs"><label value="//src/app:app.hpp"/></list>
    <list name="deps">
      <label value="//third_party/stb:stb_image"/>
      <label value="//src/app:gen"/>
    </list>
  </rule>
  <rule class="cc_library" name="//src/app:gen">
    <list name="hdrs"><label value="//src/app:gen_rule"/></list>
  </rule>
  <rule class="cc_library" name="//third_party/stb:stb_image">
    <list name="srcs"><label value="//third_party/stb:impl.cpp"/></list>
    <list name="hdrs"><label value="//third_party/stb:stb_image.h"/></list>
    <list name="includes"><string value="."/></list>
  </rule>
</query>
"""


class ParseQueryXmlTest(unittest.TestCase):
    def setUp(self):
        self.targets, self.headers_of = unused_deps.parseQueryXml(QUERY_XML)

    def testOnlyNonThirdPartyRulesAreChecked(self):
        self.assertEqual(set(self.targets), {"//src/app:app", "//src/app:gen"})

    def testReadsSrcsHdrsAndDeps(self):
        info = self.targets["//src/app:app"]
        self.assertEqual(info.files, ["src/app/app.cpp", "src/app/app.hpp"])
        self.assertEqual(info.deps, ["//third_party/stb:stb_image", "//src/app:gen"])

    def testIncludesDotGivesBothSpellings(self):
        self.assertEqual(
            set(self.headers_of["//third_party/stb:stb_image"]),
            {"third_party/stb/stb_image.h", "stb_image.h"},
        )

    def testSuffixlessHdrsEntryIsNoHeader(self):
        self.assertEqual(self.headers_of["//src/app:gen"], [])

    def testFindingDisappearsWhenTheFileIncludesTheShortSpelling(self):
        findings = unused_deps.unused_deps(self.targets, self.headers_of, {}, set())
        self.assertEqual(findings, [("//src/app:app", "//third_party/stb:stb_image")])
        includes = {"src/app/app.cpp": {"stb_image.h"}}
        self.assertEqual(
            unused_deps.unused_deps(self.targets, self.headers_of, includes, set()), []
        )


if __name__ == "__main__":
    unittest.main()
