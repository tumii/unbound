# PLAN-tutorial-map: the 2D tutorial course, first-launch routing, key-cap HUD

Status: in-progress (coder in fix round 1 2026-09-05 — developer correction + jet-drain stall + two Doxygen gaps; tester done 828be85; PLAN-deployables merged 78f14a6). DEVELOPER CORRECTION 2026-09-05, to apply as the coder's fix round before merge: the ball launcher is SIDEARM-sized (category sidearm, sidearm slot) and is replaced by the pistol once the player reaches the weapon-switch phase; melee is NOT part of the 2D course (introduced only in 3D) — the light ego's loadout through the course is {ball launcher (sidearm) → pistol, chaingun_s} with no melee row, and the switch/boss prompts name those.
Backlog source: docs/backlog/add-tutorial-map.md
Concept sources: csvs/unbound - progression.csv rows "tutorials / idea: since the experience in this game is radically different from a mainstream fps, people need to be guided climbing the learning cliff", "core tutorials: all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory"; csvs/unbound - movement.csv rows "up, aka. jump: if jetting: jet upwards, if not: jump", "down, aka. ski: if jetting: jet downwards, if not: ski", "jet: use jet (costs energy!)", "remark: jets are powerful but not overly economic, meaning you have to use terrain for good speeds/heights"; csvs/unbound - gameplay.csv rows "respawn (k-out): there is a bind for suiciding and respawning", "regeneration / middle ground: players will have a (small amount of) regenerating ""shield"" as well as ""hitpoints"", which do not regenerate"; csvs/unbound - gunplay.csv rows "off-hand reload: weapons you are not currently holding are reloaded at half-speed", "time-to-switch-weapons: really short"; csvs/unbound - hud.csv row "modability: almost all elements can be activated/deactivated, positioned, scaled"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Developer decisions (2026-09-04): destructible blocks are the new deployable entity (PLAN-deployables); this plan covers the 2D course through the heavy boss and the view-switch step plus first-launch routing; the tutorial runs on the player's own active bindings (key caps and prompts read the bound names; locked phases mask actions programmatically); completing the last step unlocks free play, writes `tutorial_completed = 1` and keeps the session running. The key-configuration walkthrough, the 3D parcours and the exit zone are a follow-up plan from a later backlog draft.

Draft lines this plan implements, verbatim: "at first launch, the player should always go to tutorial. web based browser will later still have the start tutorial button (play is grayed out until first launch)"; "game will launch in 2d mode and prompt the player to use the movement keys => we will need a rendition of the movement keys in the gui (left, down, right and up (in the row above, centered), where each key has the currently bound key (from config) as symbol at its lower left edge)"; "Tasks are drawn as checklist and marked once done (checkmark, text green)"; the eleven "Prompt/Next/After" step lines; "make sure simple sliding does not suffice and simply jetting up from the valley is also not possible"; "if a player falls down the initial ramp into the valley, they are told to press k to respawn on top of the building. After that, the respawn point is always the start of their section."

One deliberate deviation: the draft says "press z, 3d side view, then X - he now is in 3d 3rd person, told to press x again, 3s 1st person". KEYS.md/STATUS "Views, toggles" bind it the other way round — **X** cycles the side views (2D → 3D side), **Z** toggles third ↔ first person. The three view steps below teach the keys as they are bound: X (3D side view), Z (third person), Z (first person).

## Goal

A fresh install boots straight into a guided 2D course that teaches move, jump, ski, jet, the ski-kicker-jet chain, aiming, shields vs hitpoints, passive reload and weapon switching against destructible blocks and a scripted heavy, then hands the player the 3D views — with a checklist HUD whose key caps show the player's real bindings. PLAN-ship-v0 gates the ship on it (row 5); progression.csv calls the core tutorials "kind-of obligatory", which is why the browser panel greys out Play until it has been completed once.

## Scope

- In:
  - `maps/tutorial_source/` (generator + manifest + PNG), `maps/tutorial.fpsmap` build product, and `physics/tutorial_course.hpp` — the one table of every course coordinate, pinned against the baked map by a test.
  - `WeaponType::k_ball_launcher` (sidearm, fires `k_test_ball`).
  - `GameServer::setAgentWeapons` (in-place loadout grant).
  - `app/tutorial_director` — the phase machine driven from the local physics thread: spawns the ego and the blocks, grants weapons, respawns at section starts, spawns and drives the boss, publishes the checklist view. `app/tutorial_boss` (pure boss input script), `app/tutorial_input` (pure action gating), `ui/tutorial_view` (the view data + placeholder substitution).
  - HUD: `render:keycaps` (one key-cap drawer), `keymap` element `set=free|slice` + bound-name labels, `HudKeyLabels`, `drawTutorialPanel`.
  - First-launch routing: `player` domain `tutorial_completed`, `--tutorial`, the panel's "Start tutorial" button and greyed Play buttons, the completion write.
  - `main.cpp` tutorial gates (no map screen, no funnel, K = suicide only, X/Z gated).
- Out (non-goals and follow-ups):
  - Key-configuration walkthrough, 3D parcours, exit zone, "attach" teaching, melee/grenade mentions (follow-up plan; the draft's 3D half).
  - Block/boss visuals beyond what PLAN-deployables and the suit capsules give; sounds or voice-over; localisation.
  - A name/uid first-launch prompt (ISSUES "No first-launch setup flow" stays open; this plan is the tutorial half of it).
  - Hosted/joined tutorial (`--tutorial` is local play only).
  - Making F1–F9/N/M/Tab bindable (ISSUES "Not every key is configurable").
  - Tuning constants in `weapon_table.hpp` beyond the one new row.

## Current state

- Local play: `app/session.hpp` `runPhysicsThread(...)` builds the world with `makeWorld(initial_state, slice, map, rng, bots, bot_team)`, `assignSpectator`s the ego before the first tick, rebuilds the WHOLE world on every `RespawnRequest` (session.cpp ~880–915), applies `ConstraintRequest`/`SuicideRequest`/`TeamRequest` at the loop top, feeds the ego's latched `PlayerInputState` to `GameServer::setInput`/`queueInput`, ticks, publishes via `publishWorld`. `k_simulated_ping_ms = 60` → the render side is a predicting `GameClient` over `LoopbackLink` (server-side changes reach the screen through snapshots).
- `main.cpp`: join funnel (`ui/join_flow.hpp`, `JoinFunnel`, `canRequestSpawn`), `app_mode` starts at `k_birds_eye_select_spawn`, a body arriving without a local pick flips it to `k_playing` (~1860–1870), a bodiless non-watching ego reopens the picker (~1872–1879); K = `respawnKeyReopen` + `SuicideRequest` (~1401–1407); M = `mapKeyReopen`; F1–F8 / 1–9 / N funnel and loadout keys; X/Z view keys (~1450–1530, gated on `supportsMouselook`, publish `ConstraintRequest`); `apply_bindings` (~380–400) resolves bindings; `sampleActions` → `KeyMapper::map` each frame; `HudState` filled per frame (`keys`, `weapon_keys` via `app::hudWeaponKeyLabels`); config saved by `config_menu.cpp`'s file-local `saveDomainAs`.
- `render/hud.cpp` `drawKeymapElement(rect, e, HudKeyLevels)`: eight fixed caps "W A S D / JUMP SKI JET ATT", 4×2 grid, no bound-name labels; `render/hud_layout.hpp` grammar (`keys=` generic bool, `minimap`-only tokens as the precedent for type-specific tokens); `render/view_state.hpp` `HudKeyLevels`, `HudWeaponKeyLabels`, `HudState`; `render/hud_common.hpp` (`drawJoinPrompt`, `drawMatchHud` — the ImGui overlays main.cpp submits for both backends).
- `physics/weapon_table.hpp`: 16 rows, declaration order = wire index, `k_weapon_type_count = 16`; `weaponConfigToken`; `physics/loadout.hpp` `nthWeaponSlot`, `defaultSpawnSlot`, `validateLoadout`; `physics/projectile_properties.hpp` `k_test_ball` (150 mm, 5 kg, restitution 0.9, bounces, no explosion, lifetime 3 s).
- `server/game_server.hpp`: `resetAgent(id, state)` adds-or-overwrites (no-op while spectating), `assignTeam`, `killAgent`, `setInput`, `events()`, `state()`; after PLAN-deployables `addDeployable`.
- Suits (`physics/suit.hpp`): light 100 kg, run 10 m/s, jump impulse 4.5 m/s (≈1 m), ski min speed 8 m/s, energy 1000 draining 1000/s while jetting (≈1 s of jet), regen 500/s; thrust 1950 N per pair → net ≈ +9.7 m/s² for a light; heavy 700 kg, 8 thrusters, energy 4000.
- `world/map_compile_lib.hpp` manifest schema: `structures[] {kind box|wedge, center_mm, half_mm, yaw_deg, ground_relative}`, `spawn_zones`, `objectives`; `maps/cave_source/gen_cave.py` / `maps/testbed_source/gen_testbed.py` are the generator pattern (stdlib PNG writer); `world/cave_map_test.cc` the baked-fixture test pattern; `physics/cave_sim_test.cc` the sim-on-baked-map pattern.
- `serve/config_server.cpp`: Play tab buttons `start('local'|'host')`/`startConnect()`, `parseStartAction` (~1324), `StartAction::Mode`; `app/launch.cpp` maps modes to argv; `app/cli_args.hpp` `NetConfig`.
- `config/game_config_fields.cpp` `player` domain: `player_name`, `player_color`, `effect_color`, `player_uid`; `configs/default.player.cfg`; `config/default_config_files_test` pins completeness.
- ISSUES.md "Tutorial 'mission' map" (placeholder — closed by this plan), "No first-launch setup flow" (narrowed by this plan), "Not every key is configurable" (untouched). PLAN-ship-v0 row 5.

## Design

### The course (`physics/tutorial_course.hpp`, target `physics:tutorial_course`, data leaf, deps `physics:types` only — it names `WeaponType`, `Loadout`, `DeployableState`, so it cannot live in `world/` without a `world -> physics` cycle; the world-side map test depends on it, `world:world` does not)

World frame: map 420 m × 80 m (211 × 41 cells of 2 m), centred on (0, 0); the course runs along +x at y = 0 (the default `Slice{}`); the terrain profile is extruded along y. All numbers in world mm. Heights are absolute z (ground z is 20 m at the start so valleys can go to 0 without negative heights).

Terrain profile z(x), linear between knots (metres): x ≤ −150: 20 · −120: 12 · −90: 12 · −70: 18 · −32: 18 · −30: 24 · −24: 24 · 6: 6 · 16: 6 · 18: 0 · 50: 0 · 54: 14 · x ≥ 54: 14. (Slope −150→−120 is 15°: a light skis it at ≈12 m/s > the 8 m/s ski gate; the ramp −24→6 drops 18 m at ≈31°, giving ≈17–18 m/s at the kicker; the far wall 50→54 rises 14 m over two cells.)

Structures (manifest `structures[]`, absolute z, yaw 0, every `half_mm.y = 40000` so each is a full-depth slab):

| name | kind | center_mm | half_mm | purpose |
|---|---|---|---|---|
| step | box | (−164000, 0, 20400) | (1000, 40000, 400) | the 0.8 m step before the slope (jump ≈1 m) |
| building | box | (−40000, 0, 21000) | (10000, 40000, 3000) | straight wall, roof at z 24 = the plateau |
| kicker | wedge | (10000, 0, 8000) | (4000, 40000, 2000) | top rises 6 → 10 m over x 6 → 14 (26.6°), lip at (14, 10) |
| corridor roof | box | (84000, 0, 17200) | (16000, 40000, 1000) | bottom z 16.2 over x 68..100: a 2.2 m corridor over the blocks (block top 16 → 0.2 m gap, impassable) |
| corridor barrier | box | (99000, 0, 39100) | (1000, 40000, 20900) | x 98..100, z 18.2..60: the only way into the arena is under the roof |
| arena roof | box | (140000, 0, 35000) | (40000, 40000, 1000) | the "cave" ceiling, bottom z 34 over x 100..180 |
| arena wall | box | (182000, 0, 24000) | (2000, 40000, 10000) | the right wall, z 14..34 |

Deployables (placed by the director on its first tick; `half_extents (1000, 40000, 1000)`, `center.z 15000`, yaw 0, team 0, owner 0):

| id (in placement order) | x_mm | hitpoints / max | shield / max |
|---|---|---|---|
| blocks 1–3 | 74000, 78000, 82000 | 1 / 1 | 0 / 0 |
| shielded 1–2 | 92000, 96000 | 60 / 60 | 500 / 500 |

(60 hp so the hitpoint bar visibly drops and stays; two chaingun S hits or one disc.)

```cpp
namespace unbound::tutorial {

/// \brief The course's phases, in play order. The checklist shows one task per phase.
enum class Phase : std::uint8_t {
    k_move, k_jump, k_step, k_ski, k_bowl_exit, k_building, k_gap, k_fire, k_blocks,
    k_shielded, k_switch, k_lessons, k_boss, k_view_3d, k_view_third, k_view_first, k_done,
};
inline constexpr std::size_t k_phase_count = 17;

/// \brief Where the ego (re)spawns while `phase` is active: the start of the phase's section.
/// \detail k_move..k_step: -190000; k_ski, k_bowl_exit: -150000; k_building: -70000; k_gap:
///   -40000 (the building roof -- spawnSurfaceHeight resolves the roof top); k_fire..k_lessons:
///   58000; k_boss..k_done: 106000. y is always 0. Pure.
[[nodiscard]] constexpr double sectionSpawnXmm(Phase phase);

/// \brief The ego's inventory while `phase` is active (light suit).
/// \detail k_move..k_gap: {melee, none, none, none, none}; k_fire..k_shielded: {melee,
///   ball_launcher, none, none, none}; k_switch..k_done: {melee, ball_launcher, chaingun_s,
///   disc_launcher_m, none}. Every one satisfies validateLoadout for SuitType::k_light. Pure.
[[nodiscard]] constexpr std::array<WeaponType, k_inventory_slot_count> weaponsForPhase(Phase phase);

/// \brief The equipped slot a grant or spawn selects for `phase`: 1 (sidearm) from k_fire on,
///   0 (melee) before.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase);

inline constexpr std::uint64_t k_boss_agent_id = 100;
inline constexpr double k_boss_x_mm = 172000.0;
inline constexpr double k_arena_entry_x_mm = 110000.0;
inline constexpr double k_far_shore_x_mm = 55000.0;
inline constexpr double k_roof_x_min_mm = -50000.0;
inline constexpr double k_roof_x_max_mm = -30000.0;
inline constexpr double k_valley_x_min_mm = 18000.0;
inline constexpr double k_valley_x_max_mm = 50000.0;
inline constexpr double k_slope_x_mm = -150000.0;
inline constexpr double k_bowl_exit_x_mm = -70000.0;
inline constexpr double k_move_left_x_mm = -195000.0;
inline constexpr double k_move_right_x_mm = -185000.0;
inline constexpr std::array<double, 3> k_block_x_mm = {74000.0, 78000.0, 82000.0};
inline constexpr std::array<double, 2> k_shielded_block_x_mm = {92000.0, 96000.0};
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
inline constexpr std::int32_t k_shielded_damage_to_advance = 100;
inline constexpr std::int32_t k_ski_ticks_to_advance = 100;
inline constexpr std::int32_t k_valley_stuck_ticks = 100;

/// \brief The boss's loadout: heavy, {melee, shotgun, grenade_launcher_s, disc_launcher_m, mortar}
///   (the draft's "mortar, medium disc, light grenade, shotgun"). Satisfies validateLoadout.
[[nodiscard]] constexpr Loadout bossLoadout();

/// \brief The five blocks in placement order (the table above), as DeployableState values with
///   `id == 0` (GameServer::addDeployable mints the ids).
[[nodiscard]] std::array<DeployableState, 5> courseDeployables();

}  // namespace unbound::tutorial
```

### Map generator (`maps/tutorial_source/gen_tutorial.py`)

Pattern of `gen_testbed.py`: stdlib only, writes `tutorial_layer0.png` (16-bit, `z_step_mm 1`, `z_zero_mm 0`, sample = z_mm) and `tutorial.json` (`name tutorial`, `cell_size_mm 2000`, one layer, the seven structures, no regions, one unbound circular spawn zone at (−190000, 0) radius 6000 — so the ordinary spawn picker, if ever used on this map, lands at the start —, no objectives, no skybox). Named constants at the top: `RAMP_TOP_Z_M = 24`, `RAMP_END_X_M = 6`, `KICKER_RISE_M = 4`, `VALLEY_FLOOR_Z_M = 0`, `SHORE_X_M = 54`, `SHORE_Z_M = 14` — the four knobs the gap tests below may force the coder to retune; any retune must be mirrored in `tutorial_course.hpp`'s constants and the map test keeps the two honest. `maps/BUILD.bazel`: `tutorial_fpsmap_gen` genrule + public `tutorial_fpsmap` filegroup (the `cave` pattern); `maps/tutorial_source/` is checked in.

### The ball launcher (`physics/weapon_table.hpp`)

New row after `k_thumper` (sidearm group): `{k_ball_launcher, "Ball Launcher", SlotCategory::k_sidearm, ProjectileKind::k_test_ball, 1'000'000'000 * ns, 30'000.0, false, 100, 1, 20.0}` — 1 s cooldown and 30 m/s so a ball drops ≈0.5 m over the 8 m to the first block (engineering choice: a slow, visible, bouncy teaching projectile; `flat_hit_damage 20` so a ball takes a visible bite out of a 500 shield without out-racing the regen gate on its own). `k_weapon_type_count = 17`, config token `"ball_launcher"`; every `switch (WeaponType)` gains a case (`-Wswitch` finds them: `weapon_shape.hpp` box half extents/mounts = the thumper's, `render/visuals.hpp` `weaponColor` = `{0.9f, 0.85f, 0.4f, 1.0f}`, `app/loadout_config.cpp` choices come from the table). Wire index shift → `sync/serialization.cpp` `k_format_version` 11 → 12 (after PLAN-deployables' bump).

### Server (`server/game_server.hpp`)

```cpp
/// \brief Replaces a living agent's inventory in place -- `weapons`, `current_slot`, and every
///   `slot_cooldown_remaining` zeroed -- leaving position, velocity, energy, armor and shield
///   untouched. The tutorial's weapon grants.
/// \pre Between ticks. `validateLoadout(Loadout{that agent's suit_type, weapons})` holds and
///   `weapons[current_slot] != WeaponType::k_none`; a violation returns false and changes nothing.
/// \detail Returns false when `agent_id` has no body. The change reaches a predicting client on
///   its next snapshot like any authoritative overwrite.
[[nodiscard]] bool setAgentWeapons(std::uint64_t agent_id,
                                   std::array<WeaponType, k_inventory_slot_count> const& weapons,
                                   std::uint8_t current_slot);
```

### View data (`ui/tutorial_view.hpp`, target `ui:tutorial_view`, deps none)

```cpp
namespace unbound::ui {

/// \brief Which actions the tutorial lets through right now (app/tutorial_input.hpp applies it).
struct TutorialGates {
    bool move = false;
    bool jump = false;
    bool ski = false;
    bool jet = false;
    bool fire = false;
    bool weapon_select = false;
    bool view_toggle = false;
};

/// \brief A key cap the panel draws under the prompt; the app resolves each to a bound name.
enum class TutorialCap : std::uint8_t {
    k_left, k_right, k_up, k_down, k_jet, k_fire, k_slot_2, k_slot_3, k_respawn, k_side_view,
    k_toggle_view,
};

/// \brief One checklist row.
struct TutorialTask {
    std::string text;
    bool done = false;
    bool active = false;
};

/// \brief Everything the shell shows for the tutorial this frame. Published by the director,
///   read by main.cpp.
/// \detail `message`/`hint`/`tasks[].text` may contain `{left}` `{right}` `{up}` `{down}` `{jet}`
///   `{fire}` `{slot2}` `{slot3}` `{respawn}` `{side_view}` `{toggle_view}` placeholders for
///   substituteKeyNames. `completed` is true from the tick the last phase completed on; `gates`
///   are all true then.
struct TutorialView {
    bool active = false;
    std::vector<TutorialTask> tasks;
    std::string message;
    std::string hint;
    std::vector<TutorialCap> caps;
    TutorialGates gates;
    bool completed = false;
};

/// \brief The bound key names the placeholders resolve to (filled by the app from GameConfig:
///   primary, else secondary, else the empty string).
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot2, slot3, respawn, side_view, toggle_view;
};

/// \brief `text` with every `{placeholder}` replaced by its name from `names`; an unbound name
///   substitutes "(unbound)"; an unknown placeholder is left verbatim. Pure.
[[nodiscard]] std::string substituteKeyNames(std::string_view text, TutorialKeyNames const& names);

/// \brief The name `cap` resolves to in `names` (the same table substituteKeyNames uses). Pure.
[[nodiscard]] std::string_view capKeyName(TutorialCap cap, TutorialKeyNames const& names);

}  // namespace unbound::ui
```

### Phase table (the director's script; `app/tutorial_director.cpp` holds it as one constexpr array)

| phase | task text (checklist) | message (prompt) | caps | gates (cumulative) | completes when |
|---|---|---|---|---|---|
| k_move | "Move left and right" | "Move around with {left} and {right}." | left, right | move | ego x ≤ −195000 seen AND x ≥ −185000 seen (any order) |
| k_jump | "Jump" | "Jump with {up}." | up | + jump | a tick where the ego goes `grounded` → not `grounded` with `velocity.z >= 3000` mm/s (the 4.5 m/s jump impulse; state-based so the local simulated-ping lead cannot skew it) |
| k_step | "Walk to the slope" | "Head right to the slope. There is a step in the way -- jump over it." | right, up | (same) | ego x ≥ −150000 |
| k_ski | "Ski down the slope" | "Hold {down} while going downhill to ski. Try it in the bowl below." | down | + ski | `skiing == true` on 100 (k_ski_ticks_to_advance) ticks, cumulative |
| k_bowl_exit | "Move on to the right" | "Play around as long as you like, then keep going right." | right | (same) | ego x ≥ −70000 |
| k_building | "Jet onto the building" | "That wall is too high to jump. Jump, then hold {jet} to fly up onto the roof." | up, jet | + jet | ego `grounded` with x in [−50000, −30000] |
| k_gap | "Cross the valley" | "Ski down the ramp, take the kicker and hold {jet} at the top to reach the far side. You cannot jet up from the valley floor." | down, jet | (same) | ego `grounded` with x ≥ 55000 and x < 98000 |
| k_fire | "Fire the ball launcher" | "You picked up a ball launcher. Aim with the mouse and fire with {fire}." | fire | + fire | a `FireEvent` with `owner == 0` |
| k_blocks | "Shoot the blocks" | "Blocks are in your way. Shoot them down." | fire | (same) | the three 1-hp deployables' ids all in `deployable_destroyed` (cumulative) |
| k_shielded | "Hit the shielded blocks" | "These blocks have shields. Keep shooting." | fire | (same) | cumulative `DeployableDamageEvent.amount` on the two shielded ids ≥ 100 |
| k_switch | "Switch weapons, destroy them" | "Balls will not cut it. You got a chaingun on {slot2} and a disc launcher on {slot3}. Switch and destroy the shielded blocks." | slot_2, slot_3, fire | + weapon_select | both shielded ids destroyed |
| k_lessons | "Learn: shield and reload" | "Shields regenerate after a few seconds without damage (the bar blinks while it does); hitpoints never come back. Weapons you are not holding reload at half speed -- switching is instant, so keep both loaded. Go right when ready." | right | (same) | ego x ≥ 110000 |
| k_boss | "Defeat the heavy" | "A heavy armor guards the exit. Take it down to leave the second dimension." | fire, slot_2, slot_3 | (same) | `DeathEvent.victim == k_boss_agent_id` |
| k_view_3d | "Press {side_view}: 3D side view" | "Press {side_view} to see this world in 3D." | side_view | + view_toggle | app state `k_side_3d` |
| k_view_third | "Press {toggle_view}: third person" | "Press {toggle_view} for the third-person view. Look around with the mouse." | toggle_view | (same) | app state `k_third` |
| k_view_first | "Press {toggle_view}: first person" | "Press {toggle_view} again for first person." | toggle_view | (same) | app state `k_first` |
| k_done | — | "Part 1 complete -- free play is unlocked. Explore, or press Escape for the menu." | (none) | all | never (terminal) |

Hint line: from k_gap on, `hint = "Stuck? {respawn} restarts the section."`; during k_gap it becomes `"You are in the valley. Press {respawn} to respawn on the roof."` after the ego has been `grounded` with x in [18000, 50000] for 100 consecutive ticks (`k_valley_stuck_ticks`); caps then also include `k_respawn`. Before k_gap the hint is empty and K is not mentioned (it still works).

Director side effects, by transition:
- First `beforeTick` ever: `server.assignTeam(0, 0)` (the local ego joined as a spectator), `server.resetAgent(0, spawn(k_move))`, `server.addDeployable` × 5 in `courseDeployables()` order (ids remembered; the first three are "blocks", the last two "shielded").
- Entering k_fire and k_switch: `server.setAgentWeapons(0, weaponsForPhase(phase), spawnSlotForPhase(phase))`.
- Entering k_boss (i.e. k_lessons completes): `server.resetAgent(k_boss_agent_id, boss spawn)` — `makeSpawnState`-equivalent at (172000, 0) with `bossLoadout()`, `team_id 0`, `agent_id 100`. From then on every `beforeTick` feeds `server.setInput(k_boss_agent_id, bossInput(boss state, ego position if it has a body, now, &script))` while the boss has a body.
- Ego death (the ego id absent from `server.state().agents` after a tick in which it was present, or a `DeathEvent.victim == 0`): after `respawn_delay_s * 100` ticks, `server.resetAgent(0, spawn(current phase))` with `weaponsForPhase`/`spawnSlotForPhase`. The spawn state is `makeSpawnState(map, x, 0, Loadout{k_light, weaponsForPhase(phase)})` — `app:tutorial` depends on `app:session` for it.
- k_view_first completing: `completed = true`, phase → k_done, all gates true.
Phases never regress. A deployable destroyed "early" (a ball fired at a shielded block before k_shielded) still counts — completion checks are cumulative over events since the first tick.

### Director API (`app/tutorial_director.hpp`, target `app:tutorial`, deps `app:session`, `server:game_server`, `physics:types`, `physics:tutorial_course`, `ui:tutorial_view`, `world`)

```cpp
namespace unbound::app {

/// \brief The view kind the shell is showing, published to the director every frame.
enum class TutorialViewKind : std::uint8_t { k_side_2d, k_side_3d, k_third, k_first };
struct TutorialAppState {
    TutorialViewKind view = TutorialViewKind::k_side_2d;
};

/// \brief The tutorial's phase machine, run by the local physics thread between ticks.
/// \detail Owns the phase, the completion counters (blocks destroyed, damage to shielded blocks,
///   ski ticks, valley ticks, respawn countdown), the boss script state and the deployable ids
///   it placed. Deterministic given the server's state and the inputs it is shown; reads no
///   clock, no config, no devices.
class TutorialDirector {
   public:
    /// \pre `map` outlives the director; `respawn_delay_s >= 0`.
    TutorialDirector(GameMap const* map, double respawn_delay_s);

    /// \brief Runs BEFORE `server.tick()`: first call spawns the ego (assignTeam 0 + resetAgent at
    ///   the k_move section) and the five course deployables; every call applies a pending
    ///   weapon grant, respawns a dead ego once the delay has elapsed, spawns the boss on the
    ///   k_boss entry, and feeds the boss its scripted input.
    /// \pre Called between ticks (GameServer::setConstraint's discipline), exactly once per
    ///   tick, before afterTick for that tick.
    void beforeTick(GameServer& server, TutorialAppState const& app_state);

    /// \brief Runs AFTER `server.tick()`: evaluates the active phase's completion rule (phase
    ///   table) against `server.state()` (this tick's and the previous tick's ego state, for
    ///   the grounded-transition rules), `events` and the `app_state` given to the preceding
    ///   beforeTick, advances at most one phase per tick, and refreshes view().
    /// \pre Exactly once per tick, after that tick's beforeTick.
    void afterTick(GameServer const& server, WorldStepEvents const& events);

    /// \brief The checklist/prompt/gates for the shell, as of the last afterTick (or the initial
    ///   k_move view before any tick).
    [[nodiscard]] ui::TutorialView const& view() const;
    [[nodiscard]] tutorial::Phase phase() const;
    /// \brief The ids addDeployable returned, in courseDeployables() order (empty before the
    ///   first beforeTick).
    [[nodiscard]] std::span<std::uint64_t const> deployableIds() const;
};

/// \brief The three channels the local physics thread needs when a tutorial runs: null
///   `director` means no tutorial (the other two are then ignored).
struct TutorialChannels {
    TutorialDirector* director = nullptr;
    SnapshotBuffer<TutorialAppState>* app_in = nullptr;
    SnapshotBuffer<ui::TutorialView>* view_out = nullptr;
};

}  // namespace unbound::app
```
`runPhysicsThread` gains a trailing `TutorialChannels tutorial` parameter (default `{}`): at the loop top, after the constraint/team/suicide requests and BEFORE the ego input is applied, `if (tutorial.director) director->beforeTick(server, tutorial.app_in->read())`; after `server.tick()`: `director->afterTick(server, server.events()); tutorial.view_out->publish(director->view())`. The `RespawnRequest` branch is unchanged (main.cpp never publishes one in tutorial mode). `runHostThread`/`runClientThread`/`runDedicatedServer` are untouched.

### Boss script (`app/tutorial_boss.hpp`, target `app:tutorial_boss`, deps `physics:types`, `core`; pure)

```cpp
namespace unbound::app {

enum class BossStage : std::uint8_t { k_launch, k_fall, k_volley };

/// \brief The script's own memory between ticks.
struct BossScript {
    BossStage stage = BossStage::k_launch;
    std::int32_t stage_ticks = 0;
    std::uint8_t shot = 0;
    std::int32_t wait_ticks = 0;
};

inline constexpr std::int32_t k_boss_launch_ticks = 300;      // 3 s of jet: a heavy climbs ~6 m
inline constexpr std::int32_t k_boss_settle_ticks = 20;       // after landing, before the first shot
inline constexpr std::int32_t k_boss_volley_gap_ticks = 30;   // added to each weapon's own cooldown
/// \brief InventorySlot indices fired in order: large (mortar), medium (disc M), small (grenade
///   S), sidearm (shotgun) -- the draft's "mortar, medium disc, light grenade, shotgun repeat".
inline constexpr std::array<std::uint8_t, 4> k_boss_volley_slots = {4, 3, 2, 1};

/// \brief One tick of the heavy's input: launch (jump on the first launch tick, then jet up for
///   k_boss_launch_ticks), fall (no keys until `boss.grounded`), volley (four shots in
///   k_boss_volley_slots order: `desired_slot` set every tick, `fire_pressed`/`fire_held` for
///   exactly one tick once `wait_ticks` reaches 0, then wait = that weapon's fire_cooldown in
///   ticks + k_boss_volley_gap_ticks; the first shot waits k_boss_settle_ticks), then launch
///   again.
/// \pre `script` non-null; `boss.weapons` is bossLoadout()'s (every volley slot occupied).
/// \detail Aim: `aim_target` = `*target` when given, else 100 m to the boss's -x; `view_yaw` =
///   yawToQuantum(atan2 of the horizontal aim delta), `view_pitch` 0, `timestamp` = `now`.
///   Never moves left/right, never skis, never throws or melees. Deterministic: the same
///   (boss, target, now, *script) sequence gives the same inputs and script states.
[[nodiscard]] PlayerInputState bossInput(PlayerState const& boss,
                                         std::optional<Vec3Point<ExactLength>> const& target,
                                         TickPoint now, BossScript* script);

}  // namespace unbound::app
```

### Action gating (`app/tutorial_input.hpp`, target `app:tutorial_input`, deps `input:keymap`, `ui:tutorial_view`; pure)

```cpp
/// \brief `levels` with every action the gates do not allow set to false.
/// \detail move gates k_move_left/right/forward/back; jump gates k_up, k_jump, k_up_jump,
///   k_up_jump_jet; ski gates k_down, k_ski, k_ski_down; jet gates k_jet (and k_up_jump_jet
///   needs BOTH jump and jet); fire gates k_fire; weapon_select gates k_weapon_slot_1..4,
///   k_weapon_slot_melee, k_weapon_slot_arm, k_weapon_next/prev/last. k_throw, k_melee_attack
///   and k_attach are always false while `!completed`. The k_fov_* levels pass through
///   untouched. `completed == true` returns `levels` unchanged. Pure.
[[nodiscard]] ActionLevels applyTutorialGates(ActionLevels levels, ui::TutorialGates const& gates,
                                              bool completed);
```

### Key caps and the checklist panel

`render/keycaps.hpp` (target `render:keycaps`, deps `render:api`, `@imgui`):

```cpp
namespace unbound::render {

/// \brief One drawn key cap: the action label (centred), the bound key's name (lower-left,
///   small), its lit state and its grid cell.
struct Keycap {
    std::string_view label;
    std::string_view key_name;
    bool lit = false;
    int col = 0;
    int row = 0;
};

/// \brief Draws `caps` as `cap_px` squares on a grid whose (0, 0) cell's top-left is `origin`,
///   `gap_px` between cells; a lit cap fills `lit_color` with dark text, an unlit one dark grey
///   with light text; `key_name` is drawn at 9 px in the cap's lower-left corner when
///   `show_key_names` and non-empty, the label at 12 px centred.
/// \pre `cap_px > 0`; `draw_list` non-null.
void drawKeycaps(ImDrawList* draw_list, ImVec2 origin, float cap_px, float gap_px,
                 std::span<Keycap const> caps, bool show_key_names, ImU32 lit_color);

/// \brief The cap list for a `keymap` element's set. Pure.
/// \detail k_free: today's eight caps, 4 columns x 2 rows: W A S D / JUMP SKI JET ATT with
///   labels from `labels.move_forward/move_left/move_back/move_right/jump/ski/jet/attach`.
///   k_slice: an inverted T plus jet -- UP at (1, 0); LEFT (0, 1), DOWN (1, 1), RIGHT (2, 1);
///   JET (3, 1); labels from `labels.jump/move_left/ski/move_right/jet`. Lit from `levels`.
[[nodiscard]] std::vector<Keycap> keymapCaps(HudKeySet set, HudKeyLevels const& levels,
                                             HudKeyLabels const& labels);

/// \brief Grid columns x rows a set occupies (k_free 4x2, k_slice 4x2). Pure.
[[nodiscard]] constexpr std::pair<int, int> keymapGrid(HudKeySet set);

}  // namespace unbound::render
```

`render/view_state.hpp`: `HudKeyLabels { std::string move_left, move_right, move_forward, move_back, jump, ski, jet, attach, fire; }` and `HudState::key_labels`. `render/hud_layout.hpp`: `enum class HudKeySet : std::uint8_t { k_free, k_slice };`, `HudElement::keyset` (default `k_free`), token `set=free|slice` accepted only when the line's type is `keymap` (else the ordinary "unknown key" error; a bad value is the error "set must be free or slice"), serialized only when `k_slice`; the existing generic `keys=` bool now also governs the keymap element's key-name labels (default true). `render/hud.cpp` `drawKeymapElement(rect, e, levels, labels)`: `cap_px = min(rect.w / cols, rect.h / rows) - gap`, `drawKeycaps(..., keymapCaps(e.keyset, ...), e.keys, colorU32(e.color))`; `render:hud` gains dep `render:keycaps`. `app/hud_weapon_keys.hpp` gains `[[nodiscard]] HudKeyLabels hudKeyLabels(GameConfig const&)` (primary, else secondary; `jump` = `bind_up_jump` else `bind_jump`; `ski` = `bind_ski_down` else `bind_ski`; the header comment widens to "key-label bridges") and `[[nodiscard]] ui::TutorialKeyNames tutorialKeyNames(GameConfig const&)` (`slot2/slot3` = `bind_weapon_slot_2/3`, `respawn` = `bind_respawn`, `side_view` = `bind_toggle_slice_view`, `toggle_view` = `bind_toggle_view`).

`render/hud_common.hpp` (target gains deps `render:keycaps`, `ui:tutorial_view`):

```cpp
/// \brief Draws the tutorial checklist panel: title, one row per task (`[x]` green #5AD25A
///   text for done, `[>]` white for active, `[ ]` grey #8C8C8C for upcoming), the prompt
///   (wrapped) and the hint, then `view.caps` as key caps (labels per TutorialCap: LEFT RIGHT UP
///   DOWN JET FIRE "2" "3" K-cap "RESPAWN", "SIDE", "VIEW"; key names via capKeyName;
///   `caps_lit[i]` lights cap i).
/// \pre `caps_lit.size() == view.caps.size()`; `window_width > 0`.
/// \detail Fixed at the right edge: width 360 px, x = window_width - 376, y = 212 (below the
///   default 180 px minimap), background #000000A0, title 20 px, rows 16 px on a 22 px pitch,
///   prompt 16 px wrapped to the width, caps 40 px with a 4 px gap, 12 px padding. Every
///   placeholder in the texts is already substituted by the caller. `view.active == false`
///   draws nothing. Takes no input (a NoInputs foreground draw), like drawJoinPrompt.
void drawTutorialPanel(ui::TutorialView const& view, std::span<bool const> caps_lit,
                       ui::TutorialKeyNames const& names, int window_width, int window_height);
```

### First-launch routing

- `config/game_config.hpp` `int tutorial_completed = 0;` — `player` domain, `IntField` 0..1, key `tutorial_completed`; `configs/default.player.cfg` gains `tutorial_completed = 0` (regenerate the pinned file for `default_config_files_test`).
- `app/cli_args.hpp` `NetConfig::tutorial` (bool, `--tutorial`). `main.cpp`: `tutorial_active = net.mode == NetMode::k_local && !net.configure_first && (net.tutorial || config.tutorial_completed == 0)`; `--tutorial` with any other mode prints `[tutorial] --tutorial needs local play -- ignored` and is ignored. When active: `map_path = resolveRuntimePath("maps/tutorial.fpsmap")`, `render3d = false`, `mode_rules = rulesFor(ModeKind::k_roam)`, bots 0, and `[tutorial] first launch -- starting the tutorial (set tutorial_completed = 1 in your player config to skip)` printed.
- `serve/config_server.hpp` `StartAction::Mode::k_tutorial` (`parseStartAction("tutorial")`); `app/launch.cpp` → `--tutorial`. Page: a `<button class="action" onclick="start('tutorial')">Start tutorial</button>` first on the Play tab; the three Play buttons get `disabled` and a dim note "finish the tutorial to unlock (player tab: tutorial_completed)" whenever the player form's `tutorial_completed` field reads `0` — evaluated after the form renders and on every change of that field.
- Completion write: `app/config_menu.hpp` exports `void saveConfigDomain(std::string const& config_dir, ConfigSection domain, std::string const& name, GameConfig const& config);` (today's file-local `saveDomainAs`). On the first frame `view.completed` is seen, main.cpp sets `config.tutorial_completed = 1` and calls it for `ConfigSection::k_player` with the name `readActiveSelection(config_dir)[k_player]` (or `"default"` when absent), then prints `[tutorial] complete -- free play unlocked`.

### main.cpp in tutorial mode (every gate keyed on `tutorial_active`)

1. Owns `TutorialDirector director(&map, config.respawn_delay_s)`, `SnapshotBuffer<TutorialAppState> tutorial_app_buffer`, `SnapshotBuffer<ui::TutorialView> tutorial_view_buffer`; passes `TutorialChannels{&director, &tutorial_app_buffer, &tutorial_view_buffer}` to `runPhysicsThread`.
2. Never publishes a `RespawnRequest`; `app_mode` is forced to `k_playing` every frame (no picker on death, no funnel prompt, no spawn dialogs, no map screen); F1–F8, the map-screen 1–9, N and M key handlers return early; K publishes only the `SuicideRequest` (no `reopen_funnel_screen`); Escape (menu), Tab (scoreboard), chat and screenshot keys work as usual.
3. X and Z handlers return early unless `view.gates.view_toggle || view.completed`.
4. `levels = applyTutorialGates(sampleActions(bindings, notches), view.gates, view.completed)` before `KeyMapper::map`.
5. Publishes `TutorialAppState{kind}` every frame: `k_side_2d` when `!render3d`, else `k_side_3d`/`k_third`/`k_first` from `view_mode`.
6. Reads the view each frame; substitutes key names (`tutorialKeyNames(config)`, recomputed with `apply_bindings`); computes `caps_lit` from the same `ActionLevels` (left/right/up/down/jet/fire/slot2/slot3 from their actions; respawn/side_view/toggle_view from the raw key state of their bindings); calls `drawTutorialPanel` with the other shell overlays (both backends).
7. `HudState::key_labels = hudKeyLabels(config)` (tutorial or not — the keymap element's labels are a general feature).
8. Completion write (above), once.

### Numbers

| number | value | source |
|---|---|---|
| map | 211 × 41 cells, 2 m | engineering: 420 m course + 80 m depth for the follow-up 3D part |
| profile knots, structures, blocks | tables above | engineering choices derived from the suit numbers (`suit.hpp`): a light jumps ≈1 m (step 0.8), jets ≈1 s (roof 6 m above ground needs jump + jet), reaches ≈17–18 m/s after the 18 m ramp (`csvs movement.csv`: "use terrain for good speeds/heights"); the kicker's 26.6° arc peaks ≈2.9 m above the lip without jet (shore is 4 m above → falls short), crosses with jet; from the valley floor 14 m up is beyond a full tank |
| shielded block 60 hp, 100 damage to advance | engineering: visible bar drop; "did some damage" | draft |
| ski ticks 100, valley stuck ticks 100 | 1 s each, engineering | — |
| boss 300/20/30 ticks, volley order | draft's sequence; heavy energy 4000 at 1000/s allows 3 s | armors.csv energy/regen |
| ball launcher 1 s, 30 m/s, flat 20 | engineering, see above | — |
| panel geometry, colours | engineering | hud.csv "positioned, scaled" applies later; fixed for now |
| `k_boss_agent_id` 100 | engineering: above any bot id `spawnBots` mints (1..N) | — |

## Acceptance criteria

- `bazel build //maps:all` produces `tutorial.fpsmap`; `world/tutorial_map_test` passes: every `sectionSpawnXmm` stands on the expected surface (−190000: 20 m, −150000: 20 m, −70000: 18 m, −40000: 24 m roof, 58000: 14 m, 106000: 14 m via `spawnSurfaceHeight`), the profile knots sample within 1 mm on layer 0, exactly seven structures with the table's centres/half extents/kinds, valley floor 0 at x 30 m, `courseDeployables()` all sit with their bottom face on z 14 m ground.
- `physics/tutorial_course_test` passes: (a) ski-only run from x −28 m lands grounded in [18 m, 50 m] and is never grounded at x ≥ 55 m; (b) ski + jet from the lip is grounded at x in [55 m, 98 m) within 15 s; (c) jetting from the valley floor at x 30 m never lifts the capsule centre above 14 m + the light half height; (d) with the five deployables in the world, walking right from x 60 m never passes x 73 m, and never rises above z 16.2 m in the corridor; with the three 1-hp blocks removed it never passes x 91 m.
- `WeaponType::k_ball_launcher` exists with the row above; `weaponFromConfigToken("ball_launcher")` round-trips; format version 12; `validateLoadout` accepts every `weaponsForPhase` and `bossLoadout()`.
- `GameServer::setAgentWeapons` honours its contract (see test contract).
- `TutorialDirector` on the baked map: first `beforeTick` gives the ego a body at (−190 m, 0) on team 0 and five deployables with ids 1..5; scripted world evolution advances each phase exactly per the table; a killed ego reappears at the section spawn after `respawn_delay_s`; k_lessons → k_boss spawns agent 100 at x 172 m with `bossLoadout()`; the boss receives inputs per `bossInput`; boss death completes k_boss; app states k_side_3d / k_third / k_first complete the three view phases; `completed` then true, gates all true.
- `applyTutorialGates` masks exactly per its `\detail`.
- `keymapCaps` produces the two layouts; `parseHudElement("type=keymap anchor=top-left offset=0,0 size=160,80 set=slice")` yields `keyset == k_slice` and serializes back to the same tokens; `set=` on a non-keymap type is an "unknown key" error; `set=diag` is "set must be free or slice".
- `substituteKeyNames("Hold {down} and {jet}", names)` → the bound names; unbound → "(unbound)"; `{nope}` stays.
- `bossInput`: stage sequence and edges per its `\detail`.
- `--tutorial` parses; `parseStartAction("tutorial")` → `k_tutorial`; `launchGameProcess` emits `--tutorial`; `default.player.cfg` carries `tutorial_completed = 0` and the pinned-files test passes.
- A fresh config dir + `./play` (no args) starts on `maps/tutorial.fpsmap` in 2D with the checklist showing; after the last step `tutorial_completed = 1` is on disk and the next `./play` starts free play (playtest).
- `scripts/dependency-graph.sh --check` passes (new edges: `render:hud -> render:keycaps`, `render:hud_common -> render:keycaps`, `render:hud_common -> ui:tutorial_view`, `ui -> nothing new`, `physics:tutorial_course -> physics:types`; app edges are free).
- KEYS.md gains a "Tutorial" note: K = suicide + section respawn, F1–F9/N/M inert, X/Z unlocked by the course.

## Test contract

Do not test: message wording, panel pixels, colours, the generator's PNG bytes, `k_*` tuning values as numbers, ImGui output, the simulated-ping client path.

- `physics/tutorial_course.hpp`: `sectionSpawnXmm` per phase (17 cases collapse to 6 classes); `weaponsForPhase`/`spawnSlotForPhase` per class and `validateLoadout` on each; `bossLoadout` valid; `courseDeployables` count/order/ids-zero/values.
- `world/tutorial_map_test.cc` and `physics/tutorial_course_test.cc`: the acceptance items above; the sim tests build agents with `testing/net_test_util.hpp`'s factories, `WorldState::deployables` from `courseDeployables()` with ids 1..5, and step with `stepWorld` on the loaded map; inputs are scripted per tick. Boundaries: (a) must also assert the run reaches x ≥ 10 m (the lip) so a failure is "fell short", not "never skied".
- `GameServer::setAgentWeapons`: living agent + valid weapons → true, fields replaced, cooldowns zero, position/energy/armor unchanged; `current_slot` naming `k_none` → false, unchanged; `validateLoadout` failure (a large weapon on a light) → false; no body → false; spectator → false.
- `substituteKeyNames`/`capKeyName`: every placeholder once; unbound; unknown; empty text; adjacent placeholders `{left}{right}`.
- `applyTutorialGates`: for each gate flag, one action it allows and one it does not; the always-masked trio; fov pass-through; completed identity; all-false gates → only fov survive.
- `bossInput`: first call → `jump_pressed`, `jet_held`, `thrust_z == 1`; ticks 2..300 → jet, no jump; tick 301 → nothing held, stage k_fall; grounded → k_volley; shot timing: the first `fire_pressed` after `k_boss_settle_ticks`, then exactly one `fire_pressed` per shot, each `desired_slot` per `k_boss_volley_slots`, waits = cooldown ticks + gap; after the fourth → k_launch; aim: target at +x → `view_yaw == 0`, at −x → 32768; no target → the −x fallback; `move_*`, `ski_held`, `throw_held`, `melee_pressed` always false; determinism (two scripts fed the same sequence agree).
- `TutorialDirector` (a `GameServer` on `maps/tutorial.fpsmap`, `data = //maps:tutorial_fpsmap`): the acceptance sequence, driven by teleporting the ego via `resetAgent` between ticks where movement would be slow (the director must not care HOW the ego got there; the jump rule is exercised with a real `jump_pressed` input on the grounded ego), plus: `beforeTick` twice without a tick in between is not required to be safe (documented \pre — not tested); death respawn timing (`respawn_delay_s = 0.5` → body back on the 50th tick after the death tick); valley hint appears after 100 grounded ticks in [18 m, 50 m] and only during k_gap; `view().tasks` has 16 entries (k_done has no row), `done`/`active` flags follow the phase; deployable ids in placement order; early destruction of a shielded block still completes k_switch later.
- `keymapCaps`: cell positions and labels per set; lit follows levels; `keymapGrid`.
- `parseHudElement`/`serializeHudElement`: the `set=` cases above; round trip with `set=slice keys=0`.
- `hudKeyLabels`/`tutorialKeyNames`: primary-then-secondary; composite-then-elemental for jump/ski; all-empty config → all empty.
- `cli_args`: `--tutorial` alone, with `--host` (flag still parsed true; main ignores), unknown flags unchanged. `serve`: `parseStartAction("tutorial")`, `launchGameProcess` argv. Config: `tutorial_completed` parses 0/1, clamps 2 → warn-and-default per the descriptor's rule, serializes in the player domain only.
- Smoke: `TutorialDirector` + `GameServer` + scripted inputs run 60 s of ticks from k_move to k_fire (real movement, no teleports: right/left, jump, walk, ski, bowl exit, roof via jump+jet, the gap via ski+jet) — the same input scripts the physics tests use — and assert the phase reaches k_fire. This is the one test that proves the course is playable by the numbers.

## Playtest steps

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; move `configs/active.cfg` and any personal `*.player.cfg` aside so `default.player.cfg` (with `tutorial_completed = 0`) is what loads; `./play`.

1. **First launch routes to the tutorial.** Expect the 2D side view on a flat start with a checklist panel at the right, "Move left and right" active, LEFT/RIGHT caps with "Left"/"Right" printed in their corners. Wrong: the map/spawn screen, the "CHOOSE YOUR TEAM" prompt, a 3D view.
2. **Locked keys are inert.** Press Up, Down, RMB, LMB before their phase: nothing happens. K, Escape, Tab, PrintScreen work.
3. **Move → jump → step → slope.** Walk 5 m each way (task ticks green), jump (ticks), walk right over the 0.8 m step (a jump is needed; walking into it must not climb it), reach the slope.
4. **Ski.** Hold Down going downhill; the task completes after about a second of actual skiing (the DOWN cap lights while held). Over-corrected: it completes while standing still holding Down.
5. **Building.** Try to jump the wall: impossible. Jump + hold RMB: land on the roof, task completes. The roof must not be reachable by jump alone.
6. **The gap, three ways.** (a) Walk off the ramp without skiing: you fall in the valley; after ~1 s the hint says K respawns on the roof; K puts you on the roof. (b) Ski down, hit the kicker, no jet: you fall short into the valley. (c) Ski, kicker, hold RMB at the lip: you land on the far shore (or the corridor roof top; walking left off it drops you on the shore). If (b) crosses or (c) cannot cross after a few tries, report the numbers you see on the speed bar at the lip.
7. **Blocks.** The prompt names the ball launcher and LMB; fire once (task); three grey blocks under a low roof stop you; one ball each removes them (the 2D quad vanishes). You cannot jump over them or squeeze past.
8. **Shielded blocks.** Two blocks with a blue outline; balls chip the shield bar; after ~100 shield damage the prompt switches to "Balls will not cut it" and names keys 2 and 3; pressing them switches weapons (weapons widget highlights); the blue outline blinks when regen kicks in after 3 s without hits; chaingun/disc destroy both; the hitpoint bar stays down between hits.
9. **Lessons.** Two-sentence prompt about shields/hitpoints and passive reload; walk right into the arena (roof 20 m up, wall at the right).
10. **Boss.** A heavy appears at the right wall, jumps and jets up, falls, then fires mortar → disc → grenade → shotgun at you, repeating. Dying puts you back at the arena entrance after the respawn delay with your weapons; the boss keeps its damage. Killing it completes the task.
11. **Views.** Prompt says press X: the 3D side view appears (2D→3D swap). Then Z: third person with mouselook; Z again: first person. Panel says "Part 1 complete"; the terminal prints the unlock line; `configs/default.player.cfg` now has `tutorial_completed = 1`. Everything (E, F, N, M, all keys) works from here.
12. **Second launch is free play.** `./play` again starts the configured map with the ordinary spawn screen. `./play --tutorial` restarts the tutorial. In `./play --configure`, the Play tab shows "Start tutorial"; with `tutorial_completed` set back to 0 in the player tab the three Play buttons grey out with the note.
13. **Keymap element in free play.** Add `type=keymap name=keys anchor=bottom offset=0,-40 size=180,90 set=slice` to a HUD config: the inverted-T caps with bound names appear and light up with the keys; `keys=0` hides the names; `set=free` shows the WASD set.
14. **3D check of the course** (after step 11, or `render_mode = 3d` with `--tutorial`): blocks are boxes with a translucent blue shell while shielded; the roof/barrier/arena boxes look as the table says.

## Sequencing

Starts after PLAN-deployables merges (shares `main.cpp`, `session.hpp`, `serialization.cpp`'s version constant, `frame_scene`).

1. `physics/weapon_table.hpp` row + every `WeaponType` switch + `k_weapon_type_count` + serialization version 12; tests.
2. `physics/tutorial_course.hpp` (`physics:tutorial_course`) + test; `maps/tutorial_source/` + `maps/BUILD.bazel`; `world/tutorial_map_test.cc`.
3. `physics/tutorial_course_test.cc` — tune `gen_tutorial.py`'s named knobs (and mirror them in the course header) until (a)–(d) pass.
4. `server/game_server` `setAgentWeapons` + test.
5. `ui/tutorial_view` + test; `app/tutorial_input` + test; `app/tutorial_boss` + test.
6. `app/tutorial_director` (+ `TutorialChannels`) + test + smoke; `app/session` `runPhysicsThread` parameter and loop hooks.
7. HUD: `render:keycaps` + test, `view_state` `HudKeyLabels`, `hud_layout` `set=` + tests, `hud.cpp` keymap element, `hud_common` `drawTutorialPanel`, `app/hud_weapon_keys` new functions + test.
8. Config field + `default.player.cfg` + `cli_args` + `serve` + `launch` + `saveConfigDomain`; tests.
9. `main.cpp` wiring (gates 1–8), KEYS.md note.
10. `scripts/dependency-graph.sh --check`; the orchestrator lands STATUS/ISSUES/PLAYTEST/MAP.

Steps 1–5 and 7–8 touch disjoint files and may run in parallel; 6 needs 2, 4, 5; 9 needs everything.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`physics:tutorial_course` sits on `physics:types`; `ui:tutorial_view` is dependency-free; `render:hud_common -> ui` already exists; `app` may depend on everything).
- [x] Simulation invariants hold: the director runs between ticks through `GameServer`'s existing between-tick API; `stepWorld` is untouched by this plan; the boss script is pure over sim state and `TickPoint`.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.


## Orchestrator notes 2026-09-05 (from the tester)

- The shore knots were retuned during implementation: the baked map rises `48:0, 50:14` (not the Design table's `50:0, 54:14`); `tutorial_course.hpp`'s `k_valley_x_max_mm = 50000` is the source of truth.
- Acceptance line "106000: 14 m via `spawnSurfaceHeight`" is wrong by `spawnSurfaceHeight`'s own contract (the arena roof's top wins); the arena floor is tested via layer 0.
- The map has 8 structures: the plan's 7 plus `shore_wall` (terrain ramps are walkable at any slope, so the far-shore climb needed a real wall).
- Developer 2026-09-05: raise the far shore so the ground-effect-boosted straight-up jet peak (~18.6 m) stays below it; jet initiation rule = enough energy for 200 ms of thrust; melee hidden from all 2D phases.
