# PLAN-state-datums: the game state as pure data in //unbound/state, shared geometry in //unbound/kinematics, presentation cut off from physics, and the presentation-only fields out of the sim

Status: in-progress (phases 1-3 on main; phase 4 remains)
High pair: no
Backlog source: none (the developer, 2026-10-15, in the planning conversation: "the software architecture is too complicated, leading to too large contexts and too involved modules ... separate the state of each actor/entity (dynamic and static) into pure data structs ... everything that renders (3d, 2d, hud, sound) shall only depend on the datums ... physics shall get the data + player control + external state updates by server and step it forward ... a well-defined interface data representation to decouple modules and to get a clearer picture of what is currently in the game state, minimize local contexts and which may incidentally help also later to optimize netcode"). Also folds in docs/backlog/NEXT--1--investigate-architectural-debt.md ("no bleed from physics defines outwards, suit and weapon constants are not physics but game specific!").
Concept sources: none (architecture only; no gameplay row changes).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as phases land.

Plan 1 of the dependency cleanup series, in this order: PLAN-state-datums, PLAN-unbound-self-contained, then PLAN-shell-orchestrator and PLAN-rules-module (these two may run in parallel); a netcode/wire plan follows them (out of scope here, see the end).

## Goal

The world state lives in physics headers that also carry the algorithms. So everything that only wants to read a player or a projectile — render, ui, audio, animation, HUD — includes physics: `physics/state.hpp` reaches 122 of 317 headers, and render includes physics headers in 46 files. A player record mixes what is fixed for a life (6 fields), what the sim steps (43) and what only the renderer reads (11), and all of it rides every snapshot. This plan moves the state into a pure-data package, splits every entity into its spawn part and its live part, moves the shared geometry (aim, look rig, suit and tuning constants) below physics, and cuts every presentation package off physics. The presentation-only fields leave the sim state and the network snapshot. Module contexts shrink, and the state's contents become one readable package.

## Scope

- In:
  - `//unbound/state` (new): pure data, one header per datum (list below); may reach `//src/unbound/core`, `//unbound/common`, `//unbound/game` and nothing else.
  - Every entity composed from a spawn part and a live part: `PlayerState { AgentSpawn spawn; AgentLive live; }` (developer: literal), and the same for projectiles, deployables and flags.
  - `//unbound/kinematics` (new): the shared pure geometry and game tuning that the sim and presentation both use (`weapon_pose`, `look_rig`, `suit`, `sim_constants`, the game part of `constants`, and the other pure helpers the classification below assigns to it).
  - render, ui, audio and animation depend on `//unbound/{state,kinematics,modelling,common,game}`, `core` and `world` only, never on `//src/unbound/physics`; a structural assertion enforces it.
  - The presentation-only fields (`AgentPresentation`) leave the sim state and the network snapshot. They are produced from the step's output by a pure fold, published with the world, and kept in replays.
  - Session rules grouped into one datum (`WorldState::rules`).
  - Identity as one datum (`AgentIdentity`) shared by the roster, the wire payload and render (replacing `PlayerTag`'s fields).
- Out (non-goals and follow-ups):
  - main.cpp's shell state machines (PLAN-shell-orchestrator).
  - Match state, rounds and the round-start tick, rules out of `GameServer` (PLAN-rules-module).
  - Wire changes beyond dropping the presentation fields: per-datum codecs, tick-indexed ring buffers, user-authoritative events (the netcode plan after the three).
  - Moving `src/unbound/core` into `//unbound/common` (PLAN-unbound-self-contained).
  - `app` and `preview` keep their physics edge (they run `stepWorld`); so do `server`, `client`, `net`, `sync`, `replay`.
  - Any gameplay change. Apart from phase 4's planned format bump and kernel re-pin, behaviour is bit-identical.

## Decisions (developer, 2026-10-15)

- Three plans plus a netcode plan later; this is the first.
- Entities are composed structs; for agents literally `PlayerState { AgentSpawn spawn; AgentLive live; }`, every live sub-struct under `live` (`state.live.body.position`).
- The presentation-only fields move out of the sim and the snapshot; render gets them from a per-agent `AgentPresentation` datum folded from the step's output.
- Time: one monotonic session tick everywhere (`TickPoint`); round-relative time is derived from the match datum's round start (PLAN-rules-module). No clock change on the wire.
- The datums live in `//unbound/state`, which may reach `src/unbound/core`.

## Current state

After phase 1 (on main): the datums live in `//unbound/state` (`agent`, `projectile`, `deployable`, `flag`, `explosion`, `controls`, `events`, `rules`, `world`, `debug`, `agent_identity`), composed as designed; the physics headers listed below keep their functions and include the datums (forwarding until phase 3, with their old include lists). Deviations from the sketch, accepted: `AgentSpawn::loadout` is the weapons-only `AgentLoadout`; `AgentIdentity::uid` is `std::uint64_t` and its colours `Color` with alpha 255; `SessionRules` is in `rules.hpp`; `GrappleCastOutcome` stays in `physics/grapple_state.hpp`. The rename script `tools/refactor/compose_entities.py` is reusable for phases 2-3 and deleted at the end. Rules already granted: `physics/net/server/render:api/ui/tools/scene_viewer -> state` (ui only for `agent_identity` so far). After phase 2 (on main): `//unbound/kinematics` holds `tuning` (ex `sim_constants` plus the game constants read outside physics), `volume`, `suit`, `weapon`, `look_rig`, `weapon_pose`, `wrist_laser`, `jet_ground_effect`, `flag_standing_pose`, `agent_queries`, `flag`, `deployable` (incl. `deployableSolid`, so `kinematics -> world` for `StructurePrimitive`), `explosion`, `projectile`, `constraint`, `debug`; assertion 10 checks its libraries. Physics includes the kinematics paths itself; the physics headers named above forward for outside callers only (phase 3 deletes them; the phase-1 state forwarders are still included inside physics and switch in phase 3 too). Stay in physics: `initialFlags`, `WorldStepTiming`, `tutorial_course`, `GrappleCastOutcome`. `k_action_late_window_ticks` and `k_attach_normal_scale` are in `//unbound/state`, `k_max_actions_per_message` in `net/messages.hpp`. Phase 3 inputs from the classification (commit message of the phase-2 move): render's `deployableSolid` call now resolves to kinematics; the animation tests that step the world and `render/weapon_pips_test` move to app; animation's `physics/grapple_state.hpp` includes only need `state/agent.hpp`. 

After phase 3 (on main): render, ui, audio, animation and overview depend on state/kinematics only (assertion 11); every physics forwarder is deleted and callers include `//unbound/state` / `//unbound/kinematics` directly; the remaining physics headers outside the kernel's own are `world_state` (`stepWorld`, `WorldStepTiming`), `flag` (`initialFlags`), `projectile` (stepping/contact API), `explosion` (`applyExplosionForce`), `constants` (physics-private), `grapple_state` (`GrappleCastOutcome`). The animation tests that step the world and `weapon_presentation_snapshot_test` live in `//src/unbound/app`. Phase 4 is what remains; it also deletes `tools/refactor/`. Line numbers below predate phase 1.


- State headers in `src/unbound/physics/`: `state.hpp` (`PlayerState` l.358-372 with `AgentBody` l.55, `AgentVitals` l.133, `AgentSlots` l.187, `AgentArm` l.240, `AgentGrapple` l.274, `AgentMelee` l.329, `AgentLook` l.30; 64 leaf fields), `world_state.hpp` (`WorldState` l.38-85; `WorldInput` l.98), `projectile.hpp` (`ProjectileState` l.73-173), `deployable.hpp` (`DeployableState` l.64-141), `flag.hpp` (`FlagState` l.36-54), `explosion.hpp` (`Explosion` l.24-32), `events.hpp` (`WorldStepEvents` l.242 and the event structs), `agent_input.hpp` (`PlayerControls` l.37, `PlayerIntents` l.74, `PlayerInputState` l.86), `agent_action.hpp` (`AgentAction` l.63, `AgentInput` l.108), `grapple_state.hpp`, `movement_constraint.hpp`, `entity.hpp`, `player_debug.hpp`. These headers mix data with algorithms (`projectile.hpp` 26 includes incl. world/map, structure primitives; `explosion.hpp` includes state, projectile, deployable).
- Use outside physics (includes in animation, render, ui, audio, app, preview): `state.hpp` 132, `weapon_pose.hpp` 81, `world_state.hpp` 39, `sim_constants.hpp` 38, `constants.hpp` 22, `suit.hpp` 21, `flag.hpp` 20, `projectile.hpp` 17, `deployable.hpp` 17, `agent_input.hpp` 15, `events.hpp` 12, `movement_constraint.hpp` 11, `wrist_laser.hpp` 9, `player_debug.hpp` 9, `explosion.hpp` 9, `physics_world.hpp` 8, `agent_action.hpp` 8, `look_rig.hpp` 6, `weapon.hpp` 5, `tutorial_course.hpp` 5, `laser_ray.hpp` 5, `grapple_state.hpp` 4, `deployable_step.hpp` 4, `ski_field.hpp` 3, `flag_standing_pose.hpp` 3, `action_gate.hpp` 3, `jet_ground_effect.hpp` 2, `ballistic_aim.hpp` 2, `projectile_motion.hpp` 1, `grapple.hpp` 1. `weapon_pose.hpp` includes `look_rig`, `sim_constants`, `state`, `suit` only (plus core); `look_rig` includes `sim_constants`, `suit`; `suit` includes `sim_constants`, `volume`.
- Field classification (64 PlayerState leaves): S (fixed for a life) 6: `agent_id`, `team_id`, `suit_type`, `loadout.weapons`, `arm.weapon`, `vitals.hold_until_release`; P (presentation only, per their own Doxygen "never read by the sim"/"presentation only") 11: `body.structure_supported`, `body.ski_axis`, `body.ski_preparing`, `body.ski_lock_assisting`, `body.last_dash_at`, `vitals.last_damage_yaw`, `vitals.last_shield_block`, `slots.previous`, `slots.spin_rising`, `grapple.miss`, `grapple.cast_origin`; C (controls echo) 4: `look.view_yaw`, `look.view_pitch`, `look.aim_target`, `look.laser_on`; the rest D. `team_id` and `loadout.weapons` can be rewritten by the server on a live body (`game_server.cpp:233`, `:620`); they stay in `spawn` (a spawn-part change is a server action between steps, not a step).
- Entities: `ProjectileState` S = id, owner, owner_team, spawn_timestamp, weapon; transient step scratch (not serialized) = impact_solid, stuck_this_tick, bounced_this_tick, struck_agent. `DeployableState` S = id, owner, team_id, center, half_extents, yaw, hitpoints_max, shield_max, kind, payload, mine_hovers. `FlagState` S = team_id, stand; P = grabbed_at, grabbed_from.
- World: `WorldState` fields tick, slice (serialized), constraint (not serialized; `k_session_info`), phase and friendly_fire (not serialized; `k_sim_rules`), flag_return_ns (serialized), agents, projectiles, explosions, deployables, flags, next_deployable_id.
- Wire: `sync/serialization.cpp` `putPlayer` (l.761) writes every Agent* sub-struct (loadout only with `k_loadouts`); sections `k_projectiles` 1, `k_explosions` 2, `k_deployables` 4, `k_full` 0b0111, `k_loadouts` 0b1000; snapshot format 61; kernel hash `0x43d0248a44da0a3e` (hashes `k_full | k_loadouts` serialization every tick); replay format 1 (`replay/replay_format.hpp`).
- Identity: `PlayerTag` (`render/session_types.hpp:27`: agent_id, name, colour and effect RGB), `PlayerInfoData` (`net/messages.hpp:127`: name, colours, uid), `RosterEntryData` (`:148`).
- Dependency rules: `scripts/dependency_rules.txt`; structural assertions `scripts/check_structural_deps.sh` (assertion 5 keeps audio/render/ui off `physics:sim`; 6-8 keep `//unbound/{common,game,modelling}` off `//src`).

## Design

### Packages and edges

- `//unbound/state` (new). Allowed: `state -> core` (the one `//src` edge, new structural assertion: `//unbound/state` reaches only `//src/unbound/core` in `//src`), `state -> common`, `state -> game`. Headers (one datum each; data and enums only, plus trivial accessors such as `constexpr bool alive(PlayerState const&)` where the current header already has them):
  - `agent.hpp`: `AgentSpawn`, `AgentLive` (with `AgentBody`, `AgentVitals`, `AgentSlots`, `AgentArm`, `AgentGrapple`, `AgentMelee`, `AgentLook` and `projectiles_spawned`), `PlayerState`.
  - `agent_presentation.hpp`: `AgentPresentation`, `PresentationSample`.
  - `agent_identity.hpp`: `AgentIdentity` (agent_id, name, body colour, effect colour, uid).
  - `projectile.hpp`, `deployable.hpp`, `flag.hpp`, `explosion.hpp`: `ProjectileSpawn`/`ProjectileLive`/`ProjectileState`, `DeployableSpawn`/`DeployableLive`/`DeployableState`, `FlagSpawn`/`FlagLive`/`FlagState`, `Explosion`.
  - `controls.hpp`: `PlayerControls`, `PlayerIntents`, `PlayerInputState`, `AgentAction`, `LaunchBasis`, `AgentInput`, `WorldInput`.
  - `events.hpp`: `WorldStepEvents` and every event struct it holds.
  - `rules.hpp`: `SessionRules` (slice, constraint, friendly_fire, flag_return_ns), `MovementConstraint`.
  - `world.hpp`: `WorldState` (tick, `rules`, phase, the entity vectors, next_deployable_id).
  - `debug.hpp`: `AgentDebugSample` (from `player_debug.hpp`).
- `//unbound/kinematics` (new). Allowed: `kinematics -> state, modelling, common, game, core`. Holds the pure functions of datums and tables that both the sim and presentation call: `weapon_pose.hpp`, `look_rig.hpp`, `suit.hpp` (suit capsule geometry), `sim_constants.hpp` (game tuning; renamed `tuning.hpp`), the game constants of `constants.hpp`, and whatever the classification (below) assigns. `volume.hpp`'s `Capsule`/`Sphere` geometry moves with `suit.hpp`.
- `//src/unbound/physics` keeps the steppers and collision; it depends on state and kinematics. Its old headers are removed, not left as forwarding headers past phase 3.
- render, ui, audio, animation: edges to `physics` removed; edges to `state` and `kinematics` added. `app`, `preview`, `server`, `client`, `net`, `sync`, `replay`, `tools/scene_viewer` keep `physics` and add `state` (and `kinematics` where they use it).

### Classification rule for every physics header used outside physics

The coder applies this rule to each header in the "Current state" list at the start of phase 2 and writes the result as a table in that phase's first commit message, which the reviewer checks:
- Plain data (structs, enums, constants that are data): `//unbound/state`.
- Pure functions of datums, game tables and constants that the sim and presentation both need (geometry, tuning, predicates such as `wristLaserShown`): `//unbound/kinematics`. A function that needs the map (`world`) may move too (`kinematics -> world` is then added); one that needs collision or stepping may not.
- Sim steppers and collision (`stepWorld`, `physics_world.hpp`, `deployable_step`, `ski_field`, `action_gate`, `grapple`, `laser_ray` cast, `ballistic_aim`, `projectile_motion`, `tutorial_course` stepping): stay in physics. A presentation caller of one of these either gets the value from a datum or a step output instead, or the caller moves to `app`/`preview` (which may call physics). The commit message lists each such caller and which way it went.

### Composed entities

- `AgentSpawn { agent_id, team_id, suit_type, loadout, arm_weapon, hold_until_release }`.
- `AgentLive { projectiles_spawned, body, vitals, slots, arm, grapple, melee, look }` minus the P fields and minus `arm.weapon`/`vitals.hold_until_release`.
- `PlayerState { AgentSpawn spawn; AgentLive live; }`. The rename is mechanical (`state.body.x` -> `state.live.body.x`, `state.suit_type` -> `state.spawn.suit_type`, ...), done by a script the coder writes once (checked in under `tools/refactor/` only for the duration of the plan, deleted at the end); the diff of that commit contains nothing but the rename.
- `ProjectileState { ProjectileSpawn spawn; ProjectileLive live; ProjectileScratch scratch; }`: `scratch` holds the four transient fields, documented "step-local, never serialized, cleared by the step". `DeployableState { DeployableSpawn spawn; DeployableLive live; }` (`marked_agent`/`tracked_agent` stay live). `FlagState { FlagSpawn spawn; FlagLive live; }`; `grabbed_at`/`grabbed_from` move to `FlagPresentation` like the agents' P fields.
- `Explosion` stays one struct (it is an event with a lifetime).

### Presentation out of the sim

- `stepWorld` keeps computing the P values but writes them into its output `WorldStepEvents::presentation` (`std::vector<PresentationSample>`, one per agent and flag that has any this step) instead of into the state. It never reads them.
- `AgentPresentation foldPresentation(AgentPresentation prev, PlayerState const& before, PlayerState const& after, PresentationSample const* sample, TickPoint now)` (pure, `//unbound/kinematics`, so render, session and replay share it): copies the sample's per-step values (ski axis, ski preparing, lock assisting, structure supported, grapple miss and cast origin); stamps `last_dash_at`, `last_shield_block`, `last_damage_yaw` from the sample's "this step" flags; derives `previous_slot` (the `current` slot `before` had when `after.live.slots.current` differs) and `spin_rising` (`after.spin_ns > before.spin_ns`, kept when equal) from the two states. Same shape for flags (`foldFlagPresentation`).
- Where `stepWorld` runs and its result is shown (local session, host, client prediction, scene viewer, model shot, preview), the caller folds and publishes `presentation` per agent id beside the world: `SessionView::presentation` (map agent id -> `AgentPresentation`), `FrameScene`'s `RenderAgent::presentation`. A joined client folds from its own predicted step for every agent (it steps all of them).
- Snapshot: the P fields are not serialized; snapshot format 61 -> 62 (no back-compat). Kernel identity hash re-pinned (the serialized bytes change; the sim does not).
- Replay: a replay-only section bit `k_presentation` (0b10000) serializes the folded `AgentPresentation`/`FlagPresentation`; the recorder sets it, the network never does; `k_replay_format_version` 1 -> 2. Playback publishes the recorded presentation.

### Datums and the wire (the developer's question)

- The datums are the units the wire is built from, not the wire itself. Each wire message is a projection of datums:
  - snapshot = `WorldState` without `rules`, without presentation, with spawn parts only when `k_loadouts` is set (as today for loadouts; this plan keeps the layout otherwise);
  - welcome = full snapshot + spawn parts; `k_session_info` and `k_sim_rules` = `SessionRules` (+ phase until PLAN-rules-module);
  - `k_roster`/`k_player_info` = `AgentIdentity`;
  - inputs and actions = `controls.hpp`'s datums; game events = a subset of `WorldStepEvents`.
- What is never on the wire: presentation (derived where the world is stepped), step scratch, the map (each side loads it).
- So the datum list is also the netcode plan's inventory: a later per-datum codec, delta and redundancy choice works datum by datum. This plan does not change codecs beyond dropping the P fields.

### Numbers

- Snapshot format 62, replay format 2, section bit 0b10000: next free values.
- No tuning number changes.

### Public API sketch

```cpp
// unbound/state/agent.hpp
namespace unbound {

/// \brief What an agent is for one life: fixed at spawn; only a server action between steps
///   (team change, loadout change, spawn release) changes it, never stepWorld.
struct AgentSpawn {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    suit::SuitType suit_type = suit::SuitType::k_light;
    Loadout loadout{};
    weapon::WeaponType arm_weapon = weapon::WeaponType::k_none;
    bool hold_until_release = false;
};

/// \brief What stepWorld advances every tick for an agent (body, vitals, slots, arm, grapple,
///   melee, look). Every field is read by the sim; presentation-only values live in
///   AgentPresentation.
struct AgentLive {
    std::uint64_t projectiles_spawned = 0;
    AgentBody body;
    AgentVitals vitals;
    AgentSlots slots;
    AgentArm arm;
    AgentGrapple grapple;
    AgentMelee melee;
    AgentLook look;
};

/// \brief One agent: its spawn part and its live part.
struct PlayerState { AgentSpawn spawn; AgentLive live; };

}  // namespace unbound
```

```cpp
// unbound/state/agent_presentation.hpp
/// \brief Per-agent values only presentation reads; never in the sim state or a network snapshot.
struct AgentPresentation {
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    std::optional<TickPoint> last_dash_at;
    std::optional<TickPoint> last_shield_block;
    std::uint16_t last_damage_yaw = 0;
    std::uint8_t previous_slot = 0;
    bool spin_rising = false;
    GrappleMissKind grapple_miss = GrappleMissKind::k_none;
    Vec3Point<ExactLength> grapple_cast_origin{};
};

/// \brief What one step reports for one agent's presentation.
/// \detail The per-step values are this step's; dashed/shield_blocked/damaged are true on the
///   step the event happened.
struct PresentationSample {
    std::uint64_t agent_id = 0;
    Vec3<double> ski_axis{};
    bool ski_preparing = false;
    bool ski_lock_assisting = false;
    bool structure_supported = false;
    bool dashed = false;
    bool shield_blocked = false;
    std::optional<std::uint16_t> damage_yaw;
    GrappleMissKind grapple_miss = GrappleMissKind::k_none;
    Vec3Point<ExactLength> grapple_cast_origin{};
};
```

```cpp
// unbound/kinematics/presentation_fold.hpp
/// \brief The presentation of an agent after one step.
/// \detail Starts from `prev`. With `sample` (same agent id): copies ski_axis, ski_preparing,
///   ski_lock_assisting, structure_supported, grapple_miss, grapple_cast_origin; sets
///   last_dash_at = now when dashed, last_shield_block = now when shield_blocked, last_damage_yaw
///   = *damage_yaw when present. Without a sample those fields keep prev's values. From the two
///   states: previous_slot = before.live.slots.current when after's current differs, else prev's;
///   spin_rising = after.spin_ns > before.spin_ns when they differ, else prev's. Pure.
/// \pre before and after are the same agent (equal spawn.agent_id); sample, when given, too.
[[nodiscard]] AgentPresentation foldPresentation(AgentPresentation const& prev,
                                                 PlayerState const& before,
                                                 PlayerState const& after,
                                                 PresentationSample const* sample,
                                                 TickPoint now);
```

```cpp
// unbound/state/world.hpp
/// \brief Rules fixed for a session (or changed only by a server action between steps).
struct SessionRules {
    Slice slice{};
    MovementConstraint constraint{};
    bool friendly_fire = false;
    NanosecondI64 flag_return_ns{};
};

/// \brief The simulated world at one tick.
struct WorldState {
    TickPoint tick{};
    SessionRules rules{};
    MatchPhase phase = MatchPhase::k_live;  ///< moves to MatchState (PLAN-rules-module)
    std::vector<PlayerState> agents;
    std::vector<ProjectileState> projectiles;
    std::vector<Explosion> explosions;
    std::vector<DeployableState> deployables;
    std::vector<FlagState> flags;
    std::uint64_t next_deployable_id = 1;
};
```

```cpp
// unbound/state/agent_identity.hpp
/// \brief Who an agent is to the players: name, colours, advisory uid. Sent on join and on
///   change, never per snapshot.
struct AgentIdentity {
    std::uint64_t agent_id = 0;
    std::string name;
    Color body_color{};
    Color effect_color{};
    std::string uid;
};
```

## Acceptance criteria

1. `//unbound/state` holds every datum listed under Design; its only `//src` dependency is `//src/unbound/core` (structural assertion added to `scripts/check_structural_deps.sh` and passing).
2. `//unbound/kinematics` holds the shared geometry and tuning; it depends only on state, modelling, common, game, core (and world if the classification needed it).
3. No target in render, ui, audio or animation depends on `//src/unbound/physics` (rules file updated; structural assertion added and passing).
4. `PlayerState` is `{ AgentSpawn spawn; AgentLive live; }`; projectiles, deployables and flags are composed the same way.
5. Phases 1-3 change no behaviour: the kernel identity hash and the snapshot format stay as they were until phase 4; every test passes unchanged except for the mechanical renames.
6. Phase 4: no P field is in `AgentLive`/`FlagLive` or a network snapshot; snapshot format 62, replay format 2, kernel hash re-pinned; `stepWorld` writes `WorldStepEvents::presentation` and never reads presentation; the dash flash, shield flash, damage arc, swap animation, spin direction and grapple miss cord look the same locally, on a joined client and in a replay.
7. No physics header remains as a forwarding header after phase 3.
8. `docs/MAP.md`'s dependency section names the new packages (the orchestrator writes it at merge).
9. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` structural assertions and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `foldPresentation`: no sample and equal states -> prev unchanged; each sample flag sets its timestamp to `now`, a missing flag keeps prev's; slot change sets previous_slot to the before slot, no change keeps prev's; spin_ns rising/falling/equal; the per-step fields copied from the sample and kept without one. Same for `foldFlagPresentation` (grab sets grabbed_at/grabbed_from).
- Serialization round trips: a world with every datum filled serializes and deserializes to an equal world (presentation excluded on the network path, included with `k_presentation`); snapshot format 62 rejected by a decoder expecting 61 and vice versa.
- Replay: a recorded file with presentation plays back the recorded presentation per agent.
- Transition check: phase 4's first commit adds `PresentationSample` and `foldPresentation` while the old fields still exist, plus a test that steps a two-agent scenario (dash, shield block, slot switch, chaingun spin, grapple miss) and asserts the folded presentation equals the old fields on every tick; only the next commit removes the fields.
- Smoke (kept after the removal): the same scenario asserts relations: last_dash_at is the dash's tick, last_shield_block the block's tick, previous_slot the slot before the switch, spin_rising true while spinning up, grapple_miss set after the missed cast.
- Structural: a `bazel query` test (in `check_structural_deps.sh`) for criteria 1-3.
- Do not test: the rename itself, field orders.

## Playtest steps

- P-NET: `./play --host` and a joined client: dash, take shield hits, switch weapons, spin a chaingun, miss a grapple. On both screens the dash flash, shield flash, damage arc, swap motion, barrel spin direction and grapple miss cord show as before. Wrong: any of them missing on the client for the other player.
- P-REP: record a replay (`/record start high`) while doing the same, play it back: same effects.

## Sequencing

Phases merge one by one; each phase is several commits and leaves a green tree.
1. Phase 1, datums: on main.
2. Phase 2, kinematics: on main.
3. Phase 3, cut: on main.
4. Phase 4, presentation: `PresentationSample` output, `foldPresentation`, publishing in `SessionView`/`FrameScene`, snapshot 62, replay 2 with `k_presentation`, kernel re-pin.
This plan touches almost every package: no other plan runs in parallel with phases 1 and 3 (the renames collide); PLAN-hold-aim-fire and PLAN-core-tube-arms (modelling intervention) must either land before phase 1 or start after phase 3; the orchestrator decides the order with the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (state -> core/common/game; kinematics -> state/modelling/common/game/core; physics -> state/kinematics).
- [x] Simulation invariants in GUIDELINES.md hold (phases 1-3 are moves; phase 4 removes written-only fields; `stepWorld` stays pure).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

## After this series: the netcode plan (not planned here)

Per-datum codecs and redundancy; spawn parts and identity only on change; a tick-indexed ring buffer for state history and queued inputs (today `StateHistory` is a 256-entry deque with linear lookup); which datums are user-authoritative events (shots, switches, dashes) acknowledged by the server (docs/backlog/NEXT--2-revisit-event-handling.md).
