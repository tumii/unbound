# PLAN-spot-points: every spot scores, in every team mode

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-25.md ("spotting does not give points? (should always give at least one) (screenshot_20261125_220657)")
Concept sources: none (`guidance/` has no spotting row). The numbers are the developer's base table in `rules/role_points.hpp`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A spot (a newly marked enemy that passes the callout cooldowns, the same event that posts the "Spotted ..." team line) adds points to the spotter's SCORE in every team mode during the live phase: at least one point, ten for a spot of a capper. Today only CTF pays for spots, because the pay-out rides on the role points, which exist only in modes with roles. In tdm, duel teams or slice wars a spot earns nothing.

## Scope

- In:
  1. Spot points (`foldMatchStatsStep` rule 3b) are credited whether or not `StatsStepInputs::roles` is set.
  2. `GameServer::scoreboardScore` and the summary rows' `score` add `extra_points_milli / 1000` in every mode, not only in modes with roles.
- Out:
  - Spots in warmup. No match stat counts in warmup (the fold runs only in `k_live`), and `PLAN-go-live-reset` zeroes warmup's scoreboard at go-live. Decided here; see "For the orchestrator".
  - Teamless modes: they have no spots (`collectSpotLines` returns for `team_count == 0`).
  - The other base actions (capture assists, carrier kills and assists) and the role table: unchanged, CTF only.
  - A score-feedback popup or feed line for a spot.

## Current state (code at `250348b`)

- `src/unbound/rules/role_points.hpp`: `k_base_actions` = {capture assist 100000, carrier kill 100000, carrier assist 50000, spot capper 10000, spot other 1000} thousandths of a point. A spot of a capper is therefore worth 10 points, and any other spot 1 point.
- `src/unbound/rules/match_stats.cpp:45` `credit(...)` returns early when `in.roles == nullptr`. `foldSpotPoints` (l. 441) pays each `in.spots` entry through `credit`. `roleOf` gives `k_flex` when roles are null (l. 38), so without roles every spot would be `k_spot_other`.
- `src/unbound/server/game_server.cpp`:
  - l. 905-911: the fold runs when `phase == k_live && kind != k_roam`. `roles` is passed only when `modeHasRoles(kind)` (CTF), and `m_spots` (this tick's spots, `collectSpotLines`, l. 1112) always.
  - `scoreboardScore` (l. 1032) adds `m_match_stats.map.rows[id].extra_points_milli / 1000` only under `modeHasRoles`.
  - `buildMatchSummary` (l. 1105) does the same for each row's `score`.
- The screenshot is CTF (katab_ta_ctf). Both players are ready, and the clock reads 29:53, so the match was live for seconds. The K/CAP numbers on Tab are warmup's carry-over (`PLAN-go-live-reset`). Whether that spot fell into warmup can't be read from the shot. The CTF live path pays, and a tested rule `FoldMatchStatsRolePointsTest.ASpotOfACapperPaysTheCapperSpotAndAnyOtherTheOtherSpot` pins it at the fold level. No test pins it through `GameServer` (scoreboard), so this plan adds one for CTF as well as tdm.
- `unbound/state/match_stats.hpp:59-63` documents `extra_points_milli` as "Credited by foldMatchStatsStep only while StatsStepInputs::roles is set".

## Design

- `rules/match_stats.cpp`: `foldSpotPoints` adds to `extra_points_milli` of the spotter's row in both tables directly, skipping `credit`'s roles check (a zero amount still adds nothing). Every other `credit` caller keeps the roles gate.
- `rules/match_stats.hpp`: rule 3b and the `StatsStepInputs::roles` Doxygen say spot points are paid with or without roles. With roles null, `role(target)` is `k_flex`, so every spot pays `k_spot_other`.
- `unbound/state/match_stats.hpp` `extra_points_milli` comment: "role points and the CTF base extras are credited only while StatsStepInputs::roles is set; spot points in every mode the fold runs in". This is a comment-only edit in a shared header (317 rdeps), so it goes in a step of its own.
- `server/game_server.cpp`: drop the `modeHasRoles` condition in `scoreboardScore` and in `buildMatchSummary`'s row score. In a mode without roles, `extra_points_milli` holds spot points only. In teamless k_kills, `scoreboardScore` keeps returning the banked tally alone (no spots exist there); the summary's banked row adds `extra_points_milli / 1000`, which is 0 there.
- No wire change: `extra_points_milli` is already on the k_match_summary wire, and the k_stats datagram carries the computed score. No snapshot or kernel change.

### Public API sketch

```cpp
// src/unbound/rules/match_stats.hpp, foldMatchStatsStep \detail rule 3b becomes:
///   3b. Spot points, per Spot in `in.spots`, also when `in.roles` is null: extra_points_milli +=
///      k_base_actions[k_spot_capper] when role(target) == k_capper, else
///      k_base_actions[k_spot_other], on the spotter's row of both tables (with roles null,
///      role(target) is k_flex, so every spot pays k_spot_other).

// StatsStepInputs::roles:
/// \brief The chosen roles by agent (GameServer's record; a missing id is k_flex); null = no
///   role points and no CTF base extras this step (every mode without roles). Spot points
///   (rule 3b) are paid either way.

// src/unbound/server/game_server.hpp, scoreboardScore \detail becomes:
///   In a teamless kill-scoring match (team_count == 0 and scoring == k_kills) it is the agent's
///   entry in match().agent_kills, or 0 without an entry. In every other mode it is
///   scoreFor(kills, damage_dealt, captures, returns, scoreWeightsFor(modeRules().scoring))
///   over the agent's stats() entry (0 for an id without one), plus
///   matchStats().map.rows[agent_id].extra_points_milli / 1000 (truncating; 0 without a row,
///   also for an id without a stats() entry): role points in a mode with roles and spot points
///   in every team mode. Agent 0 is a valid id.

// matchSummaries() \detail, the row score sentence becomes:
///   each row's score = (banked mode: the agent's agent_kills, else scoreFor over the row's
///   base) + the row's extra_points_milli / 1000, in every mode.
```

### Blast radius

| Header | Target | rdeps (of 1645) |
|---|---|---|
| `unbound/state/match_stats.hpp` (comment only) | `//unbound/state:match_stats` | 317 |
| `src/unbound/rules/match_stats.hpp` (Doxygen only) | `//src/unbound/rules:match_stats` | 96 |
| `src/unbound/server/game_server.hpp` (Doxygen only) | `//src/unbound/server:game_server` | 94 |

5 files (2 `.cpp`, 3 Doxygen or comment headers), 3 modules in the narrow sense (state comment, rules, server). About 25 coder turns.

### Derived data

None. Kernel, snapshot, replay and wire are unchanged.

## Acceptance criteria

1. In tdm live, a laser spot of an enemy raises the spotter's `scoreboardScore` by `k_base_actions[k_spot_other] / 1000`, which is at least 1 (test).
2. In CTF live, a spot of a flex target raises it by the same amount, and a spot of a capper by `k_base_actions[k_spot_capper] / 1000` (test).
3. A tdm match summary row's `score` includes its spot points (test).
4. In warmup, a spot changes no `scoreboardScore` (test pins the decided out-of-scope behaviour).
5. The `modeHasRoles` condition is gone from `scoreboardScore` and `buildMatchSummary` (diff).
6. The merge gates in CLAUDE.md pass.

## Test contract

- `foldMatchStatsStep` (rules, the existing `Sim` rig in `match_stats_test.cc`):
  - Roles null with one Spot (target any) -> the spotter's `extra_points_milli` in both tables grows by `k_base_actions[k_spot_other]`.
  - Roles set with a capper target -> `k_spot_capper`.
  - Roles null with a kill near a flag (a role action) -> no extra points (the gate on role points stays).
- `GameServer` (the `Rig` in `game_server_spot_test.cc`, driven into `k_live`):
  - tdm: the spotter's `scoreboardScore` after the spot minus before equals `k_base_actions[k_spot_other] / 1000`, and that is >= 1.
  - CTF: the same for a flex target; a capper target pays `k_spot_capper / 1000`.
  - Warmup: no change.
  - A second laser rest on the same target inside the target cooldown pays nothing more (the spot rule, not a new one).
- Summary: a tdm `k_map` summary row's `score` = `scoreFor(...)` + spot points.
- Do not test: the literal 1000 / 10000 values (name them through `k_base_actions`), the cooldown durations.
- Smoke: `laser_spotting_smoke_test.cc`'s scenario extended in tdm. A live spot appears as one team line and as +`k_spot_other / 1000` on the spotter's scoreboard score in `GameHost::scores()`.

## Playtest steps

P-MOD-83:
- Host `./play --host` on `drop`, tdm, with one client on the other team. Go live (`/ready` both). Rest the wrist laser on the enemy until the "Spotted ..." team line appears.
- Correct: the spotter's SCORE on Tab rises by 1 at once. Repeat in CTF with the target set to CAP: it rises by 10.
- Wrong: no change.

## Sequencing

1. `unbound/state/match_stats.hpp`: the `extra_points_milli` comment alone.
2. `rules/match_stats.{hpp,cpp}`: spot points without the roles gate.
3. `server/game_server.{hpp,cpp}`: score in every mode, Doxygen.

Run after `PLAN-match-winner-ego` and `PLAN-go-live-reset` (all three edit `server/game_server.cpp`, and the first two `rules/match.cpp`).

## For the orchestrator

- Decided without the developer: spot points count only in the live phase, like every other match stat. If he wants points in warmup too, that needs a warmup tally of its own and goes in a separate plan.
- `docs/status/network.md` spot bullet and `docs/status/modes.md` line 10 ("in CTF the stats fold also credits ... spots"): spots now score in every team mode.
- P-MOD-83 assumes P-MOD-81 and 82 went to `PLAN-match-winner-ego` and `PLAN-go-live-reset`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete; no precondition.
- [x] Numbers from `k_base_actions` (1000 and 10000 milli -> 1 and 10 points).
- [x] Current-state claims cited from code at `250348b`.
- [x] No geometric premise; derived data: none.
- [x] P-MOD-83 free.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header edit is comment-only and step 1.
- [x] `stepWorld` untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
