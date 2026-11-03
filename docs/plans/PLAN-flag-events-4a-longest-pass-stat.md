# PLAN-flag-events-4a-longest-pass-stat: the match stats record each player's longest completed pass

Status: ready (after PLAN-flag-events-1-origin merges; meaningful once PLAN-flag-events-3-catch has landed, but builds and tests without it)
Pair: normal (a new rule in the pure match-stats fold plus one memory field; no sim, wire or threading change)
Backlog source: docs/backlog/open-decisions-review.md, item 26-09-20-21 (a), as the developer turned it (planning session): "record longest (hang time) pass (thrown and caught) for highlight stats". Asked which catches count, the developer chose "a teammate's catch of your throw", then widened it: "Self pass may also be longest pass (e.g. with re-spawn or throwing it up and catching it later)". So a pass is a flag thrown by A and caught in the air by A itself or a teammate of A, with hang time from the throw tick to the catch tick. An enemy's catch of the throw is an interception, not a pass.
Planner decision, recorded here: the pass is credited to the thrower's row (the passer), `other_agent` = the receiver, like a midair hit is credited to the shooter with the victim as `other_agent`.
Part 4a of the flag-events series. Part 4b (`PLAN-flag-events-4b-longest-pass-award.md`) turns this highlight into a summary award and carries it to clients.
Concept sources: `guidance/unbound - gametypes.csv`, roughball section, row ",passing & flag-drag,…" (the design names flag passing). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every completed flag pass is measured by how long the flag hung in the air, and each player's longest pass is a `StatHighlight` in the match and map tables. That makes it available to the summary awards in part 4b.

## Scope

- In:
  - `MatchStatsRow::longest_pass`.
  - `StatsMemory::flag_throws`.
  - The fold rule in `foldMatchStatsStep` step 4.
  - The merge in `foldMatchStatsRow`.
  - The memory clear in `clearStatsLivesAndWindows` and the prune in step 6.
- Out:
  - The award, the wire, the summary screen and the replay version (part 4b).
  - Catching itself (part 3).
  - Interceptions as a stat.
  - Passes that touch the ground.

## Current state

- `unbound/state/match_stats.hpp` (`//unbound/state:match_stats`, 225 dependents):
  - `MatchStatsRow` holds seven `StatHighlight`s (fastest_grab, slowest_grab, quickest_conversion, longest_conversion, longest_midair_hit, longest_midair_kill, best_damage_window) plus counts and accuracy.
  - `StatsMemory` holds `rounds`, `lives`, `flag_runs` (by flag index), `last_grab_by_team`, `last_grab_of_team` and `damage_windows`.
  - `MatchStatsTracker` is server-only.
- `src/unbound/rules/match_stats.hpp`/`.cpp` (`//src/unbound/rules:match_stats`, 71 dependents):
  - `foldMatchStatsStep(tracker, in)` with `StatsStepInputs in` (`before`, `after`, `events`, `match`).
  - Step 4 resolves each FlagEvent's flag index: the lowest index with `spawn.team_id == flag_team` whose state matches (grabbed: `after` holder == agent; captured/dropped/thrown: `before` holder == agent; returned: `after` k_home).
  - Step 6 prunes memory and resizes `flag_runs` to `in.after.flags.size()`.
  - `foldMatchStatsRow` merges rows; each highlight keeps the better one.
  - `clearStatsLivesAndWindows` empties the life records, damage windows and grab ticks; GameServer calls it whenever a live phase begins.
  - "Enemy" is defined on `in.match` via `teamOf`: different team ids, or both team 0.
- After part 1, `FlagEvent::origin` is k_air for a grab of a `k_flying` flag. After part 3, such grabs happen.
- `FlagLive::launches` (`unbound/state/flag.hpp`) counts the flag's launches. It rises by one at every launch (throw, drop, unearth, grapple pull) and never otherwise. A catch does not launch.

## Design

- Modules: `//unbound/state` (two fields and a struct) and `rules` (`match_stats`). No new target or dependency edge.
- Purity: the fold stays pure and deterministic (ordered containers, ticks as `TickPoint`).
- Numbers: none. The hang time is in ns, like a conversion.

### Public API sketch

`unbound/state/match_stats.hpp`:

```cpp
struct MatchStatsRow {
    …
    StatHighlight longest_conversion;
    StatHighlight longest_pass;  ///< longest completed pass this player threw: ns from the throw
                                 ///< to its catch in the air by a teammate or the thrower itself,
                                 ///< other = the receiver (the thrower's own id on a self pass)
    StatHighlight longest_midair_hit;
    …
};

/// \brief The last throw of one flag that a pass may still complete: who threw it, on which tick,
///   and the flag's `launches` count right after the throw (the flight it started).
struct FlagThrow {
    std::uint64_t thrower = 0;
    TickPoint tick = tickFromNanos(0);
    std::uint32_t launches = 0;
    [[nodiscard]] bool operator==(FlagThrow const&) const = default;
};

struct StatsMemory {
    …
    std::vector<std::optional<FlagThrow>> flag_throws;  ///< by WorldState::flags index
    …
};
```

The `MatchStatsRow` \detail's units line adds "pass hang times ns".

`src/unbound/rules/match_stats.hpp`, `foldMatchStatsStep` step 4 gains, after 4c:

```cpp
///      d. Passes, per event of flag i, after a-c: k_thrown by t sets `flag_throws[i] =
///         {t, current, in.after.flags[i].live.launches}`. A k_grabbed by g with origin k_air,
///         while `flag_throws[i]` is set, its `launches` equals `in.after.flags[i].live.launches`
///         (the same flight), and g is the thrower itself (a self pass: thrown up and caught, or
///         caught again after a respawn; the agent id survives death) or g and the thrower are on
///         the same team that is not team 0 (`teamOf` on `in.match`), is a completed pass: hang =
///         current - its tick (ns),
///         which replaces the thrower's longest_pass when unset or larger (tick = current,
///         other = g). Every k_grabbed, k_returned, k_captured and k_dropped of flag i then
///         clears `flag_throws[i]` (a k_thrown sets it, as above).
```

Step 6 gains "`flag_throws` resized to `in.after.flags.size()` (new entries empty)".

`foldMatchStatsRow`'s list of larger-wins highlights gains `longest_pass`. `clearStatsLivesAndWindows`' Doxygen and body also clear `flag_throws` (every entry reset to empty): "…and every remembered flag throw".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/state/match_stats.hpp` | `//unbound/state:match_stats` | 225 |
| `src/unbound/rules/match_stats.hpp` | `//src/unbound/rules:match_stats` | 71 |

The data header is edited in step 1 alone.

Size: 3 production files, two modules, about 35 coder turns.

### Derived data

- None. `MatchStatsTracker` is server-only and never serialized.
- The summary wire does not carry `longest_pass` until part 4b, which says so in its layout.

## Acceptance criteria

1. A throw by A caught in the air by teammate B sets A's `longest_pass` (both tables) to the hang time in ns, with `other_agent` B and the catch tick. A's own catch of its throw (thrown up, or after A respawned) does the same with `other_agent` A, on any team, team 0 included. A longer later pass replaces it; a shorter one does not.
2. No pass is recorded:
   - for a catch by an enemy (an interception reports `k_returned`, or another team's grab), or by a different agent when both are on team 0;
   - for a pickup from the ground (origin k_ground);
   - for a catch of a different flight of the same flag (`launches` differs, e.g. after landing and an unearth);
   - for a catch after any grab, return, capture or drop of that flag since the throw.
3. `foldMatchStatsRow` keeps the larger `longest_pass`. `clearStatsLivesAndWindows` forgets every remembered throw.
4. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`foldMatchStatsStep` (hand-built `before`/`after` worlds with flags, and `in.match` with teams; FlagEvents fed directly):
- Pass:
  1. Step 1: A (team 1) has `k_thrown` flag 0 (team 2's); `after.flags[0].live.launches` = n.
  2. Step k later: B (team 1) has `k_grabbed` origin k_air of flag 0, with `after` launches n.
  3. Result: A's `longest_pass` = (k - 1) ticks in ns, other B, tick = step k's.
- Same step: throw and catch in one step gives hang 0, set.
- Self pass: B == A (team 1, and again with A on team 0) -> A's `longest_pass` set with other A.
- Negative classes, one test each, no change: B on team 2 (any kind); A and B both on team 0 with B != A; origin k_ground; `launches` n + 1; a k_dropped of flag 0 between throw and catch.
- Two passes, longer then shorter: the longer stays. Shorter then longer: replaced.
- Tables: the match and map tables both get it.
- `foldMatchStatsRow`: unset into set, set into unset, larger wins.
- `clearStatsLivesAndWindows`: a remembered throw is gone, so the next catch is no pass.

Smoke (after part 3 has landed; until then the tester feeds events): a `GameServer` ctf match in live. A throws team 2's flag to teammate B, who catches it in the air. `matchStats().match.rows[A].longest_pass` is set with other B.

Do not test: exact tick counts beyond the constructed ones, team ids beyond the classes above.

## Playtest steps

None of its own; part 4b's summary award step covers it.

## Sequencing

1. `unbound/state/match_stats.hpp`: `FlagThrow`, `flag_throws`, `longest_pass` (after `longest_conversion`). Builds alone. Commit.
2. `rules/match_stats.hpp`/`.cpp`: step 4d, step 6, the merge and the clear. Commit.

After part 1 (needs `FlagEventOrigin::k_air`). Disjoint from parts 2 and 3 and may run beside them. Part 4b follows it.

## Out of scope / follow-ups

- Part 4b: the "Longest pass" award, the summary wire, the label and the replay version.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every new declaration has its doc; the fold rule is complete per input class.
- [x] No new numbers.
- [x] Every "Current state" claim cited from code (`state/match_stats.hpp`, `rules/match_stats.hpp` steps 4 and 6, `clearStatsLivesAndWindows`, `FlagLive::launches`).
- [x] Derived data listed (none).
- [x] No dependency change.
- [x] Blast radius filled in; the data header edited alone in step 1; 3 files, two modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
