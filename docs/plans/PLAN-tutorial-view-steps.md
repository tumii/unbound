# PLAN-tutorial-view-steps: key names in the checklist, all three third-person views, respawns facing the way on

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27): "{toggle_view} instead of key?"; "third person views: by default, currently the ask and number of key presses are out of sync (expects 1 3rd, has 3 -> show 3, teach that they are enable-able in the config)"; "All respawn points should have their view direction pointing towards where they should go". Also the leg-A text for the attach rule of PLAN-attach-flow.
Concept sources: guidance/unbound - progression.csv row `,core tutorials,"all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory ..."`; guidance/unbound - movement.csv row `,on wall: forward + ski,"wallrun/-slide ..."` (the leg-A text). No deviation touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The checklist shows the player's real keys instead of `{toggle_view}`. The view lesson walks through every third-person camera the player has switched on (three by default) and says they can be switched off, so the presses and the asks stay in sync. Every director respawn turns a 3D view toward where the player goes next. Leg A teaches the wall run the way it now works.

## Scope

- In:
  - The tutorial panel substitutes key names in checklist rows, as it already does in the prompt and hint.
  - `k_view_third` completes once every enabled third-person port has been on screen since its entry. New texts for `k_view_third` and `k_view_first`.
  - Respawn facing: each director (re)spawn of the ego publishes a heading toward the active row's face zone; the shell re-seeds the mouselook heading once per respawn. Two new course zones (`core_stand`, `deep_stand`) in the map.
  - `{forward}` placeholder (bind_move_forward); `{jet}` falls back to bind_up_jump_jet as the HUD's jet label does; leg A's new text.
- Out: map picks' facing (picks do not move the ego; the facing applies on the respawn that follows); facing in the 2D phases (reseedLook is a no-op in side view by contract); new phases (no phase is added or removed); facing for normal (non-tutorial) spawns.

## Current state

- `render/hud_common.cpp` ~451 draws `view.tasks[i].text` raw; message and hint go through `ui::substituteKeyNames`. Only the three view rows' task texts hold a placeholder (`steps.hpp` k_view_3d/third/first).
- View lesson: `tutorial/steps.hpp` rows k_view_3d (rule `k_view_not_side_2d`), k_view_third (`k_view_third`), k_view_first (`k_view_first`); director `phaseComplete` ~503 compares `m_last_app_state.view`. `shell/view_cycle.hpp` `nextMouselookView`: first -> lowest enabled port -> next enabled ... -> first. Default `view_mode = first` (configs/default.graphics.cfg) and three enabled ports (`third_1..3_enabled`, not advanced keys) mean three presses go from port 1 back to first; the row asks for one.
- App-state path for the view: `app/main.cpp` ~1262 builds `app::TutorialFrameFacts` (`app/tutorial_front.hpp`) -> `tutorial::ShellEvents` (`tutorial/shell_state.hpp`) -> `TutorialShell::appState()` -> `TutorialAppState` (`tutorial/app_state.hpp`) -> director. `shell::CameraState::mouselook_view` is 0 (first) or 1..3 (port); `shell::thirdPortsEnabled(config)` (`shell/cameras.hpp`) gives the enabled flags.
- Respawns: `TutorialDirector::spawnEgo` (director.cpp ~385) after `spawnBodyAtAnchor` (anchor = `planShapeAnchorMm` of the respawn spawn zone). The shell re-seeds the look only for its own published spawns (`shell/shell.cpp` `applyFunnelEffects` -> `shell/cameras.hpp` `reseedLook`, a no-op in side view).
- Key names: `shell/hud_weapon_keys.cpp` `tutorialKeyNames`; `ui::TutorialKeyNames` has no `forward`; `names.jet` is `bind_jet` only.
- Map: `maps/tutorial_source/gen_tutorial.py` `objectives()` places CORE at `CORE_STAND_R` toward `CORE_STAND_DEG` about `CRATER_C` at `RIM_Z`, DEEP at `DEEP_STAND`; `zones()` lists the course zones; `src/unbound/tutorial/course.hpp` `resolveCourseMap` lists the required names.

## Design

### Checklist placeholders

`render/hud_common.cpp`'s tutorial panel prints `ui::substituteKeyNames(task.text, names)` for each row. Doc in `ui/tutorial_view.hpp` `TutorialView` stays: the shell substitutes message, hint and task texts.

### Third-person walk

- `TutorialAppState` gains `std::uint8_t third_port = 0` (1..3 while `view == k_third`, the shown port; 0 otherwise) and `std::array<bool, 3> third_ports_enabled{true, true, true}`. The same two fields are added to `TutorialFrameFacts` and `ShellEvents`, mirrored straight through. `main.cpp` fills them from `shell.cameras.mouselook_view` (when `view_mode == k_third`) and `unbound::shell::thirdPortsEnabled(config)`.
- Director: a bitmask `m_third_ports_seen`, cleared on every phase entry. Each `afterTick` while k_view_third is active sets bit `third_port - 1` when `view == k_third` and `third_port` is 1..3. `k_view_third` holds when `(seen & enabled) == enabled`, with `enabled` the bits of `third_ports_enabled`. An empty `enabled` holds at once.
- Texts (steps.hpp):
  - k_view_third task "Press {toggle_view}: every third-person view"; message "Press {toggle_view} to step through the third-person views: each press shows the next camera, and three are switched on by default. Look around with the mouse. Escape opens the config menu, where Graphics switches each third-person view on or off and moves its camera."
  - k_view_first message "Press {toggle_view} once more and you are back in first person."

### Respawn facing

- `Step` gains `std::string_view face_zone` (empty = the row's `target_zone`). New `faceZoneName(Phase)`: `face_zone` when non-empty, else `targetZoneName(phase)`. Rows that set it: k_map "pipe_mouth", k_booths "tunnel_entrance", k_bots "bot_ring", k_loadout "tunnel_entrance", k_grab "core_stand", k_capture "deep_stand". Every other row uses its target zone or has none.
- `CourseMap` gains `std::array<std::optional<std::size_t>, k_phase_count> face_zone{}` (index of the zone named `faceZoneName(p)`). `resolveCourseMap` adds "core_stand" and "deep_stand" to its required names, after "crater_glow", passes (1) and (2) only (no z span needed).
- Map (`gen_tutorial.py` `zones()`): `core_stand` = circle `STAND_RADIUS + 1.0` m about the CORE stand's x/y, span `RIM_Z` .. `RIM_Z + 3`; `deep_stand` = circle `STAND_RADIUS + 1.0` m about `DEEP_STAND`, span the DEEP stand z .. + 3 m (absolute, as `objectives()` computes it). Appended after `crater_glow` and before the bot zones. Regenerate (`python3 maps/tutorial_source/gen_tutorial.py`), `--check` clean.
- Director: `m_respawn_generation` (uint32) +1 in every `spawnEgo`. Then `m_respawn_yaw`: with `a` = the respawn spawn zone's footprint anchor and `f` = the footprint AABB centre of `face_zone[active phase]` (completed course: none), the yaw is `atan2(f.y - a.y, f.x - a.x)` when the zone exists and `hypot(f - a) >= k_respawn_face_min_mm` (1000 mm, engineering choice: below that the heading is noise), else nullopt. `rebuildView` copies both into the view.
- `ui::TutorialView` gains `std::uint32_t respawn_generation = 0` and `std::optional<double> respawn_yaw_rad`.
- Shell: `CameraState` gains `std::uint32_t tutorial_respawns_seen = 0`; new `followTutorialRespawn(CameraState&, ui::TutorialView const&)` in `shell/cameras.hpp`; `stepShell` calls it each frame in a tutorial session with a view, before `updateCameraLook` (shell.cpp ~569), so the frame's input already uses the new heading.

### Keys and leg A

- `ui::TutorialKeyNames` gains `forward`; `substituteKeyNames` maps `{forward}`; `tutorialKeyNames` sets `forward = bindingKeyLabel(bind_move_forward)` and `jet = bind_jet` label, else `bind_up_jump_jet` label (the HUD's `labels.jet` rule).
- k_leg_a message: "Three walls float north of the roof, on the way to pillar A. Climb above their lower edge first, then ride them: hold {down} and {forward} along a wall (the side key toward it works too), and jump with {up} to reach the next one. Land on pillar A."

No sim, wire, snapshot or kernel change (the director acts between ticks through existing GameServer calls; the map change adds course zones only, so the `.fpsmap` is rebaked by the build).

### Public API sketch

```cpp
// tutorial/app_state.hpp, TutorialAppState
/// \brief The third-person port on screen (1..3) while `view == k_third`, else 0.
std::uint8_t third_port = 0;
/// \brief Which third-person ports the player's config has switched on (third_1..3_enabled).
std::array<bool, 3> third_ports_enabled{true, true, true};

// tutorial/steps.hpp
/// \brief (CompletionRule::k_view_third, revised) Every port enabled in
///   TutorialAppState::third_ports_enabled has been on screen (view k_third with that
///   third_port) on some tick since the step's entry; no enabled port at all holds at once.

// tutorial/steps.hpp, Step
/// The course zone a director (re)spawn of the ego faces while this step is active; empty = the
/// row's target_zone (see faceZoneName).
std::string_view face_zone;

/// \brief The zone a respawn faces while `phase` is active: step(phase).face_zone when
///   non-empty, else targetZoneName(phase) (nullopt when that is empty too). k_map "pipe_mouth",
///   k_booths and k_loadout "tunnel_entrance", k_bots "bot_ring", k_grab "core_stand", k_capture
///   "deep_stand"; k_done nullopt. Pure.
[[nodiscard]] constexpr std::optional<std::string_view> faceZoneName(Phase phase);

// tutorial/course.hpp
/// \brief The course zone about the CORE flag stand (a respawn facing target).
inline constexpr std::string_view k_core_stand_zone_name = "core_stand";
/// \brief The course zone about the DEEP flag stand (a respawn facing target).
inline constexpr std::string_view k_deep_stand_zone_name = "deep_stand";
/// \brief The least horizontal distance from the respawn anchor to the face zone's centre for a
///   respawn heading, mm.
inline constexpr double k_respawn_face_min_mm = 1000.0;
// CourseMap: std::array<std::optional<std::size_t>, k_phase_count> face_zone{};
//   index into map.zones of the zone named faceZoneName(p), nullopt without one.
// resolveCourseMap \detail: required names gain "core_stand", "deep_stand" after "crater_glow"
//   (passes 1 and 2 only); face_zone[p] = the first zone named faceZoneName(p).

// ui/tutorial_view.hpp, TutorialView
/// \brief How many director (re)spawns of the ego happened, the first included; changes exactly
///   when the ego was (re)spawned by the director. 0 before the first.
std::uint32_t respawn_generation = 0;
/// \brief The heading (world yaw, radians, atan2 convention) the latest respawn faces: from the
///   respawn anchor toward the footprint AABB centre of the active row's face zone
///   (faceZoneName); nullopt when the row has none, it is missing, the course is completed, or it
///   lies within k_respawn_face_min_mm of the anchor.
std::optional<double> respawn_yaw_rad;

// ui/tutorial_view.hpp, TutorialKeyNames: `forward` (bind_move_forward, placeholder {forward}).

// shell/cameras.hpp
/// \brief Turns the mouselook toward a fresh director respawn: when `view.respawn_generation`
///   differs from `state.tutorial_respawns_seen`, records it and, if `view.respawn_yaw_rad` is
///   set, calls reseedLook with (cos yaw, sin yaw, 0) (a no-op in side view). Otherwise nothing.
void followTutorialRespawn(CameraState& state, ui::TutorialView const& view);
```

`TutorialDirector::afterTick`'s `\detail` replaces "the view phases on app_state.view (k_view_3d on any view other than k_side_2d: k_side_3d, k_third or k_first)" with "k_view_3d on any view other than k_side_2d; k_view_third once every enabled port (app_state.third_ports_enabled) was shown (view k_third with that third_port) on a tick since its entry (no enabled port: at once); k_view_first on view k_first". `beforeTick`'s respawn sentence gains: "every (re)spawn of the ego increments view().respawn_generation and sets respawn_yaw_rad (TutorialView)".

## Acceptance criteria

1. The checklist shows bound key names (e.g. "Press C: 3D view") in every row; no `{` reaches the screen.
2. With three ports enabled, k_view_third completes on the press that shows port 3. The next press shows first person and completes k_view_first, so presses and asks match. With ports 1 and 3 enabled, ports 1 and 3 complete it. With none enabled, it completes at once.
3. Every director respawn in a 3D view turns the camera toward the active row's face zone, from roof_edge (toward pillar A) through the leg pillars, the roof (toward the pipe mouth at k_map / k_pipe), the top floor (toward the tunnel entrance, the bot ring at k_bots) and the volcano bottom (toward the CORE stand at k_grab, the DEEP stand at k_capture). It turns once per respawn, never while alive, and never in 2D.
4. Leg A's text names forward and ski; `{forward}` and `{jet}` resolve for the default and the simplified key schemes.
5. The map has `core_stand` and `deep_stand`; `resolveCourseMap(tutorial map).problems` is empty.

## Test contract

- `faceZoneName`: the six named rows return their face zone; a row with a target and no face zone returns its target (k_leg_a "pillar_a"); k_name and k_done nullopt.
- `resolveCourseMap`: a map lacking "core_stand" or "deep_stand" reports pass-1 lines for them in the stated order; on the tutorial map `face_zone` indexes the zones named by `faceZoneName`.
- Director (`director_test.cc`, existing harness):
  - k_view_third with all enabled: ports 1 and 2 shown -> not complete; port 3 -> complete. Ports shown before the step's entry do not count. Enabled {true, false, true}: 1 and 3 suffice. None enabled: completes on the first afterTick of the step. `third_port` 0 with view k_third counts for no port.
  - `respawn_generation` rises by one per director spawn (first spawn, K death respawn, booth-free respawn) and not otherwise. `respawn_yaw_rad` points from the anchor to the face zone's centre (compare with atan2 of the map zones' own coordinates; no literal angles). Unset with no face zone (a row whose target and face zone are both empty, e.g. k_keys) and once completed.
- `followTutorialRespawn` (`shell/cameras_test.cc`): a new generation with a yaw re-seeds `look_heading_yaw` in a mouselook view (pitch 0); the same generation again does nothing; side view is untouched; a generation without a yaw only records.
- `TutorialShell` / `TutorialFrontEnd`: `third_port` and `third_ports_enabled` reach `appState()` unchanged.
- `substituteKeyNames` `{forward}`; `tutorialKeyNames` forward and the jet fallback (bind_jet empty -> bind_up_jump_jet's label).
- Map (`map_test.cc`): `core_stand` contains the CORE stand's position, `deep_stand` the DEEP stand's (mapZoneContains with the objective's own coordinates).
- Must not be tested: message wording, the 1000 mm threshold's value.
- Smoke: director idle-ego run from k_leg_a to k_leg_b with a K respawn at each pillar. Each respawn bumps the generation and has a yaw toward the next pillar zone.

## Playtest steps

First-start tutorial (fresh config dir) at 1280x720 and 1920x1080:
1. The view steps: the checklist reads "Press <your key>: ..."; three presses walk third 1 -> 2 -> 3, the fourth returns to first person; the text mentions the config menu.
2. At each pillar press K: after the respawn you look at the next target (B from A, C from B, D from C, the orbs/roof from D). Wrong: you keep looking where you died. Over-corrected: the view snaps while you are alive.
3. In the armory press K: you face west along the floors; during the bots step, the hall.
4. Leg A text reads "hold <ski key> and <forward key>".

## Sequencing

1. ui: `TutorialKeyNames::forward`, `{forward}`; `TutorialView::respawn_generation`/`respawn_yaw_rad`; tests. shell `tutorialKeyNames` forward + jet fallback; test.
2. render: checklist substitution in hud_common.cpp.
3. App-state fields (app_state.hpp, shell_state.*, tutorial_front.*, main.cpp) + director k_view_third rule + texts; tests.
4. Map zones `core_stand`/`deep_stand` (gen_tutorial.py + regenerate + map_test), then `Step::face_zone`, `faceZoneName`, `CourseMap::face_zone`, resolveCourseMap names, director generation/yaw; tests.
5. Shell `followTutorialRespawn` + stepShell call; test.
6. k_leg_a text.
Each step builds alone. Runs after PLAN-attach-flow (the leg-A text promises its rule). Not in parallel with PLAN-tutorial-pipe-dash or PLAN-tutorial-signs (steps.hpp, director, course), or the map plans (gen_tutorial.py).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md (shell -> ui exists; tutorial -> ui exists).
- [x] Simulation invariants hold (director between ticks, no state layout change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
