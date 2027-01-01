# PLAN-capture-zones-cleanup-maps: side base map rules, scene tools and editor check

Status: ready
Branch: feature/capture-zones
Pair: low
Backlog source: none; the material is "Leftovers for the cleanup plan" in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: none (no design row changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map author gets a clear bake error for every side base that could not work in play, and the scene tools and the editor check cover side bases.

## Scope

In: the bake and parse rules below, the route runner, `scene_replay`, the scene viewer's trace, digest and expectations, the editor check, the comments listed, the tests listed.

Out:
- The editor's own "Check" button: saving already runs the bake, which names the error.
- Everything in `PLAN-capture-zones-cleanup.md` (sessions, shell, server).
- The MERC flag's shape, the marker's contrast and a heavier rim: they wait for the join with the visual fidelity branch and for P-FUNNEL-46.

## Current state

- `src/unbound/world/map_compile_lib.cpp`: `parseSpawnZone` and `parseObjective` cast "zone" from int64 to int32 unchecked; `validateFlagZones(map)` checks flag zones on the baked map, where a spawn zone's `mirror` is no longer known (`ManifestSpec::zone_placements[i].mirror`); `validateZones` checks a name only for empty and duplicate; `parseFeature` refuses a block's `"outline_color"` only when it is exactly "team", so "Team" reaches `parseStructureOutline`, whose message offers "team".
- A match event carries a zone index up to 254 (`decodeMatchEvent`), and the match state 255 owners.
- `k_max_callout_name_bytes` is 32 (`src/unbound/world/map_callout.hpp`).
- `src/unbound/route/route_follow.cpp` `startRouteRun` takes `initialFlags(map)`, zone flags included.
- `tools/scene_replay/scene_replay_args.cpp` `firstStagingOption` lacks `--zone-owner`.
- `tools/scene_viewer/scene_runner.cpp` writes the trace's flag event line, `scene_digest.cpp` the digest line, `scene_expect.cpp` the event field table; none shows `FlagEvent::zone_index`.
- `maps/tools/editor_check/editing_checks.py` has no check of the "team outline" checkbox in `maps/tools/editor/editor.js`.
- No issue file is closed.

## Design

Only `ubdev_side_base` has a flag zone, and it passes every new rule.

### Public API sketch

`src/unbound/world/map_compile_lib.hpp`, `parseManifest`:
- "a `zone` above 2147483647 fails `spawn_zone.zone: must be <= 2147483647` / `objective.zone: must be <= 2147483647`".
- "in a feature block an `outline_color` that is a string fails `<block>: "outline_color" must be a colour in a feature block`" (replaces the message for "team" there).

`bakeMap`:
- with the checks of `map.zones`: more than `k_max_map_zones` zones fails `bake: the map declares K zones, more than 255`; a name longer than `k_max_zone_name_bytes` fails `bake: zone N has a name longer than 32 bytes`.
- with the flag zone checks, after today's three rules: "4. an authored spawn zone with `mirror` set that links a k_flag zone fails `bake: spawn_zone I links the flag zone M, so it must not be mirrored` (I the manifest index), whether or not the map mirrors. 5. on a map with a k_flag zone, for team 1 and then 2: no spawn zone that serves the team under the authored owners (zoneTeamServes over effectiveSpawnZoneTeam) fails `bake: a map with a flag zone needs a spawn zone for team T outside it`."
- constants beside the other limits of this header: `inline constexpr std::size_t k_max_map_zones = 255;` ("what the match state and a match event can name") and `k_max_zone_name_bytes = 32;` ("as a callout's name").

`transformMapOrientation`: "The order of structures and spawn zones is kept, so `StructureStyle::outline_spawn_zone` stays valid."

`route_follow.hpp`, `startRouteRun`: "the world holds the map's team and MERC flags at home; zone flags (isZoneFlag) are left out".

`scene_replay_args.hpp`: `--zone-owner` joins the staging options that are refused, directly after `--flag-ahead`.

Scene viewer: the trace's flag event line gets the event's `zone_index` as its last field. The digest's flag line ends with ` zone=<int>` only for a zone flag, so existing digests stay as they are. Expectations get the event field `zone`, a number, last in `flag`: -1 for a flag without a zone.

Comments:
- `map_flag_modes.hpp`, `MapFlagModes`: "a set `one_flag` comes with a team-0 flag stand that links no zone".
- The layout comment in `map_data.cpp`: after the layer's twelve style floats, `fade_color`, `fade_start_mm` and `fade_full_mm` in the order `saveMap` writes them.
- The uneven wrap above `validateSpawnZones`.
- `src/unbound/net/messages.hpp`, `encodeMatchEvent`: "`zone_index` is in [-1, 254]; the bake allows no more zones".

Editor check, new function `check_team_outline(session)` in `editing_checks.py`, called after `check_kinds`: on `ubdev_side_base` the first box's "team outline" is ticked and there is no `outline_color` field; unticking shows the field and removes the key from the saved manifest; undo brings "team" and the tick back; on `ubdev_testbed` ticking a box saves `"outline_color": "team"`.

### Blast radius

Dependents, at 02c6a5395: `//src/unbound/world:map_flag_modes` 1124 and `//src/unbound/net:messages` 327 (comments only), `map_compile_lib` 299, `//tools/scene_viewer:scene_digest` 24, `scene_expect` 16. The two wide comments go into one commit.
Size: 14 files, most with one or two lines, about 35 coder turns. `main` has changed `messages.hpp` since the fork, and none of the others but scene viewer files this plan does not touch.

### Derived data

None: no map, hash or format changes.

## Acceptance criteria

1. Each new rule fails with exactly its message, and every map in the repository bakes as before.
2. A route run on a map with a side base never picks up its flag.
3. `scene_replay --zone-owner 1` is refused by name.
4. An existing trace expectation and digest without a zone flag passes unchanged.
5. `check.py --only editing` has the checks above.

## Test contract

- `parseManifest`: zone 2147483647 parses, 2147483648 and 4294967296 fail, for both records; the whole message of a non-integer objective `zone`; "team", "Team" and "" in a feature block.
- `bakeMap`: 255 and 256 zones; names of 32 and 33 bytes; a mirrored spawn zone linked to a flag zone (fails) and to a capture zone (bakes, its copy keeps the link, and messages count in the baked list); a flag zone map without a spawn zone for team 1, for team 2, and with one unbound (team 0, unlinked) spawn zone, which serves both.
- `startRouteRun` on `ubdev_side_base`: two flags, none a zone flag.
- `parseSceneReplayArgs`: `--zone-owner` refused.
- Digest and expectation: a zone flag's grab shows its zone; a team flag's digest line has no `zone`; `zone` reads -1 for it in an expectation.
- Two existing tests: the new fields of a zone flag in `MessagesTest.WelcomeWorldHoldsOnlyTheRecipientTheFlagsAndTheHeadFields` (`messages_test.cc`); `AChangedZoneFlagOwnerReachesTheReceiverThroughADelta` (`record_delta_test.cc`) moves to the suite of the flag entries.
- Smoke scenario: bake `ubdev_side_base` from its manifest and start a route run on it.
- Do not test: the editor in Bazel; `check.py` runs by hand.

## Playtest steps

None. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. Map compiler rules.
2. Comments, the two wide headers together.
3. The route runner, `scene_replay`, scene viewer.
4. The editor check.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function states its new behaviour and messages.
- [x] Every number has a source: 255 and 254 from the wire, 32 from `k_max_callout_name_bytes`, 2147483647 from int32.
- [x] `ubdev_side_base` was checked against rules 4 and 5: no mirrored spawn zone; team 1 and team 2 have their own.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge.
- [x] Blast radius filled in.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
