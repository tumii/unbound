# PLAN-tutorial-course-tweaks: no key step, one longer leg A wall, a boom blaster popup

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial: disable the key-setter prompt (we now have a prompt at the first startup)", "tutorial ski wall too hard, lets do only one (the left one, a bit longer)", "boom blaster needs a popup in tutorial to teach it ..." (the range and damage half of that bullet is PLAN-boom-blaster-range-damage)
Concept sources: guidance/unbound - weapons - public summary.csv boom blaster row ("special slowly expanding projectile of pure knockback") and guidance/deviation-boom-blaster-push-only.md (the popup text must not promise damage numbers, see Design). Decided with the developer: the left wall is kept and grows 5 m at each end; the key step and its walkthrough go entirely, because the first-start wizard (serve/first_start) now asks for the key scheme.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The tutorial loses three snags the playtest found. The "Set up your keys" step re-asks what the first-start wizard already asked: it goes away with its in-game key walkthrough. Leg A's two flying walls with a jump between them were too hard for new players: one wall remains, the left (west) one, 5 m longer at each end. The boom blaster booth gets a teaching popup like the other special items, because nobody discovered what the weapon does.

## Scope

- In:
  - Remove `Phase::k_keys`, `CompletionRule::k_keys_configured` and every piece of the key walkthrough that only it used (list under Design); the course goes `k_view_first -> k_balcony`.
  - `maps/tutorial_source/gen_tutorial.py`: `WALLS` keeps only the west wall, its y span widened by 5 m at each end; regenerate the checked-in outputs; leg A texts say "wall", singular.
  - `ui::TutorialPopupKind::k_boom_blaster` (appended), raised by the boom blaster booth through `boothPopup`; its text in `popupFor`.
- Out (non-goals and follow-ups):
  - The completion popup ("roam on or quit"), the Escape-menu quit and `tutorial_completed`: PLAN-quit-flow (draft).
  - Boom blaster range and damage: PLAN-boom-blaster-range-damage.
  - Tutorial 2D HUD rendering (empty boxes and popups): PLAN-ui-scale-2d-and-highres (draft).
  - Crater flicker on NVIDIA and missing shot sounds on the tutorial map: issues for the orchestrator (see the hand-over), not here.
  - Any change to the first-start wizard's key step (`serve/first_start`).
  - Leftovers of ISSUE 26-10-26-17 (tutorial map review and art): stays open.

## Current state

- Steps: `src/unbound/tutorial/steps.hpp`. `Phase` enum (`k_keys` at ~line 55, between `k_view_first` and `k_balcony`), `CompletionRule::k_keys_configured` (~line 125), the step row (~line 469, task "Set up your keys", task_group 5), the `taskGroup` Doxygen (~line 757: "5 = k_boss..k_keys"), the phase-list Doxygen (~line 25). Leg A row (~line 494): task "Ride the walls to pillar A", message "Three walls float north of the roof, ... Climb above their lower edge first, then ride them: hold {down} and {forward} along a wall (the side key toward it works too), and jump with {up} to reach the next one. Land on pillar A." (already stale: there are two walls).
- Key walkthrough, used only by the `k_keys` step (grep `key_walkthrough|key_picker|keyPicker|KeyPicker|awaiting_keys|keys_configured|save_keys|open_key_picker`):
  - `src/unbound/app/key_picker.{hpp,cpp}`, `key_picker_test.cc`, target `//src/unbound/app:key_picker` and its deps in `src/unbound/app/BUILD.bazel` (~lines 805, 1032 comment, 1057-1072, 1237, 2106, 2129).
  - `app/main.cpp` (14 refs), `app/shell_panels.{hpp,cpp}`, `app/tutorial_front.{hpp,cpp}` (`open_key_picker`, `save_keys`, the `KeyPickerState*` parameter of `update`).
  - `shell/routing.{hpp,cpp}` (`RouteTarget::k_key_walkthrough`, `panels.key_walkthrough_capturing/_open` gates), `shell/frame_inputs.hpp` (`key_walkthrough_capturing`, `key_walkthrough_open`), `shell/mouse_mode.hpp` (`MouseOwners::key_picker_open`), `shell/sim_input_gate.hpp` (`key_picker_open` parameter), `shell/cameras.cpp`, `shell/controls.{hpp,cpp}`, `shell/shell.cpp`, and their tests (`routing_test`, `controls_test`, `mouse_mode_test`, `sim_input_gate_test`).
  - `tutorial/shell_state.{hpp,cpp}` (`m_keys_configured`, `open_key_picker`, `save_keys`, `key_walkthrough_finished`), `tutorial/app_state.hpp` (`keys_configured`), `tutorial/director.{hpp,cpp}` (rule case, `m_view.awaiting_keys`), `ui/tutorial_view.hpp` (`awaiting_keys`).
  - Tests: `tutorial/course_test.cc` (~lines 126-184 pin `k_keys`' slot, weapons and order), `tutorial/director_test.cc` (~475, the smoke at ~1675 "k_keys through k_done", ~3157), `tutorial/shell_state_test.cc`.
- Map: `maps/tutorial_source/gen_tutorial.py` `WALLS` (~line 300): east wall x 156.0..156.5, y 21.0..42.5; west wall x 147.5..148.0, y 41.5..63.0; `WALL_Z` = TOP_Z + 5 .. TOP_Z + 11; `leg_a_walls()` (~line 893). Pillar A centre (158, 70), radius 5; roof x 70..156.5, half y 15. `python3 maps/tutorial_source/gen_tutorial.py` rewrites `tutorial.json` and the PNGs; `//maps:tutorial_gen_test` (`--check`) pins them byte for byte.
- Map tests `src/unbound/tutorial/map_test.cc`: `legAWalls()` (~716: high boxes between the roof's north edge and A's south edge), `westOfLegAMidline`, `TwoFlyingWallsFirstEastThenWestOverlapOneMetre` (~741), `TheRoofZoneEndsAtTheEastMostLegAWall` (~837; true only because the east wall was flush with the roof's east edge), `EveryLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardIt` (~920; rider on the west wall's east face, every suit).
- Popups: `ui/tutorial_view.hpp` `TutorialPopupKind` (7 kinds, `k_tutorial_popup_kind_count = 7`); `tutorial/course.{hpp,cpp}` `boothPopup` (~line 180); `tutorial/director.cpp` `popupFor` (~line 76, texts that read numbers from the tables, e.g. the marker's range via `extension<weapon::Marker>`). The boom blaster booth is `booth_boom_blaster` (armory row 3 in `gen_tutorial.py` ~line 217, heavy-only).
- Boom blaster facts (STATUS "Weapons"; `unbound/common/weapon/shockwave.hpp`): seven parts, no gravity, range `Shockwave::range` (25 m today, 35 m after PLAN-boom-blaster-range-damage), push only by default; a steep shot at the floor beside the feet rebounds onto the shooter (boom jump, `physics/shockwave.hpp` `\detail`).

## Design

- No new module and no new dependency edge; `//src/unbound/app:key_picker` is deleted, with every dep on it. No sim, wire or snapshot change (the tutorial director is client-side; the map change is geometry only, and the kernel hash does not cover map content).
- Key step removal: delete the step row, `Phase::k_keys`, `CompletionRule::k_keys_configured`, and then everything above that has no remaining user. Rule of thumb for the coder: after deleting the step, delete each symbol the compiler or `scripts/unused_deps.py` shows as unused, and every gate parameter that is now always false (`key_picker_open`, `key_walkthrough_open`, `key_walkthrough_capturing`). Do not keep a disabled flag. `TutorialFrontEnd::update` loses its `KeyPickerState*` parameter. `k_view_first`'s successor is `k_balcony`; `task_group` values stay (k_view_first remains in group 5). Update the `Phase` and `taskGroup` Doxygen ("5 = k_boss..k_view_first").
- Leg A wall (`gen_tutorial.py`): `WALLS = [{"x": (147.5, 148.0), "y": (36.5, 68.0)}]` (the west wall, y 41.5 - 5 .. 63.0 + 5; developer's choice). Its rider face is its east face (x 148), the side facing pillar A. Regenerate the outputs with the script. Leg A row: task "Ride the wall to pillar A"; message "A wall floats north of the roof, on the way to pillar A. Climb above its lower edge first, then ride it: hold {down} and {forward} along the wall (the side key toward it works too). Land on pillar A." Keep the row's other fields.
- Map tests: `legAWalls()` stays (it finds the one wall). Replace `TwoFlyingWalls...` by a test of the new relations: exactly one wall, lower edge at least 5 m above TOP_Z, its east face west of pillar A's zone, its north end north of A's zone's south edge minus 5 m (the wall reaches alongside A). Delete `TheRoofZoneEndsAtTheEastMostLegAWall` (the relation was an artefact of the removed wall). The physics test keeps its rule (rider 1 m off the rider face, drifting north and toward it, every suit locks) for the one wall with the east face as rider face; drop `westOfLegAMidline` (one wall has no midline) and name the rider face directly.
- Boom blaster popup: append `TutorialPopupKind::k_boom_blaster` (after `k_arm_weapons`, so existing values keep their numbers), `k_tutorial_popup_kind_count = 8`. `boothPopup` returns it for a `k_weapon` booth whose weapon is `k_boom_blaster` (checked before the arm rule). `popupFor`: title "BOOM BLASTER", body "The boom blaster fires a wave of pure force that grows as it flies, out to {R} m. It throws enemies, flags and rounds around and does next to no damage. Shoot the floor right at your feet to boom-jump." with `{R}` = `extension<weapon::Shockwave>(weapon::WeaponType::k_boom_blaster)->range` in whole metres (like the marker text). The text promises no damage number on purpose, so it stays true before and after PLAN-boom-blaster-range-damage.

### Public API sketch

```cpp
// src/unbound/tutorial/steps.hpp
/// \brief The course phases in order: ... k_view_3d, k_view_third, k_view_first, k_balcony (out
///   of room 4 onto the north balcony), k_roof, k_leg_a ... k_done. (k_keys removed.)
enum class Phase : std::uint8_t { /* ..., */ k_view_first, k_balcony, /* ... */ k_done };

// src/unbound/ui/tutorial_view.hpp
/// \brief Which teaching popup the tutorial shows.
enum class TutorialPopupKind : std::uint8_t {
    k_shield, k_grenades, k_shock_payload, k_impulse_payload, k_protector, k_marker,
    k_arm_weapons,
    k_boom_blaster  ///< raised by the boom blaster booth
};
/// \brief Number of TutorialPopupKind values.
inline constexpr std::size_t k_tutorial_popup_kind_count = 8;

// src/unbound/tutorial/course.hpp
/// \brief The teaching popup applying `booth` raises, or nullopt.
/// \detail k_boom_blaster for a weapon booth of weapon::WeaponType::k_boom_blaster;
///   k_shock_payload for k_shock_lance and for a weapon with weapon::isArmThrowable and payload
///   k_shock; k_impulse_payload for an arm throwable with payload k_impulse; k_protector for
///   k_protector; k_marker for k_marker; k_arm_weapons for a booth whose weapon goes into the arm
///   (boothEquip's slot k_arm) with armItemForWeapon ArmItem::k_weapon or ArmItem::k_grapple
///   (railgun, grapple, every k_arm_weapon booth); nullopt for every other weapon (the melee
///   blade included) and every k_suit booth. Pure.
[[nodiscard]] std::optional<ui::TutorialPopupKind> boothPopup(Booth const& booth);

// src/unbound/app/tutorial_front.hpp
/// \brief ... (unchanged, minus the open_key_picker and save_keys actions) ...
/// \return true iff install_player_config fired this frame (the caller re-applies its bindings).
/// \pre begin returned no problem; `config` non-null.
[[nodiscard]] bool update(SessionView const& view, TutorialFrameFacts const& facts,
                          std::string const& config_dir, GameConfig* config);
```

`shell/routing.hpp`, `shell/mouse_mode.hpp`, `shell/sim_input_gate.hpp`, `shell/frame_inputs.hpp` lose the walkthrough fields and parameters; their remaining Doxygen drops every walkthrough sentence and otherwise stays.

## Acceptance criteria

- `rg -n 'key_walkthrough|key_picker|keyPicker|KeyPicker|awaiting_keys|keys_configured|save_keys|open_key_picker|k_keys_configured|Phase::k_keys' src` finds nothing; `//src/unbound/app:key_picker` no longer exists.
- In a tutorial run, completing `k_view_first` enters `k_balcony` directly; no key dialog opens at any point of the course.
- The baked tutorial map has exactly one leg A wall: west of pillar A, lower edge at least 5 m above the roof level, y span widened 5 m at each end versus the old west wall; every suit (light, medium, heavy) locks onto its east face under the rider test's rule.
- `python3 maps/tutorial_source/gen_tutorial.py --check` passes (outputs regenerated and committed).
- Leg A's task and message speak of one wall and no jump between walls.
- Stepping onto the boom blaster booth raises the BOOM BLASTER popup once per run; its body names the range read from the boom blaster's `Shockwave` row, in whole metres.
- Every other booth raises the same popup as before (or none).
- `tools/run_tests.sh` and all four merge gates green (`unused_deps` in particular, after the target deletion).

## Test contract

- `boothPopup` (`course_test.cc`): the boom blaster weapon booth -> `k_boom_blaster`; every other weapon booth and every suit booth unchanged (extend the existing table-driven test so the boom blaster is a new class, keep the others).
- `popupFor` via the director (`director_test.cc`, the existing popup tests): applying the boom blaster booth queues `k_boom_blaster` once; raising it again does nothing; the body contains the row's range in whole metres (compute it from `extension<weapon::Shockwave>` in the test, do not write 25 or 35).
- Phase order (`course_test.cc`): `k_balcony` immediately follows `k_view_first`; delete the `k_keys` pins.
- Director smoke (`director_test.cc` ~1675): the "k_keys through k_done" smoke starts at `k_view_first` instead and still reaches `k_done` with a death on every leg.
- `shell_state_test.cc`, `routing_test.cc`, `controls_test.cc`, `mouse_mode_test.cc`, `sim_input_gate_test.cc`: delete the walkthrough cases; the remaining cases stay unchanged.
- Map (`map_test.cc`): the relations under Design (one wall; height; west of A; reaches alongside A; every suit locks). Do not pin the wall's coordinates or length in metres; the relation "5 m longer at each end than before" is checked by the playtest and the generator diff, not by a test.
- Do not test: popup wording beyond the range number, the wall's exact coordinates, task_group numbers.
- Smoke: the director smoke above runs the whole course headless.

## Playtest steps

- P-MAP: `./play`, start the tutorial (browser panel, or `./play --tutorial`), light suit. After the first-person step the next task is the balcony; no key dialog appears. Wrong: a "Set up your keys" step or dialog.
- P-MAP: same run, at leg A (from the roof edge): one wall floats north of the roof to the left of the direct line to pillar A, reaching alongside pillar A. Hold {down} + {forward} against its east face: the lock holds along the whole wall and you can land on A. Repeat with the heavy suit (pick the roof pillar, K). Wrong: two walls, or the wall cannot be reached from the roof by a light suit with full energy. Over-corrected: the wall touches or blocks pillar A.
- P-MAP: same run, armory: as heavy, step onto the boom blaster booth. Correct: a BOOM BLASTER popup with the range; dismissing it works after 1 s; stepping on the booth again shows nothing. Fire at your feet: boom jump as described.

## Sequencing

1. Popup: `ui/tutorial_view.hpp` kind and count, `course.cpp` `boothPopup`, `director.cpp` `popupFor`, tests. Builds alone.
2. Leg A: `gen_tutorial.py` `WALLS`, regenerate outputs, leg A row texts in `steps.hpp`, `map_test.cc`. Builds alone (run `//src/unbound/tutorial:tutorial_map_test` and `//maps:tutorial_gen_test`).
3. Key step: delete the row, `Phase::k_keys`, the rule, the director and shell-state handling, `TutorialAppState::keys_configured`, `TutorialView::awaiting_keys`, and their tests. Builds alone (the shell and app still compile: `awaiting_keys` readers are removed in the same commit).
4. Walkthrough plumbing: `app/key_picker*`, its BUILD target and deps, `app/main.cpp`, `app/shell_panels.*`, `app/tutorial_front.*`, `shell/*` fields, parameters and route, their tests. Builds alone; run `python3 scripts/unused_deps.py --check` here.

Steps 1 and 2 touch disjoint files and can go in either order. PLAN-boom-blaster-range-damage may land before or after (step 1 reads the range from the row either way). PLAN-quit-flow (draft) touches `tutorial_front` and `director`: land this plan first.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
