# PLAN-own-team-spawn-zones: the spawn screen draws only the zones the player's side can use

Status: ready
Pair: low
Backlog source: docs/backlog/advent-18-spawning.md ("spawn locations shall only be drawn of the own team")
Concept sources: none (no `guidance/` row covers the spawn screen; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 2. Can run in parallel with `PLAN-own-team-spawn-markers` and `PLAN-role-counts` (disjoint files).

## Goal

Today the spawn screen paints every team's spawn zones: the player's own at full strength, the others dimmed. After this plan it paints only the zones the player's side can spawn in. On the team step, hovering a team still shows that team's zones, so the choice reads at a glance. Spectators still see every zone.

## Scope

- In: one render-side predicate `spawnZoneShown`; both drawing sites (3D `SpawnZoneRenderer`, 2D bird's-eye `drawSpawnZonesBirdsEye`) draw nothing for a zone it rejects.
- Out: which team the shell passes (`FrameScene::spawn_zone_team`, unchanged: the hovered team on the active team panel, else the picking team); the dimming and veil rules for the zones still drawn; spawn markers (`PLAN-own-team-spawn-markers`); the pick rule (`acceptSpawnPick`, `selectSpawn`).

## Current state

- `src/unbound/render/renderer_api.hpp:536-549` `FrameScene`: `show_spawn_zones`, `spawn_zone_team` (the team whose zones light), `spawn_zone_effective_teams` (live owners, read only through `render3d::teamOfFill`), `spawn_zone_own_dimmed`, `spawn_zone_veil`.
- `src/unbound/shell/frame_assembly.hpp:360`: `spawn_zone_team` is `funnel.hovered_team` while the team panel is active and a team is hovered, else `pickingTeam(funnel)`; `spawn_zone_own_dimmed` is true on the active team panel with nothing hovered, and while any other panel than the map is active. `pickingTeam` is 0 before a team pick and `k_spectator_team` (255, `unbound/game/game_mode.hpp:114`) while watching.
- `src/unbound/world/spawn_zone.hpp:80` `zoneTeamServes(zone_team, team_id)`: false for `k_zone_closed`; else true when `zone_team == 0`, `team_id == k_merc_team` (0) or they are equal.
- `src/unbound/render/spawn_zone_mesh.hpp:91` `teamOfFill(authored, effective_teams, zone_index)`: the one way both sites learn a fill's team.
- 3D: `src/unbound/render/spawn_zone_renderer.cpp:316` `SpawnZoneRenderer::prepare` gives each zone a fill tint and an outline colour (`spawnZoneTint`, `spawnZoneOutlineColor`, dim factor `k_spawn_zone_foreign_dim` in `render/visuals.hpp:347`) with `serves_viewer = !own_dimmed && zoneTeamServes(dim_team, viewer_team)`; `render` draws every zone (`renderer3d_impl.cpp:2233-2247`).
- 2D: `src/unbound/render/renderer.cpp:2299` `drawSpawnZonesBirdsEye`: one `SDL_RenderGeometry` per fill in `SDL_BLENDMODE_MUL`, tint from the same rule.
- No other site draws spawn zones (`grep` for spawn zone in `render/`, `overview/`, `app/`: `cutaway.cpp` reads zones for cut-away geometry, not for drawing them).
- Playtests touching this: P-FUNNEL-01 (hover lights a team's zones), P-FUNNEL-16 (MERC: every zone lit as yours), P-FUNNEL-19 (zones tint the map). All stay valid.

## Design

- Add `render3d::spawnZoneShown` to `src/unbound/render/spawn_zone_mesh.hpp`, beside `teamOfFill`. Target `//src/unbound/render:spawn_zone_mesh` gains a dep on `//unbound/game:game_mode` if it lacks one (for `k_spectator_team`; `render -> game` is allowed in MAP).
- `SpawnZoneRenderer::prepare`/`render`: a zone whose `spawnZoneShown(teamOfFill(...), viewer_team)` is false contributes nothing: no fill and no outline. How (skip its draw, or give it the multiply identity white and a zero-alpha outline) is the coder's choice, as long as the frame is unchanged where that zone lies.
- `drawSpawnZonesBirdsEye`: `continue` for a fill whose `spawnZoneShown(...)` is false.
- The colour of a zone still drawn follows today's rule unchanged (`serves_viewer`, `own_dimmed`, veil).
- Consequence, intended: a closed zone (`k_zone_closed`, slice wars) is no longer drawn for players, only for spectators.

### Public API sketch

```cpp
// src/unbound/render/spawn_zone_mesh.hpp
namespace unbound::render3d {

/// \brief Whether the spawn screen draws a zone currently serving `zone_team` (teamOfFill's
///   result) for a viewer whose zones light for `viewer_team` (FrameScene::spawn_zone_team):
///   true when `viewer_team == k_spectator_team`, else exactly zoneTeamServes(zone_team,
///   viewer_team). Shared by both backends' zone drawing; a rejected zone draws neither fill nor
///   outline. Pure, constexpr.
/// \detail So: a spectator sees every zone, closed ones included; viewer 0 (teamless mode, or no
///   team picked yet) sees every open zone; a viewer on team t >= 1 sees open zones of team t and
///   of team 0 and nothing else.
[[nodiscard]] constexpr bool spawnZoneShown(std::uint8_t zone_team, std::uint8_t viewer_team);

}  // namespace unbound::render3d
```

`FrameScene::spawn_zone_team`'s comment (`renderer_api.hpp:531-537`) changes from "its own zones read at full strength, the rest dimmed" to "only zones spawnZoneShown accepts are drawn; of those, the ones serving this team read at full strength unless spawn_zone_own_dimmed".

### Blast radius

| header | target | rdeps |
|---|---|---|
| `render/spawn_zone_mesh.hpp` | `//src/unbound/render:spawn_zone_mesh` | 23 |
| `render/renderer_api.hpp` (comment only) | `//src/unbound/render:api` | most of the presentation tree; a comment-only edit, kept to the last step |
| `render/spawn_zone_renderer.cpp` | `//src/unbound/render:spawn_zone_renderer` | 18 |
| `render/renderer.cpp` | `//src/unbound/render:backend_2d` | 19 |

Size: 4 files plus `render/BUILD.bazel`, one module, about 25 coder turns.

### Derived data

None. Render only; no shader change (no `.spv`), no sim, wire or map data.

## Acceptance criteria

- `spawnZoneShown` exists as sketched in `render/spawn_zone_mesh.hpp`, and both `spawn_zone_renderer.cpp` and `renderer.cpp` call it. Neither repeats the rule inline.
- Scene viewer, 3D and `--backend 2d`, 1280x720, map `ubd_drop` (one zone for team 1, one for team 2, `maps/ubd_drop_source/ubd_drop.json`):
  - `--menu map-select --funnel-stage loadout` (team 1 picked): team 1's zone drawn, team 2's zone absent (the map shows plain terrain there).
  - `--funnel-stage team --funnel-hover 2`: only team 2's zone drawn.
  - `--funnel-stage team` (no hover): both zones drawn, dimmed as today.
- `bazel test //src/unbound/render/...` passes, including `spawn_zone_birds_eye_test`.

## Test contract

- `spawnZoneShown`: classes (zone_team, viewer_team): (1,1) true; (2,1) false; (0,1) true; (1,0) true; (2,0) true; (k_zone_closed, 0) false; (k_zone_closed, 1) false; (k_zone_closed, k_spectator_team) true; (2, k_spectator_team) true; a four-team case (4,3) false, (3,3) true.
- The drawing sites are judged on the scene shots below (art critic), not by pixel tests.
- Smoke (scenes for the art critic), from the repo root after `bazel build //tools/scene_viewer //maps/...`:
  ```sh
  bazel-bin/tools/scene_viewer/scene_viewer --out screenshots/zones_loadout_3d --map bazel-bin/maps/ubd_drop.map.ubd --menu map-select --funnel-stage loadout --size 1280x720 --at 300
  bazel-bin/tools/scene_viewer/scene_viewer --out screenshots/zones_hover2_3d --map bazel-bin/maps/ubd_drop.map.ubd --menu map-select --funnel-stage team --funnel-hover 2 --size 1280x720 --at 300
  bazel-bin/tools/scene_viewer/scene_viewer --out screenshots/zones_team_3d --map bazel-bin/maps/ubd_drop.map.ubd --menu map-select --funnel-stage team --size 1280x720 --at 300
  ```
  and the same three with `--backend 2d` (`_2d` names). The expectations are the acceptance criteria's.
- Not tested: tint values, dim factors, outline width.

## Playtest steps

- P-FUNNEL-26 Own spawn zones only (`./play --host`, `bots 0`, 1920x1080, 3D, then `view_mode` 2D; tdm on `ubd_drop`, then `/force mode ctf`, `/force map arx_novena_ta`):
  - Correct: after picking CORE, only CORE's zones show on the map; after picking DEEP, only DEEP's. On the team step, hovering CORE shows only CORE's zones and hovering DEEP only DEEP's. As SPECTATE, M shows every zone.
  - Wrong: the other team's zone visible, even dimmed, after a team pick.
  - Over-corrected: your own zone missing, or no zone at all on the team step without a hover.

Supersedes no step: P-FUNNEL-01 (hover lights a team's zones), P-FUNNEL-16 (MERC sees every zone as its own) and P-FUNNEL-19 still hold.

## Sequencing

1. `render/spawn_zone_mesh.hpp`: add `spawnZoneShown` (and the `game_mode` dep in `render/BUILD.bazel` if missing). Builds alone.
2. `render/spawn_zone_renderer.cpp`: hide rejected zones. `bazel build //src/unbound/render/...`.
3. `render/renderer.cpp` `drawSpawnZonesBirdsEye`: skip rejected fills.
4. `render/renderer_api.hpp`: the `spawn_zone_team` comment. Then `tools/run_tests.sh`.

Disjoint from `PLAN-own-team-spawn-markers` and `PLAN-role-counts`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (300); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
