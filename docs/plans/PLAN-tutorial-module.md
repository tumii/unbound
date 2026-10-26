# PLAN-tutorial-module: the tutorial as its own package, driven by a step table

Status: ready
Pair: normal (multi-package move with a dependency re-cut; no sim, wire or threading change)
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("Tutorial needs to be well capsulated from normal game (own module, not swamp main)"; "This backlog item will lead to multiple plans. Cut them for optimal context size and re-use.")
Concept sources: none (structure only; no game rule changes). Series: this is plan 1 of 8 (`PLAN-tutorial-module`, `-dims`, `-map-east`, `-2d-rooms`, `-legs`, `-armory`, `-range-bots`, `-finale`); every later plan adds steps and data to what this one builds.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The tutorial is about to grow from a 30-phase 2D course into a whole map of scripted lessons. Today its logic is spread over `app/` (director, boss, channels, shell state), `physics/` (course table), a virtual seam in `app:session`, and about 150 lines of `main.cpp`. Each phase's behaviour is spread over eight `switch` statements. This plan moves the tutorial into one package, `//src/unbound/tutorial`, and replaces the switches with one constexpr step table, so the later plans add rows instead of editing switches. Behaviour is unchanged: every existing tutorial test passes after only include, namespace and target edits.

## Scope

- In:
  - New package `src/unbound/tutorial/` with targets `:steps`, `:course`, `:boss`, `:app_state`, `:director`, `:channels`, `:shell_state` (and their tests).
  - `makeSpawnState`, `makeSpawnStateOnSurface` and `k_spawn_height_above_ground_mm` move from `app/session.*` to a new `rules/spawn_state.*`. This lets the director stop depending on `app`, so `TutorialDirectorInterface` (the virtual seam) is deleted and `app:session` holds the concrete director.
  - The step table `tutorial::k_steps` (one row per `Phase`). The director's completion rules, entry effects, gates, HUD reveals, inventory and popups are read from it.
  - `TutorialDirector::rosterIdentities()` builds the tutor and boss roster tags that `session.cpp` builds today. The tutor's `PlayerScore` row uses designated initialisers. This closes `docs/issues/low-26-09-06-04-session-tutor-boss-fixes.md`.
  - `app/tutorial_front.{hpp,cpp}` (`app::TutorialFrontEnd`) takes over every tutorial variable and block in `main.cpp`. `main.cpp` keeps one optional object and five call sites.
- Out (non-goals; do not do them here):
  - Any change to phases, texts, gates, timings, the map or the boss script.
  - Moving `ui/tutorial_view` (the view datum shell and render read) or `shell/tutorial_input` (the gate filter); they stay where they are.
  - Generalising the boss into a scripted-bot roster (PLAN-tutorial-range-bots does that when the second script exists).
  - Tutor world-edit helpers beyond what the director calls today (each later plan adds its own).
  - Folding `makeSpawnStateOnSurface` into `makeSpawnState` (it has its own caller, `app/model_shot.cpp`); its issue link moves with it.
  - Routing `shell/routing.cpp`'s `tutorial_active` gates.

## Current state

- `src/unbound/physics/tutorial_course.{hpp,cpp}` (`//src/unbound/physics:tutorial_course`, namespace `unbound::tutorial`): `Phase` (30 values), zone-name constants, `targetZoneName`, `blockerZoneName`, `BlockKind`, `blockerSet`, `blockerDeployables`, `CourseMap`, `resolveCourseMap`, `taskGroup`, `taskGroupStart`, `weaponsForPhase`, `spawnSlotForPhase`, `meleeVisibleForPhase`, `armVisibleForPhase`, `energyBarVisibleForPhase`, `healthBarsVisibleForPhase`, `bossLoadout`, ids `k_boss_agent_id` 100 and `k_tutor_agent_id` 101, `k_boss_name`, and constants. Test `physics:tutorial_course_test` (43 tests). The baked-map check `world:tutorial_map_test` depends on it.
- `src/unbound/app/tutorial_director.{hpp,cpp}` (`app:tutorial`, namespace `unbound::app`): `TutorialDirector final : TutorialDirectorInterface`. The phase machine uses switches in `phaseInfo`, `gatesForPhase`, `popupForPhase`, `applyPhaseEntry`, `phaseComplete` and `advancePhase`. It includes `app/session.hpp` only for `makeSpawnState`. Test `app:tutorial_director_test` (31 tests, real `//maps:tutorial_fpsmap`).
- `src/unbound/app/tutorial_channels.hpp` (`app:tutorial_channels`): `TutorialViewKind`, `TutorialAppState`, the virtual `TutorialDirectorInterface` (a GUIDELINES exception that exists only to break the `app:session` <-> `app:tutorial` cycle), and `TutorialChannels`.
- `src/unbound/app/tutorial_boss.hpp` (`app:tutorial_boss`, header-only): `BossStage`, `BossScript`, `bossInput` and constants. Test `app:tutorial_boss_test`.
- `src/unbound/app/tutorial_shell.{hpp,cpp}` (`app:tutorial_shell`): `NameDialogResult`, `ShellEvents`, `TutorialShellActions`, `TutorialShell`. It includes `app/session_view.hpp`, but the `SessionView` it reads is defined in `shell/session_datums.hpp`. Test `app:tutorial_shell_test`. Its header carries `\todo ISSUE 26-09-22-00` on `currentPopup`.
- `src/unbound/app/session.{hpp,cpp}`:
  - `makeSpawnState`, `makeSpawnStateOnSurface` and `k_spawn_height_above_ground_mm` (session.hpp:127-179, session.cpp:910-960; pure, deps `world` `spawnSurfaceHeight`, `game:loadout`, `game:arm`, `common:suit`, `common:weapon`).
  - `runPhysicsThread(..., app::TutorialChannels tutorial, ...)`. At session.cpp:1265-1280 it builds the tutor and boss roster tags with a file-local `identityColor`. It calls `beforeTick` at :1736 and `afterTick`, `setTutorial` and `takeTutorLines` at :1834-1845. At :1886-1890 it builds the tutor's `PlayerScore` positionally (bug: `k_spectator_team` lands in `captures`; `// ISSUE 26-09-06-04`).
  - Other `makeSpawnState*` callers: `app/main.cpp`, `app/model_shot.cpp` (`makeSpawnStateOnSurface`), `app/session_test.cc`, `tests/stress/stress_harness.cpp`, `tools/scene_viewer/scene_runner.cpp`. Doc-only mentions are in `shell/frame_inputs.hpp:139`, `shell/session_datums.hpp:45`, `server/game_host_test.cc:1086`, `tools/scene_viewer/scene_script.hpp` and `scene_runner.hpp`.
  - Issue links on the moved declarations: `\todo ISSUE 26-08-04-12` (makeSpawnState) and `\todo ISSUE 26-09-02-06` (makeSpawnStateOnSurface).
- `src/unbound/app/main.cpp` tutorial blocks:
  - :187-189 `k_tutorial_spawn_hold_s` 1.0.
  - :896-946 director, app buffer, `TutorialShell`, name-dialog state, config-set adoption.
  - :1287-1363 the `TutorialShell::update` call and the config side effects.
  - :1373 `pump_panels.tutorial_dialog_open`; :1523 the app-state publish; :1745-1747 `drawTutorialPanel`.
  - :1762-1788 the name dialog and popup draw.
- `scripts/unused_deps_allow.txt` lines 17, 19, 29, 30, 64 name tutorial targets (some are stale; see `docs/issues/nit-26-10-17-12-controls-move-leftovers.md` (c)).
- STATUS "Game modes, match flow" bullet "Tutorial"; MAP `app` bullet "Tutorial (`app:tutorial`)" and `physics` `:tutorial_course`.

## Design

### Package and dependency direction

`src/unbound/tutorial/BUILD.bazel`, namespace `unbound::tutorial` for every file in it. Type names are kept as they are (`TutorialDirector`, `TutorialShell`, `TutorialAppState`, `BossScript`, ...), so the moved tests change only in namespace qualifiers.

| Target | Files | Deps (first-party) |
|---|---|---|
| `:steps` | `steps.hpp` (header-only) | `ui:tutorial_view`, `//unbound/common:weapon`, `//unbound/game:loadout` |
| `:course` | `course.hpp`, `course.cpp` | `:steps`, `//src/unbound/world`, `//unbound/common:{suit,units,vec3,weapon}`, `//unbound/game:loadout`, `//unbound/kinematics:deployable` |
| `:boss` | `boss.hpp` (header-only, moved verbatim) | as `app:tutorial_boss` today |
| `:app_state` | `app_state.hpp` | `ui:tutorial_view` |
| `:director` | `director.hpp`, `director.cpp` | `:steps`, `:course`, `:boss`, `:app_state`, `//src/unbound/rules:spawn_state`, `//src/unbound/server:game_server`, `ui:tutorial_view`, `world`, `//unbound/state:{agent,agent_identity,events}`, plus today's `app:tutorial` common/game/kinematics deps |
| `:channels` | `channels.hpp` | `:director`, `:app_state`, `//src/unbound/sync` |
| `:shell_state` | `shell_state.hpp`, `shell_state.cpp` | `:app_state`, `//src/unbound/shell:session_datums`, `ui:tutorial_view` |

Tests in the package:
- `course_test.cc` (moved from `physics/tutorial_course_test.cc`, keeps its `physics:sim`/`:types` deps).
- `map_test.cc` (moved from `world/tutorial_map_test.cc`; target `:tutorial_map_test`, data `//maps:tutorial_fpsmap`).
- `steps_test.cc` (new).
- `boss_test.cc`, `director_test.cc` (data `//maps:tutorial_fpsmap`), `shell_state_test.cc` (all moved).

Package-level lines added to `scripts/dependency_rules.txt` under a comment `# The tutorial: course table, director, boss script and shell state; never physics, render, net or app.`:
`tutorial -> game`, `tutorial -> kinematics`, `tutorial -> rules`, `tutorial -> server`, `tutorial -> shell`, `tutorial -> state`, `tutorial -> sync`, `tutorial -> ui`, `tutorial -> world`.
`app -> *` already covers `app -> tutorial`. When `scripts/dependency-graph.sh --check` names a missing edge for a moved `makeSpawnState` caller (`tools/scene_viewer -> rules`, `tests/stress -> rules`), add exactly that line; add nothing else.

`rules:spawn_state` (new): `src/unbound/rules/spawn_state.{hpp,cpp}`, namespace `unbound`, deps `//src/unbound/world`, `//unbound/common:{suit,units,weapon}`, `//unbound/game:{arm,loadout}`, `//unbound/state:agent`. Those edges are all already allowed for `rules`. The three declarations move verbatim with their Doxygen and `\todo` links. Callers include `src/unbound/rules/spawn_state.hpp` and depend on `//src/unbound/rules:spawn_state` directly. `session.hpp` no longer declares them. The `session_test.cc` tests that exercise only these two functions move to `src/unbound/rules/spawn_state_test.cc`.

### The step table (`tutorial/steps.hpp`)

`Phase` and `k_phase_count` move here from `tutorial_course.hpp`, unchanged. Each phase gets one `Step` row in `k_steps`, in `Phase` order (a `static_assert` checks `k_steps[i].phase == Phase(i)` and `k_steps.size() == k_phase_count`). The existing per-phase functions keep their names and contracts but read the table (see the API sketch), so `course_test` and `director_test` keep passing.

Rows reproduce today's behaviour exactly. Texts (`task`, `message`) move verbatim from `phaseInfo` in `tutorial_director.cpp`. In the table below:
- W0 = `{melee, none, none, none, none, none}`, W1 = `{melee, pistol, none...}`, W2 = `{melee, pistol, disc_launcher_s, none...}`.
- "opens" lists `Unlock` bits; every row not listed opens nothing. Only `k_p_leave` closes something (`k_side_view`).

| Phase | target_zone | rule (group) | entry | task_group | opens | weapons, spawn_slot | popup |
|---|---|---|---|---|---|---|---|
| k_name | | k_name_answered | | 0 | | W0, 0 | |
| k_move_left | move_left | k_in_zone | | 0 | move | W0, 0 | |
| k_move_right | move_right | k_in_zone | | 0 | | W0, 0 | |
| k_jump | | k_jumped | | 0 | jump | W0, 0 | |
| k_step | step | k_in_zone | | 0 | | W0, 0 | |
| k_ski | | k_ski_ticks | | 1 | ski | W0, 0 | |
| k_bowl_exit | bowl_exit | k_in_zone | | 1 | | W0, 0 | |
| k_building | building | k_in_zone | | 2 | jet, energy_bar | W0, 0 | |
| k_gap | gap | k_in_zone | | 3 | | W0, 0 | |
| k_fire | | k_fired | k_grant_weapons | 4 | fire, weapon_slot_1, health_bars | W1, 1 | |
| k_blocks | | k_group_cleared (0) | | 4 | | W1, 1 | |
| k_shielded | | k_group_hit_or_cleared (1) | | 4 | | W1, 1 | |
| k_disc | | k_group_cleared (1) | k_grant_weapons | 4 | weapon_select | W2, 2 | k_shield |
| k_mixed | | k_group_hit_or_cleared (2) | | 4 | | W2, 1 | |
| k_grenades | | k_group_cleared (2) | | 4 | throw_grenade, arm_row | W2, 1 | k_grenades |
| k_arena | arena | k_in_zone | | 4 | | W2, 1 | |
| k_boss | | k_boss_dead | k_spawn_boss | 5 | | W2, 1 | |
| k_view_3d | | k_view_not_side_2d | | 5 | view_toggle, side_view, melee_row | W2, 1 | |
| k_view_third | | k_view_third | | 5 | | W2, 1 | |
| k_view_first | | k_view_first | | 5 | | W2, 1 | |
| k_keys | | k_keys_configured | | 5 | | W2, 1 | |
| k_p_leave | p_leave | k_in_zone | | 6 | closes side_view | W2, 1 | |
| k_p_ski | p_ski | k_in_zone | | 7 | | W2, 1 | |
| k_p_dash | p_dash | k_in_zone_after_dash | | 8 | | W2, 1 | |
| k_p_grind | p_grind | k_in_zone_after_wall_ride | | 9 | attach | W2, 1 | |
| k_p_pipe | p_pipe | k_in_zone | | 10 | | W2, 1 | |
| k_p_speed | p_speed | k_in_zone_at_speed | | 11 | | W2, 1 | |
| k_p_height | p_height | k_in_zone | | 12 | | W2, 1 | |
| k_p_exit | p_exit | k_in_zone | | 13 | | W2, 1 | |
| k_done | | k_never | | 13 | | W2, 1 | |

Special cases that stay as code in the director, because they belong to one phase and the later plans replace them:
- the k_gap valley-stuck hint;
- the "Stuck? {respawn}" hint from k_gap on;
- `k_p_exit` going to `k_done` and setting `completed`;
- the popup bodies with their number substitution (`popupForPhase` keeps building title and body; the row only says which kind).

### Director on the table

- `TutorialDirector` drops the base class and `override`. `bossName()` is removed: its only consumer was the roster tag, and that is now built by `rosterIdentities()`.
- `phaseComplete` switches on `step(m_phase).rule`; `k_group_*` rules use `step(m_phase).blocker_group`. `advancePhase` arms the pending entry when `step(new_phase).entry != k_none`. `applyPhaseEntry` switches on the entry.
- `rebuildView` derives gates and HUD flags from `unlocksAt(m_phase)` (`k_all_unlocks` once completed) and the popup kind from the row. The checklist is built from the rows' `task` and `task_group`.
- Respawn loadout: `Loadout{k_light, step(m_phase).weapons}`, as today through `weaponsForPhase`.
- The behaviour described by every public `\brief`/`\detail` in `tutorial_director.hpp` stays word for word, apart from file paths and the dropped interface.

### Session and channels

- `tutorial/channels.hpp`: `struct TutorialChannels { TutorialDirector* director = nullptr; SnapshotBuffer<TutorialAppState>* app_in = nullptr; };` with today's doc. Null `director` means no tutorial.
- `runPhysicsThread` takes `tutorial::TutorialChannels`.
- `publish_local_tag` appends `tutorial.director->rosterIdentities()`. The file-local `identityColor` stays for the ego's own tag only if it is still used; otherwise delete it.
- The tutor score row becomes `PlayerScore{.agent_id = tutorial::k_tutor_agent_id, .team_id = k_spectator_team}` (fields not named stay default). Delete the `// ISSUE 26-09-06-04` line and the issue file.

### Front end (`app/tutorial_front.{hpp,cpp}`, target `app:tutorial_front`)

`main.cpp` keeps:
- `std::optional<app::TutorialFrontEnd> tutorial_front;`, emplaced and `begin`-ed when `tutorial_active` (a non-empty problem list prints each line as `[tutorial] map has no complete course: <problem>` to stderr and returns 1, as today);
- `channels()` handed to `runPhysicsThread`;
- `update(...)` at today's :1295 spot, followed by `apply_bindings()` when it returns true;
- `dialogOpen()` for `pump_panels.tutorial_dialog_open` (false without a front end);
- `publishAppState()` at today's :1523;
- `drawDialogs(...)` at today's :1762.

It also keeps `drawTutorialPanel` and the key picker (state, feeding and drawing); the front end only calls `keyPickerBegin` on it.
`k_tutorial_spawn_hold_s` (1.0, "fixed, independent of `respawn_delay_s`, because the tutorial's pacing was built on it") moves to `tutorial/course.hpp`. The `[tutorial] ...` stdout lines move with the code that prints them, with unchanged text.
Deps of `app:tutorial_front`: `//src/unbound/tutorial:{director,channels,shell_state,course,app_state}`, `:key_picker`, `:shell_panels`, the config targets main.cpp uses for `loadGameConfigNamedSet`/`installPlayerConfig`/`uniqueConfigName`/`configNameFromPlayerName`/`generatePlayerUid`/`readActiveSelection`/`isProtectedConfigName`, and the target that defines `app::saveConfigDomain`. `app:shell_panels` switches its `NameDialogResult` to `tutorial::NameDialogResult` (dep `//src/unbound/tutorial:shell_state`).

### Comments

Headers describe what is, never where code came from (CLAUDE.md; `check_docs_refs.py` gate).
- Drop "split out of main.cpp", "split out of tutorial_director.hpp" and the like when moving.
- Rewrite every path mention of the old locations: `grep -rn "tutorial_course\|tutorial_director\|tutorial_boss\|tutorial_shell\|tutorial_channels\|TutorialDirectorInterface" src unbound tools tests scripts`, which reaches `ui/tutorial_view.hpp`, `render/view_state.hpp`, `render/renderer_api.hpp`, `app/session.hpp`, `shell/*`.
- Carry `\todo ISSUE 26-09-22-00` with `TutorialShell::currentPopup`, `# ISSUE 26-08-03-05` stays in `maps/BUILD.bazel`, and the two spawn-state `\todo` links move with their declarations.
- `scripts/unused_deps_allow.txt`: rename the moved targets' lines and delete lines whose target no longer exists. This also clears item (c) of `nit-26-10-17-12`: delete that item from the issue file, and the whole file if (c) was its last open item.

### Numbers

None new. Every value (ids 100/101, zone names, 1.0 s spawn hold, colours {200,200,200}, {200,40,40}, {255,90,60}, block sizes) moves unchanged from its current site.

### Public API sketch

```cpp
// src/unbound/tutorial/steps.hpp
namespace unbound::tutorial {

/// \brief How the active step completes; TutorialDirector::afterTick evaluates it once per tick.
/// \detail k_never: never (k_done). k_name_answered: TutorialAppState::name_answered.
///   k_in_zone: the ego's feet lie in the step's target zone (mapZoneContains, footprint and z span);
///   k_in_zone_after_dash / _after_wall_ride / _at_speed: in the zone AND, since the step's entry,
///   a dash flash / a ski_locked tick was seen, or AND the ego's speed >= k_speed_gate_min_mm_s.
///   k_jumped: a grounded->airborne transition with vz >= 3000 mm/s. k_ski_ticks: >=
///   k_ski_ticks_to_advance skiing ticks counted over the whole run. k_fired: an ego FireEvent.
///   k_group_cleared: every block of `blocker_group` destroyed. k_group_hit_or_cleared: a
///   DeployableDamageEvent on a block of `blocker_group` while this step is active, or the group
///   cleared. k_boss_dead: the boss's DeathEvent. k_view_not_side_2d / k_view_third / k_view_first:
///   TutorialAppState::view. k_keys_configured: TutorialAppState::keys_configured.
enum class CompletionRule : std::uint8_t {
    k_never, k_name_answered, k_in_zone, k_in_zone_after_dash, k_in_zone_after_wall_ride,
    k_in_zone_at_speed, k_jumped, k_ski_ticks, k_fired, k_group_cleared, k_group_hit_or_cleared,
    k_boss_dead, k_view_not_side_2d, k_view_third, k_view_first, k_keys_configured,
};

/// \brief What entering a step does to the world, applied by the next beforeTick.
/// \detail k_grant_weapons: the ego's inventory becomes the row's `weapons` with `spawn_slot`
///   equipped (GameServer::setAgentWeapons). k_spawn_boss: the boss spawns at the anchor of the
///   spawn zone linked to "boss" with bossLoadout() and a fresh BossScript.
enum class EntryEffect : std::uint8_t { k_none, k_grant_weapons, k_spawn_boss };

/// \brief A capability or HUD row the course reveals; one bit each in an UnlockSet.
enum class Unlock : std::uint8_t {
    k_move, k_jump, k_ski, k_jet, k_fire, k_weapon_slot_1, k_weapon_select, k_view_toggle,
    k_throw_grenade, k_side_view, k_attach, k_melee_row, k_arm_row, k_energy_bar, k_health_bars,
    k_count,
};
using UnlockSet = std::uint32_t;
/// \brief The bit of `u`. \pre u < Unlock::k_count.
[[nodiscard]] constexpr UnlockSet unlockBit(Unlock u);
/// \brief Every Unlock bit set.
inline constexpr UnlockSet k_all_unlocks = (UnlockSet{1} << static_cast<unsigned>(Unlock::k_count)) - 1;

/// \brief One row of the course: everything the director and the shell need to know about a phase.
/// \detail `target_zone` empty = no target zone. `blocker_group` is read only by the k_group_* rules
///   (< k_blocker_group_count there). `opens`/`closes` are applied on entering the step (see
///   unlocksAt). `weapons`/`spawn_slot`: the ego's inventory and equipped slot while the step is
///   active, used by grants and respawns; every `weapons` passes validateLoadout for the light suit
///   and `weapons[spawn_slot] != k_none`. `popup`: the teaching popup shown while the step is
///   active.
struct Step {
    Phase phase;
    std::string_view task;
    std::string_view message;
    std::string_view target_zone;
    CompletionRule rule;
    std::uint8_t blocker_group;
    EntryEffect entry;
    std::uint8_t task_group;
    UnlockSet opens;
    UnlockSet closes;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons;
    std::uint8_t spawn_slot;
    std::optional<ui::TutorialPopupKind> popup;
};

/// \brief The course, one row per Phase in Phase order (static_assert).
inline constexpr std::array<Step, k_phase_count> k_steps = { /* the table in the plan */ };

/// \brief The row of `phase`. Pure. \pre phase < k_phase_count.
[[nodiscard]] constexpr Step const& step(Phase phase);

/// \brief The unlocks in force while `phase` is active.
/// \detail Starts empty and folds the rows from k_name up to and including `phase`, in order:
///   set = (set | opens) & ~closes. Pure. (The director uses k_all_unlocks once completed.)
[[nodiscard]] constexpr UnlockSet unlocksAt(Phase phase);

/// \brief The shell gates of an unlock set: each ui::TutorialGates field is true iff its
///   Unlock bit (same name) is set. Pure.
[[nodiscard]] constexpr ui::TutorialGates gatesFor(UnlockSet unlocks);

/// \brief step(phase).target_zone, or nullopt when empty. Pure. (Contract of today's
///   targetZoneName: the names are listed in the table.)
[[nodiscard]] constexpr std::optional<std::string_view> targetZoneName(Phase phase);
/// \brief step(phase).task_group. Pure.
[[nodiscard]] constexpr std::uint8_t taskGroup(Phase phase);
/// \brief The earliest phase with `phase`'s task group. Pure.
[[nodiscard]] constexpr Phase taskGroupStart(Phase phase);
/// \brief step(phase).weapons. Pure.
[[nodiscard]] constexpr std::array<weapon::WeaponType, k_inventory_slot_count> weaponsForPhase(Phase phase);
/// \brief step(phase).spawn_slot. Pure.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase);
/// \brief Whether unlocksAt(phase) holds k_melee_row / k_arm_row / k_energy_bar / k_health_bars. Pure.
[[nodiscard]] constexpr bool meleeVisibleForPhase(Phase phase);
[[nodiscard]] constexpr bool armVisibleForPhase(Phase phase);
[[nodiscard]] constexpr bool energyBarVisibleForPhase(Phase phase);
[[nodiscard]] constexpr bool healthBarsVisibleForPhase(Phase phase);
}  // namespace unbound::tutorial

// src/unbound/tutorial/course.hpp: everything else of today's physics/tutorial_course.hpp,
// unchanged (zone names, blockers, CourseMap, resolveCourseMap, bossLoadout, ids, constants), plus:
/// \brief The tutorial's spawn hold, seconds: fixed, independent of respawn_delay_s, because
///   the course's pacing was built on it.
inline constexpr double k_tutorial_spawn_hold_s = 1.0;

// src/unbound/tutorial/app_state.hpp: TutorialViewKind and TutorialAppState, moved verbatim.

// src/unbound/tutorial/director.hpp
class TutorialDirector {   // no base class, no virtual
   public:
    // constructor, beforeTick, afterTick, view, phase, blockerIds, takeTutorLines:
    // contracts unchanged.
    /// \brief The roster tags the session publishes beside the ego's own, in this order: the
    ///   tutor {k_tutor_agent_id, "unbound-tutor", body and effect Color{200,200,200,255}} and the
    ///   boss {k_boss_agent_id, std::string(k_boss_name), body Color{200,40,40,255}, effect
    ///   Color{255,90,60,255}}, uid 0 for both. The same for every call over the run.
    [[nodiscard]] std::vector<AgentIdentity> rosterIdentities() const;
};

// src/unbound/tutorial/channels.hpp
/// \brief The two channels the local physics thread needs when a tutorial runs: null `director`
///   means no tutorial (`app_in` is then ignored).
struct TutorialChannels {
    TutorialDirector* director = nullptr;
    SnapshotBuffer<TutorialAppState>* app_in = nullptr;
};

// src/unbound/tutorial/shell_state.hpp: NameDialogResult, ShellEvents, TutorialShellActions,
// TutorialShell moved verbatim (contracts unchanged), SessionView from shell/session_datums.hpp.

// src/unbound/rules/spawn_state.hpp: k_spawn_height_above_ground_mm, makeSpawnState,
// makeSpawnStateOnSurface moved verbatim (contracts unchanged).

// src/unbound/app/tutorial_front.hpp
namespace unbound::app {
/// \brief One frame's facts the tutorial front end needs beside the published SessionView.
/// \detail `key_walkthrough_finished`: the key picker's stage is k_done this frame. `view`: the
///   view the shell renders (k_side_2d in the 2D backend, else side/third/first by the 3D view
///   mode). `now_ns`: monotonic frame time, non-decreasing across calls.
struct TutorialFrameFacts {
    bool key_walkthrough_finished = false;
    tutorial::TutorialViewKind view = tutorial::TutorialViewKind::k_side_2d;
    ui::TutorialKeyNames key_names;
    std::int64_t now_ns = 0;
};

/// \brief The client's tutorial run: the director and its app-state channel, the shell-side
///   latches (tutorial::TutorialShell), the name dialog's buffer, and the config set the run
///   writes to. main.cpp owns at most one and calls it in frame order.
class TutorialFrontEnd {
   public:
    /// \brief Starts the run on `*map`.
    /// \detail Returns tutorial::resolveCourseMap(*map).problems. When that is empty: builds the
    ///   director (spawn hold k_tutorial_spawn_hold_s); and when `active_player` is not a
    ///   protected config name (isProtectedConfigName), adopts it (TutorialShell::adoptPlayer with
    ///   `player_name`), makes `active_player` the run's config set, prints
    ///   "[tutorial] playing as config '<active_player>'", and the name dialog never opens.
    ///   When problems are non-empty nothing is built.
    /// \pre `map` non-null and outlives this object; called once.
    [[nodiscard]] std::vector<std::string> begin(GameMap const* map, std::string const& active_player,
                                                 std::string const& player_name);

    /// \brief The physics thread's channels: this run's director and app-state buffer.
    /// \pre begin returned no problem.
    [[nodiscard]] tutorial::TutorialChannels channels();

    /// \brief One frame. TutorialShell::update gets `view`, `facts` and whatever the last
    ///   drawDialogs recorded (a name confirm, a popup dismiss; each is consumed once). Then its
    ///   actions are applied:
    ///   install_player_config: a fresh set loaded from config_dir's "default" gets the name, the
    ///     colours and a new uid, and is installed under uniqueConfigName(config_dir,
    ///     configNameFromPlayerName(name)). On success that slug becomes the run's config set
    ///     ("[tutorial] config '<slug>' is now active"); on failure "[tutorial] could not write
    ///     config '<slug>' -- this session only". Either way `*config` becomes the fresh set.
    ///   open_key_picker: keyPickerBegin(key_picker).
    ///   save_keys: the input domain of `*config` is saved into the run's config set when there is
    ///     one ("[tutorial] keys saved into config '<slug>'"), else "[tutorial] no config of your
    ///     own -- keys apply for this session only".
    ///   write_completion: config->tutorial_completed = 1, then the player domain is saved into
    ///     the run's config set when there is one; "[tutorial] complete -- free play unlocked".
    /// \return true iff install_player_config or save_keys fired this frame (the caller
    ///   re-applies its bindings).
    /// \pre begin returned no problem; `config` and `key_picker` non-null.
    [[nodiscard]] bool update(SessionView const& view, TutorialFrameFacts const& facts,
                              std::string const& config_dir, GameConfig* config,
                              KeyPickerState* key_picker);

    /// \brief TutorialShell::dialogOpen of this run.
    [[nodiscard]] bool dialogOpen() const;
    /// \brief Publishes TutorialShell::appState() to the app-state buffer.
    void publishAppState();
    /// \brief Draws the name dialog while TutorialShell::nameDialogOpen(), else the current
    ///   popup if any (dismissible per popupDismissible). The modal dim goes under it when `dim`.
    ///   The first time the name dialog shows, its colours are seeded from `config`'s player and
    ///   effect colours. Records a confirm or dismiss for the next update. ImGui; not unit-tested.
    void drawDialogs(GameConfig const& config, bool dim, int ui_w, int ui_h);
};
}  // namespace unbound::app
```

## Acceptance criteria

1. `src/unbound/tutorial/` holds the seven targets above. `app/tutorial_{director,boss,channels,shell}.*`, `physics/tutorial_course.*` and `world/tutorial_map_test.cc` no longer exist. No `virtual` appears in `src/unbound/tutorial/`, and `TutorialDirectorInterface` appears nowhere.
2. `rules/spawn_state.hpp` declares `makeSpawnState`, `makeSpawnStateOnSurface` and `k_spawn_height_above_ground_mm` with their unchanged Doxygen; `app/session.hpp` declares none of them; every caller builds.
3. The moved tests (`course_test`, `tutorial_map_test`, `boss_test`, `director_test`, `shell_state_test`, the moved spawn-state tests) differ from their originals only in includes, namespaces, target names and `bossName()` uses, and they pass. No expectation is changed or deleted.
4. `k_steps` rows equal the table in this plan, and the `static_assert` on row order compiles. `director.cpp` has no `switch` on `Phase` and no `phaseInfo`: the texts live in the rows. The only code that names a phase is the k_gap hints and k_p_exit's completion.
5. `main.cpp` has no `TutorialDirector`, `TutorialShell`, `NameDialogState`, `tutorial_name_*`, `tutorial_popup_dismissed` or `tutorial_config_name` variable and no `installPlayerConfig` call for the tutorial; it uses only `app::TutorialFrontEnd`.
6. `session.cpp` builds the tutor and boss tags from `rosterIdentities()`, and the tutor score row with designated initialisers (team_id = `k_spectator_team`, captures 0). `docs/issues/low-26-09-06-04-session-tutor-boss-fixes.md` and its code link are gone.
7. No comment in the touched files names an old path or says where code came from. `python3 scripts/check_docs_refs.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass. `tools/run_tests.sh` is green.
8. `k_kernel_identity_hash` and `k_snapshot_format_version` are unchanged.

## Test contract

Tester reads the headers above; existing moved tests are the coder's (criterion 3). New tests:

- `steps_test`:
  - For every Phase p: `step(p).phase == p`.
  - `targetZoneName(p)` is set exactly for the phases whose row has a zone, and equals the name in today's `targetZoneName` doc.
  - `gatesFor(unlocksAt(p))` equals the opening phases documented on `ui::TutorialGates`: move >= k_move_left; jump >= k_jump; ski >= k_ski; jet >= k_building; fire and weapon_slot_1 >= k_fire; weapon_select >= k_disc; throw_grenade >= k_grenades; view_toggle >= k_view_3d; attach >= k_p_grind; side_view exactly on [k_view_3d, k_p_leave).
  - `gatesFor(k_all_unlocks)` has every field true; `gatesFor(0)` has every field false.
  - Each `*VisibleForPhase` matches the doc on `ui::TutorialView` (melee from k_view_3d, arm from k_grenades, energy from k_building, health from k_fire).
  - For every p, `validateLoadout(Loadout{k_light, weaponsForPhase(p)})` holds and `weaponsForPhase(p)[spawnSlotForPhase(p)] != k_none`.
  - `taskGroupStart(p)` has the same group as p, and the phase before it (if any) has a different group.
  - `step(p).entry` is k_grant_weapons exactly for k_fire and k_disc, k_spawn_boss exactly for k_boss.
  - `step(p).popup` is k_shield for k_disc, k_grenades for k_grenades, else empty.
  - Every k_group_* row's `blocker_group < k_blocker_group_count`.
- `director_test` (added cases): `rosterIdentities()` returns exactly the two tags in the documented order with the documented ids, names and colours (this is the BOSS_2D identity coverage issue 26-09-06-04 (a) asked for); it returns the same before the first tick and after a run to k_boss.
- `tutorial_front_test` (`app`, temp config dir; `GameMap` from `//maps:tutorial_fpsmap`):
  - `begin` on a map with no course zones (`flatFloor()` from `src/unbound/testing/map_fixtures.hpp`) returns non-empty problems.
  - `begin` on the tutorial map with active player "default" returns empty; `update` with a view awaiting a name opens the dialog (`dialogOpen()` true).
  - With a non-protected active player, `dialogOpen()` stays false for that view.
  - Name confirms are produced only by `drawDialogs` (ImGui), so do not test the install path; it stays covered by `shell_state_test`'s latch tests.
- Precondition violations: `step`/`unlockBit` out of range are undefined (do not test). `channels()`/`update()` before a successful `begin` are undefined.
- Do not test: row texts, colours beyond the documented tags, the numeric values of `Unlock` bits, the 1.0 s hold.
- Smoke: `tools/run_tests.sh` runs `director_test`'s full progression to k_done on the real map through the table-driven director. This is the end-to-end check that the table reproduces the course.

## Playtest steps

P-TUT-module-01 (orchestrator assigns the number): fresh config dir (`./play --config-dir $(mktemp -d)`), take the wizard's tutorial.
- Correct: the name dialog, every 2D phase, both popups, the boss, the 3D view phases, the key walkthrough and the parcours to "Part 1 complete" look and read exactly as before; the tutor and BOSS_2D names in chat and on the scoreboard keep their colours; the key save and `tutorial_completed = 1` land in the new player set.
- Wrong: a phase that never completes, a missing popup, a missing tutor line, or the name dialog shown to a player who already has their own set.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `rules:spawn_state`: add the files, move the three declarations, definitions and tests, and switch every caller's include and BUILD dep (main, model_shot, session, session_test, stress harness, scene_runner, tutorial_director). Add a dependency-rules line only if the check names it.
2. `tutorial:steps` + `tutorial:course` + `course_test` + `tutorial_map_test` moved, with the table and wrappers. Delete `physics:tutorial_course`. Switch `app:tutorial`, `app:session`, `main`, the tests and the dependency rules to the new targets. The director still uses its own switches in this step.
3. `tutorial:boss` + `boss_test` moved; delete `app:tutorial_boss`.
4. `tutorial:app_state`, `tutorial:director` (on the table, `rosterIdentities`), `tutorial:channels`, `director_test` moved and extended. Delete `app:tutorial` and `app:tutorial_channels`. `app:session` switches to `tutorial:channels` and does the roster and score changes. Close issue 26-09-06-04.
5. `tutorial:shell_state` + test moved; delete `app:tutorial_shell`; `app:shell_panels` switches.
6. `app:tutorial_front` + `tutorial_front_test`; `main.cpp` switches to it.
7. Comment and path sweep, `unused_deps_allow.txt`, the nit-26-10-17-12 item, and the three checks.

This plan touches `app/main.cpp`, `app/session.*` and every tutorial file, so no other tutorial plan may run in parallel. PLAN-tutorial-dims (tools only) may.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (all moved unchanged).
- [x] No new dependency edge violates MAP.md; no include cycle (`tutorial` sits above server/rules/shell/ui and below app; the virtual seam goes).
- [x] Simulation invariants hold (no sim change; the director stays between ticks on the physics thread).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
