# PLAN-ffa-summary-score: Score column on the end-of-match screen

Status: ready
Pair: normal
Backlog source: none; playtest report given by the developer in the planning session (11-11 series, `rabbit` preset): "holding the flag did not give any points on the final score board (was the usual FFA one)". Decided there: a Score column in every mode, always the last column; old replays are refused by version.
Concept sources: guidance/unbound - gametypes.csv row "tdm, general: [...] there is a flag, who holds it scores double" (the flag-in-a-kill-mode idea behind the `rabbit` preset); no deviation or under-playtest file touches it. guidance/unbound - menus.csv has no row for the summary screen's columns.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The end-of-match screen lists kills, deaths and damage, ordered by kills, in every non-CTF mode. In a free-for-all whose points come from carrying the flag (`rabbit`: 300 points, 1 per second carried, 10 per carrier kill, 0 per other kill) the winner can sit below a player with more kills and the points that decided the match are nowhere on the screen. Each summary row gets the player's score, shown as the last column in every mode, and a free-for-all table is ordered by it.

## Scope

- In:
  - `SummaryRow::score`, filled by the server, carried by `k_match_summary`.
  - A `Score` column, last in every mode's summary (tables and duel cards).
  - ffa tables ordered by score.
  - Replay format version 7 -> 8.
- Out:
  - The HUD score element (PLAN-ffa-score-hud, disjoint files, can run in parallel).
  - Any scoring rule, `buildSummaryRows`, awards, `GameServer::scoreboardScore`, the Tab board.
  - Row order in modes other than ffa. Column widths of `app/match_summary_screen.cpp` (it draws `layout.headers` generically with equal stretch columns; no edit expected).
  - A reader for version-7 replays (GUIDELINES: no back-compat readers).

## Current state

- `unbound/state/match_stats.hpp`: `SummaryRow { agent_id, name, team_id, present, base (PlayerStats), stats (MatchStatsRow), role }`; `MatchSummary` holds `mode`, `team_scores`, `rows`.
- `src/unbound/server/game_server.cpp` `GameServer::buildMatchSummary(MatchEventData const&)` (private; contract on `matchSummaries()` in `game_server.hpp`): rows from `buildSummaryRows(table, k_max_summary_rows, identities)` (`rules/match_stats.hpp`), the match table for a k_match summary, the map table for k_map. It runs in the tick that announced k_match_end / k_map_end; `MatchState::agent_kills` is emptied only at the later intermission -> warmup transition (`rules/match.hpp` stepMatch \detail), so the banked points are still there.
- `GameServer::scoreboardScore(id)`: teamless `ScoringKind::k_kills` -> `match().agent_kills[id]` or 0; else `scoreFor(kills, damage_dealt, captures, returns, scoreWeightsFor(scoring))` over the long-lived `stats()` row (`world/score_rules.hpp`). `stats()` also counts warmup, the summary tables do not: probe `generated/probe/ffa-score-1/` (BASE f57c1a1, sanity passed, no fixes) on the 11-11 rabbit_hole replay shows Tab kills 10 against summary kills 8 for the same player, and banked points 301 and 101 for 261.2 s and 101.5 s of carrying. So scoring works and the summary must not reuse `stats()`.
- `src/unbound/net/messages.hpp` / `.cpp` `encodeMatchSummary` / `decodeMatchSummary`: a row ends with `u8 role` (decode rejects role >= 3); truncation throws "net message: truncated match summary". The wire has no protocol version (STATUS "Current versions").
- `src/unbound/ui/match_summary_layout.hpp` / `.cpp`: `SummaryColumnId` (last value `k_spotted`), `summaryColumns(mode)`, `summaryHeader`, `summaryCell`, `layoutMatchSummary` (row order inside a block: present first, then CTF captures desc; then kills desc, deaths asc, damage_dealt desc, name asc; local `rowBefore(a, b, ctf)`).
- `src/unbound/replay/replay_format.hpp`: `k_replay_format_version = 7`; a recording stores `k_match_summary` datagrams verbatim (`replay/stream_memory.hpp`). `replay/codec_test.cc` reads the constant, not the literal. No `.ubreplay` is checked in.
- STATUS.md "Current versions" names the replay version (the orchestrator updates it on landing).
- Issues touched, none closed: 26-10-29-21 (f) (CTF headers may clip at about 85 px per column; one more column makes it tighter), 26-11-03-20 (ffa tie at the limit; unchanged).

## Design

Modules: `state` (data), `server` (fill), `net` (codec), `ui` (layout), `replay:format` (version constant). No new target and no new dependency edge: `//src/unbound/server:game_server` already depends on `//src/unbound/world:score_rules`. No sim, snapshot, config or key change; server thread only.

Score of a summary row, set in `buildMatchSummary` after `buildSummaryRows` returned:
- rules teamless kill scoring (`team_count == 0 && scoring == ScoringKind::k_kills`): the row id's entry in `match().agent_kills`, 0 without one;
- every other mode: `scoreFor(row.base.kills, row.base.damage_dealt, row.base.captures, row.base.returns, scoreWeightsFor(modeRules().scoring))`, i.e. the Tab formula over the row's own summary stats, so the cell agrees with the Kills and Damage cells beside it.

Wire: `i64 score` little-endian directly after a row's `u8 role`; no range check (any i64 decodes). Replay version 8, because recorded summaries change layout.

Layout: `SummaryColumnId::k_score` appended as the last enumerator; `summaryColumns` returns each mode's current list plus `k_score` at the end; header "Score"; cell `std::to_string(row.score)`. Row order: for `summary.mode == ModeKind::k_ffa`, after "present first": score desc, then the existing keys (kills desc, deaths asc, damage_dealt desc, name asc). Every other mode keeps its order.

### Public API sketch

`unbound/state/match_stats.hpp`:

```cpp
struct SummaryRow {
    // ... existing members unchanged, in their order ...
    PlayerRole role = PlayerRole::k_flex;
    /// The player's score for the summarised match or map (GameServer::matchSummaries).
    std::int64_t score = 0;
    [[nodiscard]] bool operator==(SummaryRow const&) const = default;
};
```

`src/unbound/server/game_server.hpp` (added to the \detail of `matchSummaries()`):

```cpp
///   Each row's `score`: with modeRules().team_count == 0 and scoring == ScoringKind::k_kills,
///   the row id's entry in match().agent_kills after the tick's stepMatch (0 without an entry);
///   in every other mode scoreFor(base.kills, base.damage_dealt, base.captures, base.returns,
///   scoreWeightsFor(modeRules().scoring)) over the row's own `base` (world/score_rules.hpp).
///   Agent 0 is a valid id.
```

`src/unbound/net/messages.hpp` (in the `encodeMatchSummary` \brief, the row sentence ends):

```cpp
///   ... u8 accuracy entry count then per entry (u8 weapon, i64 fired, i64 hit) in weapon order,
///   u8 role, i64 score. An award: ...
/// decodeMatchSummary: unchanged \detail; a datagram that ends inside a row's score throws
///   "net message: truncated match summary"; every i64 score decodes.
```

`src/unbound/ui/match_summary_layout.hpp`:

```cpp
enum class SummaryColumnId : std::uint8_t {
    // ... existing enumerators unchanged ...
    k_spotted,
    k_score,
};

/// \brief The columns of `mode`'s summary, in display order.
/// \detail ModeKind::k_ctf: role, kills, assists, captures, capture assists, grabs, carrier kills,
///   carrier assists, returns, spotted, score. k_duel: kills, deaths, damage dealt, damage taken,
///   midairs, damage per kill, taken per death, score. Every other mode: the duel list with
///   assists after deaths. Score is the last column in every mode. Pure.
[[nodiscard]] std::vector<SummaryColumnId> summaryColumns(ModeKind mode);

/// summaryHeader: k_score -> "Score".
/// summaryCell: k_score -> `row.score` in decimal (a negative value with its '-').
/// layoutMatchSummary, row order inside a block: present first; then for ModeKind::k_ffa score
///   desc, kills desc, deaths asc, damage_dealt desc, name asc; for CTF and every other mode as
///   before (score is not a key there).
```

`src/unbound/replay/replay_format.hpp`: `inline constexpr std::uint8_t k_replay_format_version = 8;`

### Blast radius

- `unbound/state/match_stats.hpp` (`//unbound/state:match_stats`): 293 dependents of 1355 targets. The widest header here; its one-member edit is step 1 on its own, and `score` is defaulted and last, so no user needs an edit to compile.
- `src/unbound/replay/replay_format.hpp` (`//src/unbound/replay:format`): 151 dependents; a one-literal edit, the last step.
- `src/unbound/net/messages.hpp` (`//src/unbound/net:messages`): 143 dependents; comment-only header edit plus `.cpp`.
- `src/unbound/server/game_server.hpp`: comment-only header edit plus `.cpp`.
- `src/unbound/ui/match_summary_layout.hpp` (`//src/unbound/ui:match_summary_layout`): 32 dependents.
- Size: 9 files (`match_stats.hpp`, `game_server.hpp/.cpp`, `messages.hpp/.cpp`, `match_summary_layout.hpp/.cpp`, `replay_format.hpp`, plus `replay_codec.hpp` only if its comment names the number), 5 packages but one or two small edits each, about 60 coder turns. It is over the three-module mark because one field crosses data, server, wire and screen; it cannot be cut smaller without leaving a field nobody reads.

### Derived data

- Replay format version 7 -> 8: in scope. Every existing `.ubreplay` (20 local files in `replays/`, none checked in) is refused; say so in the commit message.
- STATUS.md "Current versions" replay line: orchestrator, on landing.
- Snapshot version, kernel hashes, maps, layouts, configs: unchanged (the summary is not snapshot state).
- Wire: no protocol version; a client and server from either side of this change fail on the first summary ("truncated match summary" or a misread award). Accepted, as for every message change.

## Acceptance criteria

- A summary built at the end of a teamless kill-scoring match carries, per row, exactly the agent's `match().agent_kills` entry (0 for a row without one), including for agent 0.
- A summary of tdm, ctf, duel (k_match and k_map), shootout and slice wars carries per row `scoreFor` over that row's `base` with the mode's weights.
- `decodeMatchSummary(encodeMatchSummary(s)) == s` for rows with zero, positive, negative and extreme i64 scores; a datagram cut anywhere inside a row's score throws.
- `summaryColumns(mode)` ends with `k_score` for every `ModeKind` in `k_all_mode_kinds`, and without that last entry equals the list it returned before this plan.
- `layoutMatchSummary` gives every player one cell per column in every mode and layout kind, the last being the decimal score.
- In an ffa summary a present row with a higher score is above a present row with more kills; absent rows stay below present ones; equal scores fall back to the old keys.
- In tdm, ctf and duel summaries the row order is what it was before, whatever the scores.
- `k_replay_format_version == 8`; the commit message of that step says old replays are refused.
- `app/match_summary_screen.cpp` is unchanged, or the hand-off names why not.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

- `GameServer::matchSummaries()` rows' `score` (through `GameServer` public API, as `rabbit_preset_smoke_test` and `game_server_test` drive it):
  - teamless kill scoring: a carrier that banked hold points and kills, a player with kills that bank nothing (multiplier 0), a player with no entry (score 0), agent 0 as the scorer; assert equality with `match().agent_kills` read in the same tick, never a literal.
  - a team mode and a round-based mode: equality with `scoreFor` over the row's `base` and `scoreWeightsFor(modeRules().scoring)`.
  - a row whose stats differ between `stats()` and the summary table (kills made in warmup): the score follows the row's `base`.
- `encodeMatchSummary` / `decodeMatchSummary`: round trip with scores 0, 1, -1, `INT64_MAX`, `INT64_MIN` (the field is a full i64; no bound to step around); truncation at each byte of the last row's score throws `std::runtime_error`; existing rejections unchanged.
- `summaryColumns`, `summaryHeader`, `summaryCell`: every mode ends in `k_score`; header "Score" (documented contract); cell for 0, a positive and a negative score.
- `layoutMatchSummary`: ffa ordering classes (score decides against kills; tie on score falls to kills, then deaths, damage, name; absent row with the highest score stays below present rows); a team mode and CTF where scores disagree with the old order (order unchanged); duel cards carry the Score header and cell; `cells.size() == columns.size()` for every mode.
- Replay: a header written by this build decodes; nothing pins the number 8.
- Smoke: a rabbit-rules match played to the score limit through `GameServer::tick` (as in `src/unbound/app/rabbit_preset_smoke_test.cc`), its summary encoded, decoded and laid out: the winner's row is first and its last cell equals its banked points.
- Must not test: the preset's 300 / 10 / 0 / 1, the score weights' values, column pixel widths, the replay version literal, private `buildMatchSummary`.

## Playtest steps

- P-MOD-71 Points on the end screen (`server = rabbit` in `configs/active.cfg`, `./play --host`, `/force bot spawn 0 3`, ready up, carry the flag until the match ends; 1280x720 and 1920x1080):
  - Correct: MATCH OVER lists a last column "Score"; the winner's Score is at least 300 and its row is on top even when a bot has more kills; each Score equals what Tab showed for that player just before the end.
  - Wrong: no Score column; rows ordered by kills; Score showing hundreds per kill in ffa.
  - Over-corrected: `/force mode tdm` or `/force mode ctf` (on `skatepark`): rows inside a team no longer ordered by kills (tdm) or captures (ctf).
  - Also judge at 1280x720 in ctf: whether the eleven columns still fit their headers (ISSUE 26-10-29-21 (f)); and a duel set's cards show "Score: N" as their last line.
  - Any `.ubreplay` recorded before this change: opening it reports a version error instead of playing.

## Sequencing

1. `unbound/state/match_stats.hpp`: add `SummaryRow::score`. Builds alone (defaulted, trailing).
2. `net/messages.cpp` and the `messages.hpp` comment: encode and decode the score after the role.
3. `server/game_server.cpp` and the `game_server.hpp` comment: fill the score in `buildMatchSummary`.
4. `ui/match_summary_layout.hpp` / `.cpp`: column, header, cell, ffa order.
5. `replay/replay_format.hpp`: version 8 (and any comment that states the number). Own commit.

Steps 2 to 4 are independent of each other after step 1; each leaves the tree green. Existing tests that list a mode's exact columns or build a `SummaryRow` positionally are the tester's to adjust. Can run in parallel with PLAN-ffa-score-hud (no shared file).

## Open questions

None.

## Out of scope / follow-ups

- The Tab board counts warmup kills, the summary does not (10 against 8 in the probed match); decide whether Tab should reset at go-live.
- ISSUE 26-10-29-21 (f): the CTF table's column widths, now with eleven columns.
- Team total rows and ordering team tables by score (26-10-29-21 (e)).

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Probe: `generated/probe/ffa-score-1/`, BASE f57c1a1, sanity line passed, no fixes; derived data listed.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; size stated with the reason it spans five packages.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
