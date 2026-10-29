# PLAN-joiner-remote-look: every viewer sees where others look and which way they jet

Status: in-progress
Pair: normal (recommended: a small sim-written state field with a snapshot version bump and a new kernel hash, a render signature change across three functions, and a client-side carry; every decision is written down, but it touches the sim and the wire, so not `low`)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "as joiner, the hosts view direction and jets are not shown (fixed view direction, no jet plume) => also killcam was broken then."
Concept sources: guidance/unbound - netcode.csv row ",(user),local filter gets updated continuously with local input and as often as possible by server data"; docs/TARGET.md "Clients predict locally and reconcile to server snapshots."; docs/plans/PLAN-ship-v0.md gating item 7 (combat legibility on a joined client). No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a joined client (`--connect`, to a listen host or a `--serve` server), every other agent's head, gun, arm and wrist laser follow where that agent looks. Its thrusters plume while it jets, with the exhaust pointing away from the direction it thrusts. A joiner's kill-cam, and every replay or kill-cam on the host, show the same.

The plume direction is a deliberate read of where an enemy is about to go (developer, planning session). Today only the host's live view has it, taken from a debug sample. Without these, a joiner cannot read aim or movement intent, which is the core of combat legibility for the v0 ship.

## Scope

- In:
  1. `AgentBody::jet_thrust_dir`: the unit direction of this tick's jet thrust, written by `step()`, never read by it, and serialized (snapshot version 69 → 70, new kernel hash).
  2. The 3D thruster exhaust (`render::thrusterDemand`) reads `jet_thrust_dir` from the agent's state instead of `PlayerDebugInfo::thrust_accel`. The now-unused `debug` parameter leaves `thrusterDemand`, `thrusterPodPoses` and `addThrusters`.
  3. `GameClient` carries every remote agent's whole replicated `AgentLook`, its `body.jetting` and its `body.jet_thrust_dir` from the newest applied snapshot through every predicted and replayed tick (the constructor's `initial` world before the first snapshot). This generalises today's laser-mark-only carry.
  4. Updated Doxygen on `GameClient`, `AgentBody::jet_thrust_dir` and the three render functions.
  5. Tests: unit, a deterministic server-to-client smoke, and a real listen-host-to-`runClientThread` smoke.
- Out (non-goals and follow-ups):
  - Changing how remotes move in prediction (holding their last controls between snapshots). Rejected in planning: remote motion between snapshots stays exactly as today.
  - Smoothing a remote's look between snapshots. It updates at the snapshot rate (20 Hz), so a fast flick reads as a few steps. Accepted.
  - Thrust magnitude on the wire: the ground-effect gain changes only the strength, never the direction. The plume's length and brightness stay as they are.
  - Remote ski dish, ski lock and attach visuals on a joined client (they stay at the neutral-input prediction, as `GameClient::presentation()` documents).
  - Remote spin direction flicker (issue 26-10-17-03, same root family, kept separate).
  - Bots' and side-view players' sent `view_yaw` (issue 26-09-07-19): an input-side problem, unchanged.
  - The minimap heading of a followed remote (`render/renderer3d_impl.cpp` ~606 still uses the velocity heading, and its comment wrongly says the view yaw is not on the wire).
  - `app/sound_feed.hpp` `withSnapshotLoopFields`: its `jetting` copy becomes redundant on the client path but stays correct; leave it.
  - The debug thrust arrows (`render/hud.cpp` ~1236, `render/renderer.cpp` ~1871, `render/hud_overlays_3d.cpp` ~295) keep reading `PlayerDebugInfo::thrust_accel`.
  - The 2D renderer draws no thrusters; nothing changes there.

## Current state

- Root cause of the look and plume (found in planning; the developer confirmed it against the playtest):
  - `GameClient::buildInput` (`src/unbound/client/game_client.cpp`) gives every agent except the local one `AgentInput{PlayerControls{}, {}}`.
  - `step()` copies the input's view angles, aim point and laser key into `AgentLive::look` verbatim (`src/unbound/physics/physics_world.cpp` ~1940), and `body.jetting` needs `controls.jet_held` (~676).
  - So after the first predicted or replayed tick past a snapshot, every remote in `GameClient::state()` has view yaw 0, level pitch, no aim target, laser off and `jetting == false`.
  - A joined client always runs at least one tick ahead of the newest snapshot (`k_client_lead_ticks`, `app/session.cpp`), so remotes always face world yaw 0 and never plume.
  - Every remote is affected, not only the listen host; the playtest had host plus one joiner.
- Root cause of the plume direction: `render::thrusterDemand` (`src/unbound/render/entity_effects.{hpp,cpp}` ~256/306) takes the exhaust from `-normalized(debug.thrust_accel)`.
  - Debug samples exist only where the sim stepped the agent with its real input: the host's live view.
  - A joined client's remotes and every replay or kill-cam (replays record no debug samples) fall back to `(0, 0, -1)`. The thrust direction is not on the wire.
- How `step()` makes the thrust (`physics_world.cpp` ~690–890):
  - A hover (`jetting`, no walk direction, `thrust_z == 0`) applies `(0, 0, k_gravity)`.
  - Otherwise it applies `normalized(walk_direction.x, walk_direction.y, thrust_z) * thrustAccel(suit) * ground_effect_gain`. The walk direction comes from the move keys and the view yaw, or from the slice direction when clamped.
  - Not jetting: `thrust_accel` is zero.
  - The held (materialising) branch (~1964–1974) sets `jetting = false`.
  - `toStoredNormal` (~77) rounds a direction to the `k_attach_normal_scale` (10000) grid that `ski_normal` and `ski_heading` use. `putNormal`/`getNormal` (`sync/serialization.cpp` ~378) write it as three `i16`.
- The rest of the wire is complete: `AgentLook` (all fields) and `AgentBody::jetting` are serialized (`putLook`/`getLook`, `putBool(b, body.jetting)` ~620).
- What a joiner draws and records: `runClientThread` (`app/session.cpp` ~3384) builds `render_world = client->state()`, publishes it (`SessionView::others`), and records it with `replay.clientWorld(...)` into the live rewind buffer that the kill-cam plays from (STATUS "Replay, spectating, kill-cam"). Renderers pose remote guns, arms and lasers from `weaponAimOf(state)` and light thrusters from `state.live.body.jetting`.
- Precedent: `GameClient::applyRemoteLaserMarks()` (private) carries each remote's `look.laser_mark` from `m_last_authoritative` after every predicted and replayed step. It is pinned by `src/unbound/net/net_session_test.cc` `NetSessionTest.AJoinersLaserMarkReachesItsTeammatesAppliedSnapshot`, whose agent happens to look along yaw 0.
- The carried fields cannot change a remote's predicted motion:
  - With default controls, `step()` reads the previous `body.jetting` only when `jet_held` is set (~676).
  - It reads the previous look only on firing, throw and placement paths (`action_gate.cpp`, `projectile.cpp`, `ballistic_aim.cpp`, `world_step.cpp` ~360). A remote has no actions in prediction.
  - It also reads it in `nextLargeLaserOff` and the laser warm-up, whose outputs are look fields that the carry overwrites again.
  - `jet_thrust_dir` is new and never read by `step()`.
  - The presentation fold reads none of them.
- Versions today (STATUS "Simulation core and determinism"): `k_snapshot_format_version` = 69 (`sync/serialization.hpp`), `k_kernel_identity_hash` = `0x07b4a1fe8045f577` (`physics/kernel_identity_test.cc`), `k_replay_format_version` = 3. A replay header stores the snapshot version, so the snapshot bump alone invalidates recorded files; the replay format stays 3.
- Related issues, none closed by this plan: low-26-10-17-03, low-26-09-07-19, low-26-09-30-36, low-26-09-30-05.

## Design

### 1. State and sim: `AgentBody::jet_thrust_dir`

- `unbound/state/agent.hpp`, `AgentBody`: new field `Vec3<double> jet_thrust_dir{};`, declared right after `jetting`.
- `src/unbound/physics/physics_world.cpp` `step()` writes it in two places:
  - Next to `out.live.body.jetting = jetting;` (~1888): `out.live.body.jet_thrust_dir = jetting ? toStoredNormal(normalized(thrust_accel)) : Vec3<double>{};`. `thrust_accel` is the tick's applied jet acceleration (~840); `normalized` of a zero vector is zero (`unbound/common/vec3.hpp`). Use the existing unwrap helpers to get a `Vec3<double>`.
  - The held branch (~1973), where `jetting = false`, sets it to zero as well.
- `step()` never reads `prev.live.body.jet_thrust_dir`. It is an output for viewers, so it does not join the "anything the sim reads" list.
- Wire, `src/unbound/sync/serialization.cpp`:
  - The body encoder writes `putNormal(b, body.jet_thrust_dir)` right after `putBool(b, body.jetting)`.
  - The decoder reads `getNormal(r)` at the same position.
  - No new range check: an `i16` over 10000 is bounded, like `ski_normal`.
- `k_snapshot_format_version` 69 → 70.
- `k_kernel_identity_hash`: set it to the value the failing `kernel_identity_test` reports. The commit message names the wire change, per that file's header rule.

### 2. Render: exhaust from state

- `src/unbound/render/entity_effects.{hpp,cpp}`:
  - `thrusterDemand` reads `state.live.body.jet_thrust_dir`. Rule: while `jetting`, the exhaust is `-jet_thrust_dir` when `dot(jet_thrust_dir, jet_thrust_dir) > 0.25` (a non-zero grid unit vector; 0.25 is an engineering choice that separates zero from unit with margin), else `(0, 0, -1)`.
  - The ski-lock and unlit cases are unchanged.
- Remove the `PlayerDebugInfo const& debug` parameter from `thrusterDemand`, `thrusterPodPoses` and `addThrusters`, where it was only passed down. Update the three `render::addThrusters` call sites in `src/unbound/render/renderer3d_impl.cpp` (~1537, ~1605, ~1629).
- Delete `k_thruster_min_thrust_mm_per_s2` from `src/unbound/render/entity_visual_tuning.hpp` (its only reader goes away).
- Fix the doc references in `entity_effects.hpp` ~285 and ~303 that name `debug`.
- `render:backend_3d` / `render:entity_effects` BUILD deps: drop `//unbound/state:debug` only if `scripts/unused_deps.py --check` flags it. Add nothing.

### 3. Client: carry the replicated look, jet bit and jet direction

- Module `//src/unbound/client:game_client` (`game_client.hpp`, `game_client.cpp`). No new target, dependency edge or BUILD change.
- Private data, replacing the laser-mark-only carry:
  - `struct CarriedRemote { AgentLook look; bool jetting = false; Vec3<double> jet_thrust_dir{}; };`
  - `std::unordered_map<std::uint64_t, CarriedRemote> m_carried;`: the carry source keyed by agent id, the local agent excluded. It is only looked up, never iterated.
  - `void rememberCarried(WorldState const& source);`: clears `m_carried` and fills it from every agent of `source` whose id is not `m_local_agent_id`.
  - `void applyCarriedRemotes();`: replaces `applyRemoteLaserMarks()`. For every non-local agent of `m_world` that `m_carried` holds, it writes `live.look`, `live.body.jetting` and `live.body.jet_thrust_dir` from it. Others are untouched.
- Call sites:
  - Constructor: `rememberCarried(m_world)` after `m_world` is initialised (no apply: `state()` is `initial` as given).
  - `predict`: `applyCarriedRemotes()` where `applyRemoteLaserMarks()` is called today.
  - `applySnapshot`: `rememberCarried(authoritative)` right after `m_world = authoritative;`, before the replay loop. Inside the loop, `applyCarriedRemotes()` replaces `applyRemoteLaserMarks()`.
  - `m_last_authoritative` and `foldAuthoritativeChanges` are unchanged.
  - Delete `applyRemoteLaserMarks`.
- Intended differences from today:
  - Before the first snapshot, remotes carry `initial`'s values instead of being cleared at the first `predict()`.
  - A remote absent from the carry source keeps what `stepWorld` produced, which is also an empty mark with default controls.

### Consequences (no extra code)

- Joined clients, the live rewind buffer and kill-cam, client and host recordings, and replay playback all carry the real look, jet bit and jet direction. Old recordings are rejected by the version bump.
- Teammates' client-local enemy-information sight cones (`visibility/knowledge.cpp`, `aimDirFromViewAngles(sensor)`) point where those teammates look.

### Threads, numbers

- Threads: unchanged.
- Numbers:
  - Snapshot version 70: +1, the documented bump rule.
  - Kernel hash: whatever the test reports.
  - The 0.25 exhaust threshold: an engineering choice, stated above.
  - Grid `k_attach_normal_scale`: existing.

### Public API sketch

`unbound/state/agent.hpp`, `AgentBody`:

```cpp
    /// The unit direction of this tick's jet thrust (the way it pushes the body), on the
    ///   k_attach_normal_scale grid, or zero when `jetting` is false. step() writes
    ///   `toStoredNormal(normalized(a))` with `a` the jet acceleration it applied this tick:
    ///   `(0, 0, 1)` for a hover (jet held with no walk direction and no `thrust_z`), else the
    ///   vectoring direction `normalized(walk.x, walk.y, thrust_z)` (walk from the move keys and
    ///   the view yaw, or along the slice when clamped). A held (materialising) body writes zero.
    ///   step() never reads it: it rides the snapshot so every viewer (host, joined client,
    ///   replay, kill-cam) can point the exhaust opposite it.
    Vec3<double> jet_thrust_dir{};
```

`src/unbound/render/entity_effects.hpp`:

```cpp
/// \brief The thruster demand of `state`, whose drawn board (feet) faces `board_up`.
/// \pre `board_up` unit.
/// \detail By case, first match:
///   - `state.live.body.jetting`: lit; exhaust `-state.live.body.jet_thrust_dir` when its squared
///     length exceeds 0.25 (a stored unit direction), else `(0, 0, -1)`.
///   - `presentation.ski_lock_assisting`: lit; exhaust `(board_up.x, board_up.y, -board_up.z)`
///     (unchanged text).
///   - otherwise: not lit; exhaust `(0, 0, -1)`.
///   (remaining unchanged text) Pure.
[[nodiscard]] ThrusterDemand thrusterDemand(unbound::PlayerState const& state,
                                            unbound::AgentPresentation const& presentation,
                                            unbound::Vec3<double> const& board_up);

/// (existing Doxygen, with `D = thrusterDemand(state, presentation, torso...up)`)
[[nodiscard]] ThrusterPodPoses thrusterPodPoses(unbound::PlayerState const& state,
                                                unbound::AgentPresentation const& presentation,
                                                unbound::WeaponAim const& aim,
                                                unbound::BodyMotion const& motion,
                                                unbound::ThrusterClearance const& clearance);

/// (existing Doxygen, `P = thrusterPodPoses(state, presentation, aim, motion, ...)`)
void addThrusters(unbound::render3d::EntityRenderer& entity_renderer, unbound::GameMap const& map,
                  unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
                  unbound::TickPoint now, unbound::WeaponAim const& aim, SDL_FColor body_color,
                  SDL_FColor armor_color, SDL_FColor effect_color, unbound::BodyMotion const& motion,
                  SuitModel model, SuitMeshTable const& meshes);
```

`src/unbound/client/game_client.hpp` (signatures unchanged; Doxygen replaced):

```cpp
/// \brief Client-side simulation: runs the same deterministic stepWorld kernel locally to predict
///   ahead of the authoritative server, then reconciles on each snapshot by rolling back to it and
///   replaying the client's own logged controls and actions forward.
/// \detail Every other agent is predicted with default controls and an empty action list between
///   snapshots, so a remote never fires, switches, dashes or jets in prediction; its replicated
///   look, jet bit and jet direction are carried from the newest snapshot instead (state()).
///   Headless (no SDL) so it's unit-testable and the app can wrap it.
/// \todo ISSUE 26-09-02-07 Unified simulation buffer and future positioning (design note)
class GameClient {

    /// \brief Constructs from the server's initial state.
    /// \detail (existing text unchanged) ... `initial` is also the carry source of state() until
    ///   the first applySnapshot.
    /// \pre `first_action_seq > 0`.
    GameClient(GameMap map, std::uint64_t local_agent_id, WorldState initial,
               std::size_t input_log_capacity, std::uint64_t first_action_seq = 1);

    /// \brief (unchanged)
    /// \detail (existing text unchanged) ... After the step, every remote agent carries its look,
    ///   jet bit and jet direction from the carry source (state()).
    [[nodiscard]] PredictedTick predict(PlayerInputState local_input,
                                        std::vector<AgentDebugSample>* debug_out = nullptr);

    /// \brief (unchanged)
    /// \detail (existing text unchanged up to the lean-snapshot sentence) ... `authoritative`
    ///   becomes the carry source of state() before the first replayed step, and after every
    ///   replayed step every remote agent carries its look, jet bit and jet direction from it
    ///   (state()).
    void applySnapshot(WorldState const& authoritative, bool full = true,
                       std::uint64_t actions_received = k_every_action_received);

    /// \brief The predicted world: the last snapshot advanced by the replayed and predicted local
    ///   ticks, with every remote agent's look, jet bit and jet direction as the server last sent
    ///   them.
    /// \detail The carry source is the `authoritative` world of the newest applySnapshot call, or
    ///   the constructor's `initial` before the first. After every predict() step and every
    ///   replayed step of applySnapshot, each agent of state() whose `agent_id` differs from
    ///   localAgentId() and that the carry source holds under the same `agent_id` gets that source
    ///   agent's whole `live.look` (view_yaw, view_pitch, aim_target, laser_on, large_laser_off,
    ///   laser_warmup_ns, laser_mark), its `live.body.jetting` and its `live.body.jet_thrust_dir`,
    ///   unchanged. Without this, remotes step with default controls and would read as view yaw 0,
    ///   level pitch, no aim target, laser off, not jetting and no jet direction.
    /// \detail A remote the carry source does not hold keeps what stepWorld produced. The local
    ///   agent's look, jet bit and jet direction are always its own prediction's (from its own
    ///   controls), never the carry source's.
    /// \detail The carry never changes motion: every other field of a remote (body position,
    ///   velocity, grounded, ski and attach state, vitals, slots, arm, grapple, melee) is exactly
    ///   what stepping the same worlds with that remote on default controls and no actions gives.
    ///   Right after construction, before any predict(), state() is `initial` as given.
    WorldState const& state() const { return m_world; }
```

## Acceptance criteria

1. `step()` writes `jet_thrust_dir` per its Doxygen for every suit (light, medium, heavy):
   - hover → `(0, 0, 1)`;
   - forward at view yaw θ with `thrust_z == 0` → the horizontal unit at θ;
   - forward plus `thrust_z == 1` → the normalized diagonal;
   - strafe → the heading rotated ±90°;
   - clamped → along the slice direction;
   - not jetting (jet not held, or too little energy to initiate) → zero;
   - held spawn body → zero.

   Every component is on the 1/10000 grid.
2. `step()` output does not depend on the previous tick's `jet_thrust_dir`: two prev states that differ only in it step to identical results.
3. `jet_thrust_dir` survives `serializeWorldState`/`deserializeWorldState`, full and lean, bit-exact for grid values.
4. `k_snapshot_format_version` is 70, `k_kernel_identity_hash` is updated, `k_replay_format_version` stays 3, and `tools/run_tests.sh` is green.
5. `thrusterDemand` while jetting:
   - exhaust `-jet_thrust_dir` for a stored unit direction;
   - `(0, 0, -1)` for a zero one;
   - lit either way.

   Ski-lock and unlit cases are unchanged. No `PlayerDebugInfo` parameter remains on `thrusterDemand`, `thrusterPodPoses` or `addThrusters`; `k_thruster_min_thrust_mm_per_s2` is gone.
6. After any sequence of `GameClient::predict()` and `applySnapshot()` calls, every remote that the newest applied snapshot holds (or `initial`, before the first) has `live.look` (all seven fields), `body.jetting` and `body.jet_thrust_dir` equal to that source agent's.
7. A remote's `body.position`, `body.velocity` and `vitals.energy` in `state()` are bit-identical to stepping the same snapshot with that remote on `AgentInput{PlayerControls{}, {}}`. Its carried `jetting == true` does not make it thrust or drain energy in prediction.
8. The local agent's `look.view_yaw`, `look.view_pitch`, `body.jetting` and `body.jet_thrust_dir` in `state()` follow its own predicted controls, never the snapshot's.
9. `applyRemoteLaserMarks` no longer exists. `NetSessionTest.AJoinersLaserMarkReachesItsTeammatesAppliedSnapshot` passes unchanged.
10. In the real-host smoke, the joiner's published `SessionView::others` entry for the host ego carries the host's sent `view_yaw` and `view_pitch`.
11. The diff touches no file under `src/unbound/net/` or `src/unbound/app/` except tests, and in `src/unbound/physics/` only `physics_world.cpp` and `kernel_identity_test.cc` (plus any physics tests the coder must touch to keep the tree green). `sync/` changes only `serialization.{hpp,cpp}` and tests. `unbound/` changes only `state/agent.hpp`.

## Test contract

Locations:

- `src/unbound/physics/physics_world_test.cc`: `step()` and `jet_thrust_dir`.
- `src/unbound/sync/serialization_test.cc`: round trip.
- `src/unbound/render/entity_effects_test.cc`: `thrusterDemand`.
- `src/unbound/client/game_client_test.cc`: carry unit tests.
- `src/unbound/net/net_session_test.cc`: deterministic smoke.
- `src/unbound/app/session_test.cc`: real-thread smoke.

Helpers: `testing/net_test_util.hpp` (`makeFlatMap`, `makeAgent`, `worldSignature`), `unbound/common/angle.hpp` (`yawToQuantum`, `pitchToQuantum`).

`step()` and `AgentBody::jet_thrust_dir`:

- Classes:
  - hover (jet held only);
  - forward at a non-zero yaw;
  - strafe left and right;
  - forward plus `thrust_z` up;
  - `thrust_z` down alone;
  - clamped session with left/right keys (direction along `slice.direction`);
  - jet not held;
  - jet held with energy below the initiate threshold from a non-jetting prev;
  - held spawn body with jet held.

  Assert each against the Doxygen formula: compare to `normalized(...)` of the same inputs, rounded to the grid, never to hand-written decimals.
- Each class runs for light, medium and heavy (parameterise).
- Grid: every component times 10000 is an integer.
- Independence: two prev states identical except `jet_thrust_dir` (zero vs a unit vector) under the same input step to `PlayerState`s whose serialized bytes are equal.
- Do not test thrust magnitudes or the ground-effect gain.

Serialization:

- A world whose agents hold assorted grid `jet_thrust_dir` values (zero, axis units, a diagonal) round-trips bit-exact in a full and a lean snapshot.
- A buffer stamped with the previous version is rejected (the existing stale-version test covers this; keep it green).

`thrusterDemand(state, presentation, board_up)`:

- Classes:
  - `jetting` with a stored unit `jet_thrust_dir` (several directions, including horizontal and up): lit, exhaust exactly its negation.
  - `jetting` with a zero `jet_thrust_dir`: lit, `(0, 0, -1)`.
  - Not jetting with `ski_lock_assisting`: the board rule.
  - Neither: unlit, `(0, 0, -1)`.
  - Jetting wins over ski-lock assist.
- Do not test the 0.25 threshold value itself.

`GameClient::state()` after `predict` and `applySnapshot`:

- **Remote with non-default look, jetting and direction.**
  - `initial` with the local agent and one remote whose look has a quarter-turn yaw, non-zero pitch, an aim target, `laser_on`, warm-up at `k_laser_warmup_ns`, `large_laser_off`, and a `laser_mark` naming the local agent; plus `jetting == true` and `jet_thrust_dir` a grid unit vector that is not straight up.
  - After one predict, and after several, all of these are equal field by field.
- **Carry source switches on applySnapshot.**
  - Predict a few ticks, then apply an `authoritative` world behind the client's tick (at least one replay step) with a different look, `jetting == false` and a zero direction.
  - After the call and after further predicts, the remote carries the new values (no stale true or direction).
- **Zero replay steps.** A snapshot at the client's current tick: same carry.
- **Lean snapshot** (`full == false`): same carry.
- **Before the first snapshot.**
  - Right after construction, `state()` equals `initial`'s agents.
  - After one predict, the remote carries `initial`'s values.
- **Agent set.**
  - A remote new in a snapshot carries that snapshot's values.
  - A remote absent from the newest snapshot is absent from `state()`.
- **Local agent.**
  - Snapshot look of yaw A, `jetting == true`, a direction D.
  - Predict with its own controls at yaw B ≠ A and `jet_held == false`.
  - Result: `view_yaw == yawToQuantum(B)`, `jetting == false`, `jet_thrust_dir` zero.
- **Motion invariance.**
  - A remote with snapshot `jetting == true`, a non-zero direction and full energy: predict k ≥ 2 ticks.
  - Separately, step the same snapshot k times with `stepWorld` directly: the remote on `AgentInput{PlayerControls{}, {}}`, the local agent on the same stamped controls (`PredictedTick::controls`).
  - The remote's position, velocity and energy are equal, and `worldSignature` is equal.
- **Suits.** The first class for light, medium and heavy.

Deterministic smoke, `net_session_test.cc`:

- Pattern of `AJoinersLaserMarkReachesItsTeammatesAppliedSnapshot`: `GameServer` on `makeFlatMap()`, agents A and B, `GameClient client_b`, `LoopbackLink`.
- Each server tick, A's input has `view_yaw = yawToQuantum(pi / 2)`, a non-zero pitch, `move_forward = true` and `jet_held = true`, from a fresh spawn with full energy.
- After B has applied a snapshot in which the server's A has `jetting == true`, and has predicted past it:
  - B's A has that snapshot's `view_yaw`, `view_pitch`, `jetting == true`, and `jet_thrust_dir` equal to the server A's at that snapshot, which is non-zero with a positive y component.
- Then release jet and pull a newer snapshot with the server's A not jetting:
  - B's A reads `jetting == false` and a zero direction.

Real-thread smoke, `session_test.cc`:

- Copy the `JoinFunnelBypassRegressionTest.RemoteJoinerSpawnsOnTheLoadoutsDefaultSlotNotMelee` scaffold, including `GTEST_SKIP` without loopback UDP.
- A `GameHost` whose initial world holds the host ego (`k_ego_agent_id`, spawned with `makeSpawnState`). `host.setLocalInput` is set every pumped tick to a quarter-turn `view_yaw` and a non-zero `view_pitch`.
- A real `runClientThread` joiner, pumped until it has a body plus the existing net wait.
- Then `session_view_buffer.read().others` holds `k_ego_agent_id` with those `view_yaw` and `view_pitch`.

Must not be tested:

- The snapshot cadence, `k_client_lead_ticks`, or ticks of lead.
- The 0.25 threshold.
- Thrust magnitudes or energy literals: compare against `stepWorld` references.
- The kernel hash's value, or the version number as a literal (use the constant).
- Private names (`CarriedRemote`, `m_carried`, `rememberCarried`, `applyCarriedRemotes`).

## Playtest steps

Area `P-NET`; the orchestrator numbers them.

Settings for all steps:

- Map `testbed`, tdm, bots off, 3D renderer, first person.
- Host machine: `./play --host`. Joiner: `./play --connect <host LAN IP>` from a second machine.
- `127.0.0.1` from a second instance on the same machine is enough for steps 1–3.
- `kill_cam` on, `spectator_rewind_buffer` on, `respawn_delay_s` 3 (defaults).

1. **Host look, seen by the joiner.** Opposite teams, 20–30 m apart. The joiner watches while the host:
   - turns slowly once around: head, gun and arms turn with it the whole way.
   - looks fully up, then fully down: gun and head pitch with it.
   - holds the wrist laser: the beam points where the host aims.

   Repeat in third person on the joiner (`bind_toggle_view`).
   - Wrong: the host faces one world direction whatever it does.
   - Over: the host snaps between two headings at a steady rhythm.
   - Expected and accepted: a fast 180° flick reads as a few steps.
2. **Plume direction, seen by the joiner.** The host, airborne, holds jet:
   - alone: exhaust straight down;
   - with forward: exhaust backwards, away from the way the host is facing;
   - with strafe left: exhaust to the host's right;
   - with jet down (`thrust_z` down): exhaust upwards.

   The plume goes out when the host releases jet.
   - Wrong: the exhaust always points down, or toward the thrust direction.
   - Over: the exhaust swings between two directions while the host holds steady keys, or flickers on and off.
   - Compare with the host's view of the joiner doing the same; both read alike.
3. **Kill-cam from the host's eyes.** The host kills the joiner with a disc launcher from about 20 m while facing it, jetting forward during the shot.
   - The joiner's kill-cam shows the host's first person looking at the joiner, the disc leaving toward the joiner.
   - Wrong: the view looks along a fixed world direction.
4. **Replay.** On the host: `/record start`, repeat step 2 with the joiner, `/record stop`, then `./play --replay replays/<file>`. The plumes in playback point as in step 2, for both agents.
   - Wrong: straight down for everyone.
   - A recording made before this change is rejected with an error.
5. **Dedicated server, two joiners.** `./play --serve`, two clients `--connect` on opposite teams. Repeat steps 1–3 between the two joiners.
6. **Teammate enemy information.** Host and joiner on the same team, bots on. The host faces a bot at 50 m that the joiner cannot see.
   - The joiner gets the bot's enemy-information corners from the host's sight.
   - Wrong: the corners appear only when the host faces world +x.

## Sequencing

1. **Wire field (coder, one commit; message names the snapshot layout change):**
   - `unbound/state/agent.hpp`: the field and its Doxygen.
   - `physics_world.cpp`: both writes.
   - `serialization.cpp`: encode and decode.
   - `serialization.hpp`: `k_snapshot_format_version` = 70.
   - `kernel_identity_test.cc`: the new hash.

   `tools/run_tests.sh` green.
2. **Render (coder, one commit):**
   - `thrusterDemand` reads the field.
   - Drop `debug` from the three functions and the three `renderer3d_impl.cpp` call sites; delete `k_thruster_min_thrust_mm_per_s2`; update the doc references.
   - To keep the tree building and green, mechanically update the existing call sites in `render/entity_effects_test.cc` and `app/ski_board_smoke_test.cc`: drop the `debug` argument. Where a test set `debug.thrust_accel` to steer the exhaust, set the state's `jet_thrust_dir` to `toStoredNormal`-style grid units with the same direction instead.
   - Run `python3 scripts/unused_deps.py --check`.
3. **Client carry (coder, one commit):** `game_client.{hpp,cpp}` per Design §3; delete `applyRemoteLaserMarks`.
4. **Tester:** step and serialization tests (after step 1).
5. **Tester:** `thrusterDemand` tests (after step 2).
6. **Tester:** `GameClient` unit tests, the `net_session_test.cc` smoke, then the `session_test.cc` smoke (after step 3).

Each step builds and leaves a green tree on its own.

Parallel work: none in flight. The default keymap, UI scale, quit flow and ski drag changes are on `main`; line numbers in "Current state" may predate them, so locate by symbol.

Docs for the orchestrator on landing:

- STATUS "Simulation core and determinism": snapshot version 70 and the new kernel hash.
- The line "a joined client derives other agents' dash and shield block from snapshot changes" gains "and carries every remote's look, jet bit and jet direction from the newest snapshot".
- STATUS "Rendering 3D": the exhaust points opposite the replicated `jet_thrust_dir` on every viewer.
- File the follow-up issues below.

## Out of scope / follow-ups (for the orchestrator to file as issues)

- Remote look smoothing between snapshots on a joined client (20 Hz steps on fast flicks).
- Remote ski dish, ski lock and attach visuals on a joined client (neutral-input prediction); check whether they show at all.
- Minimap heading of a followed remote: use the replicated view yaw, and correct the stale comment in `render/renderer3d_impl.cpp` ~606.
- `withSnapshotLoopFields`' `jetting` copy is redundant on the client path; leave it or drop it in a sound-feed pass.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (version +1 by rule, hash from the test, 0.25 as a stated engineering choice, grid existing).
- [x] No new dependency edge violates MAP.md; no include cycle (render already reads `state:agent`; the client already depends on it).
- [x] Simulation invariants in GUIDELINES.md hold (`stepWorld` stays pure and deterministic; the new field is fixed-grid, written only, serialized; version, hash and replay invalidation move together).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
