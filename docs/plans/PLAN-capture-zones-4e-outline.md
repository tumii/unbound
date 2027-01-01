# PLAN-capture-zones-4e-outline: marked structures draw their base's team colour

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md` ("territories owned by one team get e.g. outlines in that team's color")
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A structure marked in the map is outlined in the colour of the team that holds its base right now. A captured side base changes colour at once; while it is neutral it keeps the map's normal outline.

## Scope

In:
- The outline colour of marked structures in the 3D view, its map view and the 2D side view.
- The live team of each spawn zone in every frame, not only on the spawn screen.

Out:
- The flat minimap and the 2D bird's-eye view: they never draw an authored outline (`overview/overview_structures.hpp`).
- Fill and grid colours, line width.
- Marks in any shipped map.

## Current state

After `PLAN-capture-zones-4d-mark.md`: `StructureStyle::outline_spawn_zone`. After `PLAN-capture-zones-4c-look.md`: the scene viewer's `--zone-owner`.

- `src/unbound/render/structure_renderer.cpp`: `render` packs `draw.style` of every run through `makeStructureFragUniforms`, which in overview mode replaces only an outline of alpha 0; `renderOutlineSurfaces` skips the outline pass when `structureOutlinesWanted` finds no outline alpha above 0.
- `src/unbound/render/renderer.cpp` `drawStyledStructureSlices` draws `sliceStructureColors(s.style)`; its one caller is `renderer2d_impl.cpp`.
- `src/unbound/shell/frame_assembly.cpp` fills `spawn_zone_effective_teams` from `zoneOwnersForMap` and `effectiveSpawnZoneTeam`, only while `show_spawn_zones`. Every reader in the renderers sits behind `show_spawn_zones`.
- No issue file is closed.

## Design

- **Rule.** The spawn zone's live team is a numbered team: the outline is that team's `effect` colour at alpha 1. Otherwise (neutral, closed, unbound, unmarked, index outside the list) the style's own outline. Alpha 1 makes a marked structure show its team also where the map default has no outline.
- The rule is one pure function in a new leaf header that both backends use.
- The colours follow the viewer's colour settings, as flags and zones do.
- The mode plays no part: a marked home base has its team's colour in a teamless mode too.
- The 3D renderer resolves the style per run and frame, so nothing is rebuilt on a capture. Runs of different bases never merge, because `outline_spawn_zone` is part of the style.
- `scripts/dependency_rules.txt` gains: `render:team_outline -> structure`, `-> world`, `-> game`; `render:backend_2d -> render:team_outline`, `render:structure_renderer -> render:team_outline`.

### Public API sketch

`src/unbound/render/team_outline.hpp`, target `//src/unbound/render:team_outline`:

```cpp
/// \brief The numbered team whose colour outlines a structure of `style`, or 0 for its own outline.
/// \detail `spawn_zone_teams[style.outline_spawn_zone]` when that index lies inside the list and
///   the entry is a numbered team (isNumberedTeam), else 0. An empty list gives 0. Pure.
[[nodiscard]] constexpr std::uint8_t outlineTeam(StructureStyle const& style,
                                                 std::span<std::uint8_t const> spawn_zone_teams);

/// \brief The style a structure draws in now: `style`, with `outline_color` replaced by
///   `paletteTeam(palette, t).effect` (each of r, g, b the byte / 255) at alpha 1 when
///   `t = outlineTeam(style, spawn_zone_teams)` is not 0.
/// \detail `spawn_zone_teams` is FrameScene::spawn_zone_effective_teams. Everything else in the
///   style is unchanged. Pure.
[[nodiscard]] StructureStyle drawnStructureStyle(StructureStyle const& style,
                                                 std::span<std::uint8_t const> spawn_zone_teams,
                                                 ColorPalette const& palette);
```

`src/unbound/render/structure_renderer.hpp`:
- `structureOutlinesWanted(batches, overview, std::span<std::uint8_t const> spawn_zone_teams = {})`: also true when some non-feature batch has `outlineTeam(...) != 0`.
- `renderOutlineSurfaces` gains a last parameter `std::span<std::uint8_t const> spawn_zone_teams`, passed on to it.
- `render` gains last parameters `std::span<std::uint8_t const> spawn_zone_teams, ColorPalette const& palette`; every run that is not a feature draws in `drawnStructureStyle(run style, spawn_zone_teams, palette)`. `\pre` both calls of a frame get the same list.

`src/unbound/render/renderer.hpp`: `drawStyledStructureSlices` takes `spawn_zone_teams` and `palette` before `visible` and draws `sliceStructureColors(drawnStructureStyle(...))`.

`src/unbound/render/renderer_api.hpp`, `spawn_zone_effective_teams`: "set in every frame of a map with spawn zones; also colours marked structures (render/team_outline.hpp)". `frame_assembly.hpp` the same; its loop leaves the `show_spawn_zones` block.

### Blast radius

Dependents, at bc3f72790: `//src/unbound/render:api` 336 (comment only), `structure_renderer` 23, `//src/unbound/shell:frame_assembly` 22, `backend_2d` 22, `backend_3d` 20.
Size: 14 files (`team_outline.hpp/.cpp`, `structure_renderer.hpp/.cpp`, `renderer.hpp/.cpp`, `renderer2d_impl.cpp`, `renderer3d_impl.cpp`, `renderer_api.hpp`, `frame_assembly.hpp/.cpp`, `scene_viewer.cpp`, `BUILD.bazel`, `dependency_rules.txt`) and one scene script; two modules and the scene viewer, about 45 coder turns.
`main` has changed `frame_assembly.*` and `scene_viewer.cpp` since the fork, and the visual branch has rewritten parts of `structure_renderer.*` and both renderers, so those merges may conflict.

### Derived data

None.

## Acceptance criteria

1. On `ubdev_side_base` the south box is outlined in team 1's effect colour and the north box in team 2's. The east box has the map's black outline while its zone is neutral, and its owner's colour otherwise.
2. This holds in the 3D view, the 3D map view and the 2D side view.
3. Every map without a mark draws as before.
4. Before the first match state, home bases have their colours and the side base its normal outline.

## Test contract

- `outlineTeam`: index -1, 0, last, size; entries 0, 1, 4, 5, `k_zone_neutral`, `k_zone_closed`; empty list.
- `drawnStructureStyle`: owned and neutral; a style whose own outline has alpha 0; fill, grid and index unchanged; a palette with changed team colours.
- `structureOutlinesWanted`: a marked batch without an own outline, with its zone owned (true) and neutral (false); the same as a feature batch (false); two arguments as before.
- `mergeStructureBatches`: two neighbours that differ only in `outline_spawn_zone` stay two runs.
- Frame assembly: `spawn_zone_effective_teams` is filled while playing and on the spawn screen, one entry per spawn zone; empty for a map without spawn zones; an owner list of another map's size reads as authored owners.
- Smoke scenario: load `ubdev_side_base`, zone owners {0} then {2}: `drawnStructureStyle` of its three structures gives teams 1, 2, none, then 1, 2, 2.
- Do not test: pixel colours, line widths, palette values.

Scene: `tools/scene_viewer/scenes/structure_team_outline_a_side_base.sh` on `ubdev_side_base`, 1280x720: the east box in 3D and in the 2D side view, and the 3D map view with all three boxes, each with `--zone-owner` 0, 1 and 2. The scene viewer fills `spawn_zone_effective_teams` in every frame for it.

## Playtest steps

- P-FUNNEL-46 A side base changes hands in play. `./play --host`, mode ctf, `bots 0`, default graphics, 1280x720, 3D, then `/dev_test_map ubdev_side_base`; a second client `./play --connect 127.0.0.1`. Host on CORE, client on DEEP. The host carries the side base's flag to its own flag at home while the client watches the side base from about 60 m; then the client does the same.
  Correct: from that distance the client can tell at a glance who holds the base, by the flag and by the box's outline; both change together at the capture; the flag still reads as a MERC flag; the spawn screen shows the neutral base in grey, clearly not one's own.
  Wrong: the outline is lost against the ground or the sky, the owned flag is taken for a team's home flag, or the grey zone looks open for a pick. Over-corrected: the coloured outlines draw more attention than players do.

Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `team_outline` with its rules lines.
2. Frame assembly and scene viewer fill the teams in every frame.
3. The 3D renderer.
4. The 2D view.
5. The scene script.

Needs 4c and 4d merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every criterion was checked against the rule and the marks of `ubdev_side_base`.
- [x] Every "Current state" claim is cited from code read for this plan (4c and 4d from their plans, since they have not landed).
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] The playtest step asks only for what a person judges; its ID is free on this branch.
- [x] No "with tests" in coder steps; no merge or rebase asked of the coder.
- [x] New module edges are listed and go one way: `team_outline` depends on nothing in render.
- [x] Blast radius filled in; the one wide header changes in a comment only.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
