# PLAN-tutorial-course-v0: tutorial texts, targeting-laser popup, early grab, minimap flags, booth capsules

Status: ready
Pair: normal
Backlog source: docs/backlog/finish-tutorial-for-v0.md (part 2 of 4)
Concept sources: guidance/unbound - gunplay.csv rows ",targeting-laser,"also always available, lot of uses, see below"" and ",idea,"marking enemies helps your team in positioning, focus fire etc. ...""; guidance/unbound - weapons - public summary.csv rows ",,(large),"mortar (rain green love as we know it, ...)"" and ",,(large),"boom blaster (special slowly expanding projectile of pure knockback, very loud)"" (no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

This plan finishes the tutorial's own lessons for v0. It delivers the developer's three requests and closes the issues the developer triaged for the tutorial module:
- The developer's requests: a hint that the mouse wheel zooms the 2D view, and a popup on the first large-weapon booth that explains the targeting laser and its key.
- A player-facing stall: a flag grabbed before the grab step blocks the finale.
- Two visible leftovers: minimap flags shown before the grab step, and suit capsules floating above their booths.

## Scope

- In:
  1. The `k_bowl_exit` message names the mouse wheel zoom.
  2. Applying a booth whose weapon is large raises a new popup, `k_laser_aim` ("TARGETING LASER"). Its body names the laser key through a new `{laser}` placeholder (bind_marker_laser).
  3. `k_grab` also completes while the ego carries CORE's flag (a grab before `k_grab`).
  4. The minimap and overview draw no flags while the tutorial hides flag markers (before `k_grab`).
  5. A suit booth's capsule prop stands on its booth floor.
  6. Texts:
     - `k_disc` says "box", not "block".
     - `k_fire` no longer says "in this room" (it shows while the player still stands in the doorway).
  7. Docs:
     - `k_flag_arm_line`'s comment (stale `EntryEffect::k_flag_arm`).
     - `weaponsForPhase`'s `k_done` sentence.
     - The protector placement latency in `director.hpp`.
  8. Close issues 26-10-27-03, 26-10-27-04, 26-10-27-05, 26-10-27-09, 26-10-26-18 and 26-10-26-23: delete their files and links. Every item not fixed above is accepted, per the table in Current state.
- Out:
  - Chat and F5 gates (PLAN-tutorial-session-gates).
  - Map geometry and generator docs (PLAN-tutorial-map-v0, PLAN-half-pipe-exit).
  - Booth label legibility (26-10-26-23 (g)) moves to the visual follow-up: the developer kept visual items out of v0.
  - A laser popup for the loadout screen or map picks (the request names the booth).
  - Changes to bot collision damage or to the kill feed (the developer keeps both).

## Current state

- Course table: `src/unbound/tutorial/steps.hpp` `k_steps`.
  - `k_bowl_exit` message (line ~338): "Play around as long as you like, then keep going right. Curious what pushes you around? F3 shows the force arrows."
  - `k_fire` (line ~376): "There is a pistol in this room -- it is yours now. Aim with the mouse and fire with {fire}. {slot1} also selects it."
  - `k_disc` (line ~403): "Take the disc launcher on {slot2} and destroy that block."
  - `weaponsForPhase` doc (line ~765) ends "k_done: the k_grapple set again (free play)".
- Popups:
  - `ui::TutorialPopupKind` (`src/unbound/ui/tutorial_view.hpp:85`) has 9 kinds; `k_complete` is last and `k_tutorial_popup_kind_count = 9`.
  - Arrays sized by the count:
    - `tutorial/app_state.hpp:42` `popups_dismissed`;
    - `tutorial/shell_state.hpp:159`;
    - `tutorial/director.hpp:360` `m_popup_raised`.
  - No code persists a kind's numeric value.
  - `popupFor(kind, key_names)` (`tutorial/director.cpp:78`) builds title and body per kind, then calls `ui::substituteKeyNames`.
  - `TutorialDirector::raisePopup` (`director.cpp:502`) queues a kind once per run.
  - `applyBooths` (`director.cpp:406`) raises `boothPopup(booth)` for an applied booth only.
  - `boothPopup` (`tutorial/course.hpp:239`, `course.cpp:191`) returns one optional kind. For the boom blaster that kind is `k_boom_blaster`; every other large weapon gets nullopt.
- Key names:
  - `ui::TutorialKeyNames` (`tutorial_view.hpp:79`) has fields left ... forward. Placeholders resolve in `placeholderValue` (`tutorial_view.cpp:7`).
  - The struct is filled by `app::tutorialKeyNames(GameConfig const&)` (`src/unbound/shell/hud_weapon_keys.cpp:59`, namespace `unbound::app`) with `bindingKeyLabel(config.bind_...)`.
  - `GameConfig::bind_marker_laser` (`config/game_config.hpp:466`) defaults to Mouse Middle.
- Targeting laser behaviour the popup describes (verified):
  - With the large carrier current the laser is on unless the dumb-fire latch is set. A laser-key press on the large carrier flips the latch (`physics/physics_world.hpp:27` `nextLargeLaserOff`).
  - Once warm, the large carrier's gravity rounds land on the laser mark (`state/controls.hpp:64`; STATUS "Wrist laser and laser ballistic aim").
  - On any other carrier the key works the wrist laser (KEYS.md row `bind_marker_laser`), whose rest marks enemies (STATUS "Spot callouts").
  - Large weapons are `weapon::category(w) == WeaponCategoryType::k_large`; the mortar and the boom blaster are among them (`unbound/common/weapon/weapons.hpp:410, 423`).
- Grab step:
  - `CompletionRule::k_flag_grabbed` is set only by an ego `k_grabbed` FlagEvent on a `k_core_team` flag after the step's entry (`director.cpp:748`).
  - A grab made during `k_volcano` (rim reached early) leaves `k_grab` waiting until the flag is thrown and grabbed again (issue 26-10-27-05 (e)).
  - `WorldState::flags` holds `FlagState{spawn.team_id, live.phase, live.holder}` (`unbound/state/flag.hpp`); `FlagPhase::k_carried` comes from `unbound/game/flag.hpp`.
- Flag markers:
  - The director sets `m_view.show_flags = has(Unlock::k_flags)` (`director.cpp:876`), true from `k_grab` on.
  - `shell/frame_assembly.cpp:496` copies it to `show_flag_markers`, which only the 3D highlights read.
  - The overview frame is built at `frame_assembly.cpp:322` (`buildOverviewFrame(OverviewSource{..., flags, ...}, map)`) and drawn as minimap and map-screen flag icons (`render/hud.cpp:1476`, `render/renderer.cpp:252`) with no tutorial gate.
- Props: `rebuildView` (`director.cpp:913`) sets `prop.center_z_mm = span.min_mm + k_booth_prop_height_mm` (1200 mm) for every booth. The render draws a suit prop as the suit capsule centred there (`render/entity_effects.cpp:877`). A capsule's total height is `suit::describe(t).height` (`unbound/kinematics/suit.hpp:51`), so every suit shorter than 2.4 m floats. `TutorialView::props`' doc (`tutorial_view.hpp:207`) says "its z_span min + 1.2 m".
- Stale or overstated docs:
  - `director.cpp:53` names `EntryEffect::k_flag_arm`, which no longer exists.
  - `director.hpp` (~line 172) says the heavy places its protector "at once when the heavy is resting". The turret appears about 56 ticks later, at the arm's throw release (issue 26-10-27-03 (c)).
- Issues closed by this plan, item by item:

| Issue | Fixed here | Accepted (reason) |
|---|---|---|
| 26-10-27-03 range bots (link `bots.cpp:88`) | (c) doc | (a) collision damage and (b) kill feed: the developer keeps both; (d) test gap; (e) recorded script deviations |
| 26-10-27-04 loadout step (link `shell_state.cpp:69`) | none | (b), (c) test gaps; (d) unobservable on today's course |
| 26-10-27-05 finale (link `director.cpp:444`) | (a), (b) docs; (e) early grab; (f) minimap flags | (c) test gaps; (d) CORE stand pocket, reachable (P-MOD-20); (g) neutral stand art; (h) absolute stand z is the design |
| 26-10-27-09 respawn facing (link `director.cpp:487`) | none | (a), (b) test gaps |
| 26-10-26-18 rooms (link `course_test.cc:486`, a comment line) | (e) texts | (b), (c), (d) test gaps |
| 26-10-26-23 booths (link `director.cpp:651`) | (b) capsules | (a), (c), (d) test gaps; (e) free heal; (f) double blend; (g) goes to the visual follow-up |

## Design

Modules:
- `ui`: `tutorial_view` (enum, key-name field, placeholder; its own first step).
- `shell`: `hud_weapon_keys.cpp`; `frame_assembly.{hpp,cpp}`.
- `tutorial`: `steps.hpp`, `course.{hpp,cpp}`, `director.{hpp,cpp}`, plus link removals in `bots.cpp`, `shell_state.cpp` and `course_test.cc`.

No new module edge. `:director` may gain `//unbound/state:flag` if `director.cpp` includes `unbound/state/flag.hpp`; that is an existing allowed direction (tutorial -> state).

- Popup: add `TutorialPopupKind::k_laser_aim` between `k_boom_blaster` and `k_complete`, and set `k_tutorial_popup_kind_count` to 10.
  - Title: `"TARGETING LASER"`.
  - Body (verbatim, then key-substituted): "Large weapons carry a targeting laser that is on while you hold one. Once it has warmed up, arcing rounds like mortar shells land on its dot, not on your crosshair. Press {laser} to switch it off and fire at the crosshair; press it again to switch it back on. With any other weapon in hand, {laser} works your wrist laser: it marks enemies for your team."
- Trigger: a new pure `boothRaisesLaserPopup(booth)` in `course.hpp`, true for a `k_weapon` booth whose weapon is large. `applyBooths` raises `boothPopup(booth)` when set, then `k_laser_aim` when `boothRaisesLaserPopup(booth)`.
  - The boom blaster booth queues BOOM BLASTER, then TARGETING LASER. Every other large booth queues TARGETING LASER only.
  - `raisePopup` already makes it once per run. A refused booth (a large weapon on light or medium) raises nothing.
  - `boothPopup` is unchanged, so its tests stay valid.
- Key name: `TutorialKeyNames::marker_laser` (bind_marker_laser), placeholder `{laser}`. `app::tutorialKeyNames` fills it with `bindingKeyLabel(config.bind_marker_laser)`.
- Zoom text: `k_bowl_exit` message (verbatim): "Play around as long as you like, then keep going right. The mouse wheel zooms the view in and out. Curious what pushes you around? F3 shows the force arrows."
- `k_fire` message (verbatim): "Here is a pistol -- it is yours now. Aim with the mouse and fire with {fire}. {slot1} also selects it."
- `k_disc` message (verbatim): "Take the disc launcher on {slot2} and destroy that box."
- Early grab:
  - In `afterTick`, while the active row's rule is `k_flag_grabbed`, set the grabbed flag also when `state.flags` holds a flag with `spawn.team_id == k_core_team`, `live.phase == FlagPhase::k_carried` and `live.holder == 0`.
  - The entering tick is excluded as for the event, so the step completes on the first afterTick after its entry while the ego carries the flag.
- Minimap flags: in `frame_assembly.cpp`, after `state.overview_frame = buildOverviewFrame(...)`, clear `state.overview_frame.flags` when `context.tutorial != nullptr && !context.tutorial->show_flags`.
- Capsules: in `rebuildView`, a suit booth's prop sets `center_z_mm = span.min_mm + 0.5 * suit::describe(booth.suit).height` in mm, so the capsule's bottom touches the floor. Weapon props keep `k_booth_prop_height_mm`.
- Docs (verbatim replacements):
  - `director.cpp:53`: `/// \brief The tutor line ensureFlagArm queues when it swaps the ego's arm.`
  - `steps.hpp` weaponsForPhase: replace "k_done: the k_grapple set again (free play)." with "k_done: the k_grapple set again (free play); a respawn uses it only while no booth or pick has stored tools (TutorialDirector's respawn tools), and the body entering k_done keeps what it carried at the capture."
  - `director.hpp` protector sentence: replace "at once when the heavy is resting, else after the rest of its flight" with "starting at once when the heavy is resting (the turret appears when the arm's throw swing releases it, not on that tick), else after the rest of its flight".

### Public API sketch

```cpp
// ui/tutorial_view.hpp

/// \brief The bound key names the placeholders resolve to (filled by the app from GameConfig:
///   primary, else secondary, else the empty string). `chat` = bind_chat, `slot1` =
///   bind_weapon_slot_1, `throw_grenade` = bind_throw (placeholder `{throw}`), `melee` = bind_melee
///   (placeholder `{melee}`), `map` = bind_map (placeholder `{map}`), `loadout` =
///   bind_loadout_screen (placeholder `{loadout}`), `forward` = bind_move_forward (placeholder
///   `{forward}`), `marker_laser` = bind_marker_laser (placeholder `{laser}`); the rest as their
///   names say.
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot1, slot2, respawn, side_view, toggle_view,
        chat, throw_grenade, melee, map, loadout, forward, marker_laser;
};

enum class TutorialPopupKind : std::uint8_t {
    // ... k_shield .. k_boom_blaster unchanged ...
    /// The first applied large-weapon booth's popup, titled "TARGETING LASER"; its body names the
    /// laser key through `{laser}` (TutorialKeyNames::marker_laser).
    k_laser_aim,
    k_complete
};

/// \brief Number of TutorialPopupKind values.
inline constexpr std::size_t k_tutorial_popup_kind_count = 10;

// substituteKeyNames: unchanged contract; `{laser}` joins the known placeholders.

/// \brief One prop per live booth ... Centre: the booth zone's footprint AABB centre in x/y; z
///   its z_span min + 1.2 m for a weapon, + half the suit's height (suit::describe(suit).height)
///   for an armour, so a suit capsule stands on the floor; half_x_mm / half_y_mm: half that AABB's
///   x / y extent; floor_z_mm: the z_span min.
std::vector<TutorialProp> props;   // (TutorialView member; doc only changes)
```

```cpp
// tutorial/course.hpp

/// \brief Whether applying `booth` also raises ui::TutorialPopupKind::k_laser_aim (after
///   boothPopup(booth), when that is set).
/// \detail True for a BoothKind::k_weapon booth whose weapon has
///   weapon::category(booth.weapon) == weapon::WeaponCategoryType::k_large (the boom blaster
///   included); false for every k_suit and k_arm_weapon booth and every other weapon. Pure.
[[nodiscard]] bool boothRaisesLaserPopup(Booth const& booth);
```

```cpp
// tutorial/director.hpp, afterTick \detail: the k_grab sentence becomes
///   k_grab (k_flag_grabbed) on an events.flags entry of kind k_grabbed with agent 0 and
///   flag_team k_core_team, or on state.flags holding a k_core_team flag in FlagPhase::k_carried
///   with holder 0, in any tick since its entry (the entering tick excluded) -- so a flag grabbed
///   before k_grab completes it on the first tick after its entry;
// and the popup sentence becomes
///   applying a booth (not refused, beforeTick) raises boothPopup(booth) when set, then
///   k_laser_aim when boothRaisesLaserPopup(booth);
// and the beforeTick booth sentence "Each applied booth also raises boothPopup(booth) when set"
// gains ", then k_laser_aim when boothRaisesLaserPopup(booth)". The k_laser_aim title is
// "TARGETING LASER" and its body contains the substituted marker_laser key name.
```

```cpp
// shell/frame_assembly.hpp, in the assembly's \detail after "overview_agents and overview_frame
// are rebuilt the same way, ...":
///   While context.tutorial is non-null and its show_flags is false, overview_frame.flags is
///   empty (the minimap and map screen show no flags before the tutorial's grab step).
```

`app::tutorialKeyNames` keeps its signature. Its doc gains "marker_laser = bind_marker_laser".

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `ui/tutorial_view.hpp` | `//src/unbound/ui:tutorial_view` | 123 (step 1 alone) |
| `shell/hud_weapon_keys.hpp` (doc only) | `//src/unbound/shell:hud_weapon_keys` | 16 |
| `shell/frame_assembly.hpp` (doc only) | `//src/unbound/shell:frame_assembly` | 11 |
| `tutorial/steps.hpp` | `//src/unbound/tutorial:steps` | 21 |
| `tutorial/course.hpp` | `//src/unbound/tutorial:course` | 20 |
| `tutorial/director.hpp` | `//src/unbound/tutorial:director` | 13 |

Step 1 changes only `tutorial_view.{hpp,cpp}` (enum value, count, struct field, placeholder, props doc). It is API-stable for every other user: no switch over the kind exists outside `director.cpp`. The rest stays within the `tutorial` and `shell` subtrees.

Size: 12 source files edited (3 of them link removals only) and 6 issue files deleted. 3 modules. About 90 coder turns.

### Derived data

None. No map, wire, snapshot or kernel data changes. The popup count is in-process only (no config persists dismissed kinds).

## Acceptance criteria

1. `TutorialPopupKind::k_laser_aim` exists before `k_complete`, and `k_tutorial_popup_kind_count == 10`.
2. `TutorialKeyNames::marker_laser` exists. `substituteKeyNames("{laser}", names)` returns `names.marker_laser`, or "(unbound)" when it is empty.
3. `app::tutorialKeyNames(config).marker_laser == bindingKeyLabel(config.bind_marker_laser)`.
4. `boothRaisesLaserPopup` holds exactly for the `k_weapon` booths of `booths()` whose weapon is large.
5. In the director, applying the boom blaster booth as heavy queues `k_boom_blaster` then `k_laser_aim`. Applying another large booth afterwards queues nothing new. A refused large booth on light queues nothing. The `k_laser_aim` popup's title is "TARGETING LASER" and its body contains the configured laser key name and no `{`.
6. `k_bowl_exit`, `k_fire` and `k_disc` messages equal the verbatim texts in Design.
7. With the ego carrying CORE's flag when `k_grab` becomes active, the active phase is `k_capture` after the next afterTick.
8. With a tutorial view whose `show_flags` is false, the assembled `overview_frame.flags` is empty. With `show_flags` true, or without a tutorial, it holds the world's flags.
9. For every suit booth prop, `center_z_mm - floor_z_mm` equals half that suit's `describe(...).height` in mm. Weapon props keep their height.
10. The three doc replacements are in place; `grep -n 'EntryEffect::k_flag_arm' src` is empty.
11. The six issue files in Current state are deleted, and `grep -rn` for their ids in `src maps tools` is empty.
12. Merge gate scripts pass.

## Test contract

- `substituteKeyNames` (`ui/tutorial_view_test.cc`): `{laser}` with a set name, with an empty name ("(unbound)"), and mixed with another placeholder. Unknown placeholders stay verbatim (existing).
- `app::tutorialKeyNames` (`shell/hud_weapon_keys_test.cc`): `marker_laser` equals the label of a non-default `bind_marker_laser`; the default config gives a non-empty label.
- `boothRaisesLaserPopup` (`tutorial/course_test.cc`): iterate `booths()`. Expect true exactly for `kind == k_weapon` with a large weapon, and false for every suit booth, every arm-weapon booth and every non-large weapon booth. Assert at least one true booth exists (premise).
- Director (`tutorial/director_test.cc`, real map):
  - Popup order: at `k_booths` as heavy, step onto the boom blaster booth. The popup queue front is BOOM BLASTER; after its dismissal it is TARGETING LASER, whose body holds `app_state.key_names.marker_laser`. Then step onto another large booth: no new popup. As light, a large booth is refused: no TARGETING LASER.
  - Early grab: reach `k_volcano`, make the ego grab CORE's flag (place it at the stand with the default throw arm), and advance to `k_grab`. After one more tick the phase is `k_capture`.
  - Event path unchanged: a grab during `k_grab` still completes it.
  - Capsule props: at `k_booths`, each suit prop's `center_z_mm - floor_z_mm` equals half the suit's height; weapon props are unchanged.
- Frame assembly (`shell/frame_assembly_test.cc`, the existing assembly entry): a world with flags and a TutorialView with `show_flags` false gives empty `overview_frame.flags`. `show_flags` true gives the flags, and so does no tutorial.
- Smoke: the existing director full-progression test still reaches completion. Extend it so that a heavy booth pass raises TARGETING LASER once.
- Do not test: popup body wording beyond the key name and the absence of `{`; message texts other than the three exact ones in criterion 6; the 1.2 m weapon height; tick counts of the protector placement.

## Playtest steps

- P-MOD-75 Tutorial course fixes (`./play --config-dir $(mktemp -d)`, the wizard's tutorial; 1280x720 and 1920x1080):
  - At the bowl the step text names the mouse wheel zoom; scrolling zooms the 2D view.
  - Room 1: the text says "Here is a pistol". At the shielded box the disc step says "box".
  - Armory as heavy: take the mortar. Correct: a TARGETING LASER popup naming your laser key (Mouse Middle by default), dismissable after a second; the laser shows on the mortar; middle mouse switches it off and on. Take the boom blaster afterwards: BOOM BLASTER only. On a fresh run take the boom blaster first: BOOM BLASTER, then TARGETING LASER. Wrong: no popup, a popup on every large booth, or a popup on a refused booth as light.
  - Medium and light armour booths: the capsule stands on the pad (no gap under it); the heavy's as before.
  - Before the grab step the minimap and M screen show no flags; from the grab step on they do.
  - Reach the rim early (fly up from the crater floor during "Reach the volcano") and grab the CORE flag: once the grab step starts it completes at once and the capture step follows (Wrong: stuck on "Take the CORE flag").

## Sequencing

1. `ui/tutorial_view.{hpp,cpp}`: `k_laser_aim`, count 10, `marker_laser` field, `{laser}` placeholder, props doc. Builds alone: the director's `switch` in `popupFor` needs a case. Add a `k_laser_aim` case in `director.cpp` in the same step with the final title and body.
2. `shell/hud_weapon_keys.{hpp,cpp}`: fill `marker_laser`, doc line.
3. `tutorial/course.{hpp,cpp}`: `boothRaisesLaserPopup`. Then `director.{hpp,cpp}`: raise it in `applyBooths`, plus its docs.
4. `tutorial/steps.hpp`: the three messages and the weaponsForPhase doc.
5. `tutorial/director.{hpp,cpp}`: early grab (and the `:director` dep on `//unbound/state:flag` if included), capsule z, `k_flag_arm_line` comment, protector doc.
6. `shell/frame_assembly.{hpp,cpp}`: the overview flag gate.
7. Link removals (`bots.cpp`, `shell_state.cpp`, `director.cpp` x3, `course_test.cc` comment line) and deletion of the six issue files.

This plan touches `tutorial/course.hpp`, as does PLAN-tutorial-map-v0, in a different place (a doc sentence there). They can run in parallel; the orchestrator merges. It is disjoint from PLAN-tutorial-session-gates and PLAN-half-pipe-exit.

## Out of scope / follow-ups

- Visual follow-up for the developer, not v0:
  - booth tag legibility in the ground cluster (26-10-26-23 (g)): rows 8 m apart overlap from 15 m whatever their height, so it needs a layout change;
  - the neutral flag stand art.
- The other parts of the backlog draft: PLAN-tutorial-session-gates, PLAN-tutorial-map-v0, PLAN-half-pipe-exit.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none: the capsule rule is the capsule's own height); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
