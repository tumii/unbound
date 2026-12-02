#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Unit tests for scripts/depgraph.py's pure graph core.

Not a bazel target (an sh_test can't run bazel-inside-bazel): run by hand,
`python3 scripts/depgraph_test.py`, after any change to depgraph.py.
"""

# ISSUE 26-09-25-01 Run scripts/*_test.py under bazel test
import unittest
from unittest import mock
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

    def testGranularityAppliesToSrcUnboundOnly(self):
        granular = frozenset({"common"})
        self.assertEqual(depgraph.pkgOf("//unbound/common:x", granular), "common")

    def testUnrecognisedLabelReturnedUnchanged(self):
        self.assertEqual(depgraph.pkgOf("//elsewhere/pkg:t"), "//elsewhere/pkg:t")


class QueryExpressionTest(unittest.TestCase):
    def testCoversTopLevelUnboundTree(self):
        self.assertIn("//unbound/...", depgraph.QUERY_EXPRESSION)

    def testStillCoversSrcTree(self):
        self.assertIn("//src/...", depgraph.QUERY_EXPRESSION)

    def testCoversToolsAndThirdPartyTrees(self):
        self.assertIn("//tools/...", depgraph.QUERY_EXPRESSION)
        self.assertIn("//third_party/...", depgraph.QUERY_EXPRESSION)

    def testKeepsOnlyEdgesAmongSelectedTargets(self):
        self.assertIn("intersect", depgraph.QUERY_EXPRESSION)


class QueryArgvTest(unittest.TestCase):
    def testIsABazelGraphQuery(self):
        self.assertEqual(depgraph.QUERY_ARGV[:2], ("bazel", "query"))
        self.assertIn("--output=graph", depgraph.QUERY_ARGV)

    def testDropsToolDeps(self):
        self.assertIn("--notool_deps", depgraph.QUERY_ARGV)

    def testRunsTheQueryExpression(self):
        self.assertEqual(depgraph.QUERY_ARGV[-1], depgraph.QUERY_EXPRESSION)


class FindNameCollisionsTest(unittest.TestCase):
    def testEmptyWithoutLabels(self):
        self.assertEqual(depgraph.findNameCollisions([]), [])

    def testEmptyWhenNamesDiffer(self):
        labels = ["//unbound/common:units", "//src/unbound/core:core"]
        self.assertEqual(depgraph.findNameCollisions(labels), [])

    def testEmptyWhenOnlyOneTreePresent(self):
        labels = ["//src/unbound/core:a", "//src/unbound/core:b"]
        self.assertEqual(depgraph.findNameCollisions(labels), [])

    def testReportsSharedName(self):
        labels = ["//unbound/core:x", "//src/unbound/core:y"]
        collisions = depgraph.findNameCollisions(labels)
        self.assertEqual(len(collisions), 1)
        self.assertIn("core", collisions[0])
        self.assertIn("//unbound/core:x", collisions[0])
        self.assertIn("//src/unbound/core:y", collisions[0])

    def testRenderComparedByPackageNotTarget(self):
        labels = ["//unbound/render:x", "//src/unbound/render:api"]
        self.assertEqual(len(depgraph.findNameCollisions(labels)), 1)

    def testUnboundSubPackageComparedByFullPath(self):
        labels = ["//unbound/core/sub:x", "//src/unbound/core:y"]
        self.assertEqual(depgraph.findNameCollisions(labels), [])

    def testOneMessagePerNameSortedByName(self):
        labels = [
            "//unbound/world:a",
            "//src/unbound/world:b",
            "//unbound/audio:c",
            "//unbound/audio:d",
            "//src/unbound/audio:e",
        ]
        collisions = depgraph.findNameCollisions(labels)
        self.assertEqual(len(collisions), 2)
        self.assertIn("audio", collisions[0])
        self.assertIn("world", collisions[1])

    def testIgnoresOtherLabels(self):
        labels = ["@core//:core", "//third_party/core:x", "//unbound/stb:x"]
        self.assertEqual(depgraph.findNameCollisions(labels), [])


class MainCollisionExitTest(unittest.TestCase):
    def testReturnsTwoOnPackageNameCollision(self):
        dot = '"//unbound/core:x" -> "//src/unbound/core:y"\n'
        with mock.patch.object(depgraph, "runBazelQuery", return_value=dot):
            with mock.patch("builtins.print"):
                self.assertEqual(depgraph.main(["--check"]), 2)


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

    def testTargetWildcardPermitsAnyInEdge(self):
        violations = depgraph.check([("audio", "core"), ("render:hud", "core")], ({("*", "core")}, set()))
        self.assertEqual(violations, [])

    def testTargetWildcardCoversOnlyItsTarget(self):
        violations = depgraph.check([("audio", "render")], ({("*", "core")}, set()))
        self.assertIn("disallowed edge: audio -> render", violations)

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

    def testTargetWildcardStaysAPair(self):
        allowed, wildcard_from = depgraph.parseRules("* -> core\n")
        self.assertEqual(allowed, {("*", "core")})
        self.assertEqual(wildcard_from, set())


class TransitiveReductionTest(unittest.TestCase):
    def testDropsImpliedEdge(self):
        edges = {("a", "b"), ("b", "c"), ("a", "c")}
        self.assertEqual(depgraph.transitiveReduction(edges), {("a", "b"), ("b", "c")})

    def testKeepsCycleEdges(self):
        edges = {("a", "b"), ("b", "a"), ("c", "a")}
        self.assertEqual(depgraph.transitiveReduction(edges), edges)

    def testEmpty(self):
        self.assertEqual(depgraph.transitiveReduction(set()), set())


class ToMermaidTest(unittest.TestCase):
    def testSanitisesIdsAndDashesCycles(self):
        text = depgraph.toMermaid({("a/x", "b"), ("b", "c"), ("c", "b")})
        self.assertIn('n_a_x["a/x"]', text)
        self.assertIn("n_a_x --> n_b", text)
        self.assertIn("n_b -.-> n_c", text)


class IsGameLabelTest(unittest.TestCase):
    def testGameVersusOther(self):
        self.assertTrue(depgraph.isGameLabel("//src/unbound/ui:x"))
        self.assertTrue(depgraph.isGameLabel("//unbound/common:x"))
        self.assertFalse(depgraph.isGameLabel("//third_party/stb:x"))
        self.assertFalse(depgraph.isGameLabel("@imgui//:imgui"))

if __name__ == "__main__":
    unittest.main()
