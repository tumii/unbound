# PLAN-cave-revamp-orb-look: a 5 m brilliant white orb with a black outline

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: the developer's decision on the runway's open "Orb size and look" point (via the orchestrator, 2026-12-20): "Orb: radius 5 m, brilliant white with a black outline". Piece CR-12 of docs/plans/PLAN-RUNWAY-cave-revamp.md.
Concept sources: guidance/unbound - gametypes.csv row "maps: are always symmetrical, ..." (the orb stays on both mirror axes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The art critic on CR-4 found the 3 m grey orb, which carries the team-0 flag, too small and too close to the walls' grey to read as the cave's centre piece.
The developer chose a 5 m orb in brilliant white with a black outline.
The flag stand keeps its height, so jetting up to the flag is exactly as hard as before.

## Scope

- In: `maps/ubd_cave_source/gen_cave.py`: the orb's radius, centre height and colours (`Layout` fields, the sphere record, the docstring Contract); regenerated `ubd_cave.json`; the map test's orb checks (tester).
- Out:
  - The flag stand's position (stays at 29 m) and the stand's or flag's look (drawn by the entity renderer, not the map).
  - Any other structure's colour (CR-13 colours the houses and the highway).
  - The map's default structure style (`structure_fill_color` and friends stay absent).

## Current state

- `gen_cave.py` `Layout`: `orb_radius_m: float = 3.0`, `orb_centre_m: float = 26.0` (lines 137-138). `build()` writes the sphere `{"kind": "sphere", "center_mm": [0, 0, mm(lay.orb_centre_m)], "radius_mm": mm(lay.orb_radius_m)}` (line 553) and the team-0 `flag_stand` at `[0, 0, mm(lay.orb_centre_m + lay.orb_radius_m)]` = 29000 mm (line 555). The docstring Contract (lines 57-59) says: "Orb: a sphere of `orb_radius_m` centred on both mirror axes at `orb_centre_m` height, floating in the middle of the crater, with the team-0 flag stand on its apex. Its bottom (`orb_centre_m` - `orb_radius_m`) lies more than 15 m above the bowl floor at the origin."
- Structure colour keys (`src/unbound/world/map_compile_lib.hpp`, `StructurePlacement` and the parse rules near line 281): each structure object may carry `fill_color`, `grid_color` and `outline_color`, each `[r, g, b, a]` in [0, 1]. A missing key inherits the map default `StructureStyle{}` (`unbound/structure/structure_style.hpp`): fill 0.80 grey, grid 0.744 grey, outline alpha 0, which means no outline. The baked structure carries its style in `StructurePrimitive::style`.
- The structure renderer draws a screen-space outline at silhouettes and creases of every structure whose `outline_color.a > 0` (`src/unbound/render/structure_renderer.hpp`, lines 26-104), so a sphere gets a black rim along its silhouette.
- `src/unbound/world/ubd_cave_map_test.cc` `TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand` samples the origin's structure column every 10 mm (`structureAt`, `k_column_step`). It expects one run whose top equals the stand's z within 10 mm and whose bottom lies more than 15 m above layer 2 at the origin.
- The bowl floor at the origin is 2 m today, and −6 m once CR-10 (`PLAN-cave-revamp-feedback-shape.md`) lands.

## Design

Module: `maps` (data); the test edit is in `world`. No C++ outside tests and no new dependency edge.

- `Layout`:
  - `orb_radius_m` becomes 5.0 (developer's decision).
  - `orb_centre_m` becomes 24.0, so the apex `orb_centre_m + orb_radius_m` stays at 29.0 m. This is an engineering choice: the stand keeps CR-4's height, so the heavy's climb from the plaza (10 m) stays 19 m and CR-4's held playtest step still holds.
  - New: `orb_fill_color: tuple = (1.0, 1.0, 1.0, 1.0)` (brilliant white, developer).
  - New: `orb_grid_color: tuple = (0.93, 0.93, 0.93, 1.0)`. This is the default style's grid-to-fill ratio (0.744 / 0.80 = 0.93) applied to white, so the grid still shows the sphere's curvature.
  - New: `orb_outline_color: tuple = (0.0, 0.0, 0.0, 1.0)` (black, developer).
- The sphere record gains `"fill_color": list(lay.orb_fill_color)`, `"grid_color": list(lay.orb_grid_color)` and `"outline_color": list(lay.orb_outline_color)`. The objective's line is unchanged; it still reads `orb_centre_m + orb_radius_m`.
- Docstring Contract, the orb bullet, gains: "in `orb_fill_color` with a `orb_outline_color` outline; the apex (the stand) stays at 29 m whatever the radius".
- Numbers checked:
  - The orb spans 19 m to 29 m over the origin and 5 m sideways.
  - The bowl floor at the origin is 2 m today and −6 m after CR-10, so 17 m or 25 m of air lie under the orb. Both exceed the contract's 15 m.
  - The middle hole is 48 m in radius today and 24 m after CR-10, and the ceiling's edge lies at r ≥ 24 m, 19 m beside the orb's side. The arch sectors start at u 24.1 m.
  - CR-13's crystals hang at r ≥ 40 m. The runway's P4 keeps every other piece at r ≥ 40 m from the origin; the orb's 5 m radius stays inside that.

### Public API sketch

None.

### Blast radius

- No header changes. `//maps:ubd_cave`'s dependents rerun (70 targets, runway "Measured facts").
- Size: `gen_cave.py` and `ubd_cave.json` for the coder; one test file for the tester. About 15 coder turns.

### Derived data

- `ubd_cave.map.ubd` (build product). The five layer PNGs and the sky image are unchanged (no terrain change).
- Kernel hash, snapshot, wire: unchanged.
- `docs/status/maps.md`'s `ubd_cave` orb wording (orchestrator, at merge).

## Acceptance criteria

- `bazel test //maps:cave_gen_check_test` passes, and rerunning `python3 maps/ubd_cave_source/gen_cave.py` leaves `git status` clean.
- `git diff --stat` of the plan's commits lists no `.png`.
- In `ubd_cave.json`, the one `sphere` structure has `radius_mm` 5000, `center_mm` [0, 0, 24000], `fill_color` [1.0, 1.0, 1.0, 1.0], `grid_color` [0.93, 0.93, 0.93, 1.0] and `outline_color` [0.0, 0.0, 0.0, 1.0]. The team-0 `flag_stand` is at [0, 0, 29000].
- The tester's tests below pass, and `tools/merge_gate.sh --config=quiet` passes.

## Test contract

In `src/unbound/world/ubd_cave_map_test.cc`, change the orb section:
- `TheOrbIsOneFloatingRunAtTheOriginWhoseTopCarriesTheStand` stays as it is; it must still pass. Its bottom check (more than 15 m above layer 2 at the origin) holds both before and after CR-10.
- New: `TheOrbIsWhiteWithABlackOutline`. Find the structures that contain the point (0, 0, stand z − 1000 mm): iterate `map.structures` with `structureContainsPoint` (dep `:structure_contains`). Expect exactly one, with:
  - `style.fill_color` = (1, 1, 1, 1);
  - `style.outline_color` = (0, 0, 0, 1);
  - `style.grid_color` rgb each in [0.85, 1.0), so a grid shows on white;
  - every component within 1e-6.
- New: `TheOrbIsWiderThanAHeavyStandingOnItsApex`. Test the same structure at the points (±4000, 0, stand z − 5000) and (0, ±4000, stand z − 5000), which lie at the orb's centre height. All four are contained. This pins a radius of at least 4 m by relation, not the exact 5 m.
- Do not test: the exact radius, the centre height, or the grid colour's exact value.

## Playtest steps

None of its own.
The held CR-4 step (area MOD, "a grey stand and the MERC flag sit on the top of the sphere ...") stays valid: the stand height is unchanged.
At the branch end, the orchestrator rewords "the sphere" to "the white sphere with a black rim" in that step.
The look itself goes to the art critic after the reviewer (runway F5).
Suggested shot: plaza overview at 35000,-80000,24000 looking at 0,0,24000, at 1280x720.

## Sequencing

1. `Layout` fields, the sphere record's colours and the docstring in `gen_cave.py`. Regenerate with `python3 maps/ubd_cave_source/gen_cave.py`, then run `bazel test //maps:cave_gen_check_test`.
2. `tools/merge_gate.sh --config=quiet`.

This plan touches `gen_cave.py` and `ubd_cave.json`, so it does not run in parallel with CR-10, CR-11, CR-13 or CR-14.
It does not depend on CR-10 (its numbers hold before and after), so the orchestrator may run it before or after CR-10.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. (Apex 24 + 5 = 29; bottom 19 m against bowl floors of 2 and −6 m; grid 0.744 / 0.80 = 0.93.)
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the stand height is unchanged from CR-4, and the orb lies inside the runway's 40 m keep-out. No new reach premise, so no probe.
- [x] Playtest steps hold only what a human must see; none is added; the held CR-4 step is reworded at the branch end.
- [x] No new dependency edge; no shared header; the plan fits the size limit.
- [x] Simulation invariants hold (map data only).
- [x] Open questions empty.
