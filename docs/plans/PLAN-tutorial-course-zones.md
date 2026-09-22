# PLAN-tutorial-course-zones: the tutorial reads its course from map zones, name dialog, teaching popups

Status: done (merged 2026-09-22 `b1a105a`)
High pair: no
Backlog source: docs/backlog/housekeeping.md, bullet "tutorial: major rework (once again)" (lines 57-63 on 2026-09-22). `docs/backlog/once-again-tutorial.md` is empty, so this plan is built from that bullet. Quoted:
> map shall model all zones (and their respective spawn zones) directly, tutor only uses these zones · target zones are also visible in 2d · use a pop-up dialog to set name rather than chat (user where overwhelmed by too much happening and missed the chat) · once the name is set (and colors, plus maybe some more in initial settings) write down the names configs (all copies from default) and set it s the active set · split first left, then right as tasks (with visible target zones), then jump (as is), ski (as is), jet (as is), then jump over valley (as is, geometry might change and zone, but if it is editable from the map editor, the tutor shall not require any change) · ego shall get the pistol as first weapon, first entrance shall be blocked by 3 boxes w/o shield, then a hall; second entrance is blocked by a shielded box, after first damage: popup with explanation regarding shield regeneration -> player gets disc launcher; through the cleared next entrance, next empty hall, next entry is blocked with multiple non-shielded and shielded boxes, after first damage to those: popup with grenade arm explanation (hold to charge, release to throw, n carried), player gets their grenades; boss is then in next room (fix shotgun not firing bug that persists still)

Concept sources: `csvs/unbound - progression.csv` rows "core tutorials,all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory…"; `csvs/unbound - numbers - armors.csv` rows "shield [hitpoints],500,500,500", "shield-regen [hp/s],after 3[s] no dmg: …", "#grenades,3,4,5"; `csvs/unbound - gunplay.csv` row "the arm slot,your armor is equipped with a multi-function arm, usually used to toss grenades".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (2026-09-22, this session):
- D1: `maps/tutorial_source/tutorial.json` becomes the map's source and is edited in the map editor. `gen_tutorial.py` is deleted. The coder adds only zones and spawn zones, placed at today's coordinates, and changes no geometry. This is the single exception to ISSUES "Tutorial map: human pass first", and the geometry stays untouched.
- D2: The blocking boxes come from three course zones (`blockers_1..3`). The director fills each zone with its block set, so moving a doorway in the editor moves its blocks.
- D3: Phases: keep step and bowl-exit (now with target zones), drop `k_room` (the pistol now arrives at `k_fire`), drop `k_lessons` (its shield and reload text moves into the shield popup), and split `k_move` into `k_move_left`/`k_move_right`.
- D4: The name dialog holds name, suit colour and effect colour. Confirming installs all six domains copied from the shared `default.*.cfg`, with those three fields and a fresh uid, and makes that set active. The k_keys walkthrough later saves into the same set.

## Goal

The tutorial stops encoding its course as coordinates in C++. Every place it reacts to (targets, respawn points, entrances to fill with blocks, the valley, the boss's spot) is a named zone in the map, so the map maker can reshape the course in the editor without touching code. That is a step toward TARGET's editable maps and "core tutorials". The first minutes also get calmer: the name and colours come from a dialog instead of chat, the player's own config set exists from the first confirm onward, and the two teaching moments (shields, grenades) arrive as popups that stop input until they are read. The draft also asks for a fix to the boss's shotgun, which players still report as never firing.

## Scope

In:
1. Map format: zone kind `course`; an optional vertical span `z_span_mm` on zones and spawn zones; a spawn zone's span constrains the surface a spawn inside it stands on. Compiler, exporter, `.fpsmap` I/O, editor (kind select, span fields, course-zone colour).
2. `maps/tutorial_source/tutorial.json` carries every course zone and spawn zone in the table in Design §3. `gen_tutorial.py` is deleted.
3. `physics/tutorial_course.hpp` rewritten as a phase table plus zone names. It drops every coordinate constant and gains `resolveCourseMap` and `blockerDeployables`.
4. The director reads targets, respawn anchors, blockers, the valley and the boss spawn from the map only. The new phase list is in Design §4.
5. The active phase's target zone is drawn in the 2D and 3D views for every phase that has one, 2D phases included.
6. Name dialog (name, suit colour, effect colour) replaces the chat prompt. Confirm installs a named config set from the defaults and makes it active. The key walkthrough and the completion write go into that set.
7. Two popups: shield (at `k_disc` entry, which grants the disc launcher) and grenades (at `k_grenades` entry, which opens throw and shows the arm row). While a popup or the name dialog is open, the sim gets no input.
8. Pistol is the first weapon. Entrance 1 has 3 plain blocks, entrance 2 one shielded block, entrance 3 a mix.
9. Boss shotgun: a real-sim test for the in-front branch, a root-cause fix if that test fails, and a minimum drawn radius for projectiles in the 2D backend.

Out (follow-ups, do not add):
- Any geometry change to the tutorial map (halls, doorways, boss room). The boss keeps today's spot in the arena, reached through room 3. Moving it is the map maker's call via the `boss` zone.
- Drawing z spans in the editor's side views; a JS test harness for the editor.
- Showing course zones in the spawn picker or the minimap.
- Off-hand reload behaviour (housekeeping "minor stuff"), the chaingun-tracer 3D thickness (ISSUES "Chaingun-tracer leftovers" (a)).
- More fields in the name dialog (loadout, sensitivity, …).

## Current state

- `src/unbound/physics/tutorial_course.hpp` (`:tutorial_course`, data leaf on `physics:types`) holds 29 phases and every course coordinate. That covers `sectionSpawn`, `sectionSpawnUsesMapSurface`, `phaseAdvanceXMm` (x-threshold slices), `checkpointForPhase` (parcours boxes, `.cpp`), `k_move_left_x_mm`/`k_move_right_x_mm`, `k_valley_x_min_mm`/`max`, `k_block_x_mm`, `k_shielded_block_x_mm`, `k_boss_x_mm`/`z`, `k_zone_arrival_radius_mm`, `zoneIndex`/`zoneStartPhase`/`zoneEndPhase` and `courseDeployables()`. The same numbers are baked into `maps/tutorial_source/gen_tutorial.py`, and `world/tutorial_map_test.cc` pins the two against each other.
- `src/unbound/app/tutorial_director.{hpp,cpp}` is the phase machine on the physics thread. `phaseInfo` holds the texts, `gatesForPhase` the gates, and `phaseComplete` does x-threshold/checkpoint tests plus counters. Deployables are addressed by position in `m_deployable_ids` (0-2 plain, 3-4 shielded).
- `src/unbound/ui/tutorial_view.hpp` (`TutorialView`, `TutorialMarker`, `TutorialKeyNames`, `tutorialNameFromChat`) is the director→shell data. `marker` is set only for parcours checkpoints, so 2D phases show no target.
- `src/unbound/app/tutorial_shell.hpp` (`TutorialShell`, `ShellEvents`, `TutorialShellActions`). The name comes from a chat line (`write_player_name` writes into whatever player set is active, which is `default` on a first launch). The named set is installed only after the key walkthrough (`write_player_config`). `write_completion` writes into the active player set.
- `src/unbound/app/main.cpp` ~1505-1555 applies the shell actions, and ~2917 feeds `tutorial_view.marker` into `FrameScene::course_markers`. The 2D backend already draws course markers (`render/renderer.hpp` `drawCourseMarkerSlices`), and so does the 3D backend.
- `src/unbound/app/shell_panels.hpp` `drawKeyPickerPanel` (the centred "CONTROLS" modal) is the precedent for the new dialogs. `src/unbound/app/sim_input_gate.hpp` `simInputLive(app_mode, config_menu_open, chat_input_open, loadout_screen_open, key_picker_open)`.
- World: `world/spawn_zone.hpp` `MapZone{footprint, kind (only k_capture), owner_team, name}` and `SpawnZone{footprint, team_id, zone_index}` (linked spawn zones already exist). `world/map_data.hpp` `spawnSurfaceHeight` (highest surface wins), `planShapeAabbMm`; `world/volume_sample.hpp` `pointInPlanShape`; `world/map_compile_lib.cpp` `parseZone` (allow-list of keys) and the spawn-zone parser; `.fpsmap` is unversioned (GUIDELINES). Readers of `map.zones`: `server/slice_wars.*`, `server/game_server.cpp`, `server/spawn_select.hpp`, `world/spawn_zone.cpp`.
- Editor: `maps/tools/editor/model.js` `captureZoneRecordFromManifest`/`ToManifest`, `zoneRecordFromManifest`/`ToManifest`; `editor.js` `renderCaptureZonePanel`, `renderZonePanel`; `views.js` draws capture zones in `teamColor(owner)`.
- Boss: `app/tutorial_boss.hpp` `bossInput`. The in-front volley fires slots {4,3,2,1}, so the shotgun comes last. `tutorial_boss_test.cc` proves the **behind** branch fires a six-pellet volley through real `stepWorld`, but nothing proves the **in-front** branch does, and that is where the player stands. In 2D, `drawProjectiles` draws a `k_chaingun_round` at `projectileHeadRenderRadiusMm` (sub-pixel at the 2D zoom). ISSUES entries "Investigate shotgun tracer visibility in the 2D view" and "Tutorial boss never fires the shotgun at a player behind it" are the history.
- ISSUES touched: "Tutorial leftovers (pass 2 + findings pass)" (b) (`zoneStartPhase` compares doubles) and (c) (zone display lag) are closed by this plan. The zones are replaced, and the lag is removed (Design §4). "Event-log leftovers" (g) (tutor `PlayerScore` positional init) is not touched.

## Design

### 1. World: course zones and vertical spans (package `world`, one target `:world`)

- `world/spawn_zone.hpp`:
  - `enum class MapZoneKind : std::uint8_t { k_capture = 0, k_course = 1 };`, `k_map_zone_kind_count = 2`. JSON `"kind": "course"`.
  - `struct ZSpanMm { double min_mm = 0.0; double max_mm = 0.0; };`
  - `MapZone::z_span` and `SpawnZone::z_span`, both `std::optional<ZSpanMm>`. JSON key `"z_span_mm": [min, max]` on `zones[]` and `spawn_zones[]` entries (absent means no span). The bake fails with `"bake: zone N z_span_mm needs min < max"` / `"bake: spawn_zone N z_span_mm needs min < max"` when `min >= max`. A mirrored spawn zone's copy keeps the span.
  - `mapZoneContains` (API below).
- `world/map_data.{hpp,cpp}`: `.fpsmap` writes and reads the span as a `uint8` presence flag followed by two `double`s, for zones and spawn zones. There is no version bump (unversioned dev format), and every map rebakes with `bazel build //...`. `spawnSurfaceHeight` gains the spawn-zone band rule (API below).
- `world/map_compile_lib.cpp`: `parseMapZoneKind` accepts `"course"`, and the error text lists both. `parseZone`'s allow-list and the spawn-zone parser's allow-list gain `"z_span_mm"`. The export (`map_export`, ~line 1122-1134) writes `"kind": "course"` and `"z_span_mm"` back.
- `server/slice_wars.cpp`: the slice-wars map contract gains the clause "every zone is `k_capture`". Course zones are for the tutorial only, and no mode reads them.
- Editor (`maps/tools/editor/`, outside Bazel):
  - `model.js` round-trips `kind` and `z_span_mm` on zones, and `z_span_mm` on spawn zones (omitted when absent). Its findings list gains `"zone i: z span min must be below max"` and `"spawn zone i: z span min must be below max"`.
  - `editor.js` `renderCaptureZonePanel` gains a `kind` select (`capture`/`course`) and a "z span" checkbox with `min` and `max` number fields (mm). `renderZonePanel` (spawn zones) gains the same checkbox and fields. `owner` stays.
  - `views.js` draws `course` zones with outline `#59D9FF` (the course-marker colour, see §5) and a 20 % fill instead of the team colour, and labels them with their name as today.

### 2. Course table (`physics/tutorial_course.hpp`, target `:tutorial_course`)

New dependency edge `physics:tutorial_course -> world` (allowed direction, `world <- physics`; `world/tutorial_map_test` already depends on this target). The target gets a `.cpp` for `resolveCourseMap`/`blockerDeployables` (it already has `tutorial_course.cpp`). `scripts/dependency_rules.txt` needs no change if `physics -> world` is already allowed; if it is not, add exactly that edge.

Removed: `CoursePoint`, `sectionSpawn`, `sectionSpawnUsesMapSurface`, `phaseAdvanceXMm`, `CourseCheckpoint`, `checkpointForPhase`, `checkpointContains`, `courseDeployables`, `k_boss_x_mm`, `k_boss_z_mm`, `k_valley_x_min_mm`, `k_valley_x_max_mm`, `k_move_left_x_mm`, `k_move_right_x_mm`, `k_block_x_mm`, `k_shielded_block_x_mm`, `k_zone_arrival_radius_mm`, `zoneIndex`, `zoneStartPhase`, `zoneEndPhase`.

Kept, with the new phases: `k_boss_name`, `k_boss_agent_id`, `k_tutor_agent_id`, `k_ski_ticks_to_advance`, `k_valley_stuck_ticks`, `k_speed_gate_min_mm_s`, `k_shielded_block_hitpoints`, `bossLoadout`, `weaponsForPhase`, `spawnSlotForPhase`, the `*VisibleForPhase` functions.

Zone names (the contract between map and code; editable only by renaming both):

| Name | Role | Needs `z_span` |
|---|---|---|
| `start` | the course's start; the spawn zone linked to it is the first respawn anchor | no |
| `move_left`, `move_right`, `step`, `bowl_exit`, `building`, `gap`, `arena` | 2D target zones | yes |
| `p_leave`, `p_ski`, `p_dash`, `p_grind`, `p_pipe`, `p_speed`, `p_height`, `p_exit` | parcours target zones | yes |
| `valley` | the stuck hint area during `k_gap` | yes |
| `blockers_1`, `blockers_2`, `blockers_3` | entrances the director fills with blocks | yes |
| `boss` | the spawn zone linked to it is where the boss spawns | no |

Respawn rule (replaces `sectionSpawn`): the ego's **respawn anchor** starts as the first spawn zone (map order) linked to `start`. When a phase with a target zone completes, the first spawn zone linked to that target zone, if any, becomes the anchor. A spawn or respawn puts the ego at `planShapeAnchorMm(anchor.footprint)` through `makeSpawnState(map, x, y, …)`, which uses the band rule. The same applies to the boss with the spawn zone linked to `boss`.

Block sets (draft: "3 boxes w/o shield", "a shielded box", "multiple non-shielded and shielded boxes"; the fourth is an engineering choice): `blockers_1` = plain ×3; `blockers_2` = shielded ×1; `blockers_3` = plain, shielded, plain, shielded. Plain block: hitpoints 1/1, no shield. Shielded block: hitpoints `k_shielded_block_hitpoints`/same, shield 500/500. Both values are today's (`courseDeployables`). The shield equals the suits' 500 in the armors CSV. `k_block_half_thickness_mm = 1000.0` is today's block half-x.

### 3. The tutorial map (`maps/tutorial_source/tutorial.json`)

Delete `gen_tutorial.py`, and update every comment that names it (`tutorial_course.hpp`, `world/tutorial_map_test.cc`, MAP.md). Add the zones below and change nothing else. The source of every number is today's constant, named in the last column. "Band [a, b]" means a rectangle polygon x ∈ [a, b], y ∈ [-40000, 40000]. For a 2D target, the replacement of today's open-in-z x-threshold slice at T is the band [T, T+10000] with span [s − 5000, s + 30000], where s = `spawnSurfaceHeight` at (T + 5000, 0) on today's baked map.

Course zones (kind `course`, owner 0):

| Zone | Footprint | z_span_mm | Today's source |
|---|---|---|---|
| `start` | circle (-190000, 0) r 6000 | — | the existing spawn zone |
| `move_left` | band [-205000, -195000] | s rule | `k_move_left_x_mm` (x ≤ -195000) |
| `move_right` | band [-185000, -175000] | s rule | `k_move_right_x_mm` |
| `step` | band [-150000, -140000] | s rule | `phaseAdvanceXMm(k_step)` |
| `bowl_exit` | band [-70000, -60000] | s rule | `phaseAdvanceXMm(k_bowl_exit)` |
| `building` | band [-40000, -30000] | s rule (s = roof) | `phaseAdvanceXMm(k_building)` |
| `gap` | band [68000, 78000] | s rule | `phaseAdvanceXMm(k_gap)` |
| `valley` | band [18000, 66000] | [-60000, 7000] | `k_valley_x_min/max_mm`; layer `z_zero_mm` to the shore top |
| `blockers_1` | band [80000, 92000] | [7000, 9000] | `k_block_x_mm` 82/86/90 k (3 blocks spread over 12 m), today's block z 8000 ± 1000 |
| `blockers_2` | band [106000, 108000] | [7000, 9000] | under `lintel_a` (x 107000) |
| `blockers_3` | band [127000, 135000] | [7000, 10800] | west of `lintel_b` (136000-138000), below `base_roof`'s 11000 bottom, 0.2 m clearance as today |
| `arena` | band [178000, 188000] | [7000, 27000] | `phaseAdvanceXMm(k_lessons)`; under `arena_roof`'s 27000 bottom |
| `boss` | circle (244000, 0) r 4000 | — | `k_boss_x_mm` |
| `p_leave` … `p_exit` | square, centre and half-extent of `checkpointForPhase(k_p_*)` (x/y) | [c − 8000, c + 8000] with c = that checkpoint's centre z; `p_height` likewise | `tutorial_course.cpp` `checkpointForPhase` |

Spawn zones (team 0; circle r 2000 unless noted; `zone` = link):

| Linked zone | Centre | Today's source |
|---|---|---|
| `start` | the existing circle (-190000, 0) r 6000, now linked | `sectionSpawn(k_name)` |
| `step` | (-150000, 0) | `sectionSpawn(k_ski)` |
| `bowl_exit` | (-70000, 0) | `sectionSpawn(k_building)` |
| `building` | (-40000, 0) | `sectionSpawn(k_gap)` |
| `gap` | (70000, 0) | `sectionSpawn(k_fire)` |
| `arena` | (174000, 0) | `sectionSpawn(k_boss)` |
| `boss` | (244000, 0) | `k_boss_x_mm` |
| `p_leave` … `p_height` | each at `sectionSpawn` of the NEXT station (`p_leave` → k_p_ski's, …, `p_height` → k_p_exit's) | `sectionSpawn(k_p_*)` |

For every spawn zone, compare `spawnSurfaceHeight(map, centre)` with today's surface for that section: the explicit `z_mm` for 2D sections, `k_boss_z_mm` for the boss. Where they differ, give the spawn zone `z_span_mm` = [z − 1000, z + 1000]. At least the `arena` and `boss` spawn zones need this, because they are under `arena_roof`. Today's `k_p_leave` spawn (250000, 50000) has no successor. A death during `k_p_leave` respawns at the `arena` anchor, inside the base, which is accepted.

### 4. Phases, completion rules, texts (`tutorial_course.hpp` + `tutorial_director.cpp`)

`enum class Phase`, in order (30 values, `k_phase_count = 30`):
`k_name, k_move_left, k_move_right, k_jump, k_step, k_ski, k_bowl_exit, k_building, k_gap, k_fire, k_blocks, k_shielded, k_disc, k_mixed, k_grenades, k_arena, k_boss, k_view_3d, k_view_third, k_view_first, k_keys, k_p_leave, k_p_ski, k_p_dash, k_p_grind, k_p_pipe, k_p_speed, k_p_height, k_p_exit, k_done`.

| Phase | Completes when | Entry effect |
|---|---|---|
| k_name | `app_state.name_answered` | — |
| k_move_left / k_move_right / k_step / k_bowl_exit / k_building / k_gap / k_arena | ego inside the phase's target zone (`mapZoneContains`, ego position) | — |
| k_jump | as today (grounded→airborne with vz ≥ 3000 mm/s) | — |
| k_ski | as today (`k_ski_ticks_to_advance`) | — |
| k_fire | the ego fired (as today) | grant pistol (`weaponsForPhase`, slot 1) |
| k_blocks | every `blockers_1` block destroyed | — |
| k_shielded | a `DeployableDamageEvent` on a `blockers_2` block while `k_shielded` is active (the phase guard as today) | — |
| k_disc | every `blockers_2` block destroyed | grant disc launcher S (slot 2); `popup` = shield |
| k_mixed | a `DeployableDamageEvent` on a `blockers_3` block while `k_mixed` is active | — |
| k_grenades | every `blockers_3` block destroyed | `popup` = grenades; throw gate and arm row open |
| k_boss | boss dead (as today) | boss spawns in the `boss` spawn zone |
| k_view_3d / k_view_third / k_view_first / k_keys | as today | — |
| k_p_* | ego inside the phase's zone, plus today's extra rule: `k_p_dash` a dash this phase, `k_p_grind` a wall ride this phase, `k_p_speed` speed ≥ `k_speed_gate_min_mm_s` | — |
| k_p_exit | ego inside `p_exit` → `k_done` (completed) | — |

- The `k_gap` valley hint: grounded inside `valley` for `k_valley_stuck_ticks` (as today, with zone containment instead of x range).
- Deployables: on the first `beforeTick`, the director calls `blockerDeployables` for the three groups and `addDeployable`s each, keeping the ids per group.
- `weaponsForPhase`: k_name…k_gap = {melee, none…}; k_fire…k_shielded = {melee, pistol, none…}; k_disc…k_done = {melee, pistol, disc_launcher_s, none…}. `spawnSlotForPhase`: 0 before k_fire, 2 for k_disc, 1 otherwise.
- Gates (`gatesForPhase`): move ≥ k_move_left; jump ≥ k_jump; ski ≥ k_ski; jet ≥ k_building; fire and weapon_slot_1 ≥ k_fire; weapon_select ≥ k_disc; throw_grenade ≥ k_grenades; view_toggle ≥ k_view_3d; side_view in [k_view_3d, k_p_leave); attach ≥ k_p_grind; all true once completed.
- Visibility: energy bar ≥ k_building; health bars ≥ k_fire; melee ≥ k_view_3d; arm ≥ k_grenades.
- Checklist grouping (`taskGroup`, a pure phase-table function that replaces `zoneIndex`): 0 = k_name…k_step; 1 = k_ski, k_bowl_exit; 2 = k_building; 3 = k_gap; 4 = k_fire…k_arena; 5 = k_boss…k_keys; 6…13 = k_p_leave…k_p_exit; 13 also k_done. `tasks` = the rows from `taskGroupStart(active)` to the active phase, with no display lag. The finished-group "proceed" hint and `m_displayed_zone_start` are removed, because the visible target zone now does that job.
- Texts. The coder uses these; the tester must not pin them. `k_name`: task "Tell me your name", message "Welcome to unbound! Tell me who you are." (queued on the first `beforeTick`; the key-name deferral goes away). `k_move_left`: "Move left" / "Walk left with {left} into the marked zone." `k_move_right`: "Move right" / "Now walk right with {right} into the marked zone." `k_fire`: "Fire the pistol" / "You picked up a pistol. Aim with the mouse and fire with {fire}. {slot1} also selects it." `k_blocks`: "Shoot the blocks" / "Three blocks bar the entrance. Shoot them down." `k_shielded`: "Hit the shielded block" / "This block carries a shield. Hit it with the pistol." `k_disc`: "Destroy it with the disc launcher" / "Take the disc launcher on {slot2} and destroy that block." `k_mixed`: "Hit the last barrier" / "Blocks, some shielded, bar the last entrance. Hit one." `k_grenades`: "Clear the barrier" / "Throw grenades with {throw}, or use your guns. Clear every block." `k_arena`: "Enter the arena" / "The way is clear. Head into the next room." The other phases keep today's texts. `k_ski` through `k_gap` keep theirs verbatim (draft: "as is").
- Popups. Numbers are formatted from the constants, never typed in. Replace the `static_assert` sentinels with formatting.
  - Shield: title "SHIELDS", body "Your shield takes damage first. It starts to regenerate after {S} s without being hit; hitpoints never come back. Your disc launcher on {slot2} hits much harder than the pistol. Weapons you are not holding reload slower, and switching is instant, so keep both loaded." {S} = `k_shield_regen_delay` in whole seconds.
  - Grenades: title "GRENADES", body "Your suit's arm throws grenades. Hold {throw} to charge, release to throw. You carry {N}; they regrow one at a time, {R} s each." {N} = `grenadeCountForSuit(SuitType::k_light)`, {R} = `k_grenade_reload_ns` in whole seconds.
  - Key placeholders are substituted by the director with `substituteKeyNames`.

### 5. View, shell, dialogs (`ui`, `app`, `render`)

- `ui/tutorial_view.hpp`:
  - `TutorialKeyNames` gains `throw_grenade` (placeholder `{throw}`, filled from `bind_throw`).
  - New `TutorialPopupKind`/`TutorialPopup`.
  - `TutorialView` gains `std::optional<TutorialPopup> popup`.
  - `marker` is now set for every phase that has a target zone: the footprint's `planShapeAabbMm` in x/y and the zone's `z_span` in z.
  - `tutorialNameFromChat` is renamed `tutorialNameFromInput`, with the same rules.
  - New `k_tutorial_popup_min_open_ns = 1'000'000'000` (engineering choice: a player holding fire when the popup appears cannot click it away unread).
- `app/tutorial_shell.hpp`: rewritten API below. The chat path for the name is removed from `main.cpp` (`tutorial_chat_line_sent` plumbing).
- `app/shell_panels.hpp`:
  - `drawTutorialNameDialog`: centred, auto-sized, title "WELCOME". It holds a line "What should we call you?", an `InputText` capped at `k_tutorial_name_max_bytes`, `ColorEdit3` "Suit colour" and "Effect colour", and a "Start" button enabled iff `tutorialNameFromInput(buffer)` has a value. Enter confirms under the same condition. The colours start at the running config's `player_color_*`/`effect_color_*`.
  - `drawTutorialPopup`: centred, auto-sized modal. The body wraps at 520 px, and a "Got it" button sits below it. Enter or the button dismisses, but only once the shell says the popup is dismissible.
  - Both are drawn over `drawModalDim()`, and both fit inside 1280×720.
- `app/sim_input_gate.hpp`: `simInputLive` gains a trailing `bool tutorial_dialog_open`, which main passes as `tutorial_shell.dialogOpen()`.
- `main.cpp` actions:
  - `install_player_config`: `GameConfig fresh = loadGameConfigNamedSet(config_dir, "default")`. Overlay the dialog's name and colours, set `player_uid = generatePlayerUid()`, pick `slug = uniqueConfigName(config_dir, configNameFromPlayerName(name))`, call `installPlayerConfig(config_dir, slug, fresh)`, then `config = fresh` and `apply_bindings()`. The existing per-frame identity diff publishes the name and colours. On success, remember `tutorial_config_name = slug`. On failure, print "[tutorial] could not write config '<slug>' -- this session only" and keep it unset.
  - `save_keys`: when `tutorial_config_name` is set, `saveConfigDomain(config_dir, ConfigSection::k_input, *tutorial_config_name, config)`; otherwise print a session-only note.
  - `write_completion`: `config.tutorial_completed = 1`, then `saveConfigDomain(…k_player, *tutorial_config_name…)` only when set. This closes the path that wrote into `default.player.cfg`.
- `config/game_config.hpp`: new `loadGameConfigNamedSet` (below).
- `docs/KEYS.md`: add "Enter: confirm the tutorial name dialog / dismiss a tutorial popup".

### 6. Boss shotgun and 2D pellets

- New test `app/tutorial_director_test.cc` `BossFiresAShotgunVolleyAtAnEgoInFront`. It builds `GameServer` plus `TutorialDirector` on the baked tutorial map, drives the director to `k_boss`, and parks the ego on the arena floor in front of the boss (x less than the boss's, same y), not firing. It runs 3 full boss cycles and asserts that some tick carries `weaponSpec(WeaponType::k_shotgun).pellets` `FireEvent`s with `owner == k_boss_agent_id` and kind `k_chaingun_round`. If it fails, the root cause is fixed in whichever layer it sits (boss script, loadout, server grant). The fix is recorded in the commit message and in ISSUES (the two shotgun entries closed).
- Whether or not it fails: `render/renderer.hpp` gains `sliceProjectileDrawRadiusMm` (below), which `drawProjectiles` uses for every non-hover-mine projectile. `k_min_slice_projectile_radius_px = 1.5` (engineering choice: a 3 px wide streak is the smallest that reads on both 720p and 1080p). Hover mines keep `k_mine_radius_mm`.

### Public API sketch

```cpp
// world/spawn_zone.hpp
/// \brief A vertical extent in world millimetres, inclusive on both ends.
/// \pre min_mm < max_mm (the bake rejects anything else).
struct ZSpanMm { double min_mm = 0.0; double max_mm = 0.0; };

enum class MapZoneKind : std::uint8_t { k_capture = 0, k_course = 1 };
inline constexpr std::size_t k_map_zone_kind_count = 2;

/// \brief One authored zone: footprint, kind, owner, unique name and an optional vertical span.
/// \detail `k_course` zones are read by the tutorial alone; no mode reads them (the slice-wars
///   contract rejects a map carrying one). `z_span` absent = unbounded in z.
struct MapZone { PlanShape footprint; MapZoneKind kind = MapZoneKind::k_capture;
                 std::uint8_t owner_team = 0; std::string name; std::optional<ZSpanMm> z_span; };

/// \brief One authored spawn area (footprint, team, zone link) with an optional vertical span.
/// \detail `z_span` present: a spawn standing anywhere in this footprint stands on the highest
///   surface whose top lies in the span (spawnSurfaceHeight). Absent: highest surface, as before.
struct SpawnZone { PlanShape footprint; std::uint8_t team_id = 0;
                   std::int32_t zone_index = k_spawn_zone_unlinked; std::optional<ZSpanMm> z_span; };

/// \brief Whether world point (x, y, z) lies inside `zone`: inside its footprint
///   (pointInPlanShape, boundary included) and, when `zone.z_span` is set, min_mm <= z <= max_mm.
/// \detail No span: any z inside the footprint counts. Pure.
/// \pre `zone` is one of `map.zones` (a polygon footprint indexes `map.region_points`).
[[nodiscard]] bool mapZoneContains(GameMap const& map, MapZone const& zone, double x_mm,
                                   double y_mm, double z_mm);

// world/map_data.hpp
/// \brief Highest surface a spawn at world (x, y) should stand on.
/// \detail Candidates are layer-0 terrain and the top of every structure covering (x, y). When
///   (x, y) lies inside a spawn zone that carries a `z_span` (the first such zone in map order,
///   pointInPlanShape), the result is the highest candidate whose height lies within that span;
///   if no candidate does, or no such zone covers (x, y), the highest candidate overall (today's
///   rule). Arc tops as today (full ring). Spawn-time only.
MilliMeterF64 spawnSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm);

// config/game_config.hpp
/// \brief Loads the six domains of the saved set `name` from `dir` (`<name>.<domain>.cfg`),
///   ignoring active.cfg.
/// \detail A missing domain file yields that domain's schema defaults; a malformed one warns
///   into `warnings` (when non-null) and keeps that domain's defaults. Writes nothing -- unlike
///   loadGameConfigFromDomains it never mints or persists a player_uid; `player_uid` is whatever
///   the player file holds (empty when absent).
/// \pre isValidConfigName(name).
[[nodiscard]] GameConfig loadGameConfigNamedSet(std::string const& dir, std::string const& name,
                                                std::vector<std::string>* warnings = nullptr);

// physics/tutorial_course.hpp
enum class Phase : std::uint8_t { /* the 30 values of Design §4, in that order */ };
inline constexpr std::size_t k_phase_count = 30;

/// \brief The map zone name `phase` completes in, or nullopt for a phase with another rule.
/// \detail k_move_left "move_left", k_move_right "move_right", k_step "step", k_bowl_exit
///   "bowl_exit", k_building "building", k_gap "gap", k_arena "arena", k_p_leave..k_p_exit
///   "p_leave", "p_ski", "p_dash", "p_grind", "p_pipe", "p_speed", "p_height", "p_exit". Every
///   other phase: nullopt. Pure.
[[nodiscard]] constexpr std::optional<std::string_view> targetZoneName(Phase phase);

inline constexpr std::string_view k_start_zone_name = "start";
inline constexpr std::string_view k_boss_zone_name = "boss";
inline constexpr std::string_view k_valley_zone_name = "valley";
inline constexpr std::size_t k_blocker_group_count = 3;
/// \brief "blockers_1", "blockers_2", "blockers_3" for group 0, 1, 2.
/// \pre group < k_blocker_group_count.
[[nodiscard]] constexpr std::string_view blockerZoneName(std::size_t group);

enum class BlockKind : std::uint8_t { k_plain, k_shielded };
/// \brief The blocks group `group` is filled with, west to east: group 0 {plain, plain, plain},
///   group 1 {shielded}, group 2 {plain, shielded, plain, shielded}.
/// \pre group < k_blocker_group_count.
[[nodiscard]] std::span<BlockKind const> blockerSet(std::size_t group);

inline constexpr double k_block_half_thickness_mm = 1000.0;
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
inline constexpr std::int32_t k_shielded_block_shield = 500;

/// \brief The deployables that fill blocker group `group` inside `box` (x/y) and `span` (z).
/// \detail n = blockerSet(group).size() blocks, in blockerSet order; block i has centre x =
///   box.min_x_mm + (i + 0.5) * (box.max_x_mm - box.min_x_mm) / n, centre y = the box's y midpoint,
///   centre z = the span's midpoint, half_extents (k_block_half_thickness_mm, half the box's y
///   size, half the span), yaw 0, team 0, owner 0, id 0 (GameServer::addDeployable mints ids).
///   Plain: hitpoints 1/1, shield 0/0. Shielded: hitpoints k_shielded_block_hitpoints both, shield
///   k_shielded_block_shield both. Pure.
/// \pre group < k_blocker_group_count; box.max_x_mm - box.min_x_mm >= n * 2 * k_block_half_thickness_mm
///   (resolveCourseMap reports a narrower zone); span.min_mm < span.max_mm.
[[nodiscard]] std::vector<DeployableState> blockerDeployables(std::size_t group,
                                                             RegionAabbMm const& box,
                                                             ZSpanMm const& span);

/// \brief The course as found in a map: indices into map.zones / map.spawn_zones, plus problems.
struct CourseMap {
    std::array<std::optional<std::size_t>, k_phase_count> target_zone;   ///< per phase
    std::array<std::optional<std::size_t>, k_phase_count> respawn_after; ///< spawn zone per phase
    std::array<std::size_t, k_blocker_group_count> blocker_zone{};
    std::size_t valley_zone = 0;
    std::size_t start_spawn = 0;
    std::size_t boss_spawn = 0;
    /// Empty iff the map carries a complete course; the indices above mean nothing otherwise.
    std::vector<std::string> problems;
};

/// \brief Finds every course zone and spawn zone the tutorial needs in `map`.
/// \detail target_zone[p] = index of the zone named targetZoneName(p) (nullopt for phases
///   without one). respawn_after[p] = the first spawn zone (map order) whose zone_index is
///   target_zone[p], else nullopt. start_spawn/boss_spawn = the first spawn zone linked to the
///   zone named "start"/"boss". One `problems` line per defect, in this order of checks: a
///   required name (every targetZoneName, start, boss, valley, blockers_1..3) with no zone ->
///   "course zone \"<name>\" missing"; present but not k_course -> "zone \"<name>\" is not a
///   course zone"; a target, valley or blocker zone without z_span -> "course zone \"<name>\"
///   needs a z span"; a blocker zone whose footprint AABB is narrower in x than its blocks
///   (blockerDeployables' \pre) -> "course zone \"<name>\" is too narrow for its <n> blocks"; no
///   spawn zone linked to start / boss -> "no spawn zone linked to \"start\"" / "... \"boss\"".
///   Pure.
[[nodiscard]] CourseMap resolveCourseMap(GameMap const& map);

/// \brief The checklist group of `phase` (Design §4 table: 0..13, k_done shares 13). Pure.
[[nodiscard]] constexpr std::uint8_t taskGroup(Phase phase);
/// \brief The earliest phase with `phase`'s taskGroup. Pure.
[[nodiscard]] constexpr Phase taskGroupStart(Phase phase);

// ui/tutorial_view.hpp
enum class TutorialPopupKind : std::uint8_t { k_shield, k_grenades };
/// \brief A teaching popup: shown by the shell until dismissed, once per kind per run.
struct TutorialPopup { TutorialPopupKind kind = TutorialPopupKind::k_shield;
                       std::string title; std::string body; };
/// \brief How long a popup must have been shown before it can be dismissed.
inline constexpr std::int64_t k_tutorial_popup_min_open_ns = 1'000'000'000;
/// \brief TutorialView additions/changes:
///   `popup`: set exactly while the active phase is k_disc (kind k_shield) or k_grenades (kind
///   k_grenades), body already key-substituted and free of `{`. `marker`: set exactly while the
///   active phase has a target zone -- x/y = that zone's footprint AABB, z = its z_span.
///   `tasks`: rows taskGroupStart(active)..active, the active one `active`, earlier ones `done`
///   (tasks.size() == index(active) - index(taskGroupStart(active)) + 1); once completed, every
///   phase except k_done listed and done.
/// \brief (renamed from tutorialNameFromChat, same contract.)
[[nodiscard]] std::optional<std::string> tutorialNameFromInput(std::string_view typed);

// app/tutorial_director.hpp
/// \pre respawn_delay_s >= 0; map != nullptr, outlives the director, and
///   resolveCourseMap(*map).problems is empty.
TutorialDirector(double respawn_delay_s, GameMap const* map);
/// \brief (beforeTick) First call: tutor to spectator, ego spawned at the start anchor, every
///   blocker group's blockerDeployables added, the k_name line queued. Every call: pending grant
///   (k_fire pistol, k_disc disc launcher), respawn at the current anchor after the delay, boss
///   spawn at the boss spawn zone on k_boss entry, boss input.
/// \brief (afterTick) Completion per Design §4's table, at most one phase per tick. Completing a
///   phase with respawn_after set moves the respawn anchor there.
/// \brief The ids addDeployable returned for blocker group `group`, in blockerSet order (empty
///   before the first beforeTick).
/// \pre group < tutorial::k_blocker_group_count.
[[nodiscard]] std::span<std::uint64_t const> blockerIds(std::size_t group) const;

// app/tutorial_shell.hpp
/// \brief What the name dialog returned: the typed name and two colours, each channel 0..255.
struct NameDialogResult { std::string name; std::array<int, 3> suit_rgb{}; std::array<int, 3> effect_rgb{}; };

struct ShellEvents {
    /// The name dialog's confirm this frame, if any. Ignored unless the view is awaiting a name
    /// and tutorialNameFromInput(name) has a value; channels are clamped to 0..255.
    std::optional<NameDialogResult> name_confirmed;
    /// The player pressed Enter or "Got it" on the popup this frame.
    bool popup_dismissed = false;
    bool key_walkthrough_finished = false;
    TutorialViewKind view = TutorialViewKind::k_side_2d;
    ui::TutorialKeyNames key_names;
    /// Monotonic frame time, ns (any epoch, non-decreasing across calls).
    std::int64_t now_ns = 0;
};

struct TutorialShellActions {
    /// Set on the one frame an accepted name_confirmed arrives: the sanitized name and colours
    /// to install as a fresh config set (main.cpp, Design §5).
    std::optional<NameDialogResult> install_player_config;
    bool open_key_picker = false;   ///< rising edge of awaiting_keys, once (as today)
    bool save_keys = false;         ///< the frame the key walkthrough finishes, once
    bool write_completion = false;  ///< the frame the view first reports completed, once
};

/// \brief The tutorial's shell state machine. Each action fires at most once per run.
/// \detail Outside the tutorial (view.tutorial nullopt) every action is empty/false and no
///   dialog is open.
class TutorialShell {
   public:
    TutorialShellActions update(SessionView const& view, ShellEvents const& events);
    /// \brief TutorialAppState for the director: name_answered/player_name latched from the
    ///   accepted confirm; keys_configured latched from key_walkthrough_finished; view/key_names
    ///   from the last update.
    [[nodiscard]] TutorialAppState appState() const;
    /// \brief True while the last view awaited a name and no confirm was accepted yet.
    [[nodiscard]] bool nameDialogOpen() const;
    /// \brief The last view's popup, unless one of that kind was already dismissed this run.
    [[nodiscard]] std::optional<ui::TutorialPopup> currentPopup() const;
    /// \brief Whether a popup_dismissed now would be taken: the current popup has been shown
    ///   (first seen by update) for at least k_tutorial_popup_min_open_ns as of the last
    ///   update's now_ns. A dismiss before that is ignored and the popup stays.
    [[nodiscard]] bool popupDismissible() const;
    /// \brief nameDialogOpen() || currentPopup().has_value() -- the sim input gate's operand.
    [[nodiscard]] bool dialogOpen() const;
};

// app/sim_input_gate.hpp
/// \brief ... and no tutorial dialog (name dialog or popup) is open.
[[nodiscard]] constexpr bool simInputLive(AppMode app_mode, bool config_menu_open,
                                          bool chat_input_open, bool loadout_screen_open,
                                          bool key_picker_open, bool tutorial_dialog_open);

// app/shell_panels.hpp (ImGui, not unit-tested)
/// \brief The name dialog's edit state, owned by main.cpp for the dialog's lifetime.
/// \detail `name` is the edit buffer (k_tutorial_name_max_bytes + 1 bytes, NUL-terminated);
///   colours are 0..1 floats for ImGui::ColorEdit3, seeded once from the running config.
struct NameDialogState { std::array<char, ui::k_tutorial_name_max_bytes + 1> name{};
                         std::array<float, 3> suit_rgb{}; std::array<float, 3> effect_rgb{}; };
/// \brief Submits the centred "WELCOME" dialog (Design §5); returns the result on the frame
///   Start or Enter confirms a valid name, else nullopt. `state` holds the edit buffer/colours.
std::optional<NameDialogResult> drawTutorialNameDialog(NameDialogState* state, int window_width,
                                                       int window_height);
/// \brief Submits the centred popup; returns true on the frame "Got it" or Enter is pressed
///   (the caller forwards it as ShellEvents::popup_dismissed).
bool drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible, int window_width,
                       int window_height);

// render/renderer.hpp
/// \brief The world radius the 2D backend draws a projectile of true radius `radius_mm` at:
///   max(radius_mm, k_min_slice_projectile_radius_px / pixels_per_mm).
/// \pre pixels_per_mm > 0.
[[nodiscard]] double sliceProjectileDrawRadiusMm(double radius_mm, double pixels_per_mm);
inline constexpr double k_min_slice_projectile_radius_px = 1.5;
```

## Acceptance criteria

1. `bazel build //...` and `bazel test //...` are green, and `scripts/dependency-graph.sh --check` shows no new violation beyond the pre-existing `render` edges (ISSUES "Prenet-visual-fixes leftovers" (g)).
2. A manifest zone with `"kind": "course"` and a `z_span_mm` round-trips through `map_compile` → `.fpsmap` → `map_export` unchanged. The same holds for a spawn zone's `z_span_mm`, and `min >= max` fails the bake with the documented message.
3. `resolveCourseMap(baked tutorial map).problems` is empty.
4. `grep -rn "gen_tutorial" src maps docs` returns nothing, and `maps/tutorial_source/gen_tutorial.py` is gone. The map's structures and heightmap are byte-identical to `main`, so the diff of `tutorial.json` only adds `zones` and `spawn_zones` entries and links.
5. `tutorial_course.hpp` contains no world coordinate. The removed list in Design §2 is gone, and no file references it.
6. Every 2D target phase and every parcours phase shows its target zone in 2D and in 3D (marker from the zone). No phase without a target zone shows one.
7. A first-launch tutorial opens the WELCOME dialog. Confirm writes six `<slug>.<domain>.cfg` files that equal the `default.*` set except name, colours and uid, and `active.cfg` names the slug for all six domains. After the key walkthrough, `<slug>.input.cfg` holds the chosen keys. After completion, `<slug>.player.cfg` has `tutorial_completed = 1`. `configs/default.*.cfg` are never written.
8. The sim receives no input while the WELCOME dialog or a popup is open, and a popup cannot be dismissed during its first `k_tutorial_popup_min_open_ns`.
9. The first weapon is the pistol. `blockers_1` holds 3 plain blocks and `blockers_2` one shielded block. The first damage to it shows the SHIELDS popup and grants the disc launcher on slot 2. The first damage to a `blockers_3` block shows the GRENADES popup and opens throw and the arm row. The boss spawns in the `boss` spawn zone.
10. Popup numbers equal `k_shield_regen_delay`, `grenadeCountForSuit(k_light)` and `k_grenade_reload_ns` in seconds, and no digit of them is a string literal in the source.
11. `BossFiresAShotgunVolleyAtAnEgoInFront` passes.
12. The 2D backend draws every projectile at least `k_min_slice_projectile_radius_px` in radius, at 720p and 1080p.
13. Editor: a course zone's kind, span and a spawn zone's span can be set in the panel and survive save → reload → bake.

## Test contract

- `mapZoneContains`: point inside/outside the footprint for circle, polygon and wall; on the boundary (inside); with a span: z below min, = min, inside, = max, above max; without a span, extreme z values both inside. Do not test PlanShape internals.
- `spawnSurfaceHeight`: fixture (`testing/map_fixtures.hpp`) with a floor box under a roof box at (x, y). Without a spawn zone it returns the roof top. With a spawn zone covering (x, y) whose span contains only the floor top, it returns the floor top. With a span containing no candidate, it returns the roof top. The same point outside the spawn zone's footprint returns the roof top. With two overlapping spanned spawn zones, the first in map order wins.
- Compiler/export: `"kind": "course"` accepted, an unknown kind rejected, `z_span_mm` with min == max or min > max rejected on zones and spawn zones, an unknown key still rejected, round-trip equality (criterion 2). `.fpsmap` write/read keeps presence and values.
- Slice-wars contract: a map that is otherwise valid for slice wars but carries a course zone is refused.
- `loadGameConfigNamedSet`: all six files present → fields as written; one domain file missing → that domain's schema defaults, others as written; malformed file → warning and defaults for it; the directory's listing and file contents are unchanged after the call (nothing written, active.cfg untouched).
- `targetZoneName`/`blockerZoneName`/`blockerSet`: relations only. Every phase with a zone name is exactly the set in Design §4. Names are unique across targets, blockers, start, boss and valley. Group sizes match the draft's shapes (group 0 all plain with three blocks, group 1 exactly one shielded, group 2 contains both kinds). Do not pin the fourth block of group 2.
- `blockerDeployables`: blocks lie inside the box and span, do not overlap each other, keep `blockerSet` order west→east, and sit evenly spaced (equal centre gaps). Plain blocks have no shield, shielded ones have hitpoints `k_shielded_block_hitpoints` and shield `k_shielded_block_shield`. The minimal legal width (exactly n × 2 × half-thickness) is accepted with touching blocks. Narrower is a precondition violation (undefined; not tested).
- `resolveCourseMap`: the baked tutorial map has no problems. A fixture copy with one required zone removed reports exactly that name. A kind flipped to capture, a target without a span, a too-narrow blocker, and a missing start/boss link each report their documented line. `respawn_after[p]` is the first linked spawn zone in map order when two link the same zone.
- `taskGroup`/`taskGroupStart`: groups are non-decreasing in phase order, `taskGroupStart` returns a phase of the same group with no earlier phase in it, and `k_done` shares `k_p_exit`'s group.
- `weaponsForPhase`/`spawnSlotForPhase`/visibility/gates: every loadout passes `validateLoadout` for the light suit. The pistol first appears at `k_fire`, the disc launcher at `k_disc`, and no phase carries the ball launcher. The throw gate and arm visibility open at the same phase. Each gate is monotonic except `side_view`.
- `TutorialDirector` (baked map, through `GameServer`):
  - Each target phase completes when the ego is placed inside its zone and not before, including placements inside the footprint but outside the span.
  - Death after completing `k_step` respawns inside the spawn zone linked to `step`. Death during `k_move_right` respawns in the start spawn zone.
  - Blocker groups are added with `blockerSet` sizes (`blockerIds`).
  - `k_shielded` completes on the first damage to a `blockers_2` block (group index 1) and not on damage before the phase.
  - `view().popup` is set exactly during `k_disc`/`k_grenades` with the right kind and contains no `{`.
  - The disc launcher is in slot 2 and current on `k_disc` entry.
  - The boss spawns inside the `boss` spawn zone's footprint.
  - `view().marker` equals the active target zone's AABB and span.
  - `tasks` follows the TutorialView contract.
  - Plus `BossFiresAShotgunVolleyAtAnEgoInFront` (Design §6).
- `TutorialShell`:
  - A confirm with an empty or whitespace name is ignored. A valid one fires `install_player_config` once with the sanitized name and clamped colours, and sets `appState().name_answered`.
  - A confirm while not awaiting a name is ignored.
  - `nameDialogOpen` follows `awaiting_name`.
  - A popup is shown until dismissed, a dismiss earlier than `k_tutorial_popup_min_open_ns` after first sight is ignored, and a dismissed kind never returns even if the view keeps reporting it.
  - `dialogOpen` is the OR of both.
  - `save_keys` and `write_completion` fire once.
  - Outside the tutorial nothing fires.
- `simInputLive`: false when only `tutorial_dialog_open` is true, otherwise unchanged.
- `tutorialNameFromInput`: today's `tutorialNameFromChat` cases, renamed.
- `sliceProjectileDrawRadiusMm`: a radius above the floor is returned unchanged; below it, the floor in mm for the given scale; the equality boundary.
- Smoke scenario: on the baked tutorial map, drive a `TutorialDirector` from `k_name` to `k_done`. Set `name_answered`, teleport the ego into each target zone, fire, destroy each blocker group via damage, kill the boss, report the views and `keys_configured`, then pass the parcours zones with each station's extra rule satisfied. Assert every phase is visited in order and `view().completed`.
- Do not test: the phase texts and popup wording (only "no `{` left" and the constant-derived numbers as relations), dialog pixel layout, the editor, tuning constants (`k_min_slice_projectile_radius_px`, `k_block_half_thickness_mm` values), exact zone coordinates of the baked map (only that `resolveCourseMap` is clean).

## Playtest steps

Setup: move personal files out of `configs/` (keep `default.*.cfg`), then `./play --tutorial`. Run once at 1280×720 windowed and once at 1920×1080.

1. The WELCOME dialog is centred and fully visible. The game behind it does not move while you type, and WASD typed into the name field does not walk the suit. Start stays disabled for an empty or blank name. Enter confirms. Suit and effect colour show on your suit right after confirm. `configs/` now holds six `<yourname>.*.cfg` files and `active.cfg` names them. Wrong: the dialog is clipped at 720p, or chat opens.
2. Move left, then right: each target shows as a translucent box in 2D before you reach it, and the task ticks when you enter. Correct: one box at a time. Wrong: no box, or a box that does not tick on entry. Over-corrected: every course zone drawn at once.
3. Jump, step, ski, bowl, building, gap play as before, each with its box visible (gap: the box sits past the shore edge). Die in the valley: you respawn at the building roof as before.
4. The pistol is in hand at the fire task. The 3 plain blocks at entrance 1 fall to the pistol. Hitting the shielded block at entrance 2 once opens SHIELDS: you cannot move, and a click within the first second does nothing. "Got it" closes it, and the disc launcher is in hand. Its numbers match 3 s regen.
5. Entrance 3: the first hit on any block opens GRENADES (count matches 3 for the light suit). After dismissing, hold F to charge and release to throw.
6. In the arena, stand in front of the boss for three of its cycles. You see and feel the shotgun volley (dots/streaks from the boss after its disc/grenade shots). Wrong: no pellets in 2D. Over-corrected: pellets drawn as thick bars wider than the disc.
7. Finish the key walkthrough with one custom key: `<yourname>.input.cfg` holds it and `default.input.cfg` is unchanged (`git status configs/`). Complete the course: `tutorial_completed = 1` is in `<yourname>.player.cfg` only.
8. Map maker check: in `./run_map_editor`, open `tutorial`, move the `building` zone 10 m right and its linked spawn zone with it, save and bake, then play. The task now ticks at the new place with no code change.

## Sequencing

Each step builds and tests green on its own unless noted.

1. **World format** (`world/spawn_zone.hpp`, `map_data.{hpp,cpp}`, `map_compile_lib.cpp`, `server/slice_wars.cpp`, tests). Kind, span, I/O, export, `mapZoneContains`, `spawnSurfaceHeight` band rule, slice-wars clause. No map uses them yet.
2. **Editor** (`maps/tools/editor/*.js`). Independent of 3-7 and can run in parallel with step 1 once the JSON keys are fixed (they are, here).
3. **Tutorial map** (`maps/tutorial_source/tutorial.json`, delete `gen_tutorial.py`, fix comments that name it). Needs step 1. Nothing reads the zones yet, so the tree stays green.
4. **Config loader** `loadGameConfigNamedSet` + test. Independent; can run any time.
5. **2D pellet floor + boss shotgun test** (`render/renderer.{hpp,cpp}`, the new director test against today's director). Independent of 1-4. If the test fails, the root-cause fix belongs to this step.
6. **Course table + director + view** (`physics/tutorial_course.{hpp,cpp}`, `app/tutorial_director.{hpp,cpp}`, `ui/tutorial_view.{hpp,cpp}`, `world/tutorial_map_test.cc`, `physics/tutorial_course_test.cc`, `app/tutorial_director_test.cc`, `app/tutorial_input*`, BUILD deps `:tutorial_course -> //src/unbound/world`, and the `main.cpp` refusal: before constructing the director, non-empty `resolveCourseMap(map).problems` → print each to stderr and exit 1). **This step does not build in parts**: the `Phase` enum change breaks every user at once, so land it as one commit. The shell is left compiling against the old `ShellEvents` (the view gains fields, so nothing is removed from the shell here). Rename `tutorialNameFromChat` in this step, updating its one caller. Needs 1 and 3.
7. **Shell, dialogs, config flow** (`app/tutorial_shell.{hpp,cpp}`, `app/shell_panels.{hpp,cpp}`, `app/sim_input_gate.hpp`, `main.cpp`, `docs/KEYS.md`). Needs 4 and 6.
8. **Docs**: MAP.md (`:tutorial_course` now on `world`, zone kinds, `gen_tutorial.py` gone), ISSUES (close the two shotgun entries if fixed, close "Tutorial leftovers (pass 2 + findings pass)" (b)(c)), PLAYTEST from the steps above.

Parallel with other plans: steps 1-3 conflict with any plan touching `world/map_compile_lib.cpp`, `spawn_zone.hpp` or the editor. Step 6 conflicts with anything in `app/tutorial_*` or `main.cpp`'s tutorial block.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (today's constant, a CSV row, or a named engineering choice).
- [x] No new dependency edge violates MAP.md; the only new edge `physics:tutorial_course -> world` follows the allowed direction.
- [x] Simulation invariants hold: nothing touches `stepWorld`; the director stays deterministic and reads the map only; spawn resolution is spawn-time only.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
