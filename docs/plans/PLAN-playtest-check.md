# PLAN-playtest-check: a PLAYTEST.md pass in the merge gate's `check_docs_refs.py`

Status: ready
Pair: low (Python only, two coder files, no sim, wire, thread or C++ change; every rule below is written out)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-1 "PLAYTEST check"; findings in `docs/reports/2026-12-11-playtest-triage.md` (section 2 items 5 and 7, section 5 O1, O2 and the same-day follow-up).
Concept sources: none (tooling; no `guidance/` row is touched).
Base: `547e739`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`docs/PLAYTEST.md` rots mechanically: steps name maps that went internal, keys that moved (F8 spectate), commands that never existed (`/kill`), personal config files, retired step IDs and expectations "than before".
The merge gate already runs `python3 scripts/check_docs_refs.py --check`; this plan adds a pass over `docs/PLAYTEST.md` to it, so every merge keeps the file's names valid and its expectations absolute, which is the "Setup that runs" and "Absolute expectations" rules of `docs/ORCHESTRATION.md` ("PLAYTEST.md") made checkable.
No new gate command and no CLAUDE.md change.

## Scope

- In:
  - A new leaf module `scripts/playtest_check.py`: a pure pass `check_playtest(text, catalog)` and the tree reader `load_catalog(...)` that builds its name catalogue (issue IDs, tracked files, map catalogue, internal maps, input keys, function keys, chat command words).
  - `scripts/check_docs_refs.py` runs the pass over `docs/PLAYTEST.md` in every run (so `--check` fails on a finding), and gains `--playtest PATH` to run the pass alone over any file.
  - The ten finding kinds of "Design", each an error with file and line.
- Out (follow-ups, see the end):
  - Editing `docs/PLAYTEST.md`: the coder never touches it; the cleanup is the orchestrator's (see "Sequencing", step 3).
  - Config keys in `` `key = value` `` (map-JSON and HUD-element fields share the shape; 17 false keys on the current file), `./play` flags, mode names after `/mode`, map names in prose ("on `drop`"), judge and decide questions without an issue link, commit hashes in setups.
  - Any C++ change (the command tables are read as text; no comment is added to their headers).

## Current state

- `scripts/check_docs_refs.py` (read for this plan): `tracked_sources()` runs `git ls-files` and yields code, BUILD, script and config files; for each line it checks `ISSUE <YY-MM-DD>-<NN>` links against `docs/issues/` and the `FORBIDDEN` history pattern (`PLAN-[a-z]`, `docs/plans`, `csvs/`, `guidance/`, `ISSUES.md`, `STATUS.md`, `PLAYTEST\.md`, `20\d\d-\d\d-\d\d`); `issue_ids(errors)` reads the file names of `docs/issues/` (filesystem, not git) and returns `{id: file name}`; `SKIP = {'scripts/check_docs_refs.py'}`; `--check` exits 1 on any error, `--orphans` lists unlinked issues. It reads no Markdown today.
- The gate runs it in four places: the orchestrator after every merge (`.claude/agents/orchestrator.md`), `coder_low` before its report, the coder and reviewer contracts (`.claude/skills/coder-contract/SKILL.md`, `.claude/skills/reviewer-contract/SKILL.md`).
- `scripts/BUILD.bazel` holds two `py_test`s (`depgraph_test`, `unused_deps_test`) over pure script cores, `legacy_create_init = False`, the test adding its own directory to `sys.path` (`scripts/unused_deps_test.py`). `rules_python` 2.3.2 (`MODULE.bazel`).
- `docs/PLAYTEST.md` at `547e739`: 843 steps `- P-<AREA>-<NN> ...` at column 0 under 19 headings `## <AREA> <title>` (MOV, WPN, ARM, REN, HUD, VIS, COLOR, MERC, AUD, VGS, NET, MOD, REP, FUNNEL, SHELL, CFG, MAP, PERF, WIN); each heading may be followed by a `Settings:` or `Build first:` line before its first step; bullets and numbered sub-steps are indented; four fenced `sh` blocks sit indented inside REP steps; lines 1 to 4 are the file preamble (it names `P-MOV-03` as an example). MERC already has its own heading (the triage follow-up did O2).
- Chat command table: `k_command_words` in `src/unbound/world/command_grammar.hpp`, `std::array<CommandWord, 23>`, rows `{"<name>", BareUse::k_<who>, <forcible>, <votable>, <listed>, ...}`; preambles `vote`, `force` (`k_command_preambles`). Rule settings are command words of their own ("a setting key is a command word"): `k_rule_settings` in `unbound/game/rule_settings.hpp`, `std::array<RuleSetting, 16>`, rows `{"<key>", RuleSettingKind::k_<kind>, <min>, <max>}`; `docs/KEYS.md` ("settings: /vote|/force <setting> <value>") and `server/chat_commands.hpp` say both preambles take a setting.
- Command line syntax (`src/unbound/world/chat_command.hpp`): `isChatCommand` = after leading whitespace one of `/`, `\`, `!` directly followed by an ASCII letter; `parseChatCommand` lower-cases the name and splits arguments on whitespace. Map arguments resolve through `matchMapNames(names, needle)`: empty needle gives all names; a name equal to the needle ignoring ASCII case wins alone; else every name containing it (ASCII case-insensitive), in input order. `/map <map> [<mode>]` and `/mode <mode> [<map>]` match over the listed maps (`CommandContext::map_names` = `MapCatalog::listed`); `/dev_test_map <map>` matches over all maps (`all_map_names`); a unique match changes the map, several answer "matches: ...", none "no map matches" (`server/chat_commands.hpp`).
- Map catalogue: `maps/*.map.ubd` are build outputs and git-ignored (`.gitignore` `/maps/*.map.ubd`); `maps/maps.bzl` `maps_sources()` declares a map `<stem>` for every `maps/<stem>_source/<stem>.json`, and the hand-declared maps of `maps/BUILD.bazel` follow the same layout: 40 tracked manifests at `547e739`, which is the set a fresh `bazel build //...` makes. At run time `resolveRuntimePath` finds them in the runfiles tree (`src/unbound/platform/paths.hpp`). `maps/internal_maps.txt` lists 9 internal stems and says they are "reachable through the server config (map_path) and /dev_test_map"; its grammar is `parseInternalMapList` (`src/unbound/world/map_catalog.hpp`: `#` starts a comment, the rest trimmed of ASCII whitespace, empty skipped, duplicates dropped, first-occurrence order).
- `--map <v>` (scene tools, `route_search`) and `map_path = <v>` (server config) resolve through `mapFilePath(v)` (`unbound/common/file_kinds.hpp`): `v` ending in `.map.ubd` is a path as-is, else `maps/<v>.map.ubd`, an exact stem; scene tools also take `flat` (`tools/scene_viewer/scene_script.hpp`).
- Keys: `configs/default.input.cfg` holds every `bind_*` field once (pinned by `src/unbound/config/default_config_files_test.cc`); `docs/KEYS.md` names the function keys F1, F2, F3, F5, F6, F7, F9, F10, F11 (F4, F8, F12 nowhere).
- Issues: no `docs/issues/` file is about this check; the plan closes none.

What the current file would report, counted with `grep` on the working tree at `547e739` (the planner session could not execute Python; these are estimates, the reviewer recounts with the real pass): about 150 findings. relative about 90 lines; layout about 14 unindented numbered sub-steps under MAP steps (e.g. "1. Fly round each base:"); key 13 (F8 eleven times, F4 once, `bind_spawn_now` once); path about 12 (`configs/foo.graphics.cfg`, `configs/me.input.cfg`, `configs/mine.graphics.cfg`, `configs/probe.game.cfg`, `configs/stemtest.server.cfg`, `maps/scratch_source`, `maps/ubd_cave.ubdmap`, `unbound/README.txt`, `unbound/configs/`, `unbound/maps/`, `configs/tumi.game.cfg`, `configs/tumi.graphics.cfg`); command 10 (`/kill` 4, `/info` 3, `/vote drop ffa`, `/vote skatepark`, `/force rabbit`); map 10 (`/force map ubd_tutorial` 3, `/force map ubdev_rolling_hills` 3, `/force map ubdev_carve_slope`, `/dev_test_map cave` 2 (ambiguous: `ubd_cave`, `ubdev_cave_stress`), `map_path = maps/ubd_cave.ubdmap`); reference 6 (P-NET-72, -73 via "P-NET-72/73", -74, -75, -76, -90, all in "folds ..." notes); issue 0; step 0; heading 0.

## Design

### Decisions

1. **The pass lives in a new leaf module** `scripts/playtest_check.py`, imported by `check_docs_refs.py` (same directory; a script's own directory is on `sys.path`). The gate command stays `python3 scripts/check_docs_refs.py --check`.
2. **The chat command list is read from the C++ tables as text**: the rows of `k_command_words` and `k_rule_settings`, each count checked against the `std::array<..., N>` size of its declaration. A count mismatch or a missing declaration is an error of the gate ("cannot read ..."), so a reformatted or renamed table fails loudly instead of passing silently. No generated list file, no Bazel in the gate.
3. **The map catalogue is the set of tracked manifests** `maps/<stem>_source/<stem>.json` (what a fresh checkout builds), not the `maps/*.map.ubd` files in a working tree, which are git-ignored and may be stale.
4. **`--map` and `map_path` may name internal maps.** The runway's "never one in `internal_maps.txt`" contradicts `maps/internal_maps.txt` itself ("reachable through the server config (map_path)") and the tools, which take any stem; the check asks only that the value names a map a fresh checkout builds.
5. **`/dev_test_map <x>` must resolve to exactly one map, and it must be internal** (runway); a listed map goes through `/force map`.
6. **Paths exist when they are git-tracked** (a fresh checkout), with directories as prefixes of tracked files. Only tokens whose first component is a tracked top-level directory are paths, so `generated/`, `replays/`, `screenshots/`, `bazel-bin/`, `dist-out/`, `$TMPDIR/...`, `~/...` and `./play` are never checked. A token holding `<`, `>`, `*`, `{`, `}` or `$` is a placeholder or glob and is skipped. `configs/active.cfg` is exempt (the game writes it at first start). A file the step itself creates, or one inside an archive, is written with a `<...>` part (`configs/<new>.graphics.cfg`, `<zip>/unbound/README.txt`): that is the convention the cleanup applies.
7. **Chat commands are checked in backtick spans only.** Prose slashes ("m/s", "and/or", "/ma" as a typed prefix) are too noisy; setups write commands in backticks. A span whose first word contains a second `/` (`/home/dev`) is a path, not a command. Web-page paths of the configure page (`/info`) are written as "the info page" or as a full URL.
8. **Keys**: every `bind_*` word must be a key of `configs/default.input.cfg`; every function-key word `F<n>` outside double-quoted text must appear as a word in `docs/KEYS.md` or `configs/default.input.cfg`. Letters and digits are not checkable by name (every letter is some key); a key whose meaning moved (N to L) stays the merge rule's job.
9. **Step references in the file preamble** (lines before the first `## ` heading) are not checked, so the "e.g. `P-MOV-03`" example never breaks the gate; every other check applies to the preamble.
10. **The gate goes live at the merge**, with no flag and no baseline file: the orchestrator cleans `docs/PLAYTEST.md` on `main` from the branch's findings before merging (Sequencing step 3). In the branch itself `--check` is red only with `docs/PLAYTEST.md:` lines, by design.

### The rules (contract of `check_playtest`)

The text is read line by line, numbered from 1. A line whose stripped text starts with three backticks toggles a fenced block; the fence lines and the lines inside a fence are "code lines". Backtick spans are the pieces at odd indexes (1, 3, ...) of ``line.split('`')`` for a non-code line; when the line holds an odd number of backticks, the last piece is not a span. Each finding is `(line, kind, message)`; the message contains the offending token verbatim; identical findings collapse to one.
In the table, `\|` inside a regular expression or a character list is the Markdown escape of a plain `|`; the regular expressions are Python `re` syntax, matched with `re.search`/`re.finditer` per line (the `relative` one with `re.IGNORECASE`).

| Kind | Rule | Applies to |
|---|---|---|
| `heading` | A line starting `## ` whose first word is not `[A-Z]+`, or whose first word an earlier `## ` heading already used. Either way the line opens a section whose area is its first word. | non-code lines |
| `step` | A step line is `^- (P-([A-Z]+)-(\d+)) ` (column 0). Its ID occurs on no earlier step line; its area equals the first word of the nearest `## ` heading above; a step line before any heading is a finding. | non-code lines |
| `layout` | A column-0 line starting `- ` that is not a step line; and, after the first step line of a section (until the next `## `), a non-blank line that is not a step line and does not start with whitespace. | non-code lines |
| `reference` | Every match of `(?<![\w-])P-([A-Z]+)-(\d+)((?:/\d+)*)(?!\w)` names the step `P-<A>-<N>`, and each `/<M>` continuation names `P-<A>-<M>`; each must be a step line's ID somewhere in the text. | lines after the first `## ` heading |
| `issue` | Every match of `(?<![\d-])\d\d-\d\d-\d\d-\d\d(?![\d-])` is in `catalog.issue_ids`. | all lines |
| `path` | A token matching `` (?<![^\s`("'=\[])(?:\./)?(<top>)/[^\s`"'()\[\],;]* ``, where `<top>` is a first component of a tracked file that has a `/`, not starting with `.`; the token is the match without its optional leading `./`; strip trailing `.` and `:`, then a trailing `:<digits>` line suffix, then a trailing `/`. Skipped when it contains any of `<>*{}$` or equals `configs/active.cfg`. Valid when it is a tracked file, a proper directory prefix of one, or `maps/<stem>.map.ubd` with `<stem>` in `catalog.map_stems`. Bazel labels: every match of `(?<![\w@/:])//([A-Za-z0-9_/.-]*)`: the package is the group with a trailing `/...` and `/` removed; valid when `<package>/BUILD.bazel` or `<package>/BUILD` (root: `BUILD.bazel` or `BUILD`) is tracked. | all lines |
| `map` | In a command span (see `command`) after preamble removal: `map` takes its 1st argument, `mode` its 2nd (when present), `dev_test_map` its 1st. An argument holding any of `<>[]\|` is skipped. `map`/`mode`: `match_map_names(listed, arg)` must give exactly one stem, `listed` = `catalog.map_stems` minus `catalog.internal_maps` in catalogue order; none with exactly one internal match is the finding "internal map, use /dev_test_map"; several name them. `dev_test_map`: `match_map_names(map_stems, arg)` must give exactly one stem and it must be internal. And on every line: each match of `` (?:--map\|map_path)(?:\s*=\s*\|\s+)([^\s`,;)]+) `` whose value holds none of `<>$*`: `flat` after `--map` is valid; otherwise `p` = the value if it ends in `.map.ubd` else `maps/<value>.map.ubd`, minus a leading `./`; valid when `p` is `maps/<stem>.map.ubd` with `<stem>` in `map_stems`, or `p` is a tracked file. | command spans; all lines for `--map`/`map_path` |
| `command` | A command span is a backtick span whose stripped text starts with `/`, `\` or `!` followed by an ASCII letter and whose first word has no other `/`. Its words are split on whitespace; the name is the first word without its prefix, lower-cased. When the name is `vote` or `force` and a second word follows: that word (lower-cased) must be a `catalog.commands` entry with `votable` (after `vote`) or `forcible` (after `force`) set, and it becomes the name with the remaining words as arguments. Otherwise the name must be a `catalog.commands` key; a bare `vote` or `force` is valid. | non-code lines |
| `key` | Every `\bbind_[a-z0-9_]*[a-z0-9]\b` is in `catalog.input_keys`. Every `\bF\d{1,2}\b` outside `"..."` pairs on the line is in `catalog.function_keys`. | non-code lines |
| `relative` | Every case-insensitive `\b(as before\|than before\|previous build\|before this plan\|before this change)\b`. | all lines |

Rule-setting keys are `catalog.commands` entries with `forcible` and `votable` set (both preambles take a setting).
A finding list for a text with no violations is empty; findings are sorted by `(line, kind, message)`.

### Files

- `scripts/playtest_check.py` (new, coder): the API below; standard library only (`re`, `dataclasses`, `pathlib`, `typing`); Python 3.10 syntax at most; docstrings that quote regular expressions are raw strings (`r"""..."""`).
- `scripts/check_docs_refs.py` (changed, coder):
  - one `git ls-files` call feeds both `tracked_sources()` and `load_catalog`;
  - every run appends the pass's findings over `ROOT/docs/PLAYTEST.md` (skipped when the file does not exist) to `errors`, printed as `docs/PLAYTEST.md:<line>: <kind>: <message>`;
  - `--playtest PATH` runs the pass alone over `PATH` (relative to the current directory) with the catalogue of the script's own tree, prints `<PATH as given>:<line>: <kind>: <message>`, and none of the other checks; an unreadable `PATH` prints `<PATH>: cannot read` as an error;
  - a `ValueError` from `load_catalog` becomes one error line (its message) and the pass is skipped;
  - `SKIP` gains `scripts/playtest_check.py` and `scripts/playtest_check_test.py` (both name `PLAYTEST.md`, which the history pattern forbids elsewhere);
  - the module docstring lists the new pass and `--playtest PATH`;
  - `--check` and `--orphans` keep their meaning: exit 1 under `--check` when any error line was printed.
- `scripts/playtest_check_test.py` and its `py_test` block in `scripts/BUILD.bazel` (new, tester), shaped like `unused_deps_test`.

Run time: the pass is regular expressions over a 660 KB file and one `git ls-files`; the whole `check_docs_refs.py --check` stays under 5 s on the repo.

### Public API sketch

```python
"""The PLAYTEST.md pass of check_docs_refs.py: names a step uses must exist, expectations must be absolute.

The rule table of the plan is this module's contract; check_playtest's docstring restates it in full
(kinds, regular expressions, scopes, exemptions)."""

@dataclass(frozen=True)
class CommandWord:
    """One chat command word: a k_command_words row or a k_rule_settings key.
    forcible: valid after /force; votable: valid after /vote. A rule-setting key has both set."""
    name: str
    forcible: bool
    votable: bool

@dataclass(frozen=True)
class Catalog:
    """Every name the pass checks against. Built by load_catalog; tests build it directly.
    issue_ids: 'YY-MM-DD-NN' ids of docs/issues/.
    tracked_files: repo-relative '/'-separated paths of tracked files (no directories; the pass derives
      directory prefixes and the top-level directory set from them).
    map_stems: the map catalogue in ascending order.
    internal_maps: the internal stems (a subset or not of map_stems; an internal name that is no stem has no effect).
    input_keys: the keys of configs/default.input.cfg.
    function_keys: the F<n> words of docs/KEYS.md and configs/default.input.cfg.
    commands: CommandWord by lower-case name."""
    issue_ids: frozenset[str]
    tracked_files: frozenset[str]
    map_stems: tuple[str, ...]
    internal_maps: frozenset[str]
    input_keys: frozenset[str]
    function_keys: frozenset[str]
    commands: Mapping[str, CommandWord]

@dataclass(frozen=True, order=True)
class Finding:
    """One violation. line: 1-based line number in the checked text. kind: one of 'heading', 'step',
    'layout', 'reference', 'issue', 'path', 'map', 'command', 'key', 'relative'. message: free text
    that contains the offending token verbatim (the step ID, issue id, path, map argument, command
    word, key name or phrase as written)."""
    line: int
    kind: str
    message: str

def check_playtest(text: str, catalog: Catalog) -> list[Finding]:
    """The findings of the PLAYTEST rules over `text`, sorted by (line, kind, message), identical
    findings collapsed. Pure. Empty for a text that breaks no rule (an empty text included).
    \detail <the rule table of the plan, verbatim, with the fenced-block and backtick-span
    definitions and decisions 6, 7 and 9 as exemptions>"""

def match_map_names(names: Sequence[str], needle: str) -> list[str]:
    """The names a chat command's map argument matches; mirrors matchMapNames
    (src/unbound/world/chat_command.hpp). Pure.
    Empty needle: all names, in input order. A name equal to the needle ignoring ASCII case: that
    name alone (first such name), even when it is a substring of others. Else every name containing
    the needle ignoring ASCII case, in input order; none gives []."""

def parse_internal_map_list(text: str) -> list[str]:
    """The stems of an internal-maps manifest; mirrors parseInternalMapList
    (src/unbound/world/map_catalog.hpp). Pure.
    Lines end at '\n'; '#' and everything after it is a comment; the rest is trimmed of ASCII
    whitespace (space, \t, \r, \v, \f); an empty remainder is skipped; duplicates dropped,
    first-occurrence order kept."""

def parse_command_table(grammar_text: str, settings_text: str) -> dict[str, CommandWord]:
    """The chat command words from the texts of command_grammar.hpp and rule_settings.hpp. Pure.
    Rows of k_command_words: '{"<name>", BareUse::<id>, <bool>, <bool>, <bool>' with any whitespace
    (newlines included) between tokens; the first bool is forcible, the second votable. Rows of
    k_rule_settings: '{"<key>", RuleSettingKind::<id>,'; each gives forcible=votable=True.
    Rows are read only between a declaration 'std::array<CommandWord, N> k_command_words' (resp.
    'std::array<RuleSetting, N> k_rule_settings') and the next '}};'.
    Raises ValueError naming the table when its declaration is missing or the rows read differ in
    number from N."""

def load_catalog(root: Path, tracked_files: Iterable[str], issue_ids: Iterable[str]) -> Catalog:
    """The catalogue of the tree at `root`. Reads files under root only; runs no git and no Bazel.
    map_stems: the sorted stems S with 'maps/S_source/S.json' in tracked_files.
    internal_maps: parse_internal_map_list(root/maps/internal_maps.txt); a missing file gives none.
    input_keys: the text before the first '=' (stripped) of every line of
      root/configs/default.input.cfg that holds '=' and does not start with '#' after leading space.
    function_keys: every \bF\d{1,2}\b word of root/docs/KEYS.md and root/configs/default.input.cfg.
    commands: parse_command_table(root/src/unbound/world/command_grammar.hpp,
      root/unbound/game/rule_settings.hpp).
    \pre root/configs/default.input.cfg, root/docs/KEYS.md and both table headers exist
      (FileNotFoundError otherwise).
    Raises ValueError from parse_command_table."""
```

### Blast radius

- No C++ header changes, so no Bazel target is invalidated by the coder's files: `scripts/playtest_check.py` and `scripts/check_docs_refs.py` are in no Bazel target; the tester's `//scripts:playtest_check_test` is a leaf `py_test` with no reverse dependencies.
- The pass reads `src/unbound/world/command_grammar.hpp` and `unbound/game/rule_settings.hpp` as text: from now on, a change to the shape of their table rows fails the gate with a "cannot read" line until the parser follows. This is the intended coupling (decision 2).
- Size: 2 coder files (1 new, 1 changed), 2 tester files, 1 module (`scripts/`), about 40 to 60 coder turns.

### Derived data

- None of the game's derived data (hold tables, layouts, baked maps, kernel hash, snapshot version) is touched.
- `docs/PLAYTEST.md` must be cleaned before the merge (Sequencing step 3).
- Orchestrator-owned docs at merge: `docs/MAP.md` (the `scripts/` list gains `playtest_check.py`), `docs/ORCHESTRATION.md` ("Knowledge conventions": the check also runs a PLAYTEST pass; "PLAYTEST.md" bullet "Setup that runs": `check_docs_refs.py --check` checks its mechanical half), the runway's "State".

## Acceptance criteria

1. On the branch, `python3 scripts/check_docs_refs.py --check` prints no line that does not start with `docs/PLAYTEST.md:`, and every line it prints has the shape `docs/PLAYTEST.md:<n>: <kind>: <message>` with `<kind>` from the ten kinds.
2. On the branch with `docs/PLAYTEST.md` as at `547e739`, the output holds at least: a `reference` finding naming `P-NET-90`, one naming `P-NET-73`; a `command` finding for `/kill` and one for `/info`; `map` findings for `/force map ubd_tutorial` and `/dev_test_map cave`; `key` findings for `F8` and `bind_spawn_now`; a `path` finding for `configs/tumi.game.cfg`; a `layout` finding on the line `1. Fly round each base:`; a `relative` finding on the P-MOV-23 bullet "light visibly stronger than before". (A finding the orchestrator has already fixed on `main` meanwhile may be absent; its token is then absent from the file too.)
3. On the same file, no finding names: `P-MOV-03` (preamble), `/force map ubd_stalactite` (an exact name wins over `ubd_stalactite_s`), `/dev_test_map testbed`, `/vote map drop`, `` `/score_limit` ``, `map_path = ubdev_rolling_hills`, `maps/ubd_skatepark.map.ubd`, `--map $PWD/bazel-bin/maps/ubdev_rolling_hills.map.ubd`, `//tools/route_search:route_search`, `configs/active.cfg`, a `generated/` path, an issue id with a file in `docs/issues/`, `F5`, `/home/dev`.
4. `python3 scripts/check_docs_refs.py --check --playtest <file>` prints only `<file>:` lines, exits 1 when it printed any and 0 on a file without findings; without `--check` it exits 0.
5. With `k_command_words`' declared size edited to a wrong number in a scratch copy of the tree, `check_docs_refs.py --check` prints one error line naming `k_command_words` and exits 1 (the reviewer checks it in a throwaway worktree; it is also the tester's `parse_command_table` case).
6. `python3 scripts/check_docs_refs.py --check` runs under 5 s on the repo; it starts no Bazel and makes no network access.
7. `scripts/playtest_check.py` imports only the standard library; `bazel test //scripts:all` passes.
8. The coder's diff touches only `scripts/playtest_check.py` and `scripts/check_docs_refs.py` (plus the tester's two files); `docs/PLAYTEST.md` is unchanged in the branch.

## Test contract

Tests are unit tests of the pure functions with hand-built `Catalog`s and texts; no git, no repo files. A small catalogue for the cases: maps `ubd_cave`, `ubd_drop`, `ubdev_cave_stress`, `ubdev_testbed`, `ubd_stalactite`, `ubd_stalactite_s` with internal `ubdev_cave_stress`, `ubdev_testbed`; commands `map` (forcible, votable), `mode` (forcible, votable), `bot` (forcible only), `ready` (forcible only), `help` (neither), `dev_test_map` (forcible only), a setting `score_limit` (both); input keys `bind_jet`; function keys `F3`, `F5`; one issue id; a tracked file set with `tools/a/BUILD.bazel`, `tools/a/x.sh`, `configs/default.input.cfg`.

- `check_playtest`, per kind; assert on `(line, kind)` and that the message contains the token, never on message wording:
  - `heading`: lowercase first word; a repeated area; a valid heading gives nothing.
  - `step`: a duplicate ID (finding on the second line); a step under another area's heading; a step before any heading; a step whose area matches gives nothing.
  - `layout`: a column-0 `- ` bullet that is no step; an unindented line after a step; an unindented `Settings:` line between the heading and the first step gives nothing; blank lines and indented lines inside a step give nothing; an indented fenced block inside a step gives nothing.
  - `reference`: an unknown ID; `P-X-1/2` where step 1 exists and 2 does not (one finding, naming `P-X-2`); a reference to a step defined later in the text gives nothing; an unknown ID in the preamble gives nothing.
  - `issue`: unknown id; known id; a date `2026-12-11` gives nothing.
  - `path`: an untracked file under a tracked top dir; a tracked file; a directory prefix with and without trailing `/`; a `:<line>` suffix and trailing punctuation stripped; `maps/<stem>.map.ubd` for a catalogue stem and for a non-stem; placeholders and globs (`<`, `*`, `{`, `$`) skipped; `configs/active.cfg` skipped; a path under an untracked top dir (`generated/x`) skipped; a token preceded by `/` or a word character (`bazel-bin/tools/a/y`, `$PWD/tools/a/y`) skipped; a path inside a fenced block checked; a label `//tools/a:x` valid, `//tools/missing:x` a finding, `//...` and `@repo//x:y` skipped.
  - `map`: `/force map ubd_stalactite` valid (the exact name beats `ubd_stalactite_s`); `/force map UBD_CAVE` valid (case ignored); `/force map stalactite` ambiguous (two listed matches); `/force map testbed` a finding (internal only); `/vote map drop` valid; `/force mode ctf ubd_drop` valid, `/force mode ctf nomap` a finding; `/dev_test_map testbed` valid, `/dev_test_map cave` a finding (two matches), `/dev_test_map ubd_drop` a finding (listed); `/force map <m>` skipped; `map_path = ubdev_testbed` valid (internal allowed), `map_path = maps/ubd_cave.ubdmap` a finding, `--map flat` valid, `map_path = flat` a finding, `--map $PWD/x.map.ubd` skipped.
  - `command`: unknown word; `\help` and `!help` prefixes; upper-case `/MAP x` read as `map`; `/force bot` valid, `/vote bot` a finding; `/vote score_limit 1` valid; `/force drop` a finding; bare `/force` valid; `/home/dev` and `/<key>` not commands; a command outside backticks not checked; a command inside a fenced block not checked.
  - `key`: unknown `bind_*`; known one; `F8` a finding, `F5` none; `F8` inside `"..."` none; `bind_*` inside a fenced block not checked.
  - `relative`: each of the five phrases, in mixed case; "before the countdown" gives nothing.
  - Collapsing: the same unknown command twice on one line gives one finding; on two lines, two.
  - Order: findings come sorted by line.
- `match_map_names`: empty needle (all, in order); exact match in other case (alone, even when a substring of another name); substring matches in input order; no match.
- `parse_internal_map_list`: comments, trailing `\r`, blank lines, inner spaces kept, duplicates dropped in first-occurrence order, empty text.
- `parse_command_table`: rows on one line and split over lines; forcible/votable read per row; settings both set; a missing declaration and a count mismatch raise `ValueError` whose message names the table.
- `load_catalog`: in a temporary directory with the four required files and a `maps/internal_maps.txt`: map stems from tracked manifests only (a `maps/x.map.ubd` path in `tracked_files` without manifest is no stem; a manifest `maps/a_source/b.json` is none either); a missing `internal_maps.txt` gives none; `#` lines of the input config give no key; a missing required file raises `FileNotFoundError`.
- Smoke: one text with two sections, a preamble and a fenced block that holds exactly one violation of each of the ten kinds on known lines gives exactly those ten `(line, kind)` pairs; the same text with the violations fixed gives `[]`.
- Not tested: the real `docs/PLAYTEST.md` (its content changes with every merge), the real tables' counts or names, message wording, run time.

## Playtest steps

None: the plan changes no game behaviour. It supersedes no step; the cleanup in Sequencing step 3 rewrites steps but retires none by itself.

## Sequencing

1. Coder: `scripts/playtest_check.py` with the API above, docstrings carrying the full contract (the rule table verbatim in `check_playtest`'s docstring). Builds on its own: nothing imports it yet.
2. Coder: `scripts/check_docs_refs.py` wiring (one `git ls-files`, the pass, `--playtest PATH`, `SKIP`, docstring). After this step `--check` in the branch prints only `docs/PLAYTEST.md:` lines (acceptance 1); that is expected and is not fixed by editing `docs/PLAYTEST.md`. The coder's report gives the count of findings per kind on the branch's `docs/PLAYTEST.md`. The Bazel suite is unaffected and stays green.
   The tester then adds `scripts/playtest_check_test.py` and its `py_test`; the reviewer checks acceptance 1 to 8.
3. Orchestrator, before `git merge` (this is how the gate goes live):
   1. From the main checkout: `python3 <coder worktree>/scripts/check_docs_refs.py --playtest docs/PLAYTEST.md` lists the findings on `main`'s file.
   2. Fix every finding in a docs commit on `main`: delete the "folds P-..." notes; rewrite relative expectations in absolute terms (or delete the bullet, or the step when nothing absolute is left); `/force map <internal>` becomes `/dev_test_map <stem>`; `/dev_test_map cave` becomes `/dev_test_map cave_stress` (the internal one) or `/force map ubd_cave`; `/kill` becomes the respawn key (K, `bind_respawn`); `/info` becomes "the info page"; `/vote drop ffa` and `/vote skatepark` become `/vote map ...`, `/force rabbit` becomes `/force mode rabbit`; F8 spectate becomes funnel digit 8; `bind_spawn_now` becomes `bind_respawn`; files a step creates or that sit in an archive get a `<...>` part; steps on `configs/tumi.*.cfg` name the player's own config file (`configs/<yours>.game.cfg`); unindented numbered sub-steps get indented under their step.
   3. Re-run step 3.1 until it prints nothing, then merge. The merge gate's `check_docs_refs.py --check` on `main` is now green and the pass is live for every later merge; a leftover from a `main` change between 3.2 and the merge is fixed in the merge's docs commit.
   4. Update `docs/MAP.md`, `docs/ORCHESTRATION.md` and the runway's "State" (see "Derived data").
   Until step 3 is done the branch is not merged, so `main` is never red; other plans can merge meanwhile (their files are disjoint), and step 3.1 is simply re-run.

Parallel: disjoint from every C++ plan and from PA-2 (`PLAN-scene-trace-expect.md` works in `tools/scene_viewer/`).

## Open questions

None.

## Out of scope / follow-ups

- Config keys in `` `key = value` `` against the `configs/default.*.cfg` keys, with an exemption for map-JSON and HUD-element fields (`anchor`, `shape`, `team`, ...): today 17 false keys, so it needs a field list first.
- `./play` flags against `src/unbound/app/cli_args.cpp` (e.g. `./play --host <m>` ignores the map; the client has no `--map`).
- Mode names after `/mode` and `/map <map> <mode>` against `commandModeNames()`.
- Judge and decide questions without an `ISSUE` link (about 67 lines): a rule would need the developer's pass over them (triage O3), not a mechanical cleanup.
- `configs/tester.server.cfg` sets `map_path = maps/arx_novena_ta.ubdmap`, which names no map file (untracked config, outside this check's file).

## Ready checklist (planner)

- [x] Every function in the API sketch has a docstring with its contract, and `\pre` where a precondition is real.
- [x] Every number has a source (counts from `grep` at `547e739`, marked as estimates), and every criterion was checked against the rules.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data listed.
- [x] No playtest steps; none superseded.
- [x] No playtest or issue IDs introduced; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (no C++); no include cycle.
- [x] Blast radius filled in; no shared header edited; 2 coder files.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
