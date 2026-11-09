# PLAN-merc-spawn-zones: MERC (team 0) may spawn in every open spawn zone

Status: ready
Pair: low
Backlog source: docs/backlog/new-map-rabbit-hole.md (line 23: "spawn zones are north and south 20% of playable field for team-modes -> what does this do for ffa? are both viable (that would be the idea)")
Concept sources: guidance/unbound - gametypes.csv row "spawn zones,usually approx 25% of the map close to your base; ..." (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

In the teamless modes (ffa, roam) every agent is MERC, team 0. Today a team-1 or team-2 spawn zone serves only its own team, so on every shipped map (all of them author only team-1/team-2 zones) a MERC agent matches no zone and spawns anywhere in the play area, including over tunnels and caves, where the spawn lands on the floor below. Developer decision: MERC may use every open zone, so on a map with N/S team strips both strips are valid FFA spawns. This is the first of three plans for `docs/backlog/new-map-rabbit-hole.md` (see "Out of scope / follow-ups").

## Scope

- In: `zoneTeamServes` gains the MERC rule (team 0 is served by every zone except a closed one) and states the closed-zone rule it already documents elsewhere. Every consumer (server `selectSpawn`, picker `spawnPickAllowed`/`spawnPickRefusal`, 3D and minimap zone glow) follows automatically, because they all call this one predicate.
- In: the Doxygen of `zoneTeamServes`, `zoneServesTeam` and the `SpawnZone` comment updated to the new rule.
- Out: any mode-aware variant (roam is MERC too and is confined the same way: developer decision). No map edits, no new zones, no change to `effectiveSpawnZoneTeam`, `sameSide` or the reservation rule.

## Current state

- `src/unbound/world/spawn_zone.hpp:76`: `constexpr bool zoneTeamServes(std::uint8_t zone_team, std::uint8_t team_id) { return zone_team == 0 || zone_team == team_id; }`; `zoneServesTeam(zone, team_id)` (line 81) forwards to it. The header already includes `unbound/game/game_mode.hpp`, which defines `k_merc_team = 0`, `k_zone_closed = 255` and `k_spectator_team = 255` (`unbound/game/game_mode.hpp:105,113,119`).
- `effectiveSpawnZoneTeam` (spawn_zone.hpp:96) returns `k_zone_closed` for a linked zone whose zone is closed and documents "serves nobody: zoneTeamServes is false for every team". That is false today for `team_id == 255` (255 == 255). No body ever has team 255, so it never mattered.
- Callers: `src/unbound/rules/spawn_select.cpp:136` (`placeInZone`, used by `selectSpawn`) and `:211` (`spawnPickRefusal`); `src/unbound/render/renderer.cpp:2265` (minimap zone fills) and `src/unbound/render/spawn_zone_renderer.cpp:318` (3D zone fills: `serves_viewer` glow). `selectSpawn` falls back to the whole `effectivePlayBounds` when no zone serves the team (`placeInZone` returns `zone == nullptr`), which is why MERC spawns anywhere today.
- Every map source except the tutorial authors only `"team": 1` and `"team": 2` spawn zones (checked: all 20 `maps/*_source/*.json`). The tutorial's spawn zones are linked (`"team": 0`, `"zone": i`: follow the zone owner); its session runs `tutorialModeRules()` (roam with `team_count` 2, `src/unbound/tutorial/course.hpp:52`), its ego is assigned DEEP (`director.cpp:516`), and `pickableZoneOwners` closes the zones it must not offer (`course.cpp:451`, `k_zone_closed`). A closed zone still serves nobody under the new rule and the ego is never MERC there, so the tutorial is unaffected.
- Tests that pin the predicate: `src/unbound/render/renderer_test.cc:423-425` (`(0,2)` true, `(2,2)` true, `(1,2)` false; all still hold), `src/unbound/rules/spawn_select_test.cc` `UnboundZoneServesEveryTeam` (still holds) and `TeamWithNoMatchingZoneFallsBackToTheRequest` (team 3, still holds).

## Design

One-line rule change in the one shared predicate; no new edge, no new file.

```cpp
// src/unbound/world/spawn_zone.hpp
[[nodiscard]] constexpr bool zoneTeamServes(std::uint8_t zone_team, std::uint8_t team_id) {
    if (zone_team == k_zone_closed) return false;
    return zone_team == 0 || team_id == k_merc_team || zone_team == team_id;
}
```

Consequences the coder does not implement (they follow): in ffa and roam, `selectSpawn` pulls a request outside every zone to the nearest zone anchor and keeps a request inside any zone; the picker refuses a pick outside every zone with `SpawnPickRefusal::k_outside_zone`; every zone glows as the viewer's own for a MERC viewer. Numbered teams are unchanged.

### Public API sketch

```cpp
/// \brief Whether an agent of `team_id` may spawn in a zone currently serving `zone_team`.
/// \detail THE rule; the server's selectSpawn, the picker and the zone overlays must never
///   disagree about which zones are yours. A closed zone (`zone_team == k_zone_closed`) serves
///   nobody. An unbound zone (`zone_team == 0`) serves every team. MERC (`team_id ==
///   k_merc_team`, every agent of a teamless mode: ffa, roam) is served by every zone that is not
///   closed. Otherwise a zone serves only its own team. The team-id form is what a renderer
///   holding a zone's colour (but not its footprint) asks.
[[nodiscard]] constexpr bool zoneTeamServes(std::uint8_t zone_team, std::uint8_t team_id);

/// \brief Whether `team_id` may spawn in `zone`: zoneTeamServes(zone.team_id, team_id).
[[nodiscard]] constexpr bool zoneServesTeam(SpawnZone const& zone, std::uint8_t team_id);
```

The `SpawnZone` struct comment (spawn_zone.hpp:55-62) keeps its wording; add one sentence: "MERC (team 0) may use every zone that is not closed (zoneTeamServes)."

### Blast radius

- `src/unbound/world/spawn_zone.hpp` belongs to `//src/unbound/world:world`: 575 of 1263 targets depend on it (`bazel query 'rdeps(//..., //src/unbound/world:world)' | wc -l`). The edit is API-stable (same signature, constexpr body), so it is the whole plan and one commit.
- Size: 1 changed source file (plus the tester's tests), 1 module, about 10 coder turns.

### Derived data

None: no serialized field, no map data, no snapshot or replay format. No baked map changes.

## Acceptance criteria

- `zoneTeamServes(z, k_merc_team)` is true for every `z` in `[0, k_max_teams]` and false for `k_zone_closed`; `zoneTeamServes(k_zone_closed, t)` is false for every `t` (`spawn_zone.hpp`, read in the diff).
- For numbered `team_id` in `[1, k_max_teams]` the predicate's results are unchanged (the three cases at `renderer_test.cc:423-425` still pass).
- `rules/spawn_select.cpp` and both render call sites are not edited (they inherit the rule).
- `tools/run_tests.sh` passes.

## Test contract

`zoneTeamServes(zone_team, team_id)` (constexpr, pure; testable with `static_assert` or `EXPECT_*`):
- zone_team classes: 0 (unbound); numbered, equal to team_id; numbered, other than team_id; `k_zone_closed`.
- team_id classes: `k_merc_team`; numbered (1 and `k_max_teams` as boundaries).
- Expected: unbound serves all; MERC served by 0 and by every numbered zone, not by closed; numbered served by 0 and its own, not by another numbered, not by closed.

`selectSpawn` / `spawnPickRefusal` (rules/spawn_select.hpp), the entry points `GameHost`, local respawn and the spawn picker call:
- Map with one team-1 and one team-2 zone, nothing else (the `twoTeamZoneMap` shape in `spawn_select_test.cc`): team 0 request inside the team-2 zone is returned unchanged; team 0 request outside both zones lands inside one of them (assert containment with `pointInPlanShape`, not which one or the exact point); `spawnPickRefusal` for team 0 outside both zones is `k_outside_zone`, inside either zone is not.
- A linked spawn zone whose `zone_owners` entry is `k_zone_closed` does not serve team 0 (team 0 request inside it is pulled to another open zone, or to the play bounds when it was the only zone).
- Numbered teams: existing tests unchanged.

Smoke: `selectSpawn(map, k_merc_team, {}, 0, 0, {}, separation, std::nullopt)` on the two-zone map returns a point inside a zone (this is the FFA spawn path end to end below the server).

Do not test: zone anchor coordinates, the ring-walk step, which of two equidistant zones wins.

## Playtest steps

P-FUNNEL-16 (orchestrator copies on landing): `./play --host`, mode `ffa`, map `rolling_hills_1600x1600` through the server config or `/dev_test_map rolling_hills_1600x1600`. Open the spawn screen (M).
- Correct: both the north and the south strip draw lit as yours; a pick in the middle of the map is refused with the outside-zone text; a pick in either strip is accepted and you spawn there. Same with mode `roam`.
- Wrong: only one strip lit, or a middle pick accepted.
- Over-corrected: in `tdm` a team-1 player can pick inside the team-2 strip.

## Sequencing

1. Edit `zoneTeamServes` and the three comments in `src/unbound/world/spawn_zone.hpp`. Builds alone. Shares no file with PLAN-pinch-coincident-layers or PLAN-rabbit-hole-map; may run in parallel with either.

## Out of scope / follow-ups

This plan is part 1 of the Rabbit Hole backlog draft. Part 2 is `PLAN-pinch-coincident-layers` (physics; closes ISSUE 26-10-27-02), part 3 is `PLAN-rabbit-hole-map` (the map data; needs part 2). Terrain paint volumes (per-arm interior colours) are a later follow-up named in part 3.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (a predicate change).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
