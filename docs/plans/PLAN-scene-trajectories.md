# PLAN-scene-trajectories: multi-agent scripted scenes and headless state traces

Status: ready
High pair: no
Sequence: 1 of 8 from `misc-loadouts-weapons.md` (run first; every later plan's smoke scene uses it).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("frameworking: increase self-testing capabilities ... enable scene-viewer to capture dynamic scenes with any initial state and an input trajectory ... including multi-agent behavior ... logical pre-requisite (deterministic recomputability)")
Concept sources: docs/TARGET.md "Deterministic simulation. From an initial state + timestamped inputs the sim forward-computes to an identical result on one binary."
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

An agent (not only a human) can set up any dynamic situation -- several agents with their own suits, loadouts, positions, teams and per-agent input trajectories -- run it through the real `stepWorld`, and read the result as a plain-text trace without a GPU, plus prove the run is deterministic. Today `tools/scene_viewer` steps exactly one agent at the origin and only produces pixels, so mine arming, flag drops on hits, magazine reloads and every two-player interaction are "human only" (PLAYTEST.md). This plan is the precondition the seven plans after it use for their smoke scenes.

## Scope

- In: `SceneScript` grows to N agents (`--agent`), per-agent actions (`--do <i>:...`), an `aim_at:<agent>` action, `--spawn-xy` for the ego, `flag=<team>` per agent; a shared runner library that builds the world and steps it (used by `scene_viewer` and by a new sandbox-runnable `scene_trace` binary); a line-oriented trace format; `--verify-determinism` (two runs, first diverging tick); tests for parsing, the runner, the trace, and determinism; one checked-in two-agent scene.
- Out (non-goals and follow-ups): rendering a non-ego agent's view; camera placement flags (ISSUES "Scene viewer cannot start away from the origin" (b) orbit distance, "Structure style leftovers" (b)); a JSON trace (no JSON library in the game graph, see MAP.md `maps/` note); replaying a recorded net session; GameServer/GameHost in the runner (the runner steps `stepWorld` directly, spawn hold 0); bots' AI (every non-ego agent is script-driven only).

## Current state

- `tools/scene_viewer/scene_script.hpp` (pure): `SceneScript` (one agent: `suit`, `loadout_index`, `weapons`, `arm_item`, `ego_team`, `spawn`), `SceneAction{kind, at_ms, duration_ms, slot, move_dir, yaw_deg, pitch_deg}`, `parseSceneArgs`, `inputForTick(script, tick)`.
- `tools/scene_viewer/scene_viewer.cpp`: builds `WorldState` with `makeSpawnState(map, 0, 0, loadout, spawnHoldFromDelay(0))` (app/session.hpp), seeds `--deployables`, `--flags`, `--flag-dropped`, `--box`/`--box-yaw`/`--box-style`, `--ego-team`, computes `aimTargetFor(ego, view_yaw, view_pitch)` (`k_aim_distance_mm` along the look ray) every tick, steps `stepWorld(world, WorldInput{[input]}, map)` and renders. Needs a GPU; the sandbox cannot run it (STATUS "Scene viewer").
- `src/unbound/testing/net_test_util.hpp`: `worldSignature(WorldState)` (tick, agents' id/x/z/vx/vz/armor/shield, projectiles, deployables) and `flatFloor()`.
- `physics/replay_test.cc` pins determinism for a fixed in-C++ scenario only.
- STATUS "Scene viewer -- an eye for agents"; ISSUES "scene_viewer follow-ups" (c) spawn always at the origin, "Scene viewer cannot start away from the origin", "Flag-physics leftovers" (a) (the thrower re-grabs -- a second agent as thrower/receiver now becomes possible), "Grapple-rope leftovers" (a) (multi-box: out of scope here).

## Design

Modules touched: `tools/scene_viewer` only (plus one MAP.md paragraph). No `src/unbound` change. Dependency direction: `tools/scene_viewer:scene_runner` depends on `:scene_script`, `//src/unbound/app:session` (for `makeSpawnState`, already a scene_viewer dep), `physics:sim`, `world`, `config`, `testing`. `scene_trace` depends on `:scene_runner`, `platform:paths`, `config` -- never on `render:*`, SDL or `net` directly. `scene_viewer` keeps its deps and adds `:scene_runner`.

Threads: none (single-threaded tools). Wire/map formats: unchanged. Config keys/bindings: none.

### Script grammar additions (`scene_script.hpp`)

- `--agent <k=v>[,<k=v>...]` (repeatable; the i-th occurrence is agent index i, i >= 1; agent 0 is the ego built from the existing flags). Keys, all optional: `suit=light|medium|heavy` (default light), `loadout=<0..9>` (0 = `defaultLoadout(suit)`, else the saved config loadout like `--loadout`), `weapons=<tok>;<tok>;...` (semicolon-separated `weaponConfigToken`s in `InventorySlot` order, same rule as `--weapons`), `arm=grenade|protector|weapon|grapple` (default grenade), `grenade=<chassis>:<payload>` (tokens from `grenadeChassisToken`/`grenadePayloadToken`, default `bouncy:explosive`), `x=<mm>`, `y=<mm>` (default 0,0), `z=<mm>` (default: on the surface like `SceneSpawn::k_ground`; giving `z` places the agent exactly there, `k_air`-style), `team=<0..4>` (default 0), `yaw=<deg>` (initial `view_yaw`, default 0), `flag=<team>` (the agent starts carrying a freshly seeded flag of that team: `arm_item = k_flag`, `stowed_arm_item` = the `arm=` item, `grenades_ready = 1`, one extra `FlagState{k_carried, holder = agent id}` appended to `world.flags` with `stand = position`; default: none).
- Agent ids: agent index i has `agent_id == i` (`makeSpawnState` output's `agent_id` overwritten); the ego stays 0.
- `--spawn-xy <x_mm>,<y_mm>`: the ego's x/y (closes ISSUES "Scene viewer cannot start away from the origin" (a)); `--spawn ground|air` and every other ego flag keep working.
- `--do` action prefix: `<i>:<action>@<ms>` targets agent i; no prefix = agent 0. Example: `--do 1:fire_hold:500@100,0:look:90,0@0`.
- New action `aim_at:<i>` (level, latest-wins like `look`): the acting agent's `aim_target` every tick is agent i's capsule centre (`position + (0,0, suitHeightMm/2)` -- use the same centre `resolveProjectileCollisions` treats as the capsule centre, i.e. `PlayerState::position` plus half the suit height; take the helper the sim already uses if one exists, else add one to the runner), and its `view_yaw`/`view_pitch` are set to face that point (so held weapons and the muzzle point the right way); a scripted `look` for the same tick is ignored while `aim_at` is active. `aim_at` on a missing/dead agent falls back to the plain look ray.
- `--trace <path>|-`: write the trace (below) to the file (parent dirs created) or stdout.
- `--until <ms>`: last simulated tick when no `--at` is given (scene_trace has no screenshots); with both, the last tick is `max(--until, last --at, last action end)`.
- `--verify-determinism`: run the whole scene twice from scratch and compare `worldSignature` after every tick; report the first diverging tick.

Every new field has a default, so every existing `scenes/*.sh` parses and behaves byte-identically (acceptance criterion).

### Runner (`tools/scene_viewer/scene_runner.hpp/.cpp`, target `:scene_runner`, `testonly`)

Moves out of `scene_viewer.cpp`, unchanged in behaviour: `resolveLoadout`, `placeSpawnHeight` (renamed `spawnOnSurface`), `aimTargetFor`, `k_aim_distance_mm`, the `--deployables`/`--flags`/`--flag-dropped`/`--box*`/`--ego-team` seeding (the `--box` structure is appended to a COPY of the map; hence the runner returns the map too). `scene_viewer.cpp` keeps only rendering, camera and screenshot logic.

### Trace format

Plain text, one record per line, space-separated, integers only (mm, mm/s, ns), so `grep`/`awk` suffice. Per tick, in this order:

```
tick <ns>
agent <id> <team> <x> <y> <z> <vx> <vy> <vz> <armor> <shield> <energy> <current_slot> <weapon_token> <grenades_ready> <arm_item_token>
projectile <id> <owner> <kind_token> <x> <y> <z> <vx> <vy> <vz>
deployable <id> <owner> <kind:box|mine|protector> <x> <y> <z> <hitpoints> <mine_armed:0|1>
flag <index> <team> <phase:home|carried|flying|dropped> <holder> <x> <y> <z>
event damage <source> <target> <amount> <source_kind:projectile|explosion|melee|environment>
event death <killer> <victim>
event fire <owner> <projectile_id> <kind_token>
event explosion <owner> <projectile_id> <kind_token> <x> <y> <z>
event despawn <owner> <projectile_id> <kind_token>
event melee <owner>
event deployable_damage <source> <deployable_id> <amount>
event deployable_destroyed <killer> <deployable_id>
event flag <kind:grabbed|dropped|thrown|returned|captured> <agent> <flag_team> <agent_team>
```

`agent` lines appear in `world.agents` order; a pruned (dead) agent simply stops appearing. Later plans may append fields to a record type at the END of its line only (so existing `awk '$1=="agent"{print $5}'` readers keep working); a new record type is a new first word.

### Public API sketch

```cpp
// tools/scene_viewer/scene_script.hpp (additions)

/// \brief One scripted agent's initial state: suit/loadout/weapons/arm/grenade like the ego's
///   own flags, plus placement (`x_mm`/`y_mm`, `z_mm` exact when given, else on the surface),
///   `team`, initial `yaw_deg`, and an optional carried flag (`flag_team`, 0 = none).
struct SceneAgentSpec {
    SuitType suit = SuitType::k_light;
    int loadout_index = 0;
    std::optional<std::array<WeaponType, k_inventory_slot_count>> weapons;
    ArmItem arm_item = ArmItem::k_grenade;
    GrenadeSpec grenade;
    double x_mm = 0.0;
    double y_mm = 0.0;
    std::optional<double> z_mm;
    int team = 0;
    double yaw_deg = 0.0;
    int flag_team = 0;
};

// SceneScript additions:
//   std::vector<SceneAgentSpec> agents;   // agents[0] == the ego; parseSceneArgs ALWAYS fills [0]
//                                         // from --suit/--loadout/--weapons/--arm-item/--ego-team/
//                                         // --spawn-xy/--spawn (k_air => z_mm = 10 m above ground,
//                                         // resolved by the runner exactly as before)
//   std::string trace_path;               // "" = no trace; "-" = stdout
//   std::int64_t until_ms = 0;
//   bool verify_determinism = false;
// SceneAction additions:
//   int agent = 0;                        // which agent this action drives
//   int target_agent = 0;                 // k_aim_at only
//   Kind::k_aim_at

/// \brief Parses `args` (see the grammar in this plan): `--agent` occurrences append agents 1..N
///   in order; `--do` entries accept an optional `<i>:` prefix (i must name an agent that exists
///   by the END of parsing, so `--do 2:fire@0 --agent ... --agent ...` is valid); `aim_at:<i>`
///   likewise. Errors (returned as the string, exact wording free but naming the token): unknown
///   `--agent` key, `--agent` value out of range (`team` not in 0..4, `loadout` not in 0..9,
///   `flag` not in 0..4), a `<i>:` prefix or `aim_at` target with no such agent, a bad
///   `--spawn-xy` shape, a negative `--until`, `--verify-determinism` together with `--trace -`
///   (the two runs would interleave on stdout).
/// \pre None; every input parses or returns a specific error.
[[nodiscard]] std::variant<SceneScript, std::string> parseSceneArgs(
    std::vector<std::string_view> const& args);

/// \brief The input for `agent_index` at `tick`: exactly `inputForTick(script, tick)`'s rules
///   applied to the actions whose `agent == agent_index` only. `k_aim_at` is not resolved here
///   (needs world positions) -- `sceneInputsForTick` (scene_runner.hpp) applies it.
/// \pre `0 <= agent_index < script.agents.size()`.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, int agent_index,
                                            std::int64_t tick);

/// \brief `inputForTick(script, 0, tick)` -- kept so every existing caller and test is unchanged.
[[nodiscard]] PlayerInputState inputForTick(SceneScript const& script, std::int64_t tick);

/// \brief The active `k_aim_at` target for `agent_index` at `tick` (latest `at_ms <= tick*10`
///   wins), or nullopt when no such action covers the tick.
[[nodiscard]] std::optional<int> aimAtTargetForTick(SceneScript const& script, int agent_index,
                                                    std::int64_t tick);

// tools/scene_viewer/scene_runner.hpp (new)

/// \brief What a scene starts from: the (possibly `--box`-extended) map and the tick-0 world.
struct SceneSetup {
    GameMap map;
    WorldState world;
};

/// \brief Builds the scene's map copy and initial world from `script`: one `PlayerState` per
///   `script.agents` entry (index i gets `agent_id == i`, `team_id == team`, `view_yaw` from
///   `yaw_deg`, the loadout from `loadout_index`/`weapons`/`arm_item`/`grenade` through
///   `sanitizeLoadout`, placed at `(x_mm, y_mm, z)` with z on the surface unless `z_mm` is
///   given), `world.constraint = freeHeading()`, then the legacy seeding (`--deployables`,
///   `--flags`, `--flag-dropped`, `--box*`) exactly as scene_viewer.cpp did before this plan, then
///   one carried flag per agent with `flag_team != 0`. `config` supplies the saved loadouts for
///   `loadout_index >= 1`.
/// \pre `script.agents` is non-empty (parseSceneArgs guarantees it).
[[nodiscard]] SceneSetup buildSceneSetup(SceneScript const& script, GameMap const& base_map,
                                         GameConfig const& config);

/// \brief The `WorldInput` for `tick`: `world.agents.size()` entries, entry k for the agent at
///   index k of `world.agents` (looked up by `agent_id` into `script.agents`; an agent id with no
///   spec -- never the case for a scene built by `buildSceneSetup` -- gets a default input).
///   Each entry is `inputForTick(script, id, tick)` with `aim_target` = the `aim_at` target's
///   capsule centre and `view_yaw`/`view_pitch` facing it when `aimAtTargetForTick` names a live
///   agent, else `aimTargetFor(agent, view_yaw, view_pitch)` (the pre-plan look-ray rule).
/// \pre `world.agents` non-empty.
[[nodiscard]] WorldInput sceneInputsForTick(SceneScript const& script, WorldState const& world,
                                            std::int64_t tick);

/// \brief One stepped tick: `stepWorld(world, sceneInputsForTick(...), map)` plus its events.
struct SceneTick {
    WorldState world;
    WorldStepEvents events;
};
[[nodiscard]] SceneTick stepScene(SceneScript const& script, WorldState const& world,
                                  GameMap const& map, std::int64_t tick);

/// \brief Appends the trace records for one stepped tick (format: this plan's "Trace format"),
///   `tick` first, then agents, projectiles, deployables, flags, then events in the order damage,
///   deaths, fires, explosions, despawns, melee, deployable_damage, deployable_destroyed, flags.
///   Every line ends with '\n'. Pure.
void appendTrace(std::string* out, WorldState const& world, WorldStepEvents const& events);

/// \brief Runs the scene from tick 0 to `last_tick` inclusive twice, each from a fresh
///   `buildSceneSetup`, and returns the first tick whose `worldSignature` (testing/
///   net_test_util.hpp) differs between the runs, or nullopt when both runs agree on every tick.
/// \pre `last_tick >= 0`.
[[nodiscard]] std::optional<std::int64_t> firstDivergingTick(SceneScript const& script,
                                                             GameMap const& base_map,
                                                             GameConfig const& config,
                                                             std::int64_t last_tick);

/// \brief `max(script.until_ms, last shots_ms, max over actions of at_ms + duration_ms) / 10`,
///   0 when everything is empty. Pure.
[[nodiscard]] std::int64_t lastSceneTick(SceneScript const& script);
```

`scene_trace` (`cc_binary`, `testonly`): parses argv with `parseSceneArgs`, loads the map exactly as `scene_viewer` does (`--map`, default `flatFloor()`), reads `configs/` like `scene_viewer` for `loadout >= 1`, runs `lastSceneTick` ticks, writes the trace when `trace_path` is set, runs `firstDivergingTick` when asked. Exit codes: 0 ok; 2 bad argument (message on stderr names it); 4 determinism mismatch (stderr: `scene_trace: runs diverge at tick <n>`); 5 map/config unreadable.

## Acceptance criteria

- Every checked-in `tools/scene_viewer/scenes/*.sh` still parses and produces byte-identical PNGs (developer runs the sheet once; the coder asserts parse-equivalence in `scene_script_test`: the pre-plan flag set maps to `agents[0]` with the documented defaults).
- `parseSceneArgs` accepts the grammar above and rejects each listed error with a message naming the token.
- `buildSceneSetup` places N agents with ids 0..N-1, teams, yaws, loadouts and optional carried flags; `--spawn-xy` moves the ego.
- `sceneInputsForTick` resolves `aim_at` to the target's capsule centre and faces the aimer at it.
- `scene_trace` runs inside the Bazel sandbox (no SDL/GPU link) and emits the trace format exactly as specified.
- `--verify-determinism` reports nullopt/0 for the checked-in two-agent scene and exit 4 with the tick number when a run diverges (test injects divergence by comparing against a deliberately perturbed second world in the unit test, not in the binary).
- `scene_viewer.cpp` no longer contains world-building or aim code of its own (it calls the runner).
- `tools/scene_viewer/scenes/trace_a_two_agents.sh` is checked in: agent 1 (medium, team 2) at `x=6000`, agent 0 (light, team 1, chaingun S in slot small) `aim_at:1@0` + `switch:2@0` + `fire_hold:800@50`, `--until 1500 --trace - --verify-determinism`.
- MAP.md `tools/scene_viewer` paragraph names `scene_runner`, `scene_trace`, the trace format's location (this plan until it lands, then STATUS).

## Test contract

- `parseSceneArgs`: (a) no new flags -> `agents.size()==1`, `agents[0]` mirrors `--suit/--loadout/--weapons/--arm-item/--ego-team`, `until_ms==0`, `trace_path==""`; (b) two `--agent` -> size 3, order preserved, per-key defaults; (c) each `--agent` key round-trips (`suit`, `loadout`, `weapons` with semicolons, `arm`, `grenade`, `x/y/z`, `team`, `yaw`, `flag`); (d) prefixed `--do 1:fire@30` -> `actions[k].agent==1`; unprefixed -> 0; (e) `aim_at:1` -> `k_aim_at`, `target_agent==1`; (f) errors: unknown key, `team=7`, `loadout=12`, `flag=9`, `--do 3:fire@0` with two agents, `aim_at:5`, `--spawn-xy 1`, `--until -5`, `--verify-determinism --trace -`; (g) `--spawn-xy 1000,2000` -> `agents[0].x_mm/y_mm`. Do NOT test the exact error wording.
- `inputForTick(script, i, tick)`: an action for agent 1 contributes nothing to agent 0's input and vice versa; the single-agent overload equals index 0.
- `aimAtTargetForTick`: none -> nullopt; latest-wins with two `aim_at` for the same agent; per-agent independence.
- `buildSceneSetup`: ids 0..N-1; `team_id`; `view_yaw == yawQuantumFromDegrees(yaw_deg)` (or whatever `core/angle.hpp` helper exists); `z` on the surface for the flat floor (`== flatFloor` ground + 0) vs. exact `z_mm`; `flag=2` -> one extra flag `k_carried` with `holder == id`, agent `arm_item == k_flag`; loadout sanitized (an invalid `weapons` list still yields `validateLoadout`).
- `sceneInputsForTick`: with `aim_at:1`, agent 0's `aim_target` equals agent 1's capsule centre (exact integer mm) and `view_yaw` faces +y when agent 1 sits at (0, 6000); without it, `aim_target` equals the look-ray point at `k_aim_distance_mm`.
- `appendTrace`: a world with 1 agent, 1 projectile, 1 mine deployable, 1 flag and one damage + one fire event yields exactly the 7 expected lines in the documented order; integers only (no '.' in the output); the agent line's field count is 15.
- `firstDivergingTick`: nullopt for the two-agent scene over 150 ticks; a unit test that runs the scene once, perturbs a copy's agent velocity at tick 40 and compares signatures via the same comparison helper shows 40 (test the comparison helper, `firstDivergingSignature(std::vector<sig> a, b)`, which the coder exposes in the header for this purpose).
- `lastSceneTick`: empty -> 0; `until_ms=1500` -> 150; an action `fire_hold:800@50` alone -> 85.
- Smoke (`scene_trace_test`, cc_test, no GPU): build the two-agent scene in C++ (same args as `trace_a_two_agents.sh`), step 150 ticks, assert at least one `event damage 0 1 <n>` line with `n > 0` in the trace, and `firstDivergingTick == nullopt`.
- Must NOT be tested: pixel output, `k_aim_distance_mm`'s value, the exact damage amount, the runner's internal seeding offsets for `--flags`/`--deployables` (pre-existing, pinned by scenes).

## Playtest steps

None required by a human: the contact sheet check is the only human step -- run `for s in tools/scene_viewer/scenes/*.sh; do bash $s; done` before and after the merge on the developer's box and compare the PNGs (`cmp`); every pre-existing scene must be byte-identical. Record under PLAYTEST as "scene viewer refactor: no visual change".

## Sequencing

1. `scene_script.hpp/.cpp`: `SceneAgentSpec`, new `SceneScript`/`SceneAction` fields, grammar, `inputForTick(script, i, tick)`, `aimAtTargetForTick`; `scene_script_test` additions. Build green; `scene_viewer` still compiles (it uses the old overload).
2. `scene_runner.hpp/.cpp` + BUILD target; move `resolveLoadout`/`spawnOnSurface`/`aimTargetFor`/seeding out of `scene_viewer.cpp` (delete them there); `scene_runner_test`. `scene_viewer.cpp` calls `buildSceneSetup`/`sceneInputsForTick`/`stepScene`.
3. `appendTrace`, `firstDivergingTick`, `firstDivergingSignature`, `lastSceneTick` + tests.
4. `scene_trace` binary + `scene_trace_test` + `scenes/trace_a_two_agents.sh`; MAP.md paragraph.

Nothing here can run in parallel with another plan of this series (each later plan edits scenes and the trace readers).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (tick = 10 ms from the 100 Hz sim; exit codes are engineering choices stated here).
- [x] No new dependency edge violates MAP.md; `tools/` may depend on `app`; `scene_trace` avoids `render`/SDL.
- [x] Simulation invariants hold: the runner only calls `stepWorld`; nothing in `src/unbound` changes.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
