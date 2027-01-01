# PLAN-capture-zones-4d-mark: a map marks structures that take their base's team outline

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md` ("if you set that option in the map: outline color: team (rather than the map default)")
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map author writes `"outline_color": "team"` on a structure, and the baked map knows which base the structure belongs to. This works for home bases and side bases alike. Nothing draws differently yet; that is `PLAN-capture-zones-4e-outline.md`.

## Scope

In:
- The manifest value, the bake rule, the map file, the export, the editor.
- The marks in `ubdev_side_base`.

Out:
- Drawing (4e).
- `"team"` for the map-wide `structure_outline_color`, for regions, and for features and their blocks.
- Marks in any shipped map.

## Current state

- `unbound/structure/structure_style.hpp` `StructureStyle`: fill, grid and outline colour. The bake resolves it into every `StructurePrimitive::style`; render alone reads it. `mergeStructureBatches` (`render/structure_renderer.cpp`) merges neighbours with an equal style.
- `src/unbound/world/map_compile_lib.cpp`: `parseStructureIn` reads `structure.outline_color` with `parseLayerRgba`; `resolvePlacement` overlays it; `placeStructures` emits cut pieces, bowl ends and mirror copies, all copies of the resolved host; `map.spawn_zones` is set later in `bakeMap`, before `transformMapOrientation`; `exportedPlacement` writes a colour where it differs from the map default.
- `src/unbound/world/map_data.cpp` writes the twelve colour floats of each structure, and separately those of `structure_style` and of styled regions. `k_map_format_version` is 0x0002'4D56 here and 0x0001'4D56 on `main`.
- `maps/tools/editor/model.js` copies `outline_color` with `.slice()`, which keeps a string, so "team" already survives a load and save; `editor.js` shows it in a colour field, which cannot show a string.
- No issue file is closed.

## Design

- **Which base.** A marked structure belongs to the spawn zone whose anchor (`planShapeAnchorMm`) is nearest in plan to the structure's centre; a tie takes the lowest index. Each baked structure is looked up by its own centre, so a mirror copy in the other half belongs to the other team's base. It is a nearest rule and not "inside the zone", so a tower beside the zone can be marked and a cut piece near the rim cannot fail the bake.
- The team is not baked: it is the spawn zone's live team, which for a home base is its fixed team and for a side base its owner (4e).
- **Own outline.** A marked structure's normal outline is the map default, because its `outline_color` key holds "team".
- **Bake order.** `resolvePlacement` sets a marked host's `outline_spawn_zone` to 0, and a pass directly after `validateSpawnZones` replaces every value >= 0 by the nearest zone.

### Public API sketch

`unbound/structure/structure_style.hpp`, last member:

```cpp
/// \brief Index into `GameMap::spawn_zones` of the base whose team colours this structure's
///   outline, or k_no_outline_spawn_zone (then `outline_color` is always the outline). Set by the
///   bake for a structure authored with "outline_color": "team"; always k_no_outline_spawn_zone in
///   GameMap::structure_style, in a region's style and in a feature block's.
std::int32_t outline_spawn_zone = k_no_outline_spawn_zone;
```

with `inline constexpr std::int32_t k_no_outline_spawn_zone = -1;` before the struct.

`src/unbound/world/map_compile_lib.hpp`:
- `StructurePlacement::outline_team`: `bool`, default false, "`"outline_color": "team"`; then `outline_color` is absent".
- `parseManifest`: "a structure's `outline_color` may also be the string "team"; any other value that is not a colour fails `structure.outline_color: expected [r, g, b, a] in [0, 1] or "team"`. In a feature block "team" fails `<block>: "outline_color": "team" is not supported in a feature block`." A feature's own, a region's and the map default's key keep the colour rule.
- `bakeMap`: "each structure from a placement with `outline_team` (cut pieces, bowl ends and mirror copies included) gets `style.outline_spawn_zone` = the index in `map.spawn_zones` whose planShapeAnchorMm is nearest in plan to that structure's own centre, the lowest index on a tie; a map without spawn zones fails `bake: structure N has outline_color "team", but the map declares no spawn zones` (N the authored index)".
- `exportMap`, `serializeManifest`: "a structure with `outline_spawn_zone >= 0` emits `"outline_color": "team"`, so baking the export gives the same index".

`src/unbound/world/map_data.hpp`: `k_map_format_version` becomes 0x0003'4D56; `saveMap` writes the index as int32 directly after the structure's outline colour; `loadMap` throws "bad outline spawn zone" for a value below -1 or not below the spawn zone count, checked once the spawn zones are read.

Editor: a structure's panel gets a checkbox "team outline"; ticked sets `outline_color` to "team" and hides the colour field, unticked sets `null`. `validate` in `model.js` adds "structure <i>: a team outline needs a spawn zone" when the model has none.

`maps/ubdev_side_base_source/gen_side_base.py`: all three boxes get `"outline_color": "team"`. Their nearest spawn zones are 0, 1 and 2, in order.

### Blast radius

Dependents, at bc3f72790: `//unbound/structure:structure_style` 1176, `//src/unbound/world:map_data` 1120, `map_compile_lib` 296. Nearly the whole tree rebuilds and every map is baked again, so both headers change in the first commit, by one member and one number, and no later step touches them.
Size: 9 files (`structure_style.hpp`, `map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `editor.js`, `model.js`, the generator and its `ubdev_side_base.json`), about 35 coder turns. None of these has changed on `main` since the fork.

### Derived data

- Every baked map (format version); `bazel build //...` bakes them. Copies in `maps/` used outside Bazel need a fresh copy.
- `ubdev_side_base.json`, from the generator. Its `--check` passes.
- No kernel hash, snapshot or wire change: the sim never reads a style.

## Acceptance criteria

1. Every manifest without "team" bakes to the same `GameMap` as before, with `outline_spawn_zone` -1 everywhere.
2. In `ubdev_side_base` the south, north and east box have the index of team 1's, team 2's and the side base's spawn zone.
3. On a map mirrored across y with a marked box in the south and team zones in both halves, the two boxes have different indices.
4. Export and bake again gives the same indices.
5. A map file of the older version fails to load with the rebake hint.

## Test contract

- `parseManifest`: "team", a colour, absent; "Team", "", a number and a three-number array rejected with the message; "team" in a feature block, on a feature, on a region and as the map default rejected.
- `bakeMap`: nearest of several zones, a centre outside every zone, a tie, cut pieces, bowl ends, mirror copies over x, y and both, `flip_x` with a quarter turn, no spawn zones (error names the authored structure); an unmarked structure between marked ones stays -1.
- `saveMap`/`loadMap`: -1, 0 and the last index round-trip; -2 and the count are rejected; the older version is rejected.
- `exportMap`: marked and unmarked; baking the export gives the same indices.
- Smoke scenario: load the baked `ubdev_side_base` and check criterion 2 through `effectiveSpawnZoneTeam`: 1, 2 and `k_zone_neutral`.
- Do not test: the byte offset of the field, the editor's layout.

## Playtest steps

None: nothing draws differently yet. Supersedes none.

## Sequencing

1. `StructureStyle` member, `saveMap`/`loadMap` and the version.
2. Parse, bake and export.
3. The generator with its json.
4. The editor.

Each step builds on its own and ends in a commit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new declaration in the API sketch has `\brief`.
- [x] Every criterion was checked against the nearest rule. For `ubdev_side_base` from its generator: box (-15, -95) m is 15.8 m from zone 0's centre (0, -90), box (15, 95) as far from zone 1's (0, 90), box (85, 0) is 10 m from zone 2's (75, 0); every other zone is over 100 m away.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Derived data is listed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new module edge.
- [x] Blast radius filled in; the two wide headers change in one small first step.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line; the editor has no test and is checked by the reviewer.
- [x] Open questions empty.
