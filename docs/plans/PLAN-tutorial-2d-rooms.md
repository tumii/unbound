# PLAN-tutorial-2d-rooms: the East-building lessons on the generated map, DEEP team, one-way 3D

Status: ready
Pair: normal (tutorial package, a shell gate and two shell display rules, the map rename; no sim, wire or threading change)
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("we start with 2d movement keys ... in the current fashion"; "change in teaching: first entry one box -> melee, small room, get pistol, clear next box in next entry, small room, shielded box blocks, teach shield, give disc, medium sized room with low wall in the middle, teach grenade -> large room with boss"; "we let the player switch once to 3d and never back now"; "own flagstand is right next to the staring position")
Concept sources: guidance/unbound - gametypes.csv (roam; teams CORE 1 and DEEP 2 as `world/team_palette.hpp` names them), unchanged. Series: plan 4 of 8 (after PLAN-tutorial-map-east).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The tutorial moves onto the generated map. The 2D movement lessons stay as they are. The East building's four rooms teach in the draft's order: melee on a box, the pistol, a shielded box, the disc, grenades over a wall, then the boss. After the boss the player switches to 3D once and the side view never comes back. The player is on DEEP from the first tick, so the finale's capture can be real; team scores stay hidden until the flag phase. The old parcours ends here. Until PLAN-tutorial-legs adds the 3D legs, the course completes after the key walkthrough.

## Scope

- In:
  - The map rename `tutorial_next` -> `tutorial`; the old map, its test and issue 26-08-03-05 are deleted.
  - A new step list (22 phases).
  - Five blocker groups on the new zones.
  - The melee-breaks-box rule and the open-group entry effect.
  - Melee gating: `Unlock::k_melee`, `TutorialGates::melee`, `{melee}` key name.
  - Side view never opened before completion.
  - DEEP ego and CORE boss on a roam session with `team_count` 2.
  - `Unlock::k_teams`, and the shell hiding team scores and team tables while it is closed.
  - Completion on entering `k_done`.
  - Absorbing `docs/issues/nit-26-10-26-14-tutorial-package-leftovers.md` (all six items; they are in the files this plan rewrites).
- Out (non-goals):
  - The 3D legs, the north-balcony and roof targets, and M/N (PLAN-tutorial-legs).
  - The flag stands and the `k_teams` opening step (PLAN-tutorial-finale).
  - Any change to the boss script, its loadout or its timings.
  - Any melee damage to deployables in the sim.

## Current state

- `src/unbound/tutorial/steps.hpp`:
  - 30-phase `Phase` enum and `k_steps`;
  - `CompletionRule` (16 kinds), `EntryEffect {k_none, k_grant_weapons, k_spawn_boss}`;
  - `Unlock` (15 bits) and `gatesFor`;
  - `steps_detail::k_w0/k_w1/k_w2`.
- `src/unbound/tutorial/course.hpp/.cpp`:
  - `k_blocker_group_count` 3, `blockerZoneName` ("blockers_1..3"), `blockerSet`;
  - `resolveCourseMap` (required names: targets in phase order, "start", "boss", "valley", the blocker zones);
  - `bossLoadout`; ids 100 (boss) and 101 (tutor).
  - Its header comment says the zones live in `maps/tutorial_source/tutorial.json` "edited in the map editor".
- `src/unbound/tutorial/director.cpp`:
  - `beforeTick` assigns the ego `assignTeam(0, 0)`, spawns it, places the blocks and applies the pending entry;
  - `phaseComplete` switches on the rule;
  - `advancePhase` special-cases `k_p_exit -> k_done` (completed);
  - `rebuildView` derives gates and HUD flags from `unlocksAt`, the valley hint on `k_gap`, and the "Stuck?" hint from `k_gap` on;
  - `queueEntryLines` greets after a `k_name_answered` row (nit-26-10-26-14 (b)).
- `src/unbound/tutorial/director.hpp`, `shell_state.hpp`, `director_test.cc` (nit (a), (b), (c)); `steps.hpp` file comment (nit (d)); `render/view_state.hpp` `hide_arm_slot` doc (nit (e)); the tutor score row in `app/session.cpp` has no test (nit (f)).
- `src/unbound/ui/tutorial_view.hpp`:
  - `TutorialGates` (11 fields, the opening phases documented);
  - `TutorialKeyNames` (13 names; placeholder `{throw}` -> `throw_grenade`);
  - `TutorialView` (`hide_melee`, `hide_arm`, `show_energy_bar`, `show_health_bars`, `marker`, `popup`, ...).
  - `ui/tutorial_view.cpp` `substituteKeyNames` maps tokens to names.
- `src/unbound/shell/tutorial_input.hpp` `applyTutorialGates`: `k_melee_attack` is gated by `weapon_select`.
- `src/unbound/shell/hud_weapon_keys.cpp` `tutorialKeyNames(config)`; melee binding `GameConfig::bind_melee` (KEYS.md "Melee attack", default E).
- Views: `toggle_view` from the 2D view requests the last mouselook view (the 3D swap); only `bind_toggle_slice_view` (`SideView`, gated by `slice_toggle_allowed` <- `gates.side_view`, `shell/shell.cpp:280`) goes back to the side view (`shell/cameras.cpp:385`).
- Teams:
  - `app/main.cpp:668` gives the tutorial `rulesFor(ModeKind::k_roam)` (team_count 0).
  - `GameServer::assignTeam` accepts only [1, team_count] when the mode has teams; `resetAgent` stamps the server's team record onto the body (`applyTeam`).
  - `app/main.cpp:1748` `match_view.show = match.round_based || match.team_count > 0` gates the `score` HUD element.
  - `shell/frame_assembly.cpp:451` builds `overlays.scoreboard = ui::scoreRowsFrom(...)`. The scoreboard draws one table per team found in the rows' `team_id`.
- Melee hit geometry: `physics_world.hpp` `resolveMeleeHits` (reach `range` + target radius, arc `half_angle_cos` in the swing plane). `MeleeSwingEvent{tick, owner, position (feet), yaw, pitch}`. `weapon::meleeOf(w)` (`range`, `half_angle_cos`). `kinematics/weapon_pose.hpp` `aimDirFromYawPitch`; `common/angle.hpp` `yawFromQuantum`/`pitchFromQuantum`; `kinematics/suit.hpp` `suitCapsule`.
- Map: PLAN-tutorial-map-east's `maps/tutorial_next_source/` with the zones `start`, `move_left`, `move_right`, `step`, `bowl_exit`, `building`, `gap`, `valley`, `entry_1..entry_4`, `room_1..room_4`, `grenade_targets`, `boss`, `balcony_north`, `roof`, `roof_edge`, `pillar_a..d`, and spawn zones linked to start, step, bowl_exit, building, gap, boss, room_4, roof and the pillars. Test `src/unbound/tutorial/next_map_test.cc`.

## Design

### Map rename

- `git mv maps/tutorial_next_source maps/tutorial_source` after deleting the old `maps/tutorial_source/`.
- In the generator, `MAP_NAME = "tutorial"`; its outputs are `tutorial.json` and `tutorial_layer0.png` (regenerate).
- `maps/BUILD.bazel`: the old `tutorial_fpsmap_gen` now bakes the generated source. Delete the `tutorial_next_*` targets and `tutorial_next_gen_test` becomes `tutorial_gen_test`. Delete the `# ISSUE 26-08-03-05` line.
- `src/unbound/tutorial/map_test.cc` (the old map's test) is deleted. `next_map_test.cc` becomes `map_test.cc` (target `:tutorial_map_test`, data `//maps:tutorial_fpsmap`).
- Delete `docs/issues/low-26-08-03-05-tutorial-map-parcours-pass.md`.
- `course.hpp`'s header comment: zones come from the generated `maps/tutorial_source/gen_tutorial.py`.

### Teams

- `tutorial/course.hpp`:
  - `k_core_team` = 1, `k_deep_team` = 2 (`world/team_palette.hpp` names);
  - `[[nodiscard]] ModeRules tutorialModeRules()` = `rulesFor(ModeKind::k_roam)` with `team_count` 2. Dep `//unbound/game:game_mode`, already reachable from `tutorial`.
- `app/main.cpp:668` uses `tutorial::tutorialModeRules()`.
- Director first `beforeTick`: `assignTeam(0, k_deep_team)`. Boss spawn: `assignTeam(k_boss_agent_id, k_core_team)` before `resetAgent`. Blocks stay team 0 (anyone may shoot them). Both assignments are first assignments, so no body is removed.
- `Unlock::k_teams` (new bit). `TutorialView::show_teams` = that bit (all bits once completed). No row of this plan opens it; PLAN-tutorial-finale does.
- Shell, both in a tutorial session only, while `!show_teams`:
  - (a) the `MatchHudView::show` expression in `main.cpp` is additionally false, so no `score` element;
  - (b) `frame_assembly.cpp` sets every scoreboard row's `team_id` to 0 after `scoreRowsFrom`, so one table.
  - Outside a tutorial, nothing changes.

### Melee gate and key name

- `Unlock::k_melee`; `TutorialGates::melee` (doc: "lets k_melee_attack through: from k_melee on").
- `applyTutorialGates` gates `k_melee_attack` by `gates.melee` instead of `weapon_select`.
- `TutorialKeyNames::melee` from `config.bind_melee`; placeholder `{melee}` in `substituteKeyNames`.

### Steps (`k_steps`, 22 rows; `k_phase_count` 22)

The texts of unchanged rows are kept verbatim. "opens" lists `Unlock` bits. W0/W1/W2 are as today.

| Phase | target_zone | rule (group) | entry (group) | tg | opens | weapons, slot | popup |
|---|---|---|---|---|---|---|---|
| k_name .. k_gap | as today | as today | | 0–3 | as today | W0, 0 | |
| k_melee | | k_group_meleed (0) | | 4 | melee, melee_row | W0, 0 | |
| k_fire | | k_fired | k_grant_weapons | 4 | fire, weapon_slot_1, health_bars | W1, 1 | |
| k_shoot_box | | k_group_cleared (1) | | 4 | | W1, 1 | |
| k_shielded | | k_group_hit_or_cleared (2) | | 4 | | W1, 1 | |
| k_disc | | k_group_cleared (2) | k_grant_weapons | 4 | weapon_select | W2, 2 | k_shield |
| k_grenades | | k_group_cleared (3) | | 4 | throw_grenade, arm_row | W2, 1 | k_grenades |
| k_arena | room_4 | k_in_zone | k_open_group (4) | 4 | | W2, 1 | |
| k_boss | | k_boss_dead | k_spawn_boss | 5 | | W2, 1 | |
| k_view_3d | | k_view_not_side_2d | | 5 | view_toggle | W2, 1 | |
| k_view_third, k_view_first, k_keys | as today | as today | | 5 | | W2, 1 | |
| k_done | | k_never | | 5 | | W2, 1 | |

New texts (task / message):

| Phase | Task | Message |
|---|---|---|
| k_melee | "Break the box" | "A box blocks the door. Hit it with {melee}." |
| k_fire | (as today) | "There is a pistol in this room -- it is yours now. Aim with the mouse and fire with {fire}. {slot1} also selects it." |
| k_shoot_box | "Shoot the box" | "Another box bars the next door. Shoot it." |
| k_shielded | "Hit the shielded box" | "This box carries a shield. Hit it with the pistol." |
| k_disc | (as today) | (as today) |
| k_grenades | "Clear the targets behind the wall" | "Two targets hide behind the wall. Throw grenades over it with {throw}: hold to throw farther." |
| k_arena | "Enter the last room" | "The door is open. Go through." |

- Removed: `k_blocks`, `k_mixed` and the parcours `k_p_leave..k_p_exit`.
- `k_side_view` is opened by no row (the side view never returns before completion; `completed` opens every bit as today).
- `k_attach` is opened by no row in this plan (PLAN-tutorial-legs).

### Blocker groups (`course.hpp`)

`k_blocker_group_count` 5.
- `blockerZoneName`: 0 "entry_1", 1 "entry_2", 2 "entry_3", 3 "grenade_targets", 4 "entry_4".
- `blockerSet`: {plain}, {plain}, {shielded}, {plain, shielded}, {plain}.
- `resolveCourseMap`'s pass order and messages are unchanged; it now requires these five names.

### New rule and entry effect

- `CompletionRule::k_group_meleed`:
  - completes when every block of `blocker_group` is destroyed;
  - while the step is active, each ego `MeleeSwingEvent` that `meleeReachesBlock` (below) reports for a live block of that group marks it for removal;
  - the next `beforeTick` removes it (`GameServer::removeDeployable`) and marks it destroyed.
  - This is the tutor acting outside the rules: the sim never damages a block by melee.
- `EntryEffect::k_open_group`: on entry, every live block of the row's `blocker_group` is removed (`removeDeployable`) and marked destroyed. `Step::blocker_group` doc: read by the k_group_* rules and by k_open_group.
- `advancePhase`: entering `k_done` sets `completed` (replaces the `k_p_exit` special case).

### Director leftovers (nit-26-10-26-14, delete the file and its code links when done)

- (a) `director_test` drops the `app/session.hpp` include and the `//src/unbound/app:session` dep.
- (b) `queueEntryLines` and `afterTick` docs state the greeting rule: "entering the step after the k_name_answered row first queues 'Nice to meet you, <name>!' (name, or 'friend' when empty)".
- (c) Fix the `shell_state.hpp` comment reflow.
- (d) `steps.hpp` file comment: "The director reads every per-phase fact from here; the shell reads the director's TutorialView."
- (e) `render/view_state.hpp` `hide_arm_slot` doc: "true before the step that opens the arm row (k_grenades)".
- (f) An `app` test pins the tutor's score row (`team_id == k_spectator_team`, `captures == 0`). Extract the row into `app/session.hpp` `tutorScoreRow()` (returns `PlayerScore{.agent_id = tutorial::k_tutor_agent_id, .team_id = k_spectator_team}`) so it is testable; `session.cpp` uses it.

### Public API sketch

```cpp
// src/unbound/tutorial/steps.hpp (additions)
enum class CompletionRule : std::uint8_t {
    /* ...existing...; */
    /// Every block of `blocker_group` destroyed; while active, the tutor removes a live block of
    /// that group that an ego melee swing reaches (meleeReachesBlock).
    k_group_meleed,
};
enum class EntryEffect : std::uint8_t {
    k_none, k_grant_weapons, k_spawn_boss,
    /// Removes every live block of the row's `blocker_group` and marks it destroyed.
    k_open_group,
};
enum class Unlock : std::uint8_t { /* ...existing..., */ k_melee, k_teams, k_count };

// src/unbound/tutorial/course.hpp (additions and changes)
inline constexpr std::uint8_t k_core_team = 1;
inline constexpr std::uint8_t k_deep_team = 2;
/// \brief The tutorial session's rules: rulesFor(k_roam) with team_count 2, so the ego can play
///   for DEEP and the boss and bots for CORE. Pure.
[[nodiscard]] ModeRules tutorialModeRules();
inline constexpr std::size_t k_blocker_group_count = 5;
/// \brief "entry_1", "entry_2", "entry_3", "grenade_targets", "entry_4" for group 0..4.
/// \pre group < k_blocker_group_count.
[[nodiscard]] constexpr std::string_view blockerZoneName(std::size_t group);
/// \brief group 0 {plain}, 1 {plain}, 2 {shielded}, 3 {plain, shielded}, 4 {plain}. Pure.
/// \pre group < k_blocker_group_count.
[[nodiscard]] std::span<BlockKind const> blockerSet(std::size_t group);

/// \brief Whether the melee swing `swing` of an agent wearing `suit` with melee weapon `melee`
///   reaches `block`.
/// \detail p = swing.position raised by suitCapsule(suit).heightMm() / 2 (the capsule centre);
///   f = aimDirFromYawPitch(yawFromQuantum(swing.yaw), pitchFromQuantum(swing.pitch)); q = the
///   point of the block's box (centre +- half_extents; its yaw is 0 for every block the tutorial
///   places) nearest to p; v = q - p. True iff |v| <= meleeOf(melee).range and (|v| < 1 mm or
///   dot(f, v) >= meleeOf(melee).half_angle_cos * |v|). Pure.
/// \pre `melee` is a melee weapon (weapon::meleeOf has a row); block.spawn.yaw == 0.
[[nodiscard]] bool meleeReachesBlock(MeleeSwingEvent const& swing, suit::SuitType suit,
                                     weapon::WeaponType melee, DeployableState const& block);

// src/unbound/ui/tutorial_view.hpp (additions)
struct TutorialGates { /* ... */ bool melee = false; /* lets k_melee_attack through: from k_melee on */ };
struct TutorialKeyNames { /* ... */ std::string melee; /* bind_melee; placeholder {melee} */ };
struct TutorialView { /* ... */
    /// \brief Whether team scores and team tables show: the k_teams unlock (true once completed).
    ///   While false in a tutorial session the shell hides the score element and draws the
    ///   scoreboard as one table.
    bool show_teams = false;
};

// src/unbound/app/session.hpp
/// \brief The tutor's scoreboard row: agent k_tutor_agent_id on k_spectator_team, every count 0
///   (so the chat overlay prefixes its lines "(spec)"; the scoreboard drops spectators).
[[nodiscard]] PlayerScore tutorScoreRow();
```

The `TutorialGates` doc's opening list becomes:
- move >= k_move_left; jump >= k_jump; ski >= k_ski; jet >= k_building;
- melee >= k_melee; fire and weapon_slot_1 >= k_fire; weapon_select >= k_disc; throw_grenade >= k_grenades;
- view_toggle >= k_view_3d;
- side_view and attach: never before completion;
- everything once completed.

The `TutorialView` doc's popup line: k_disc (k_shield) and k_grenades (k_grenades). Update every doc that names removed phases.

## Acceptance criteria

1. `maps/tutorial_source/` is the generated map (`MAP_NAME` "tutorial") and its py_test passes. The old hand-made map, its test and issue 26-08-03-05 are gone; `main.cpp` loads `maps/tutorial.fpsmap` and `resolveCourseMap` on it has no problems.
2. `k_steps` equals the table. Phases `k_blocks`, `k_mixed` and `k_p_*` are gone. No row opens `k_side_view`, `k_attach` or `k_teams`.
3. A full director run on the real map reaches `k_done` with `completed`:
   - the first block falls only to ego melee swings that reach it;
   - the entry_4 block disappears on entering k_arena;
   - the boss dies;
   - the views reach first person; the keys are configured.
4. The ego's body is on team 2 from its first spawn, the boss's on team 1, every block on team 0.
5. In a tutorial session with `show_teams` false, `MatchHudView::show` is false and every scoreboard row is team 0. With `show_teams` true, or outside a tutorial, both behave as today.
6. In the tutorial before completion, `k_melee_attack` passes exactly from k_melee on, and `bind_toggle_slice_view` never fires `SideView`.
7. The six nit-26-10-26-14 items are done and its file and code links are deleted. `tools/run_tests.sh` and the three gate scripts pass.

## Test contract

- `steps_test` (rewrite the table cases):
  - row order;
  - for every phase, the gates equal the opening list above;
  - `step(p).entry`: k_grant_weapons exactly for k_fire and k_disc, k_spawn_boss for k_boss, k_open_group (group 4) for k_arena;
  - popups as listed;
  - every `weapons` passes `validateLoadout` for light with `weapons[spawn_slot] != k_none`;
  - every k_group_* and k_open_group row's group < `k_blocker_group_count`;
  - no row opens `k_side_view`, `k_attach` or `k_teams`;
  - `targetZoneName` is set exactly for k_move_left, k_move_right, k_step, k_bowl_exit, k_building, k_gap, k_arena.
- `course_test`:
  - `blockerZoneName`/`blockerSet` per group;
  - `resolveCourseMap` on the real map is clean, and on a map missing "grenade_targets" reports that name first in pass 1;
  - `tutorialModeRules()` is roam with team_count 2;
  - `meleeReachesBlock` input classes:
    - a block straight ahead within range: true;
    - the same block one range plus 0.5 m away: false;
    - a block behind the swing (yaw + 180 degrees): false;
    - a block beside at 90 degrees with `half_angle_cos` 0.5: false;
    - pitch down 30 degrees toward a block below: true;
    - a block overlapping the capsule centre (|v| < 1 mm): true.
- `director_test` (real map):
  - the full progression to k_done with `completed`;
  - during k_melee, a non-ego swing and an ego swing out of range leave the block; an ego swing in reach removes it within the next `beforeTick`, and the phase advances;
  - entering k_arena removes entry_4's block;
  - the ego's team is 2 after the first tick and the boss's is 1 after k_boss's entry;
  - `view().show_teams` is false through k_keys and true once completed;
  - `view().gates.side_view` is false before completion at every phase;
  - the greeting is the first line after the name step.
- `tutorial_input_test`: `k_melee_attack` passes iff `gates.melee` (or completed); `weapon_select` no longer gates it.
- `tutorial_view_test`: `{melee}` substitutes `TutorialKeyNames::melee`.
- Shell (`frame_assembly` or `shell` test, whichever already builds scoreboard rows): a tutorial view with `show_teams` false gives rows with team 0; with true, rows keep their teams.
- `app` test: `tutorScoreRow()` has `team_id == k_spectator_team`, `captures == 0`, `agent_id == k_tutor_agent_id`.
- Do not test: texts beyond the `{melee}` substitution, the melee range value, the team colours.
- Smoke: `director_test`'s full run on the baked map is the end-to-end check.

## Playtest steps

P-TUT-rooms-01: fresh config dir, the wizard's tutorial.
- The 2D lessons up to the gap read as before; the gap flight lands on the building's west balcony.
- A box in the first doorway: E (melee) breaks it; fire before that does nothing.
- Room 1: the pistol arrives.
- The next box: shot down.
- The shielded box: a hit, then the shield popup, then the disc.
- Room 3: two targets hidden behind the 3 m wall; grenades thrown over it clear them, and the last door opens.
- Room 4: the boss.
- After the boss: C to 3D, third, first, keys, "complete".
- In 3D the side-view key does nothing.
- The suit wears DEEP's colour; the boss wears CORE's.
- No team score on the HUD; Tab shows one table.

Wrong: a melee swing breaking the box from across the room or from behind; a way back into 2D; two tables on Tab.

## Sequencing

1. Teams and display: `k_core_team`/`k_deep_team`, `tutorialModeRules` and `main.cpp`; `Unlock::k_teams`, `show_teams` and the two shell rules; the director's team assignments (on the old map; green).
2. Melee gate and key name: `Unlock::k_melee`, `TutorialGates::melee`, `applyTutorialGates`, `TutorialKeyNames::melee`, `{melee}`.
3. `meleeReachesBlock`, `k_group_meleed`, `k_open_group`, completion on entering k_done (unit tests on hand-built states).
4. The map rename and the new table, groups and texts, in one commit (the old table cannot run on the new map), with `director_test`, `steps_test`, `course_test` and the map test updated together.
5. The nit-26-10-26-14 items.

Touches `app/main.cpp`, `shell/frame_assembly.cpp`, `shell/tutorial_input.hpp`, `ui/tutorial_view.*` and the whole tutorial package. It may run in parallel with PLAN-jump-with-jet (physics only), not with any other tutorial plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (team ids from `team_palette`; block sets and zones from the draft and PLAN-tutorial-map-east; melee reach from the weapon row).
- [x] No new dependency edge (tutorial -> game, kinematics, state already allowed).
- [x] Simulation invariants hold (the tutor edits the world between ticks only; the sim is unchanged).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
