# PLAN-capture-zones-1-map: flag zones in the map format, and a test map

Status: ready
Branch: feature/capture-zones
Pair: normal
Backlog source: none; the developer's request is quoted in `docs/plans/PLAN-RUNWAY-capture-zones.md`
Concept sources: `guidance/unbound - gametypes.csv` row "spawn zones, usually approx 25% of the map close to your base; for 9v9 capturable side bases and thus spawn zones" (no deviation file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map can declare a neutral zone that is captured by flag: a zone of kind `flag`, the flag stand that belongs to it, and the spawn zones it opens. While nobody owns it, neither team can spawn there. This plan delivers the format, the spawn rule, the editor and an internal test map; the capturing itself is the next piece of the series.

## Scope

In:
- Zone kind `flag` (`MapZoneKind::k_flag`) and a flag stand's link to its zone (`MapObjective::zone_index`), in the manifest, the bake, the export and `.map.ubd`.
- `effectiveSpawnZoneTeam` answers "neutral" for an unowned flag zone, so it serves no numbered team.
- The browser editor keeps, shows and edits both.
- The generated internal map `ubdev_side_base`.

Out:
- Seeding or drawing the zone's flag, capturing, ownership changes, refusing a respawn, colours, outlines: later pieces. After this plan the test map's side base has no flag in any mode and stays closed to both teams.
- An authored owner other than neutral; per-structure outline marks; any change to a shipped map.
- Repairing links when a zone is deleted in the editor (spawn zones have the same gap today).

## Current state

- `src/unbound/world/spawn_zone.hpp`: `MapZone` (kind `k_capture` or `k_course`, `owner_team`, name), `SpawnZone::zone_index` linking a spawn zone to a zone, `zoneTeamServes`, `effectiveSpawnZoneTeam` (in `spawn_zone.cpp`), `MapObjective` (kind, team, position; no link). `k_zone_closed` = 255 is in `unbound/game/game_mode.hpp`.
- `effectiveSpawnZoneTeam` returns the owner for a linked spawn zone with team 0. Owner 0 means "serves every team", so a neutral zone is open to both teams today.
- `zoneTeamServes(zone_team, team)` is false for `k_zone_closed`, else `zone_team == 0 || team == k_merc_team || zone_team == team`.
- `src/unbound/world/map_compile_lib.cpp`: `parseMapZoneKind`, `parseZone`, `parseObjective` (rejects unknown keys), `validateZones`, `validateSpawnZones` (also checks objectives), `validateFlagModes` (called after `validatePlayBounds`, once `map.flag_modes` is set), `zoneToJson`, `objectiveToJson`. `bakeMap` and `exportMap` copy `zones` and `objectives` whole.
- `src/unbound/world/map_data.cpp` writes and reads each zone's kind byte (a byte `>= k_map_zone_kind_count` throws "unknown zone kind") and each objective's kind, team, x, y, z. `k_map_format_version` = `0x0001'4D56` in `map_data.hpp`.
- `src/unbound/rules/slice_wars.cpp` `sliceWarsLayoutError` refuses any zone that is not `k_capture`, so a map with a flag zone cannot host slice wars. That is wanted.
- `src/unbound/world/map_data_test.cc:280` uses `static_cast<MapZoneKind>(2)` as an invalid kind; 2 becomes valid (tester's file).
- Editor (`maps/tools/editor/`): `model.js` `objectiveRecordFromManifest` / `objectiveRecordToManifest` copy a fixed set of keys, so an objective's `zone` would be lost on save; `editor.js` `renderCaptureZonePanel` offers `capture` and `course`, `renderZonePanel` has a zone select built from `zoneLinkLabel`, `renderObjectivePanel` has team and position.
- `maps/maps.bzl` `maps_sources()` registers every `maps/<stem>_source/<stem>.json` without a hand-written genrule as target `<stem>` and adds it to `//maps:all`. `ubdev_ski_school` is built that way, with only a gen-check test in `maps/BUILD.bazel`.
- `docs/status/maps.md`, `docs/status/modes.md`. No issue file is closed.

## Design

All in `src/unbound/world` and `maps`; no new dependency edge, no thread, no config key, no wire change.

- **Neutral value.** `k_zone_neutral = 254`, defined in `spawn_zone.hpp` (not in the more widely included `game_mode.hpp`). It is only ever returned by `effectiveSpawnZoneTeam`: never authored, never in a zone-owner vector, never on the wire. `zoneTeamServes` keeps its code: 254 is no agent's team, so it is true for team 0 alone. `paletteTeam` gives the MERC colours for any id out of range (`color_palette_test.cc`), so the spawn overlay draws a neutral zone in MERC grey with no render change.
- **Link direction.** The stand names its zone (`"zone": i`), as a spawn zone does.
- **Bake checks.** The range check of an objective's link sits beside the spawn zones' one in `validateSpawnZones`. The rest is a new `validateFlagZones(map)`, called directly after `validateFlagModes(map)`.
- **one_flag.** A stand linked to a zone does not count as the team-0 stand that `one_flag` needs.
- **File format.** `saveMap` writes each objective's `zone_index` (int32) directly after its `team_id`; `loadMap` reads it there. `k_map_format_version` becomes `0x0002'4D56`. No reader for the old layout.

### Public API sketch

`src/unbound/world/spawn_zone.hpp`:

```cpp
/// \brief What a zone is for: `k_capture` is an area a mode can hand to a team (JSON "capture");
///   `k_course` is a named place the tutorial reacts to (JSON "course") and no mode reads; `k_flag`
///   is an area owned by the team that brought its flag home (JSON "flag").
/// \detail A `k_flag` zone is authored without an owner. Its flag is the one flag stand linked to
///   it (`MapObjective::zone_index`).
enum class MapZoneKind : std::uint8_t { k_capture = 0, k_course = 1, k_flag = 2 };
inline constexpr std::size_t k_map_zone_kind_count = 3;

/// \brief What effectiveSpawnZoneTeam returns for a spawn zone whose `k_flag` zone nobody owns.
/// \detail Never authored, never an entry of a zone-owner vector, never on the wire. No agent has
///   this team id, so zoneTeamServes(k_zone_neutral, t) is true for t == k_merc_team only.
inline constexpr std::uint8_t k_zone_neutral = 254;

/// \brief `MapObjective::zone_index` for an objective that belongs to no zone.
inline constexpr std::int32_t k_objective_unlinked = -1;

/// \brief One authored objective: a point placement (world millimetres, map center at (0, 0))
///   owned by a team.
/// \detail `zone_index >= 0` links a team-0 flag stand to the `k_flag` zone
///   `GameMap::zones[zone_index]`: its flag is the one that captures the zone (the bake guarantees
///   the index, the kind and the team).
struct MapObjective {
    ObjectiveKind kind = ObjectiveKind::k_flag_stand;
    std::uint8_t team_id = 0;
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
    std::int32_t zone_index = k_objective_unlinked;
};

/// \brief The team a spawn zone serves right now.
/// \detail Unlinked: `spawn_zone.team_id`. Linked: let `owner` be `zone_owners[zone_index]` when
///   `zone_owners` is non-empty, else the zone's authored `owner_team`. Then, first match:
///   `owner == k_zone_closed` -> `k_zone_closed`; `spawn_zone.team_id != 0` ->
///   `spawn_zone.team_id`; the zone's kind is `k_flag` and `owner == 0` -> `k_zone_neutral`;
///   else `owner` (0 means "serves every team", as for zoneTeamServes).
/// \pre unchanged
[[nodiscard]] std::uint8_t effectiveSpawnZoneTeam(GameMap const& map,
                                                  std::span<std::uint8_t const> zone_owners,
                                                  std::size_t spawn_zone_index);
```

`zone_index` stays the last member of `MapObjective`, so existing aggregate initialisers keep their meaning. The comments on `ObjectiveKind` ("nothing reads it yet") and `MapObjective` ("Every map in the game declares an empty list") are wrong today; correct them. Extend `zoneTeamServes`'s comment by one sentence on `k_zone_neutral`, and `SpawnZone`'s by one on `k_flag`.

`map_compile_lib.hpp`, added to the Doxygen of `parseManifest`, `bakeMap` and `serializeManifest`:

```
parseManifest:
  zones[i]."kind" also takes "flag" -> MapZoneKind::k_flag; any other text fails
    `zone.kind: unknown value "<v>" (expected capture|course|flag)`.
  objectives[i] may carry an integer "zone" -> MapObjective::zone_index; absent leaves it unlinked;
    a negative one fails `objective.zone: must be >= 0`; a non-integer fails with the existing
    readInteger message for `objective.zone`.
bakeMap, with N zones:
  In validateSpawnZones, per objective J (after its team check): a link outside [0, N) fails
    `bake: objective J links zone M, but the map declares N zones`.
  After the flag-mode check, first failure in this order:
  1. objectives in order: linked to a zone that is not k_flag ->
     `bake: objective J links zone M, which is not of kind flag`; linked with team != 0 ->
     `bake: objective J links a zone, so its team must be 0`.
  2. spawn zones in order: linked to a k_flag zone with team != 0 ->
     `bake: spawn_zone I links the flag zone M, so its team must be 0`.
  3. k_flag zones in order: owner != 0 -> `bake: zone M of kind flag must have owner 0`;
     flag_modes.two_flag not set -> `bake: zone M of kind flag needs modes two_flag`;
     linked stands != 1 -> `bake: zone M of kind flag needs exactly one linked flag stand, has K`;
     no linked spawn zone -> `bake: zone M of kind flag has no linked spawn zone`.
  modes one_flag needs a team-0 flag stand that links no zone (message unchanged).
serializeManifest / exportMap:
  a zone's "kind" may be "flag"; an objective writes "zone" only when linked. Both re-parse equal.
```

`saveMap`/`loadMap`: every `MapObjective` field round-trips, `zone_index` included. Add that to `saveMap`'s Doxygen.

Editor, `maps/tools/editor/model.js` (the records are what the tests see):

```js
/** objectiveRecordFromManifest: adds `zone`, the linked zone's index into `model.zones`, or null
 *  when the manifest's "zone" key is absent. objectiveRecordToManifest emits `zone` only when it
 *  is neither null nor undefined. */
/** validate(model) adds these findings:
 *  "objective <i>: zone <z> does not exist"          link outside model.zones
 *  "objective <i>: zone <z> is not of kind flag"     link to another kind
 *  "objective <i>: a stand linked to a zone needs team 0"
 *  "zone <i>: a flag zone needs owner 0"
 *  "zone <i>: a flag zone needs exactly one linked flag stand" */
```

`editor.js`: the kind select offers `capture`, `course`, `flag` and shows the record's own kind. `renderObjectivePanel` gets the same zone select as `renderZonePanel`, with "(no zone)" for unlinked; give `zoneLinkLabel` the unlinked label as a parameter. A stand placed by the objective tool has `zone: null`. `views.js` needs no change: an unowned zone draws in team 0's colour.

### The test map

`maps/ubdev_side_base_source/gen_side_base.py`, modelled on `maps/ubdev_tilt_park_source/gen_tilt_park.py` (stdlib only, `--check`, docstring as the contract), writes `ubdev_side_base.json` and `ubdev_side_base_layer0.png`. All positions in mm:

| Item | Value |
|---|---|
| Terrain | one flat layer at z 0, 101 x 121 samples at 2000 mm: x in [-100000, 100000], y in [-120000, 120000]; no mirror, no skybox, no play bounds |
| `modes` | `["two_flag"]` |
| `structure_outline_color` | `[0, 0, 0, 1]` |
| Stands | objective 0: team 1 (0, -80000, 0); objective 1: team 2 (0, 80000, 0); objective 2: team 0 (65000, 0, 0), `"zone": 0` |
| Zone 0 | circle (75000, 0) radius 20000, kind `flag`, name `side base` |
| Spawn zones | 0: circle (0, -90000) radius 25000, team 1; 1: circle (0, 90000) radius 25000, team 2; 2: circle (75000, 0) radius 15000, team 0, `"zone": 0` |
| Boxes (`half_mm`) | (-15000, -95000, 3000) half (4000, 4000, 3000); (15000, 95000, 3000) half (4000, 4000, 3000); (85000, 0, 3000) half (2000, 8000, 3000) |

The map maps onto itself under y -> -y except for the two base boxes, which are point mirrored. Both team stands are 103.1 m from the neutral stand. Each box's centre lies inside its base's spawn zone (15.8 m and 10 m from the zone centres), which piece 4 uses.

### Blast radius

- `//src/unbound/world:map_data` (`spawn_zone.hpp`, `map_data.hpp`): 1111 dependents, nearly the whole tree. Both headers change in sequencing step 1 only.
- `//src/unbound/world:map_compile_lib`: 289. `//src/unbound/world:map_compile`: 270, every map rebakes.
- Size: about 14 files (`spawn_zone.hpp/.cpp`, `map_data.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `model.js`, `editor.js`, `maps/tools/README.md`, three test-map files, `maps/BUILD.bazel`, `maps/internal_maps.txt`), two modules, about 60 coder turns.

### Derived data

- Baked maps: all rebake through Bazel. Copies in a checkout's `maps/*.map.ubd` go stale and fail with the rebake hint (`cp -f bazel-bin/maps/*.map.ubd maps/`); they are not tracked files of this plan.
- `k_map_format_version`: updated here.
- Kernel hash, snapshot version, replays, hold tables, layouts: none.

## Acceptance criteria

1. `effectiveSpawnZoneTeam` returns `k_zone_neutral` for a spawn zone linked to an unowned `k_flag` zone, with an empty owner vector and with a live owner of 0, and the live owner once it is numbered.
2. A `k_capture` or `k_course` zone with owner 0 still gives 0; the code of `zoneTeamServes` is unchanged.
3. Each bake failure in the sketch fires with its message, in the stated order.
4. A manifest with a flag zone and a linked stand survives parse -> serialize -> parse, and bake -> save -> load -> export.
5. `k_map_format_version` is `0x0002'4D56`.
6. The editor's open and save keeps `"kind": "flag"` and an objective's `"zone"`.
7. `//maps:ubdev_side_base` bakes; `//maps:side_base_gen_check_test` passes; the stem is listed in `maps/internal_maps.txt`.
8. No file under a shipped map's `*_source/` changes.
9. `maps/tools/README.md` names the `flag` kind and the objective's `zone` key, in the key list and in the editor's "Zones and linked spawn zones" bullet.

## Test contract

- `effectiveSpawnZoneTeam`: kinds (capture, course, flag) x owner source (authored, live) x owner (0, 1, 2, closed) for a team-0 linked spawn zone; a linked spawn zone with its own team on a capture zone still gives its own team; unlinked gives its own team.
- `zoneTeamServes(k_zone_neutral, t)`: true for 0; false for each of 1..`k_max_teams` and for `k_spectator_team`.
- `parseManifest`: kind `flag`; unknown kind; objective `zone` absent, 0, positive, negative, non-integer.
- `bakeMap`: one test per failure message. For pairs that can both hold, the earlier one in the list wins. `one_flag` with only a linked team-0 stand fails; with an additional unlinked one it passes.
- `saveMap`/`loadMap`: a linked and an unlinked objective round-trip. A zone kind byte of `k_map_zone_kind_count` is rejected (replace the literal 2 in `map_data_test.cc`).
- Editor (`maps/tools/editor_tests/model_test.js`): the objective record round-trips with and without `zone`, index 0 included; one test per new finding; a valid flag zone gives none of them.
- Smoke scenario, on the loaded `//maps:ubdev_side_base` through `spawnPickRefusal` (`rules/spawn_select.hpp`, no reservations, separation 0), at the anchor of the spawn zone linked to zone 0:
  - owners `{0}`: teams 1 and 2 get `k_outside_zone`, team 0 gets `k_none`;
  - owners `{1}`: team 1 gets `k_none`, team 2 `k_outside_zone`; owners `{2}`: the reverse;
  - with owners `{0}`, each team's own spawn-zone anchor gives that team `k_none`.
- On that map also assert the relations: exactly one stand per team 0, 1 and 2; only the team-0 one is linked; the map offers two_flag and not one_flag.
- Do not test: the map's coordinates and sizes, the numeric value of `k_zone_neutral`, editor panel markup.

## Playtest steps

None: tests cover everything this piece shows. It supersedes no existing step.

## Sequencing

Each step builds on its own and ends in a commit.

1. `spawn_zone.hpp/.cpp`, `map_data.hpp/.cpp`: the kind, both constants, `MapObjective::zone_index`, the rule, the file layout and its version. In the same step `parseMapZoneKind` and `zoneToJson` in `map_compile_lib.cpp`, because `zoneToJson` switches over the enum. `map_data_test.cc`'s invalid-kind case goes red here until the tester changes it; name it in the hand-off.
2. `map_compile_lib.hpp/.cpp`: objective `zone` parse and export, the bake checks, the Doxygen.
3. Editor `model.js` and `editor.js`, `maps/tools/README.md`.
4. The test map: generator, its two outputs, the line in `maps/internal_maps.txt` between `ubdev_rolling_hills` and `ubdev_ski_school`, and a `py_test` `side_base_gen_check_test` in `maps/BUILD.bazel` written like `ski_school_gen_check_test`. No genrule and no entry in `:default`: `maps_sources()` registers the map.

Steps 1 and 2 cannot run beside another plan (rebuild of the tree); 3 and 4 touch only `maps/`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: none (flat map, whole-metre placements); derived data is listed.
- [x] Playtest steps: none needed.
- [x] Playtest and issue IDs: none used; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; shared-header edits are step 1; the plan fits the size limit.
- [x] Simulation invariants hold (nothing in `stepWorld` changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
