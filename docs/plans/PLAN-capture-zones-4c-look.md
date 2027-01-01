# PLAN-capture-zones-4c-look: a side base flag in its owner's colour, the neutral base on the spawn screen

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md` ("still flies a merc flag but in your team's color")
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A captured side base flies the MERC flag in its owner's colours, in the 3D and 2D views and on the compass. On the spawn screen every player sees a neutral side base in MERC's colour, weakly tinted like a zone he may not use.

## Scope

In:
- The flag's colour in the 3D view, its marker, the 2D view and the compass.
- `spawnZoneShown` for a neutral zone.
- A scene viewer option that stages a zone's owner, and two scene scripts.
- The outdated comments on empty zone owners.

Out:
- The flag's mesh, glow and skin pattern: they stay MERC's.
- A side base the enemy owns: it stays off the spawn screen, like every enemy spawn zone.
- Picking: `acceptSpawnPick` already refuses a pick in a neutral zone (`zoneTeamServes`), and stays the only rule.
- Structure outlines: `PLAN-capture-zones-4d-mark.md` and `PLAN-capture-zones-4e-outline.md`.
- The scene viewer's event digest and expectations: cleanup plan.

## Current state

- `src/unbound/render/renderer3d_impl.cpp`: the flag loop reads `paletteTeam(palette, flag.spawn.team_id)` for the colours and `factionOfTeam(flag.spawn.team_id)` for mesh, glow and skin; the CAPTURE/RETURN marker loop reads the palette the same way.
- `src/unbound/render/renderer.cpp` (the 2D flag patch) and `src/unbound/render/hud.cpp` `drawCompassElement` read `flag.spawn.team_id` too. It is 0 for every zone flag.
- `flagTeam(flag)` (`unbound/kinematics/flag.hpp`): the numbered `spawn.team_id`, else the zone flag's owner, 0 for nobody.
- `src/unbound/render/spawn_zone_mesh.hpp` `spawnZoneShown(zone_team, viewer_team)` is true for spectators, else exactly `zoneTeamServes`. A neutral zone (`k_zone_neutral`, 254) serves team 0 only, so numbered viewers do not see it. Both backends use this function, and both colour by `paletteTeam`, which gives MERC's colours for 254.
- `tools/scene_viewer`: `--flag-ahead` seeds a team-2 flag; the map-select scene leaves `spawn_zone_effective_teams` empty, so zones draw by their authored owner.
- No issue file is closed.

## Design

- Every colour read above uses `flagTeam(flag)`. `factionOfTeam` keeps `flag.spawn.team_id`. That call is the whole owner-colour rule, so it can be carried onto the flag meshes of `feature/visual-fidelity-opus-5-6`; there `addFlag` takes one team for both and needs two at the merge.
- `spawnZoneShown` also accepts `k_zone_neutral` for every viewer. Tint and outline follow from the existing `serves` rule: weak for a numbered viewer, full for a team-0 viewer.
- Dependency edges: `hud`, `backend_2d` and `backend_3d` gain `//unbound/kinematics:flag` where missing (module edges exist).

### Public API sketch

`src/unbound/render/spawn_zone_mesh.hpp`:

```cpp
/// \brief Whether the spawn screen draws a zone currently serving `zone_team` (teamOfFill's
///   result) for a viewer whose zones light for `viewer_team` (FrameScene::spawn_zone_team):
///   true when `viewer_team == k_spectator_team` or `zone_team == k_zone_neutral`, else exactly
///   zoneTeamServes(zone_team, viewer_team). Shared by both backends' zone drawing; a rejected
///   zone draws neither fill nor outline. Pure, constexpr.
/// \detail So: a spectator sees every zone, closed ones included; viewer 0 sees every open zone; a
///   viewer on team t >= 1 sees open zones of team t and of team 0, and every unowned flag zone,
///   which he may not use (zoneTeamServes) and which therefore draws in the weak tint.
[[nodiscard]] constexpr bool spawnZoneShown(std::uint8_t zone_team, std::uint8_t viewer_team);
```

Comments that change with it: `renderer.hpp` (the 2D flag patch: `paletteTeam(palette, flagTeam(flag)).effect`), `compass_layout.hpp` `CompassTarget::team_id` ("for a flag its flagTeam"), and the three that call an empty owner list correct for every mode but slice wars: `session_types.hpp` `zone_owners` and `renderer_api.hpp` `spawn_zone_effective_teams` ("empty before the first announcement: authored owners, so a flag zone reads as neutral"), and `renderer.hpp` at `drawSpawnZonesBirdsEye` the same.

`tools/scene_viewer/scene_script.hpp`:

```cpp
/// `--zone-owner <0..4>`: stages the map's zone 0 as owned by this team (0 = nobody). The
/// map-select screen's zones then draw by these owners (every other zone keeps its authored one),
/// and the `--flag-ahead` flag becomes zone 0's flag: team 0, zone index 0, this owner. Any other
/// value is the parse error "invalid --zone-owner '<v>'". nullopt (absent flag): authored owners,
/// and `--flag-ahead` seeds its team-2 flag. On a map without zones only the flag changes.
std::optional<int> zone_owner;
```

`scene_viewer.cpp` fills `scene.spawn_zone_effective_teams` with `effectiveSpawnZoneTeam(map, owners, i)` when the option is given and the map has zones.

Scene scripts, both 1280x720:
- `tools/scene_viewer/scenes/flag_e_zone_owner.sh`: `--flag-ahead 6000`, third person, ego on team 1, once per `--zone-owner` 0, 1 and 2, HUD default so the compass shows.
- `tools/scene_viewer/scenes/ui_r_side_base_zones.sh`: map `ubdev_side_base`, `--menu map-select`, `--funnel-hover 1`, once per `--zone-owner` 0, 1 and 2.

### Blast radius

Dependents, at bc3f72790: `//src/unbound/render:api` 336 (comments only), `//tools/scene_viewer:scene_script` 56, `scene_runner` 43, `//src/unbound/render:spawn_zone_mesh` 26, `hud` 26, `backend_2d` 22, `backend_3d` 20.
Size: 15 files, of which three change comments only, plus two scene scripts; two modules, about 35 coder turns.
`main` has changed `session_types.hpp`, `scene_script.*` and `scene_viewer.cpp` since the fork, and the visual branch both renderers, so those merges may conflict. The orchestrator writes to the visual branch's session before this piece starts (runway, "Branch state").

### Derived data

None.

## Acceptance criteria

1. A zone flag owned by team t draws the MERC flag mesh in team t's palette colours in 3D, and its 2D patch, compass mark and CAPTURE/RETURN marker in team t's effect colour. An unowned one looks as today, and so do team flags and the MERC flag.
2. On the spawn screen a viewer on team 1 sees a neutral side base with the weak MERC tint, his own with the full tint, and team 2's not at all, in 3D and 2D.
3. A pick inside a neutral zone is refused as before.
4. Maps without a flag zone draw as before.

## Test contract

- `spawnZoneShown`: `k_zone_neutral` for viewers 0, 1, 4 and spectator is true; for every other zone value and every non-spectator viewer it equals `zoneTeamServes`. The existing test `EqualsZoneTeamServesForEveryNonSpectatorViewer` states the old rule and needs 254 taken out.
- `--zone-owner`: 0, 4 accepted; -1, 5, empty and text rejected with the message above; absent leaves `--flag-ahead` at team 2. With `--flag-ahead`: the seeded flag's `spawn.team_id` 0, `zone_index` 0, `live.owner_team` the option's value.
- Smoke scenario: `buildSceneSetup` on `ubdev_side_base` with `--flag-ahead 6000 --zone-owner 1`: `flagTeam` of the seeded flag is 1 and `isZoneFlag` holds.
- Do not test: pixel colours, palette values. The drawn colours are judged on the two scenes.

## Playtest steps

None of its own: the art critic judges the two scenes, and P-FUNNEL-46 (`PLAN-capture-zones-4e-outline.md`) looks at the whole base in play. Supersedes none.

## Sequencing

Each step builds on its own and ends in a commit.

1. `spawnZoneShown` and the comments.
2. The four flag colour reads with their deps.
3. `--zone-owner` and the two scenes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration in the API sketch has `\brief`; there is no new precondition.
- [x] Every criterion was checked against `spawnZoneShown`, `zoneTeamServes` and `paletteTeam`.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none; derived data is listed.
- [x] Playtest and issue IDs exist or are free; no "with tests" in coder steps.
- [x] No new module edge.
- [x] Blast radius filled in; the one wide header changes in comments only.
- [x] Simulation invariants hold: nothing in `stepWorld` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
