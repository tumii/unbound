# PLAN-flag-events-4b-longest-pass-award: "Longest pass" in the CTF match summary

Status: ready (after PLAN-flag-events-4a-longest-pass-stat merges)
Pair: normal (one enum value whose exhaustive uses span five packages, one wire layout change with a replay version bump; every edit is small and literal)
Backlog source: docs/backlog/open-decisions-review.md, item 26-09-20-21 (a), developer (planning session): "record longest (hang time) pass (thrown and caught) for highlight stats". Part 4b of the flag-events series; part 4a records the highlight.
Concept sources: as part 4a.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A CTF map summary names the player who threw the longest completed pass and how long the flag hung in the air, next to the fastest grab and the quickest conversion.

## Scope

- In:
  - `AwardKind::k_longest_pass` and `k_award_kind_count`.
  - `pickAwards`' CTF candidates.
  - The summary message's highlight list (8 instead of 7).
  - The summary screen's label and value text.
  - `k_replay_format_version` 3 -> 4, because recorded summaries change layout.
- Out:
  - Pass awards in other modes (only CTF has flag awards).
  - A per-row pass column in the summary table.
  - Interceptions.
  - Any change to how the pass is measured (part 4a).

## Containment note

This plan touches five packages (`//unbound/state`, `rules`, `net`, `ui`, `replay`), above the usual three. The reason is one enum value: `AwardKind` is a data enum in `state`, and its exhaustive switches live in `rules/awards.cpp` and `ui/match_summary_layout.cpp`. Its wire bound is in `net/messages.cpp`, and the summary layout change forces the replay version. Splitting it would leave a tree where the new kind is emitted but cannot be named or decoded. Every edit is a handful of lines.

## Current state

- `unbound/state/match_stats.hpp`:
  - `enum class AwardKind : std::uint8_t { k_fastest_grab, k_slowest_grab, k_quickest_conversion, k_longest_conversion, k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_best_damage_window, k_best_accuracy, k_most_efficient, k_hardest_to_kill };`, "in display order".
  - `k_award_kind_count = 11` ("the wire decoder rejects bytes at or past it").
  - After part 4a, `MatchStatsRow::longest_pass` sits after `longest_conversion`.
- `src/unbound/rules/awards.hpp`/`.cpp` (`//src/unbound/rules:awards`, 73 dependents): `pickAwards(mode, rows)`.
  - CTF candidates: k_fastest_grab, k_slowest_grab, k_quickest_conversion, k_longest_conversion, k_longest_midair_kill, k_longest_midair_hit, k_most_midairs, k_best_damage_window.
  - Highlight kinds take the highlight's value with `moment` = the highlight. A kind qualifies when set; the largest wins (except slowest_grab and quickest_conversion); ties go to the earlier `moment.tick`, then the lower agent id.
  - `awards.cpp` maps each highlight kind to its `MatchStatsRow` field in a switch.
- `src/unbound/net/messages.hpp`/`.cpp` (`//src/unbound/net:messages`, 100 dependents): a summary row is its counts in declaration order, then "its seven highlights (u8 set, i64 value, i64 tick ns, u64 other)", then accuracy and role. `messages.cpp` `highlightsOf(MatchStatsRow&)` returns the seven pointers in declaration order, used by both encode and decode. An award is `u8 kind` (rejected when `>= k_award_kind_count`), agent, value and one highlight.
- `src/unbound/ui/match_summary_layout.cpp` (`//src/unbound/ui:match_summary_layout`, 28 dependents): `awardLabel` (e.g. "Longest conversion") and `awardValueText` (conversions via `conversionText(v)` from ns), both exhaustive switches over `AwardKind`.
- `src/unbound/replay/replay_format.hpp` (`//src/unbound/replay:format`, 120 dependents): `k_replay_format_version = 3`, "Rejects files of other builds; there is no backward-compat reader". Replays record `k_match_summary` (`replay/stream_memory.hpp`).

## Design

- `AwardKind` gains `k_longest_pass` right after `k_longest_conversion`, so the CTF flag awards stay together in display order; `k_award_kind_count` = 12. Later kinds shift by one byte value. That is fine because the replay version bump rejects old files, and live clients come from the same build.
- No new numbers. The value is ns, shown as seconds with one truncated decimal.

### Public API sketch

`unbound/state/match_stats.hpp`:

```cpp
enum class AwardKind : std::uint8_t {
    k_fastest_grab,
    k_slowest_grab,
    k_quickest_conversion,
    k_longest_conversion,
    k_longest_pass,
    k_longest_midair_kill,
    …
};
inline constexpr std::size_t k_award_kind_count = 12;
```

`src/unbound/rules/awards.hpp` `pickAwards` Doxygen: the CTF candidate list gains `k_longest_pass` after `k_longest_conversion`. The highlight-kinds bullet gains "longest_pass ns" with best = largest. `awards.cpp` maps `k_longest_pass` to `stats.longest_pass` and adds it to the CTF list in that position.

`src/unbound/net/messages.hpp`, the summary row layout sentence: "its eight highlights (fastest_grab, slowest_grab, quickest_conversion, longest_conversion, longest_pass, longest_midair_hit, longest_midair_kill, best_damage_window; each u8 set, i64 value, i64 tick ns, u64 other)". `messages.cpp` `highlightsOf` returns those eight in that order (`std::array<StatHighlight*, 8>`).

`src/unbound/ui/match_summary_layout.cpp`: `awardLabel(k_longest_pass)` = "Longest pass". `awardValueText` for `k_longest_pass` gives whole tenths of a second, truncated, as "<s>.<tenth> s": with `tenths = v / 100'000'000`, the text is `std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " s"`, e.g. 1 450 000 000 ns -> "1.4 s" and 0 -> "0.0 s". `conversionText`'s "m:ss.t" reads badly for a one-second pass. Any label or unit list in `match_summary_layout.hpp`'s Doxygen gains the same entry.

`src/unbound/replay/replay_format.hpp`: `k_replay_format_version = 4`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/state/match_stats.hpp` | `//unbound/state:match_stats` | 225 |
| `src/unbound/replay/replay_format.hpp` | `//src/unbound/replay:format` | 120 |
| `src/unbound/net/messages.hpp` (Doxygen) | `//src/unbound/net:messages` | 100 |
| `src/unbound/rules/awards.hpp` (Doxygen) | `//src/unbound/rules:awards` | 73 |
| `match_summary_layout.cpp` (no header change unless its Doxygen lists labels) | `//src/unbound/ui:match_summary_layout` | 28 |

Size: about 8 production files, five packages (see the containment note), about 40 coder turns.

### Derived data

- The replay format version goes 3 -> 4; old replay files are rejected, as for every format change.
- The kernel hash and snapshot are unchanged.
- Tests that pin seven highlights per row, or the byte value of an award kind after `k_longest_conversion`, are rewritten.

## Acceptance criteria

1. `pickAwards(k_ctf, rows)` gives a `k_longest_pass` award to the row with the largest set `longest_pass` (ties: earlier tick, then lower id), in AwardKind order between `k_longest_conversion` and `k_longest_midair_kill`. No row set: no such award. No other mode ever gives it.
2. A summary with a row whose `longest_pass` is set, and a `k_longest_pass` award, survives `encode`/`decode` unchanged. A kind byte of 12 or more is rejected.
3. The summary screen shows "Longest pass" with the hang time as "<s>.<tenth> s", at 1280x720 and 1920x1080, without clipping.
4. `k_replay_format_version` is 4.
5. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `pickAwards`:
  - CTF rows with `longest_pass` unset, set on one, set on two with different values, and equal values with different ticks.
  - Non-CTF mode with it set: no award.
  - Award order with every CTF kind present.
- Summary encode/decode: a row with all eight highlights set round-trips. An award of every kind, `k_longest_pass` included, round-trips. Kind byte 12 throws "net message: bad match summary".
- `awardLabel` and `awardValueText` for `k_longest_pass`: "Longest pass". Values 0 -> "0.0 s", 1 450 000 000 -> "1.4 s", 12 099 999 999 -> "12.0 s" (truncation, not rounding).
- Replay: a file written with version 3 in its header is rejected by the reader (existing rule, new constant).

Do not test: the screen's pixel layout beyond the existing layout tests' rules.

## Playtest steps

- Summary award: `./play --host` plus one `./play --connect 127.0.0.1` on the same team, plus a third player or bots on the other team; `game_mode = ctf`, `score_limit = 1`, map `drop`.
  - Throw the enemy flag to your teammate, who catches it in the air, then capture.
  - The map summary lists "Longest pass" with your name and a hang time of about the flight you saw. Check at 1280x720 and 1920x1080 that the line does not clip.
  - Restart, throw the flag straight up and catch it yourself: that also counts as a pass, so a long enough self pass wins the award.
  - Wrong: no award after a caught pass, the receiver named instead of the thrower, an award after a pickup from the ground.

## Sequencing

1. All edits in one commit. The enum, the switches, the wire and the version only build together.

After part 4a. Shares `state/match_stats.hpp` with 4a, so it runs after 4a merges, never beside it.

## Out of scope / follow-ups

- A pass column in the summary table, if the award alone is not enough.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every changed declaration and wire layout sentence is given literally.
- [x] No new numbers; the version bump has its rule (replay_format.hpp).
- [x] Every "Current state" claim cited from code (`AwardKind`, `pickAwards`, `highlightsOf`, `awardLabel`/`awardValueText`, `k_replay_format_version`, `stream_memory.hpp`).
- [x] Derived data listed (replay version).
- [x] No new dependency edge.
- [x] Blast radius filled in; five packages explained in the containment note.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
