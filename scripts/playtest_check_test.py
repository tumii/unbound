#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Unit tests for scripts/playtest_check.py, written against its docstrings.

Runs as `bazel test //scripts:playtest_check_test` (no git, no repo files), or by hand,
`python3 scripts/playtest_check_test.py`.
"""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import playtest_check  # noqa: E402
from playtest_check import Catalog, CommandWord  # noqa: E402

KNOWN_ISSUE = "26-01-02-01"


def _cmd(name, forcible, votable):
    return CommandWord(name=name, forcible=forcible, votable=votable)


CATALOG = Catalog(
    issue_ids=frozenset({KNOWN_ISSUE}),
    tracked_files=frozenset(
        {
            "BUILD.bazel",
            "tools/a/BUILD.bazel",
            "tools/a/x.sh",
            "configs/default.input.cfg",
            "maps/internal_maps.txt",
        }
    ),
    map_stems=tuple(
        sorted(
            [
                "ubd_cave",
                "ubd_drop",
                "ubdev_cave_stress",
                "ubdev_testbed",
                "ubd_stalactite",
                "ubd_stalactite_s",
            ]
        )
    ),
    internal_maps=frozenset({"ubdev_cave_stress", "ubdev_testbed"}),
    input_keys=frozenset({"bind_jet"}),
    function_keys=frozenset({"F3", "F5"}),
    commands={
        c.name: c
        for c in [
            _cmd("map", True, True),
            _cmd("mode", True, True),
            _cmd("bot", True, False),
            _cmd("ready", True, False),
            _cmd("help", False, False),
            _cmd("dev_test_map", True, False),
            _cmd("score_limit", True, True),
        ]
    },
)

HEAD = "## X Area\n- P-X-1 First step.\n"  # lines 1-2; a body starts on line 3


def findings(text):
    return playtest_check.check_playtest(text, CATALOG)


def pairs(text):
    return [(f.line, f.kind) for f in findings(text)]


def in_step(body):
    """`body` as line 3, an indented line of step P-X-1."""
    return HEAD + "  " + body + "\n"


class Base(unittest.TestCase):
    def assertOne(self, text, line, kind, token):
        fs = findings(text)
        self.assertEqual([(f.line, f.kind) for f in fs], [(line, kind)], fs)
        self.assertIn(token, fs[0].message)

    def assertClean(self, text):
        self.assertEqual(findings(text), [])

    def assertKindAt(self, text, line, kind, token):
        fs = [f for f in findings(text) if f.kind == kind]
        self.assertEqual([f.line for f in fs], [line], findings(text))
        self.assertIn(token, fs[0].message)

    def assertNoKind(self, text, kind):
        self.assertEqual([f for f in findings(text) if f.kind == kind], [])


class EmptyTest(Base):
    def test_empty_text_gives_nothing(self):
        self.assertClean("")

    def test_valid_section_gives_nothing(self):
        self.assertClean(HEAD)


class HeadingTest(Base):
    def test_lowercase_first_word(self):
        self.assertOne("## area x\n", 1, "heading", "area")

    def test_repeated_area(self):
        self.assertOne(HEAD + "## X Again\n- P-X-2 Step.\n", 3, "heading", "X")

    def test_valid_heading(self):
        self.assertClean("## NET Netcode\n- P-NET-1 Step.\n")


class StepTest(Base):
    def test_duplicate_id_on_second_line(self):
        self.assertOne(HEAD + "- P-X-1 Again.\n", 3, "step", "P-X-1")

    def test_step_under_other_area(self):
        self.assertOne("## X Area\n- P-Y-1 Step.\n", 2, "step", "P-Y-1")

    def test_step_before_any_heading(self):
        self.assertOne("- P-X-1 Step.\n## X Area\n", 1, "step", "P-X-1")

    def test_matching_area(self):
        self.assertClean(HEAD + "- P-X-2 Step.\n")


class LayoutTest(Base):
    def test_bullet_that_is_no_step(self):
        self.assertOne(HEAD + "- a plain bullet\n", 3, "layout", "a plain bullet")

    def test_unindented_line_after_step(self):
        self.assertOne(HEAD + "1. Fly round\n", 3, "layout", "1. Fly round")

    def test_unindented_line_before_first_step(self):
        self.assertClean("## X Area\nSettings: default.\n- P-X-1 Step.\n")

    def test_blank_and_indented_lines_in_step(self):
        self.assertClean(HEAD + "\n  indented\n\n      deeper\n")

    def test_indented_fence_in_step(self):
        self.assertClean(HEAD + "  ```\nunindented code\n- bullet in code\n  ```\n")


class ReferenceTest(Base):
    def test_unknown_id(self):
        self.assertOne(in_step("see P-X-9"), 3, "reference", "P-X-9")

    def test_slash_continuation_names_missing_step(self):
        self.assertOne(in_step("see P-X-1/2"), 3, "reference", "P-X-2")

    def test_reference_to_later_step(self):
        self.assertClean(in_step("see P-X-2") + "- P-X-2 Later.\n")

    def test_preamble_not_checked(self):
        self.assertClean("Preamble names P-X-9.\n" + HEAD)


class IssueTest(Base):
    def test_unknown_id(self):
        self.assertOne(in_step("ISSUE 26-01-02-03"), 3, "issue", "26-01-02-03")

    def test_known_id(self):
        self.assertClean(in_step("ISSUE " + KNOWN_ISSUE))

    def test_date_is_no_issue(self):
        self.assertClean(in_step("on 2026-12-11"))


class PathTest(Base):
    def test_untracked_file_under_tracked_top(self):
        self.assertOne(in_step("edit `tools/a/y.sh`"), 3, "path", "tools/a/y.sh")

    def test_tracked_file(self):
        self.assertClean(in_step("edit `tools/a/x.sh`"))

    def test_directory_prefix(self):
        self.assertClean(in_step("in `tools/a` and `tools/a/` and tools/"))

    def test_line_suffix_and_punctuation_stripped(self):
        self.assertClean(in_step("see tools/a/x.sh:12, then tools/a/x.sh. and tools/a/x.sh:"))

    def test_map_file_of_stem(self):
        self.assertClean(in_step("load `maps/ubd_cave.map.ubd`"))

    def test_map_file_of_non_stem(self):
        self.assertOne(in_step("load `maps/nope.map.ubd`"), 3, "path", "maps/nope.map.ubd")

    def test_placeholders_and_globs_skipped(self):
        self.assertClean(in_step("`tools/<x>/y` `tools/*.sh` `tools/{a,b}` `tools/$X/y`"))

    def test_active_cfg_skipped(self):
        self.assertClean(in_step("`configs/active.cfg`"))

    def test_untracked_top_dir_skipped(self):
        self.assertClean(in_step("`generated/x`"))

    def test_token_after_slash_or_word_skipped(self):
        self.assertClean(in_step("`bazel-bin/tools/a/y` and `$PWD/tools/a/y`"))

    def test_path_in_fence_checked(self):
        self.assertOne(HEAD + "  ```\n  tools/a/y.sh\n  ```\n", 4, "path", "tools/a/y.sh")

    def test_label_of_tracked_package(self):
        self.assertClean(in_step("`bazel run //tools/a:x`"))

    def test_label_of_missing_package(self):
        self.assertOne(in_step("`bazel run //tools/missing:x`"), 3, "path", "tools/missing")

    def test_recursive_and_external_labels(self):
        self.assertClean(in_step("`bazel test //...` `//tools/a/...` and `@repo//x:y`"))
        self.assertOne(in_step("`bazel test //tools/nope/...`"), 3, "path", "tools/nope")


class MapTest(Base):
    def test_exact_name_beats_longer(self):
        self.assertClean(in_step("`/force map ubd_stalactite`"))

    def test_case_ignored(self):
        self.assertClean(in_step("`/force map UBD_CAVE`"))

    def test_ambiguous(self):
        fs = findings(in_step("`/force map stalactite`"))
        self.assertEqual([(f.line, f.kind) for f in fs], [(3, "map")])
        self.assertIn("ubd_stalactite", fs[0].message)
        self.assertIn("ubd_stalactite_s", fs[0].message)

    def test_internal_only(self):
        self.assertOne(in_step("`/force map testbed`"), 3, "map", "testbed")

    def test_vote_map(self):
        self.assertClean(in_step("`/vote map drop`"))

    def test_mode_second_argument(self):
        self.assertClean(in_step("`/force mode ctf ubd_drop`"))
        self.assertOne(in_step("`/force mode ctf nomap`"), 3, "map", "nomap")

    def test_dev_test_map(self):
        self.assertClean(in_step("`/dev_test_map testbed`"))
        self.assertOne(in_step("`/dev_test_map cave`"), 3, "map", "cave")
        self.assertOne(in_step("`/dev_test_map ubd_drop`"), 3, "map", "ubd_drop")

    def test_placeholder_argument_skipped(self):
        self.assertClean(in_step("`/force map <m>`"))

    def test_map_path_internal_allowed(self):
        self.assertClean(in_step("map_path = ubdev_testbed"))

    def test_map_path_wrong_file(self):
        self.assertKindAt(
            in_step("map_path = maps/ubd_cave.ubdmap"), 3, "map", "maps/ubd_cave.ubdmap"
        )

    def test_flat_only_after_option(self):
        self.assertClean(in_step("run with --map flat"))
        self.assertOne(in_step("map_path = flat"), 3, "map", "flat")

    def test_sentence_period_stripped_from_map_value(self):
        self.assertClean(in_step("run with map_path = ubdev_testbed."))
        self.assertClean(in_step("run with --map flat."))
        self.assertOne(in_step("run with map_path = nomap."), 3, "map", "nomap")

    def test_value_of_periods_only_skipped(self):
        self.assertClean(in_step("map_path = ..."))

    def test_map_option_with_variable_skipped(self):
        self.assertClean(in_step("--map $PWD/x.map.ubd"))


class CommandTest(Base):
    def test_unknown_word(self):
        self.assertOne(in_step("type `/nope`"), 3, "command", "nope")

    def test_backslash_and_bang_prefixes(self):
        self.assertClean(in_step("`\\help` and `!help`"))
        self.assertOne(in_step("`!nope`"), 3, "command", "nope")

    def test_upper_case_name(self):
        self.assertClean(in_step("`/MAP ubd_cave`"))

    def test_force_and_vote_flags(self):
        self.assertClean(in_step("`/force bot`"))
        self.assertOne(in_step("`/vote bot`"), 3, "command", "bot")

    def test_setting_is_votable(self):
        self.assertClean(in_step("`/vote score_limit 1`"))

    def test_force_unknown(self):
        self.assertOne(in_step("`/force drop`"), 3, "command", "drop")

    def test_bare_force(self):
        self.assertClean(in_step("`/force` and `/vote`"))

    def test_paths_and_placeholders_no_commands(self):
        self.assertClean(in_step("`/home/dev` and `/<key>`"))

    def test_outside_backticks_not_checked(self):
        self.assertClean(in_step("type /nope"))

    def test_in_fence_not_checked(self):
        self.assertClean(HEAD + "  ```\n  `/nope`\n  ```\n")


class KeyTest(Base):
    def test_unknown_binding(self):
        self.assertOne(in_step("press bind_nope"), 3, "key", "bind_nope")

    def test_known_binding(self):
        self.assertClean(in_step("press bind_jet"))

    def test_function_keys(self):
        self.assertOne(in_step("press F8"), 3, "key", "F8")
        self.assertClean(in_step("press F5"))

    def test_function_key_in_quotes(self):
        self.assertClean(in_step('the label "F8 menu"'))

    def test_binding_in_fence_not_checked(self):
        self.assertClean(HEAD + "  ```\n  bind_nope = x\n  ```\n")


class RelativeTest(Base):
    def test_each_phrase_mixed_case(self):
        for phrase in [
            "As Before",
            "THAN before",
            "Previous Build",
            "before This Plan",
            "Before this CHANGE",
        ]:
            with self.subTest(phrase=phrase):
                self.assertOne(in_step("stronger " + phrase), 3, "relative", phrase)

    def test_absolute_before(self):
        self.assertClean(in_step("before the countdown"))


class CollapseAndOrderTest(Base):
    def test_same_finding_on_one_line_collapses(self):
        self.assertEqual(pairs(in_step("`/nope` `/nope`")), [(3, "command")])

    def test_same_finding_on_two_lines(self):
        self.assertEqual(
            pairs(in_step("`/nope`") + "  `/nope`\n"), [(3, "command"), (4, "command")]
        )

    def test_sorted_by_line(self):
        text = in_step("press F8") + "  `/nope`\n  see P-X-9\n  than before\n"
        lines = [line for line, _ in pairs(text)]
        self.assertEqual(lines, sorted(lines))
        self.assertEqual(len(lines), 4)


class MatchMapNamesTest(unittest.TestCase):
    NAMES = ["ubd_cave", "ubdev_cave_stress", "ubd_stalactite", "ubd_stalactite_s"]

    def test_empty_needle_all(self):
        self.assertEqual(playtest_check.match_map_names(self.NAMES, ""), self.NAMES)

    def test_exact_other_case_alone(self):
        self.assertEqual(
            list(playtest_check.match_map_names(self.NAMES, "UBD_Stalactite")),
            ["ubd_stalactite"],
        )

    def test_substring_in_input_order(self):
        self.assertEqual(
            list(playtest_check.match_map_names(self.NAMES, "CAVE")),
            ["ubd_cave", "ubdev_cave_stress"],
        )

    def test_no_match(self):
        self.assertEqual(list(playtest_check.match_map_names(self.NAMES, "zzz")), [])


class ParseInternalMapListTest(unittest.TestCase):
    def test_rules(self):
        text = "# header\nubdev_a  # trailing\r\n\n  \t\nub dev b\nubdev_a\r\nubdev_c\n"
        self.assertEqual(
            list(playtest_check.parse_internal_map_list(text)), ["ubdev_a", "ub dev b", "ubdev_c"]
        )

    def test_empty(self):
        self.assertEqual(list(playtest_check.parse_internal_map_list("")), [])


GRAMMAR = """
inline constexpr std::array<CommandWord, 3> k_command_words{{
    {"map", BareUse::k_anyone, true, true, false, x, y},
    {"bot",
     BareUse::k_admin,
     true,
     false, true, x},
    {"help", BareUse::k_anyone, false, false, true, x, y},
}};
"""
SETTINGS = """
inline constexpr std::array<RuleSetting, 1> k_rule_settings{{
    {"score_limit", RuleSettingKind::k_int, 1, 2},
}};
"""


class ParseCommandTableTest(unittest.TestCase):
    def test_rows_and_flags(self):
        cmds = playtest_check.parse_command_table(GRAMMAR, SETTINGS)
        flags = {n: (c.forcible, c.votable) for n, c in cmds.items()}
        self.assertEqual(
            flags,
            {
                "map": (True, True),
                "bot": (True, False),
                "help": (False, False),
                "score_limit": (True, True),
            },
        )

    def test_missing_declaration(self):
        with self.assertRaisesRegex(ValueError, "k_rule_settings"):
            playtest_check.parse_command_table(GRAMMAR, "")
        with self.assertRaisesRegex(ValueError, "k_command_words"):
            playtest_check.parse_command_table("", SETTINGS)

    def test_count_mismatch(self):
        with self.assertRaisesRegex(ValueError, "k_command_words"):
            playtest_check.parse_command_table(GRAMMAR.replace(", 3>", ", 4>"), SETTINGS)
        with self.assertRaisesRegex(ValueError, "k_rule_settings"):
            playtest_check.parse_command_table(GRAMMAR, SETTINGS.replace(", 1>", ", 2>"))


class LoadCatalogTest(unittest.TestCase):
    TRACKED = [
        "maps/ubd_a_source/ubd_a.json",
        "maps/ubdev_x_source/ubdev_x.json",
        "maps/y.map.ubd",
        "maps/a_source/b.json",
    ]

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        files = {
            "configs/default.input.cfg": "# bind_old = x\n  # bind_c = y\nbind_jet = space\n"
            "bind_menu=F3\n",
            "docs/KEYS.md": "F5 toggles.\n",
            "src/unbound/world/command_grammar.hpp": GRAMMAR,
            "unbound/game/rule_settings.hpp": SETTINGS,
            "maps/internal_maps.txt": "ubdev_x\n",
        }
        for rel, content in files.items():
            p = self.root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(content)

    def tearDown(self):
        self._tmp.cleanup()

    def load(self):
        return playtest_check.load_catalog(self.root, self.TRACKED, [KNOWN_ISSUE])

    def test_catalog(self):
        cat = self.load()
        self.assertEqual(tuple(cat.map_stems), ("ubd_a", "ubdev_x"))
        self.assertEqual(set(cat.internal_maps), {"ubdev_x"})
        self.assertEqual(set(cat.input_keys), {"bind_jet", "bind_menu"})
        self.assertLessEqual({"F3", "F5"}, set(cat.function_keys))
        self.assertIn(KNOWN_ISSUE, cat.issue_ids)
        self.assertTrue(cat.commands["bot"].forcible)
        self.assertFalse(cat.commands["bot"].votable)
        self.assertIn("score_limit", cat.commands)

    def test_missing_internal_list(self):
        (self.root / "maps/internal_maps.txt").unlink()
        self.assertEqual(set(self.load().internal_maps), set())

    def test_missing_required_file(self):
        (self.root / "docs/KEYS.md").unlink()
        with self.assertRaises(FileNotFoundError):
            self.load()


BROKEN = """Preamble names P-Z-99.
## X First
- P-X-1 Open `/nope` in chat.
  Then P-X-7 applies.
  Read ISSUE 26-01-02-03.
  Edit `tools/a/x.sh`.
- P-X-2 Bring up `/force map nomap`.
  Hold bind_nope.
  Light stronger than before.
stray line
## X Again
- P-Q-1 Fly.
  ```
  tools/a/y.sh
  ```
"""

FIXED = """Preamble names P-Z-99.
## X First
- P-X-1 Open `/help` in chat.
  Then P-X-2 applies.
  Read ISSUE 26-01-02-01.
  Edit `tools/a/x.sh`.
- P-X-2 Bring up `/force map ubd_drop`.
  Hold bind_jet.
  Light visibly stronger.
  indented line
## Y Again
- P-Y-1 Fly.
  ```
  tools/a/x.sh
  ```
"""


class SmokeTest(unittest.TestCase):
    def test_one_violation_of_each_kind(self):
        self.assertEqual(
            sorted(pairs(BROKEN)),
            [
                (3, "command"),
                (4, "reference"),
                (5, "issue"),
                (7, "map"),
                (8, "key"),
                (9, "relative"),
                (10, "layout"),
                (11, "heading"),
                (12, "step"),
                (14, "path"),
            ],
        )

    def test_fixed_text_clean(self):
        self.assertEqual(findings(FIXED), [])


if __name__ == "__main__":
    unittest.main()
