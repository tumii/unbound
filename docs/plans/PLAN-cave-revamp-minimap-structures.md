# PLAN-cave-revamp-minimap-structures: minimap structures per level; bends drawn as ring segments

Status: ready
Branch: feature/cave-revamp
Pair: normal
Backlog source: the developer's playtest note (2026-12-21, screenshots `screenshots/screenshot_20261221_095528.png`, `_095906.png`, `_095919.png` in the branch worktree): "the minimap shows a big black box on all floors. also: it shows the stones etc. on the top floor, what happened here?". Piece CR-15 of docs/plans/PLAN-RUNWAY-cave-revamp.md (decision F10).
Concept sources: none (HUD overview).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The minimap draws only the structures of the level it shows. A curved pipe (a `k_bend` corner) is drawn as its ring, not as its bounding square. On `ubd_cave` this removes the black square of about ±108 m, which is the full highway ring's bounding rectangle filled in obsidian. It also removes the floor's rocks, crystals and houses from the crater-top view. `main` has the same two defects on every multi-level map; the fix reaches `main` with the branch merge.

## Scope

- In:
  - a new leaf `src/unbound/overview/overview_structure_levels.{hpp,cpp}` that builds one structure list per overview level, with corner bends split into ring segments;
  - `ShellMap` and `AssemblyContext` carry the per-level lists;
  - `assembleFrame` points the HUD at the shown level's list;
  - `app/main.cpp` builds the lists at both map loads.
- Out:
  - `buildOverviewStructures` and `overview_structures.hpp` (309 dependents): unchanged. The 2D bird's-eye (`render/renderer2d_impl.cpp`) keeps drawing one list with a bend's bounding quad. Follow-up below.
  - HUD drawing code (`render/hud.cpp`): unchanged. It already draws each entry as a convex quad clipped to the round minimap.
  - Bowl bends (`bend_radius_mm == 0`) and every other kind keep their single footprint quad.
  - The browser watch view and `serve`: unchanged.

## Current state

Cited from the branch at 14ac46868.

- `src/unbound/overview/overview_structures.hpp`:
  - `OverviewStructure` = { `std::array<FootprintPoint, 4> corners`; `LayerRgba fill`, `rim` }.
  - `OverviewStructures = std::vector<OverviewStructure>`.
  - `buildOverviewStructures(map)`, in `overview_structures.cpp`: one entry per structure with `structureFootprint(s).top_z_mm >= sampleGround(map, s.center_x_mm, s.center_y_mm)` (the ground sample is layer 0's, `map_data.hpp`); `corners = footprint.corners`, `fill = s.style.fill_color`, `rim = fill * k_overview_structure_rim_darken` (alpha 1). The private `rimFor` in the `.cpp` computes the rim.
- `src/unbound/world/structure_footprint.hpp`, `structureFootprint` for a bend: "the bounding rectangle, in the bend's yaw frame, of the plan-view annular sector at radii [bend_radius_mm - r_out, bend_radius_mm + r_out] ... over the revolution angles the tube occupies". A 360-degree bend therefore gives a square.
- `unbound/structure/structure_primitive.hpp`:
  - a bend's section angles run `[sweep_start_rad, sweep_start_rad + sweep_rad]` from straight below the section's centre toward local +x (outward along u);
  - the shell lies on `[radius_mm, radius_mm + thickness_mm]` for `arc_concave`, else `[radius_mm - thickness_mm, radius_mm]`;
  - the revolution runs `[0, bend_rad]` counter-clockwise from `yaw_rad`;
  - `bend_radius_mm > 0` is a corner, 0 a bowl.
- `src/unbound/shell/frame_inputs.hpp:158` `ShellMap` holds `OverviewStructures const* overview_structures`.
- `src/unbound/shell/frame_assembly.hpp:133` `AssemblyContext` holds `OverviewStructures const& overview_structures`.
- `frame_assembly.cpp:383-385` sets `hud.overview_terrain = &context.overview_levels.at(minimap_level)` and `hud.overview_structures = &context.overview_structures` (the same list on every level).
- `src/unbound/shell/shell.cpp:787-790` builds the `AssemblyContext` from `m_in.map`.
- `src/unbound/app/main.cpp:857` declares `unbound::OverviewStructures overview_structures`. It is filled at line 1123 (first load) and lines 1694-1702 (a map change), and passed in `ShellMap` at line 1883.
- `OverviewStructures m_structures` is a fixture member in these shell tests: `frame_assembly_test.cc:173,178`, `shell_test.cc:169`, `shell_smoke_test.cc:126`, `replay_free_fly_smoke_test.cc:165`, `replay_track_preview_smoke_test.cc:137`.
- `HudState::overview_structures` (`shell/hud_state.hpp`, `render/view_state.hpp`) stays `OverviewStructures const*`.
- `src/unbound/world/overview_level.hpp`: `OverviewLevels::layers` (the levels' ground layers, ascending) and `overviewLevelLayers(map)`.

## Design

Probe `probes/cave-revamp-14/` (BASE 14ac46868; sanity: `ubd_cave`'s levels are [2, 4] and `ubdev_cave_fixture`'s [0, 2], as probe `cave-revamp-11` measured; no prober fixes) ran this rule on nine shipped maps:

| map | levels | entries per level (after segmenting) |
|---|---|---|
| `ubd_cave` | 2 4 | 573, 0 (the highway ring is 36 segments, radii 98.54-106.55 m) |
| `ubd_skatepark` | 2 4 | 107, 90 |
| `ubd_rabbit_hole` | 0 2 | 0, 174 (nothing stands in the tunnels under the hill) |
| `ubd_tutorial` | 0 2 | 57, 218 |
| `ubd_stalactite` | 0 2 | 488, 0 |
| `ubd_drop`, `ubdev_pipe_park` | 0 | all |

### New leaf `src/unbound/overview/overview_structure_levels.{hpp,cpp}`

Bazel target `//src/unbound/overview:overview_structure_levels`, visibility public. Deps:
- `:overview_structures`;
- `//src/unbound/world:map_data`, `:structure_footprint`, `:volume_sample`;
- `//unbound/common:units`;
- `//unbound/structure:structure_primitive`, `:structure_style`.

No new module edge (overview → world, structure, common already exist).

The rim colour uses the same rule as `buildOverviewStructures`. The new `.cpp` computes it inline as `{fill.r, fill.g, fill.b} * k_overview_structure_rim_darken`, alpha 1; it does not reach into the other `.cpp`'s anonymous namespace.

### Public API sketch

```cpp
/// \brief The plan-view quads a flat overview draws for one structure.
/// \detail A corner bend (kind k_bend, bend_radius_mm > 0) gives n = max(1, ceil(bend_rad / (pi / 18)))
///   ring segments of equal revolution angle d = bend_rad / n. Segment i spans revolution angles
///   yaw_rad + i d to yaw_rad + (i + 1) d about (center_x_mm, center_y_mm). Its corners, counter-clockwise
///   seen north-up, are: (inner, a0), (outer / cos(d / 2), a0), (outer / cos(d / 2), a1), (inner, a1),
///   where (r, a) is the point at distance r in direction a from the centre.
///   - The shell radii are [rho_a, rho_b] = [radius_mm, radius_mm + thickness_mm] when arc_concave, else
///     [radius_mm - thickness_mm, radius_mm].
///   - m and M are the least and greatest sin(theta) over the section sweep theta in
///     [sweep_start_rad, sweep_start_rad + sweep_rad]: -1 and 1 when sweep_rad >= 2 pi; otherwise
///     taken over both ends and every odd multiple of pi / 2 inside the range.
///   - inner = max(0, bend_radius_mm + min(rho_a m, rho_b m)); outer = bend_radius_mm + max(rho_a M, rho_b M).
///   So the quads together contain the plan projection of the tube, and each quad's outer edge
///   lies outside the outer circle. Every other structure (a bowl bend included) gives one quad,
///   structureFootprint(s).corners. Pure.
[[nodiscard]] std::vector<std::array<FootprintPoint, 4>> overviewQuads(StructurePrimitive const& s);

/// \brief One overview structure list per overview level.
struct OverviewStructureLevels {
    /// \brief levels[k] holds the entries drawn while the minimap shows level k.
    std::vector<OverviewStructures> levels;
    /// \brief levels[level] when level < levels.size(), else an empty list (a fixture or a map
    ///   without levels draws no structures instead of failing).
    [[nodiscard]] OverviewStructures const& at(std::uint32_t level) const;
};

/// \brief The map's overview structures split by the level they stand on.
/// \detail levels.size() == level_layers.size().
///   - A structure is skipped exactly when buildOverviewStructures skips it:
///     structureFootprint(s).top_z_mm < sampleGround(map, center_x_mm, center_y_mm).
///   - Each kept structure gives one entry per quad of overviewQuads(s), with the structure's
///     fill and the rim fill * k_overview_structure_rim_darken (alpha 1).
///   - Each entry goes to levels[k] for the greatest k with
///     layerSurfaceAt(map, level_layers[k], c).height_mm <= structureFootprint(s).top_z_mm, where c
///     is the mean of the entry's four corners. It goes to level 0 when no k qualifies.
///   - Within a level, entries keep map order, a bend's segments in order of i.
///   Built once per map. Cost: one ground sample per structure and one layer sample per entry
///   and level. Pure.
/// \pre level_layers is non-empty, ascending, even indices below map.layers.size()
///   (OverviewLevels::layers of this map); map as buildOverviewStructures requires.
[[nodiscard]] OverviewStructureLevels buildOverviewStructureLevels(
    GameMap const& map, std::span<std::uint32_t const> level_layers);
```

### Shell and app

- `frame_inputs.hpp` `ShellMap::overview_structures` becomes `OverviewStructureLevels const*`, documented as "one overview structure list per map level". Add the dep on `//src/unbound/overview:overview_structure_levels` to `frame_inputs`.
- `frame_assembly.hpp` `AssemblyContext::overview_structures` becomes `OverviewStructureLevels const&`, documented as "the map's overview structures per level". `assembleFrame`'s doc gains, after "hud.overview_terrain = &context.overview_levels.at(level)": "and hud.overview_structures = &context.overview_structures.at(level)". `frame_assembly.cpp:385` does exactly that. Add the dep to `frame_assembly`.
- `shell.cpp` needs no edit; `*m_in.map.overview_structures` now has the new type.
- `app/main.cpp`:
  - the variable at line 857 becomes `unbound::OverviewStructureLevels overview_structures;`;
  - line 1123 becomes `overview_structures = unbound::buildOverviewStructureLevels(map, overview_levels.layers);`;
  - lines 1694-1695 become `unbound::OverviewStructureLevels next_structures = unbound::buildOverviewStructureLevels(*loaded, next_levels.layers);`;
  - add the include and the dep to `//src/unbound/app:main`.
- The five shell test fixtures listed in Current state change their member to `OverviewStructureLevels m_structures;` (empty: `at` gives an empty list), plus the include and the BUILD dep.

### Blast radius

- `overview_structures.hpp` and `structure_footprint.hpp` are untouched.
- New target: 0 dependents before this plan.
- `//src/unbound/shell:frame_inputs`: 37 dependents. `//src/unbound/shell:frame_assembly`: 16 dependents.
- About 14 files across 3 modules (overview, shell, app), most of them one-line type swaps. Expected size under 80 coder turns.

### Derived data

None: no map, wire, snapshot or kernel change. The overview grids (`OverviewLevels`) are unchanged.

## Acceptance criteria

- `src/unbound/overview/overview_structure_levels.{hpp,cpp}` exist with the API above.
- `overview_structures.hpp` and `structure_footprint.hpp` are unchanged (`git diff` on the branch).
- `frame_assembly.cpp` sets `hud.overview_structures = &context.overview_structures.at(minimap_level)`.
- `main.cpp` calls `buildOverviewStructureLevels` at both map loads, with that load's `OverviewLevels::layers`.
- On `ubd_cave`, `buildOverviewStructureLevels(map, overviewLevelLayers(map))`:
  - `.at(1)` is empty;
  - no entry of `.at(0)` contains the origin (the black square is gone);
  - the obsidian entries are the ring's 36 segments, and each segment's corners lie within the ring's radii as overviewQuads states.
- Every test and `tools/merge_gate.sh` pass.

## Test contract

Tester, from the header only. New tests in `src/unbound/overview/overview_structure_levels_test.cc` with hand-built maps (`src/unbound/testing/map_fixtures.hpp`) and baked maps as data.

- `overviewQuads`:
  - Classes: a box gives one quad equal to its footprint; a bowl bend gives one quad equal to its footprint.
  - A full-ring corner bend (bend_rad 2 pi, sweep 2 pi) gives 36 quads; a 90-degree corner bend gives 9; a 5-degree bend gives 1.
  - Every quad is counter-clockwise (positive signed area).
  - For a full ring: no quad contains the bend centre; every quad corner lies at a distance from the centre within [inner, outer / cos(d / 2)]; the point at distance (inner + outer) / 2 in the direction of each segment's middle angle lies inside that segment's quad.
  - Partial sweep: a concave section swept only below its axis (sweep_start -pi/2, sweep pi) has inner = bend_radius - radius - thickness and outer = bend_radius + radius + thickness, so its section reaches both sides. One swept only outward (sweep_start 0, sweep pi/2) has inner = bend_radius (m = 0).
- `buildOverviewStructureLevels`:
  - levels.size() equals level_layers.size().
  - On a hand-built two-level map (floor, ceiling, top as flat layers), a box standing on the floor whose top is below the top layer goes to level 0; a box standing on the top goes to level 1; a box buried below layer 0's ground is in no level.
  - On a one-level map every kept structure is in level 0.
  - Each entry's fill equals its structure's fill, and its rim is fill × k_overview_structure_rim_darken with alpha 1.
  - `at` past the end returns an empty list.
- Baked `ubd_cave` (data `//maps:ubd_cave`): `.at(1)` is empty and no entry of `.at(0)` contains the origin.
- Baked `ubd_skatepark`: both levels are non-empty.
- Smoke: `frame_assembly_test` on `ubdev_cave_fixture` or a hand-built two-level map. With the viewer on the floor, `hud.overview_structures == &context.overview_structures.at(0)`; after climbing past the boundary, `== &...at(1)`.
- Not tested: the segment count's constant (pi / 18) beyond the classes above, exact colours, counts per shipped map.

## Playtest steps

New, area HUD (held in the runway, numbered at the branch end): `./play --host`, `/force map ubd_cave`, `bots 0`, 1280x720 and 1920x1080.
- On the cave floor the minimap shows the highway as a thin dark ring through the four walls, around a light-shaded centre. Rocks, houses and crystals show as small marks.
- Jet up through the middle hole: after the switch to the crater top, the minimap shows the top's relief and the five holes, with no rock, house or crystal mark and no ring.
- Wrong: a dark square in the middle of the minimap on either level, or the floor's marks over the top view.
- `/force map ubd_skatepark`: both floors show their own structures.

## Sequencing

May run in parallel with any `gen_cave.py` piece (no map file is touched).

1. Coder: the new leaf with its BUILD target. The tree builds; nothing uses it yet.
2. Coder: in one commit, the type swaps in `frame_inputs.hpp` and `frame_assembly.{hpp,cpp}`, the five shell test fixtures, and `main.cpp`, with their BUILD deps. The tree builds and every existing test passes.
3. Tester: the test contract.

## Out of scope / follow-ups

- The 2D bird's-eye (`renderer2d_impl.cpp`) still draws `buildOverviewStructures`, with a bend's bounding quad. Switching it to `overviewQuads` changes the 309-dependent header's contract; the orchestrator files a low issue for it at merge.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch with `\brief`, `\pre`, `\detail`.
- [x] Numbers from probe `cave-revamp-14` (36 segments, radii 98.54-106.55 m, level counts); the rule was rechecked on the table.
- [x] Current state cited from code read on 14ac46868.
- [x] Probe with passed sanity; derived data: none.
- [x] Playtest absolute; no superseded step (P-MAP-43's cave sub-bullet speaks of the terrain only).
- [x] No new module edge; the shared 309-dependent header is untouched.
- [x] Blast radius filled in; about 14 small files, 3 modules: one buildable step each.
- [x] Simulation untouched.
- [x] Every In line covered; open questions empty.
