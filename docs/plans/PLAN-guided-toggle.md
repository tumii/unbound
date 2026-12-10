# PLAN-guided-toggle: shoulder weapons start unguided, V toggles guided, the arm joins

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md, "heavy weapon/utility arm weapon update":
> - utility arm weapons get the same auto-up-tilt as heavy-arm weapons.
> - weapons default to non guided (currently "dump fire") and if the laser-button is pressed toggle to guided mode (adding "(guided)" on their name line)
Concept sources:
- guidance/unbound - weapons - public summary.csv row 66: "arm slot weapons are always aimed by the targeting laser, making the bearer more visible".
- guidance/unbound - armors - public summary.csv row 19: "main arm ... when used as weapon slot, is aimed with targeting laser".
- guidance/unbound - armors - public summary.csv row 25: "targeting laser: wrist mounted on left arm, thus also available at any time".
- The developer decided that the draft wins over "always": arm weapons start unguided like the large slot, and the developer adds a `guidance/deviation-*.md` for rows 66/19. No existing deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer.

Part 2 of 4 of the guided-shoulder-weapons series (PLAN-guided-arm-frame, **PLAN-guided-toggle**, PLAN-guided-reach, PLAN-guided-crosshair). Needs PLAN-guided-arm-frame merged first: without it the arm would fire along a tilt it is not drawn in.

## Goal

The heavy's large slot and the utility arm slot are the two shoulder weapons, aimed by the wrist laser.
- Both start unguided: shots go along the crosshair, and there is no laser.
- One press of the laser key switches both to guided: the laser is on, and gravity rounds are re-aimed onto the laser mark (the up-tilt). Another press switches them back.
- The name row reads "(guided)" while guided, instead of today's "(dumb fire)" while unguided.

The arm's gravity weapons (grenade launcher S, chaingun S, impaler S, imploder S, …) get the same ballistic aim as the large slot.

## Scope

- In:
  - `AgentLook::large_laser_off` (default false = guided) becomes `AgentLook::guided` (default false = unguided). One latch, shared by both shoulder slots.
  - The latch toggles on a laser press while the current slot is a guided carrier: the large carrier's slot, or the arm slot while the arm fires a weapon.
  - `laserWanted` / `laserShown` / `ballisticAimApplies` read `guided` and accept the arm slot.
  - Weapon rows: " (guided)" on both the numbered rows and the arm weapon row.
  - The client passes V raw on both guided carriers.
  - Snapshot version bump.
  - Scene viewer and advent capture follow the inversion.
- Out:
  - Reach and max-range rule: PLAN-guided-reach.
  - Crosshair link line, X and ladder: PLAN-guided-crosshair.
  - ISSUE 26-09-30-34 "fresh press" edge (holding V through a respawn now switches to guided): stays open, link kept.
  - Bots: none fire, so nothing changes for them.
  - KEYS.md and PLAYTEST.md wording: the orchestrator's.

## Current state

- `unbound/state/agent.hpp` `AgentLook::large_laser_off` (bool, default false): "while set, the large weapon's always-on laser is off (`laserShown`) and its shots get no ballistic aim". It is flipped by `nextLargeLaserOff` and survives slot switches.
- `src/unbound/physics/physics_world.hpp/.cpp`:
  - `nextLargeLaserOff(prev, current_slot, laser_held)`: on a press (`laser_held && !prev.live.look.laser_on`) while `carrierClass(...current_slot) == k_large` it returns the negation, else the value unchanged.
  - `step()` writes it at physics_world.cpp:694.
- `unbound/kinematics/wrist_laser.hpp`: `largeCarrierCurrent(state)`, `laserWanted`, `nextLaserWarmup` and `laserShown`. On the large carrier the laser is wanted or shown iff `!large_laser_off`; elsewhere iff `laser_on`.
- `src/unbound/physics/ballistic_aim.cpp:172` `ballisticAimApplies`: it rejects `large_laser_off`, a cold laser, a clamped constraint, slots outside `k_weapon_1..4`, a carrier other than `k_large`, and a weapon without `hasBallisticAim`.
- `src/unbound/sync/serialization.cpp:834/847` writes and reads the bool in `putLook`/`getLook`. `src/unbound/sync/serialization.hpp:44` has `k_snapshot_format_version = 85` at planning time.
- `src/unbound/render/hud_bar_values.cpp:209` `weaponRowName` appends " (dumb fire)" for a large-carrier slot with `large_laser_off && hasBallisticAim(weapon)`. The arm weapon row in `src/unbound/render/hud.cpp:946` builds its name from `weapon::displayName(arm_weapon)` directly, so it never shows a cue.
- `src/unbound/shell/controls.cpp:88-90`: `app::updateLaserKey(..., config.marker_laser_toggle, largeCarrierCurrent(local.state))`. `src/unbound/shell/hold_or_toggle.hpp` `updateLaserKey(key, level, toggle, large_current)` passes the raw level when `large_current` holds.
- The arm slot is selectable as current (`bind_weapon_slot_arm`, KEYS.md line 39). It fires through `k_fire` with `slot == k_arm`. `stepWorld` (world_step.cpp:301) re-aims every fire through `ballisticAimTarget(..., fire->slot, ...)`. `fireLaunchBasis` uses the current slot's hold (`HoldClass::k_arm` for the arm). The arm item is `PlayerState::live.arm.item`, and a fired arm weapon has `ArmItem::k_weapon`.
- The animation already puts the left hand in the laser pose whenever the arm slot is current (`animation/human_arm_pose.cpp:126`), so the arm needs no pose change for the laser.
- Presentation is generic once the gate accepts the arm:
  - `app::ballisticTilts` / `BallisticTiltCache` list any agent whose `ballisticLaunch(..., current slot, ...)` has a value.
  - `crosshairLaunchElevation` moves the crosshair.
  - After PLAN-guided-arm-frame, `holdAimFrame(aim, k_arm)` draws the arm in the launch frame.
- Scene viewer:
  - `tools/scene_viewer/scene_runner.cpp:423`: `script.laser` holds V unless `largeCarrierCurrent`.
  - `:444`: an `aim_lead` taps V once when `ballisticAimApplies` holds, to switch the ballistic aim off. That stays right after the inversion (it only fires while guided).
  - The docs at scene_runner.hpp:141-158 and scene_script.hpp:215-221 describe the old latch.
- `tools/capture/advent/03/feature.sh:82` and `FEATURE.md:14` tap `1:laser:20@500` to "flip the gun to dumb fire". After the inversion that tap switches guided **on**.
- Every reader of `large_laser_off` (`grep -rln large_laser_off`):
  - code: agent.hpp, controls.hpp, wrist_laser.hpp, physics_world.hpp/.cpp, ballistic_aim.hpp/.cpp, serialization.cpp, hud_bar_values.hpp/.cpp, app/ballistic_tilt.hpp, scene_runner.hpp, scene_script.hpp;
  - tests: ballistic_tilt_test, human_arm_pose_test, game_client_test, ballistic_aim_test, boom_blaster_smoke_test, laser_mark_test, weapon_warmup_test, hud_bar_values_test, serialization_test, scene_aim_lead_inputs_test, scene_runner_test, left_hand_test.
- Issues: ISSUE 26-09-30-34 (latch edge cases) is linked from app/ballistic_tilt.hpp. Its decision (2) "a press applies only to the slot current after the switch" is kept by `nextGuided`.

## Design

### Rule

- **Guided carrier slot** (one predicate, `guidedCarrierSlot` in wrist_laser.hpp, used by the sim, the client key and the HUD): slot `s` of `state` is a guided carrier iff
  - `carrierClass(suit, weapons, s) == k_large`, or
  - `s == InventorySlot::k_arm && state.live.arm.item == ArmItem::k_weapon`.

  `guidedCarrierCurrent(state)` is that predicate for `state.live.slots.current`. It replaces `largeCarrierCurrent`, which is deleted.
- **Latch**: `nextGuided(prev, current_slot, laser_held)`: `!prev.live.look.guided` on a press (`laser_held && !prev.live.look.laser_on`) when `guidedCarrierSlot(prev, current_slot)`; otherwise `prev.live.look.guided`. A fresh state is unguided.
- **Laser**: on a guided carrier the laser is wanted or shown iff `guided` (`laser_on` ignored there). Elsewhere it follows `laser_on` (`guided` ignored there). The warm-up and left-hand-busy rules are unchanged.
- **Ballistic aim**: `ballisticAimApplies(author, slot, constraint)` holds iff
  - `author.live.look.guided`,
  - warm laser,
  - free heading,
  - `slot` is in `k_weapon_1..4` or is `k_arm`,
  - `guidedCarrierSlot(author, slot)`,
  - `hasBallisticAim(weapons[slot])`.

  The melee slot and empty slots get false. The arm slot with a non-weapon arm item (grenade, turret, grapple, flag) gets false. The railgun (no gravity) gets false, but its laser still follows `guided` because the rail arm is a guided carrier.
- **Name**: `weaponRowName(snap, slot)` = `displayName` + " (guided)" iff `guidedCarrierSlot(snap, slot) && snap.live.look.guided && hasBallisticAim(weapon)`. The cue shows on every such row whether current or not, since the latch is shared. hud.cpp's arm weapon row uses `weaponRowName(snap, InventorySlot::k_arm)` instead of `displayName`.
- **Client key**: `updateLaserKey(key, level, toggle, guided_current)` with `guided_current = guidedCarrierCurrent(local.state)`. On both shoulder slots V reaches the sim raw, whatever `marker_laser_toggle` says.
- **Wire**:
  - Same bit position in `putLook`/`getLook`, now `look.guided`. The meaning is inverted, so `k_snapshot_format_version` goes up by 1 from the value at the coder's base (85 at planning).
  - The kernel identity hashes change. `physics/kernel_identity_test.cc` gets the new values in the same commit, per STATUS "A serialized-field change bumps the snapshot version, rewrites the kernel hash and invalidates replays: do all three together".
- **Arm drawing**: after PLAN-guided-arm-frame no pose code changes here. The tilt list picks up the arm because `ballisticLaunch` uses `ballisticAimApplies`.
- Modules: state, kinematics, physics, sync, render, shell, plus tools (scene_viewer, capture). No new dependency edge: `wrist_laser.hpp` already includes `game/loadout.hpp` (ArmItem via `game/arm_item.hpp`). No new config key or binding. KEYS.md line 56 needs new wording (orchestrator).

### Public API sketch

```cpp
// unbound/state/agent.hpp, AgentLook
/// The shoulder weapons' guided latch, shared by the large carrier's slot and the arm slot
///   (`guidedCarrierSlot`, kinematics/wrist_laser.hpp): while set, a guided carrier's laser is on
///   once warm (`laserShown`) and its gravity rounds get the ballistic aim
///   (`ballisticAimApplies`); while clear (unguided) its laser is off and shots go along the
///   crosshair. step() flips it on a press of the laser key (`laser_held` rising against the
///   previous tick's `laser_on`) made while the current slot after this tick's switch is a guided
///   carrier (`nextGuided`, physics_world.hpp); it survives slot switches and is false in a
///   freshly spawned state, so every spawn starts unguided.
bool guided = false;

// unbound/kinematics/wrist_laser.hpp
/// \brief Whether `slot` of `state` is a guided carrier: `carrierClass(state.spawn.suit_type,
///   state.spawn.loadout.weapons, slot) == k_large` (for an admitted loadout only a heavy's large
///   weapon slot), or `slot == InventorySlot::k_arm` with `state.live.arm.item ==
///   ArmItem::k_weapon` (the arm fires a weapon: the railgun or a small weapon). The melee slot,
///   every hand-held carrier's slot, an empty slot and the arm slot holding a grenade, turret,
///   grapple or flag give false. Pure.
/// \pre `slot < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool guidedCarrierSlot(PlayerState const& state, InventorySlot slot);

/// \brief `guidedCarrierSlot(state, state.live.slots.current)`. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool guidedCarrierCurrent(PlayerState const& state);

/// \brief Whether `state` wants its wrist laser on at `now` (the tick `state` is for).
/// \detail False while `leftHandBusy(state, now)`, whatever the look flags and the carrier.
///   Otherwise: with a guided carrier current (`guidedCarrierCurrent(state)`) it is
///   `state.live.look.guided` (`laser_on` ignored); on every other current slot it is
///   `state.live.look.laser_on` (`guided` ignored). Pure.
/// \pre as `guidedCarrierCurrent`.
[[nodiscard]] inline bool laserWanted(PlayerState const& state, TickPoint now);

/// \brief Whether `state`'s wrist laser is on: `state.live.look.laser_warmup_ns >=
///   k_laser_warmup_ns` AND, with a guided carrier current, `state.live.look.guided` (whatever
///   `laser_on` says), else `state.live.look.laser_on` (`guided` ignored). Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool laserShown(PlayerState const& state);

// src/unbound/physics/physics_world.hpp
/// \brief The guided latch (`AgentLook::guided`) step() gives the agent `prev` whose current slot
///   after this tick's switch is `current_slot` and whose controls carry `laser_held`.
/// \pre `current_slot < k_inventory_slot_count`; `prev.spawn.suit_type` valid.
/// \detail A press is `laser_held && !prev.live.look.laser_on`. On a press while
///   `guidedCarrierSlot(prev, current_slot)` the result is `!prev.live.look.guided`; in every
///   other case (no press, key held on, key released, a press on a hand-held carrier, the melee
///   slot or an arm slot that does not fire a weapon) it is `prev.live.look.guided` unchanged.
///   So the latch survives slot switches and is shared by the large slot and the arm slot: a
///   press on either flips both. A held body steps with `heldInput`, which keeps `laser_held`,
///   so a press during a spawn hold toggles too. Pure.
[[nodiscard]] bool nextGuided(PlayerState const& prev, std::uint8_t current_slot, bool laser_held);

// src/unbound/physics/ballistic_aim.hpp
/// \brief Whether a shot of `author` from `slot` gets the ballistic aim: the shoulder weapons are
///   guided (`author.live.look.guided`), the wrist laser is warm
///   (`author.live.look.laser_warmup_ns >= k_laser_warmup_ns`), the session is free heading
///   (`!constraint.clamped()`), `slot` is one of `k_weapon_1..4` or `k_arm`,
///   `guidedCarrierSlot(author, slot)` holds (the large carrier's slot, or the arm slot while
///   `author.live.arm.item == ArmItem::k_weapon`), and `hasBallisticAim(slot's weapon)`
///   (launches a projectile whose body is `affected_by_gravity`). Pure.
/// \detail An empty slot and the melee slot get false. The arm slot gets false while the arm
///   holds a grenade, a turret, the grapple or a flag, and with the railgun (no gravity). Light
///   and medium suits get true for a gravity weapon on the arm. For an admitted loadout only the
///   heavy has a large carrier; for a loadout that breaks capacity, `carrierClass`' fallback
///   gives a large weapon on a light or medium suit `k_large`, and the result is true when the
///   other conditions hold.
/// \pre `slot < k_inventory_slot_count`; `author.spawn.suit_type` valid.
/// \todo ISSUE 26-09-30-32 Ballistic aim solver reachability, pick, cost and loadout
[[nodiscard]] bool ballisticAimApplies(PlayerState const& author, std::uint8_t slot,
                                       MovementConstraint const& constraint);

// src/unbound/render/hud_bar_values.hpp
/// \brief The name a weapon row of `snap`'s `slot` starts with: `weapon::displayName` of the
///   slot's weapon, followed by " (guided)" when `guidedCarrierSlot(snap, slot)` (the large
///   carrier's slot, or the arm slot while the arm fires a weapon), that weapon has a ballistic
///   aim (`hasBallisticAim`) and `snap.live.look.guided` is set -- the persistent,
///   colour-independent cue that the shoulder weapons' laser and ballistic aim are on. The cue
///   shows whether or not that slot is current (the latch is shared and survives switches).
///   Every other row, and every row while unguided, is the bare display name. Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`; `snap.spawn.suit_type` valid.
[[nodiscard]] std::string weaponRowName(PlayerState const& snap, InventorySlot slot);

// src/unbound/shell/hold_or_toggle.hpp
/// \brief Advances the laser key `key` by one frame and returns the `laser_held` the controls
///   carry.
/// \pre `key` is non-null.
/// \detail With `guided_current` false (the current slot is not a guided carrier,
///   `guidedCarrierCurrent`) this is `updateHoldOrToggle(key, level, toggle)`, the hand-weapon
///   hold or toggle laser. With `guided_current` true the raw `level` is returned and only
///   `key->previous_level = level` is stored (`active` is kept for when a hand weapon is current
///   again): there the sim toggles the guided latch on every press (`nextGuided`), so the key
///   must reach it as pressed and released whatever `toggle` says.
inline bool updateLaserKey(HoldOrToggle* key, bool level, bool toggle, bool guided_current);
```

`PlayerControls::laser_held` doc (controls.hpp) is reworded to name `AgentLook::guided` / `nextGuided` and "a guided carrier". The `app::ballisticTilts` doc (app/ballistic_tilt.hpp:48) changes "its laser is not switched off (`look.large_laser_off`)" to "guided (`look.guided`)" and "its current slot is the large carrier's" to "a guided carrier".

### Blast radius

| Header | Target | rdeps (of 1829) |
|---|---|---|
| unbound/state/agent.hpp | //unbound/state:agent | 853 |
| unbound/kinematics/wrist_laser.hpp | //unbound/kinematics:wrist_laser | 501 |
| src/unbound/physics/physics_world.hpp | //src/unbound/physics:types | 371 |
| src/unbound/physics/ballistic_aim.hpp | //src/unbound/physics:sim | 358 |
| src/unbound/sync/serialization.hpp | //src/unbound/sync:serialization | 230 |
| src/unbound/render/hud_bar_values.hpp | //src/unbound/render:hud_bar_values | 21 |
| src/unbound/shell/hold_or_toggle.hpp | (shell) | small |
| src/unbound/app/ballistic_tilt.hpp | //src/unbound/app:ballistic_tilt | 17 (comment only) |

This plan is over the size guideline on purpose:
- About 21 non-test files in 7 modules. 14 of them are renames or comments under 10 lines each.
- The rename of one serialized field cannot be split without touching agent.hpp twice. A split would also leave `main` with a field whose name says the opposite of its meaning.

The cost is held down by doing every agent.hpp, wrist_laser.hpp and physics edit in **one** commit (step 1), so the tree-wide rebuild happens once. Everything after it is in leaf files. About 90 coder turns.

### Derived data

- Kernel identity hashes: change (sim rule and serialized meaning). Re-pinned in step 1.
- Snapshot version: +1 (step 1). Replays recorded before are refused, as STATUS requires.
- STATUS version block: the orchestrator updates it.
- Game version row: cut at series end (ORCHESTRATION "Game version cut"), not here.
- Hold tables, layouts, maps: unchanged.
- PLAYTEST P-WPN-14 and the `dumb fire` mentions at PLAYTEST.md:137/373/376, and KEYS.md:56: stale after merge. The orchestrator rewrites them.
- advent 03 capture (`tools/capture/advent/03/feature.sh`, `FEATURE.md`): in scope (step 3).

## Acceptance criteria

- `grep -rn "large_laser_off\|largeCarrierCurrent\|nextLargeLaserOff\|dumb fire" src unbound tools` prints nothing.
- A freshly spawned state of every suit has `look.guided == false`. With the heavy's large gravity weapon current, `ballisticAimApplies` is false and `laserShown` is false after any number of ticks without a laser press.
- One laser press with the large slot current, or with the arm slot current while the arm fires a weapon, makes `guided` true. A second press makes it false. A press on a hand-held slot, the melee slot, or an arm slot with a grenade/turret/grapple changes nothing.
- Guided, with the arm slot current and a gravity arm weapon (grenade launcher S on a light, a medium and a heavy), `ballisticAimApplies(author, k_arm, free)` is true once the laser is warm. With the railgun on the arm it is false, while `laserShown` is true once warm.
- `weaponRowName` gives "<name> (guided)" for a guided-carrier slot with a gravity weapon while guided, on both the large slot and the arm slot, current or not. It gives the bare name otherwise. The arm weapon row in hud.cpp calls `weaponRowName`.
- `k_snapshot_format_version` is one above the coder's base value, and `kernel_identity_test` is green with the new hashes.
- `scene_runner`: `script.laser` holds V only when the slot after the switch is not a guided carrier (`guidedCarrierCurrent`).
- advent 03 no longer carries the `1:laser:20@500` action, and its FEATURE.md says the gun is unguided by default.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

- `guidedCarrierSlot`:
  - true: the heavy's large slot (own large weapon, and a medium riding it); the arm slot with `arm.item == k_weapon` (railgun and a small weapon), on every suit.
  - false: melee slot, each hand-held weapon slot of every suit, an empty slot, the arm slot with `k_grenade`, `k_grapple`, `k_protector_turret`, `k_marker_turret`, `k_flag`.
- `nextGuided`:
  - press vs held vs released vs none, on a guided carrier (both kinds) and on a non-guided slot;
  - a press with `current_slot` after a switch (the switch target decides, not `prev.live.slots.current`);
  - the result is shared (toggling on the arm then switching to the large slot keeps it set);
  - a held body (spawn hold) toggles.
- `laserWanted` / `laserShown`: guided-carrier current × {guided, unguided} × {laser_on true/false} × {warm, cold}; a hand-held current slot follows `laser_on` whatever `guided`; left hand busy gives false.
- `ballisticAimApplies`:
  - each gate alone false (not guided, cold, clamped, melee, empty slot, a non-gravity weapon, the arm slot with a non-weapon item, a hand-held carrier);
  - all true for the large slot and the arm slot (light, medium, heavy with a gravity arm weapon).
  - The overcapacity case as documented.
- `weaponRowName`: guided/unguided × guided-carrier slot with gravity / without gravity (disc L on the large slot, the railgun on the arm) × hand-held slot. Assert the suffix relation (bare name, or bare name + " (guided)"); do not pin display names.
- `updateLaserKey`: `guided_current` true returns the raw level whatever `toggle`; false follows hold/toggle; `active` is kept across a guided stretch.
- Serialization: `guided` round-trips true and false. The version constant is not pinned by value beyond the existing version test pattern.
- Smoke (one, through `stepWorld`):
  1. A light suit with grenade launcher S on its arm selects the arm slot and fires at a solid mark 40 m away, slightly below. The round leaves along the crosshair (no re-aim: launch direction equals the unguided `fireLaunchBasis` direction).
  2. Press the laser key one tick and wait the warm-up. The next shot is re-aimed: its launch elevation is above the view pitch, and its free flight passes the mark closer than the unguided shot's.
  3. Press again. The shot after the warm-up interval is unguided again.
- Must not be tested: warm-up duration values, tilt sizes, display-name literals, the snapshot version's numeric value.

## Playtest steps

- **P-WPN-102** (guided toggle on both shoulders): heavy with mortar on the large slot and grenade launcher S on the arm; light with grenade launcher S on the arm. 720p.
  - After spawn: no laser beam. Name rows read "Mortar" and "Grenade Launcher S" without a suffix. Shells fly along the crosshair.
  - Press middle mouse with the mortar current: the beam comes on after the short warm-up, the barrel tilts up toward far marks, and both rows read "(guided)".
  - Select the arm slot (arm key): still guided, the arm's launcher tilts, and the grenade lands on the beam's mark at 30-80 m.
  - Press again on the arm: both unguided, the beam goes off, and the barrels return to the view line.
  - Wrong: the beam is on right after spawn; one shoulder stays guided when the other toggles; "(guided)" shows while the beam is off; V on a pistol or chaingun M toggles the shoulders.
- **P-WPN-103** (arm drawn on its launch): light, medium and heavy, each with grenade launcher S on the arm, guided, third person (F5) and first person. Aim at marks at 20, 60 and 100 m on level ground, and at a mark 30 m up a cliff.
  - Correct: the arm's launcher pitches up more the farther the mark. Grenades leave its muzzle along the drawn barrel. The claws stay on the gun. No jitter while walking.
  - Wrong: the barrel stays on the view line while grenades arc; the claws leave the gun; the arm snaps on toggle.
  - Over-corrected: the whole body pitches with the tilt.

## Sequencing

1. **Rule commit (the tree-wide rebuild, once).**
   - agent.hpp: rename `large_laser_off` to `guided`, invert its meaning, update its Doxygen.
   - controls.hpp: doc.
   - wrist_laser.hpp: add `guidedCarrierSlot` and `guidedCarrierCurrent`, delete `largeCarrierCurrent`, rewrite `laserWanted`/`laserShown`.
   - physics_world.hpp/.cpp: rename `nextLargeLaserOff` to `nextGuided` with the new rule, and update the `step()` call.
   - ballistic_aim.hpp/.cpp: the new gate.
   - serialization.cpp: field rename. serialization.hpp: version +1.
   - kernel_identity_test: new hashes.
   - Rename-follow in every listed test, keeping each test's intent with the inverted meaning. A test that set `large_laser_off = true` to get dumb fire now leaves `guided` false. A test that relied on the default being guided sets `guided = true`. List the rewritten suites under "Tests I rewrote or deleted".
   - shell/controls.cpp and hold_or_toggle.hpp (parameter rename `guided_current`, call `guidedCarrierCurrent`).
   - scene_runner.cpp:423 (`guidedCarrierCurrent`).

   The tree builds and is green after this commit.
2. **HUD.** hud_bar_values.hpp/.cpp "(guided)" rule; hud.cpp arm weapon row uses `weaponRowName(snap, InventorySlot::k_arm)`; hud_bar_values_test follows.
3. **Tools and docs.**
   - scene_runner.hpp and scene_script.hpp Doxygen: the `laser:` tap on a guided carrier switches guided on and off. `script.laser` does not press on a guided carrier. `aim_lead`'s tap switches a guided agent to unguided.
   - app/ballistic_tilt.hpp doc.
   - advent 03: drop `--do "1:laser:20@500"` from feature.sh, and fix the FEATURE.md actions line.
   - Check `tools/scene_viewer/scenes/human_hands_b_laser_melee_reload.sh` and `human_hands_c_first_person.sh`: `switch:2` there must be a hand-held slot. If it is a heavy's large slot, the `laser:1000@300` hold now toggles guided once; keep it only if the script's intent (beam shown) still holds.

Cannot run in parallel with PLAN-guided-reach (both edit ballistic_aim.hpp/.cpp). Can run in parallel with PLAN-guided-arm-frame, but merges after it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise beyond PLAN-guided-arm-frame's probe; derived data listed.
- [x] Playtest IDs P-WPN-102/103 free; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; shared-header edits are one commit; size overrun stated with its reason.
- [x] Simulation invariants hold (pure `stepWorld`, integer state; the latch is a bool on the snapshot).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
