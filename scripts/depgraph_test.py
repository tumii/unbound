#!/usr/bin/env python3
"""Unit tests for scripts/depgraph.py's pure graph core.

Not a bazel target (an sh_test can't run bazel-inside-bazel, per the
housekeep-architecture plan): run by hand, `python3 scripts/depgraph_test.py`,
by the coder after any change to depgraph.py and by the reviewer before
approving one.
"""

import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))

import depgraph  # noqa: E402


class PkgOfTest(unittest.TestCase):
    def testCollapsesOrdinaryPackage(self):
        self.assertEqual(depgraph.pkgOf("//src/unbound/audio:sound"), "audio")

    def testKeepsRenderTargetGranularity(self):
        self.assertEqual(depgraph.pkgOf("//src/unbound/render:api"), "render:api")

    def testCollapsesExternalRepo(self):
        self.assertEqual(depgraph.pkgOf("@imgui//:imgui"), "imgui")

    def testCollapsesThirdParty(self):
        self.assertEqual(depgraph.pkgOf("//third_party/stb:stb_image"), "stb")

    def testCollapsesTopLevelUnboundPackage(self):
        self.assertEqual(depgraph.pkgOf("//unbound/common:x"), "common")

    def testTopLevelUnboundSubPackageKeepsItsPath(self):
        self.assertEqual(depgraph.pkgOf("//unbound/common/sub:x"), "common/sub")

    def testTopLevelUnboundTargetsOfOnePackageCollapseTogether(self):
        self.assertEqual(
            depgraph.pkgOf("//unbound/common:a"), depgraph.pkgOf("//unbound/common:b")
        )

    def testTopLevelUnboundSubPackageDistinctFromParent(self):
        self.assertNotEqual(
            depgraph.pkgOf("//unbound/common/sub:x"), depgraph.pkgOf("//unbound/common:x")
        )

    def testTopLevelUnboundIsNotRenderGranular(self):
        # granularity applies to src/unbound's render only
        self.assertEqual(depgraph.pkgOf("//unbound/render:api"), "render")

    def testUnrecognisedLabelReturnedUnchanged(self):
        self.assertEqual(depgraph.pkgOf("//elsewhere/pkg:t"), "//elsewhere/pkg:t")


class QueryExpressionTest(unittest.TestCase):
    def testCoversTopLevelUnboundTree(self):
        self.assertIn("//unbound/...", depgraph.QUERY_EXPRESSION)

    def testStillCoversSrcTree(self):
        self.assertIn("//src/...", depgraph.QUERY_EXPRESSION)

    def testRestrictsDepsToTheSelectedSet(self):
        self.assertRegex(
            depgraph.QUERY_EXPRESSION,
            r"^let s = kind\(.*\) in deps\(\$s\) intersect \$s$",
        )


class ParseDotTest(unittest.TestCase):
    def testExpandsMergedNodes(self):
        text = (
            'digraph mygraph {\n'
            '  "//a:x\\n//a:y" -> "//b:z"\n'
            '}\n'
        )
        edges = depgraph.parseDot(text)
        self.assertCountEqual(edges, [("//a:x", "//b:z"), ("//a:y", "//b:z")])


class CollapseTest(unittest.TestCase):
    def testDropsSelfLoopsAfterCollapse(self):
        raw = [("//src/unbound/audio:sound", "//src/unbound/audio:sound_test")]
        self.assertEqual(depgraph.collapse(raw), set())

    def testExemptSourceDropped(self):
        raw = [("//src/unbound/world:map_compile_lib", "//third_party/stb:stb_image")]
        collapsed = depgraph.collapse(raw, exempt={"//src/unbound/world:map_compile_lib"})
        self.assertEqual(collapsed, set())


class CheckTest(unittest.TestCase):
    def testEmptyEdgeSetPasses(self):
        self.assertEqual(depgraph.check([], (set(), set())), [])

    def testTwoNodeCycleIsReported(self):
        violations = depgraph.check([("a", "b"), ("b", "a")], ({("a", "b"), ("b", "a")}, set()))
        self.assertTrue(any(v.startswith("cycle:") for v in violations))

    def testDisallowedEdgeNamesBothEndpoints(self):
        violations = depgraph.check([("audio", "render")], (set(), set()))
        self.assertIn("disallowed edge: audio -> render", violations)

    def testEdgeListedInRulesProducesNoViolation(self):
        violations = depgraph.check([("audio", "render")], ({("audio", "render")}, set()))
        self.assertEqual(violations, [])

    def testWildcardPermitsAnyOutEdge(self):
        violations = depgraph.check([("app", "anything")], (set(), {"app"}))
        self.assertEqual(violations, [])

    def testWorldReachingStbIsReported(self):
        violations = depgraph.check(
            [("world", "mid"), ("mid", "stb")],
            ({("world", "mid"), ("mid", "stb")}, set()),
        )
        self.assertIn("world reaches stb", violations)

    def testDirectWorldStbEdgeIsReported(self):
        violations = depgraph.check([("world", "stb")], ({("world", "stb")}, set()))
        self.assertIn("world reaches stb", violations)


class FindCyclesTest(unittest.TestCase):
    def testSelfLoopIsACycle(self):
        cycles = depgraph.findCycles([("a", "a")])
        self.assertEqual(cycles, [["a"]])

    def testAcyclicGraphHasNoCycles(self):
        cycles = depgraph.findCycles([("a", "b"), ("b", "c")])
        self.assertEqual(cycles, [])


class ReachesTest(unittest.TestCase):
    def testTransitiveReachability(self):
        self.assertTrue(depgraph.reaches([("a", "b"), ("b", "c")], "a", "c"))

    def testUnreachableIsFalse(self):
        self.assertFalse(depgraph.reaches([("a", "b")], "b", "a"))


class ParseRulesTest(unittest.TestCase):
    def testParsesPairsAndWildcardAndComments(self):
        text = "# comment\naudio -> core\napp -> *\n\n"
        allowed, wildcard_from = depgraph.parseRules(text)
        self.assertEqual(allowed, {("audio", "core")})
        self.assertEqual(wildcard_from, {"app"})


if __name__ == "__main__":
    unittest.main()
