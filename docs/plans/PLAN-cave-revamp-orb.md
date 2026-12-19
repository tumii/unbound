# PLAN-cave-revamp-orb: the floating orb with the team-0 flag, and ftdm on ubd_cave

Status: ready
Branch: feature/cave-revamp
Pair: low
Backlog source: docs/backlog/map-rework-cave.md ("In the middle of the central crater, there is a flying orb with the team-0 flag ontop"; piece CR-4 of docs/plans/PLAN-RUNWAY-cave-revamp.md, decision D5)
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (the orb sits on both mirror axes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The revamped `ubd_cave` gets its centre piece: a sphere floating in the middle of the central crater with the MERC (team-0) flag stand on its apex, so the map offers one-flag play, and the shipped `ftdm` server preset plays on it.
This is `ubd_drop`'s proven pattern (a 3 m sphere at (0, 0, 45 m) with the team-0 stand on its apex at 48 m, P-MOD-80), placed in the cave.

## Scope

- In:
  - `maps/ubd_cave_source/gen_cave.py`: two `Layout` fields, one sphere structure, one team-0 `flag_stand` objective, `"modes": ["one_flag"]`; regenerated outputs.
  - `configs/ftdm.server.cfg`: `map_path = ubd_cave`.
  - Tests (tester): the map test's flag checks, and one smoke test that the ftdm preset runs on the baked map.
- Out:
  - Walls, highway, houses (CR-3, CR-5). Two-flag stands. Any change to `configs/rabbit.server.cfg` (stays on `ubd_rabbit_hole`) or to the game's default `map_path` (`ubd_drop`, D5).
  - Orb styling beyond the map's default structure style.

## Current state

- Depends on CR-2 (`PLAN-cave-revamp-shell.md`) being merged: `gen_cave.py` has the frozen `Layout`, `build(lay)`, `--check` and `//maps:cave_gen_check_test`; the floor at the origin is the bowl bottom, `plaza_m - bowl_depth_m` = 2 m; the top is `top_m` = 50 m; the central crater (`crater_radius_m` 48 m) is open to the sky; the manifest has no `"structures"`, `"objectives"` or `"modes"`; `src/unbound/world/ubd_cave_map_test.cc` pins `flag_modes` none.
- Manifest keys (as in `maps/ubd_drop_source/ubd_drop.json`): a structure `{"kind": "sphere", "center_mm": [x, y, z], "radius_mm": r}`; an objective `{"kind": "flag_stand", "team": 0, "position_mm": [x, y, z]}`; `"modes": ["one_flag"]`. `bakeMap` refuses `one_flag` without a team-0 `k_flag_stand` (`src/unbound/world/map_compile_lib.hpp`); objectives must lie inside the play bounds.
- `maps/ubd_drop_source/gen_drop.py`: `BIG_SPHERE_RADIUS_M = 3.0`, the stand on the sphere's apex.
- `src/unbound/server/flag_presence.hpp`: `flagModeNeed(rules)` is `k_one_flag` for the ftdm preset (`k_tdm` with `flag_kill_holder` 2 != `flag_kill_others` 1); `flagModeRefusal(rules, offered, mode_name, map_stem)` is nullopt when the needed set is offered; `seededFlags(map, rules)` keeps only team-0 flags for `k_one_flag`.
- `unbound/game/rule_settings.hpp`: `findModePreset("ftdm")`, `withModePreset(rules, preset)`; `unbound/game/game_mode.hpp`: `rulesFor(ModeKind)`.
- `configs/ftdm.server.cfg` line 3: `map_path = ubd_rabbit_hole`. `src/unbound/config/default_config_files_test.cc` `ShippedServerPresetTest.MapPathNamesABakedMap` checks the preset's map is baked.

## Design

Module: `maps` (data), `configs` (data); tests in `world` and `server`. No C++ outside tests, no new dependency edge.

- `Layout` gains `orb_radius_m: float = 3.0` (`ubd_drop`'s `BIG_SPHERE_RADIUS_M`) and `orb_centre_m: float = 26.0` (the middle of the crater's height at the origin: floor 2 m, top 50 m; engineering).
- `build` adds `"structures": [{"kind": "sphere", "center_mm": [0, 0, orb_centre * 1000], "radius_mm": orb_radius * 1000}]`, `"objectives": [{"kind": "flag_stand", "team": 0, "position_mm": [0, 0, (orb_centre + orb_radius) * 1000]}]` (29000 mm, the apex) and `"modes": ["one_flag"]`.
  The module docstring's Contract gains the orb and the stand.
- Regenerate the outputs (`ubd_cave.json` changes; the PNGs stay byte-identical).
- `configs/ftdm.server.cfg`: `map_path = ubd_cave`.
- Numbers checked: the orb spans 23 m to 29 m over the origin; floor there 2 m, so 21 m of open air under it; the crater's ceiling edge is at 41.7 m at r = 48 m and the orb's 3 m radius stays inside CR-2's 40 m keep-out around the origin (runway P4).

### Public API sketch

None.

### Blast radius

- No header changes; `//maps:ubd_cave`'s 70 dependents re-run; `default_config_files_test` re-runs on the preset.
- Size: `gen_cave.py`, `ubd_cave.json`, `configs/ftdm.server.cfg`; tester: two test files and one BUILD `data` line. About 20 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product). Kernel hash, snapshot, wire: unchanged.
- `docs/status/maps.md` (`ubd_cave` is one flag) and `docs/status/config.md` (`ftdm` preset's map) bullets (orchestrator, at merge).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes; rerunning the generator leaves `git status` clean; the five PNGs are unchanged by this plan (`git diff --stat` lists none).
- `ubd_cave.json` has exactly one structure (the sphere above), one objective (the stand above) and `"modes": ["one_flag"]`.
- `configs/ftdm.server.cfg` reads `map_path = ubd_cave`; `bazel test //src/unbound/config:default_config_files_test` passes.
- The tester's tests below pass; `tools/merge_gate.sh --config=quiet` passes.

## Test contract

- `src/unbound/world/ubd_cave_map_test.cc` (extend CR-2's test): `flag_modes` is one_flag and not two_flag (replaces CR-2's "none"); the map has exactly one `k_flag_stand` objective, team 0, at plan position (0, 0); sampling `structureContainsPoint` (`src/unbound/world/structure_contains.hpp`, dep `:structure_contains`; `solidIntervals` reads terrain and regions only, never structures) over `map.structures` up the origin's column every 10 mm: the structure-occupied run is one run whose top equals the stand's z within 10 mm, its bottom lies more than 15 m above layer 2's height at the origin, and no structure occupies any height above the stand.
  CR-2's checks are unchanged (they keep 40 m away from the origin).
- `src/unbound/server/flag_presence_test.cc` (add `"//maps:ubd_cave"` to the test's `data`), smoke: rules = `withModePreset(rulesFor(preset->kind), *preset)` with `preset = findModePreset("ftdm")`; on `loadMap("maps/ubd_cave.map.ubd")`, `flagModeRefusal(rules, map.flag_modes, "tdm", "ubd_cave")` is nullopt and `seededFlags(map, rules)` holds exactly one flag, team 0, at home at the map's team-0 stand.
- Do not test: the orb's radius or height as numbers, the preset file's text (the config test owns it).

## Playtest steps

Held for the branch end (area MAP):
- `server = ftdm` in `configs/active.cfg`, `./play --host`, `/force bot spawn 2 3`, ready up, 1280x720, heavy suit: the map is `ubd_cave`; a grey stand and the MERC flag sit on the very top of a sphere floating in the middle of the central crater, well above the bowl; jet up from the plaza, land on the sphere's top and take the flag.
  - Correct: the flag is taken on touch; carrying it, a kill costs the enemy 2 lives (P-MOD-68's rule).
  - Wrong: no flag on the map, the flag floating apart from the sphere or sunk into it, the stand unreachable from the plaza on one tank of energy with a heavy.
P-MOD-68 stays valid (it now runs on `ubd_cave`); no step is superseded.

## Sequencing

1. `Layout` fields, structure, objective, modes in `gen_cave.py`; regenerate; `bazel test //maps:cave_gen_check_test`.
2. `configs/ftdm.server.cfg`; `bazel test //src/unbound/config:default_config_files_test`.
3. `tools/merge_gate.sh --config=quiet`.

Runs after CR-2; touches `gen_cave.py`, so it does not run in parallel with CR-3 or CR-5.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the orb-and-apex stand is `ubd_drop`'s shipped, playtested pattern (P-MOD-80); the heights follow from CR-2's probed layout (`probes/cave-revamp-1`, BASE `ba81b096e`).
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (server test -> world map data, server -> game: existing directions).
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
