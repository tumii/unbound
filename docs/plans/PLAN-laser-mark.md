# PLAN-laser-mark: The wrist laser's mark resolved in the sim and replicated, like the marker turret's

Status: draft (parked: the bench showed sim p99 2.9 -> 29.4 ms per tick on skatepark_laser, against the 0.5 ms bound; the fixed-step 1 km march costs ~4000 samples per lasering agent per tick on the sim thread. Needs a faster solid march or a revised design first. Branch `worktree-agent-a961058b3eccf32be` holds steps 1-2, green)
Pair: normal
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 1 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen), CTF stat "Spotted carriers: marked enemies that later grabed the own flag"; the gap was found in planning: the server never learns what a wrist laser rests on.
Concept sources: guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support" (marks must be the same for every viewer); guidance/unbound - netcode.csv (server-authoritative, snapshots are truth; TARGET.md "Server-authoritative multiplayer with snapshot correction"). No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

What an agent's wrist laser rests on becomes authoritative sim state, like the marker turret's `marked_agent`: `stepWorld` casts each shown wrist laser once per tick and stores the agent it hits in `AgentLook::laser_mark`, which rides the snapshot. Today every client re-casts every teammate's laser from the replicated, quantized and interpolated aim against its own copy of the world, so teammates can disagree about who is tracked, and the server knows nothing. After this plan the team shares one answer, the laser owner's own client predicts the same mark from its true aim, and the server can credit spotting (PLAN-match-stats).

## Scope

- In:
  - `AgentLook::laser_mark` (`std::optional<std::uint64_t>`), written by `stepWorld` in the marker pass, serialized; snapshot version, kernel hash and replay invalidation together.
  - `visibility::laserTrackedAgents` reads `laser_mark` instead of casting (its `map` parameter goes away).
- Out (non-goals and follow-ups):
  - Drawn beams (`app/world_overlays.cpp`, `app/preview_overlays.cpp`) and the heavy's ballistic aim (`physics/ballistic_aim.cpp`) keep casting their own rays: they need the end point and their own tick.
  - Moving knowledge itself to the server; changing the marker turret.
  - ISSUE 26-09-28-20 (laser end past a surface): unchanged, the cast is the same function.

## Current state

- `unbound/state/agent.hpp` `AgentLook`: `view_yaw`, `view_pitch`, `aim_target`, `laser_on`, `large_laser_off`, `laser_warmup_ns`; `physics/physics_world.cpp` (~line 1943) writes the laser fields in `step()`.
- `unbound/kinematics/wrist_laser.hpp` `laserShown(state)`: the wrist laser is on (warm) for every viewer.
- `src/unbound/physics/laser_ray.hpp` `castLaserRay(agents, map, excluded_agent, origin, dir, range_mm, solid_step_mm)`, `k_marker_laser_range_mm` (1 km), `k_marker_laser_solid_step_mm` (250 mm). `eyePoint`, `aimDirFromViewAngles` in `unbound/kinematics/weapon_pose.hpp`.
- `src/unbound/physics/world_step.cpp` (~line 473): the marker pass steps every live marker turret over `next.agents` (this tick's post-step agents) before the projectile step.
- `src/unbound/sync/serialization.cpp` `putLook`/`getLook`; `DeployableLive::marked_agent` is an optional id on the wire (reuse its optional-u64 helper).
- `src/unbound/visibility/knowledge.hpp/.cpp` `laserTrackedAgents(world, map, side)`: (a) casts for every sensor with `laserShown`; (b) marker marks of the side; then keeps live subjects. Called by `stepKnowledge` and tests.
- Versions (STATUS): snapshot 68, kernel hash `0x22c65c65abb62f51`, replay header stores the snapshot version.

## Design

- `stepWorld`, in the marker pass, before the marker turrets are stepped: for every agent of `next.agents` with `armor > 0` and `laserShown(agent)`: `laser_mark = castLaserRay(next.agents, map, agent's id, eyePoint(agent), aimDirFromViewAngles(agent), k_marker_laser_range_mm, k_marker_laser_solid_step_mm).agent_id`; every other agent's `laser_mark` is empty. All casts read the agents as they are when the pass starts (write the marks after all casts), so agent order never matters.
- The mark is the raw first hit, of any team; consumers filter (knowledge keeps subjects of its side, stats keeps enemies of the owner).
- No new dependency: physics already reaches `kinematics:wrist_laser` and `laser_ray`.
- Cost: one 1 km ray per lasering agent per tick on the server and in client prediction. Measure with the bench laser scenario (`tools/bench/scenarios/`, the one with lasers) before and after; report the sim p99 delta in the commit message. Over 0.5 ms per tick on the 16-agent scenario goes back to the developer before merge (engineering bound).
- Versions: `k_snapshot_format_version` 68 -> 69, `k_kernel_identity_hash` rewritten (the serialized layout changes), recorded replays invalidated, in one commit (STATUS "Non-obvious constraints").

### Public API sketch

`unbound/state/agent.hpp` (`AgentLook`, after `laser_warmup_ns`):

```cpp
    /// The agent this agent's wrist laser rests on this tick: the first agent hit by its laser
    ///   ray (any team; never itself), empty while the laser is not shown (`laserShown`), the
    ///   agent is dead, or the ray ends on a solid or nothing. Written by stepWorld's marker pass
    ///   from this tick's post-step agents; replicated, so every viewer and the server read the
    ///   same mark.
    std::optional<std::uint64_t> laser_mark;
```

`src/unbound/physics/world_state.hpp` (`stepWorld`'s `\detail`, the marker-pass sentence):

```cpp
///   The marker pass first sets every agent's `look.laser_mark`: for an agent with armor > 0 and
///   laserShown, the agent_id of castLaserRay(the pass's agents, map, its own id, eyePoint,
///   aimDirFromViewAngles, k_marker_laser_range_mm, k_marker_laser_solid_step_mm); empty for every
///   other agent. All casts read the agents as the pass found them. Then the marker turrets step.
```

`src/unbound/visibility/knowledge.hpp`:

```cpp
/// \brief Ids of the enemies a laser of `side` rests on in `world`, ascending, no duplicates.
/// \detail (a) every non-subject agent with `armor > 0`: its `look.laser_mark`; (b) every
///   `k_marker_turret` deployable with `hitpoints > 0`, `marked_agent` set and belonging to the
///   side (numbered side: `spawn.team_id == side.team_id`; teamless side: `spawn.owner ==
///   side.agent_id`): its `marked_agent`. An id counts only when it names an agent of
///   `world.agents` with `armor > 0` that is a subject of `side`. Pure; casts no ray.
[[nodiscard]] std::vector<std::uint64_t> laserTrackedAgents(WorldState const& world,
                                                            KnowledgeSide side);
```

`stepKnowledge` keeps its signature (it still needs `map` for vision) and calls the new form.

## Acceptance criteria

1. With a shown wrist laser aimed at an agent, `stepWorld` sets the owner's `laser_mark` to that agent on the same tick; aimed at a solid in front of an agent, at nothing, with the laser not warm, or with the owner dead: empty. A large carrier's always-on laser (not `large_laser_off`) marks the same way.
2. Two agents lasering each other in one tick both get their marks regardless of their order in `world.agents`.
3. The mark survives serialize/deserialize (full and lean snapshots both carry agents); `k_snapshot_format_version` is 69, the kernel hash test passes with the new hash, and an old replay is refused with the existing version message.
4. A joined client's knowledge tracks the enemy a remote teammate's laser marks on the server, with no ray cast by the client for it; two clients on the same team agree on the tracked set.
5. Knowledge's other rules (spheres, vision, marker turrets, the 3 s track duration) are unchanged; existing knowledge tests pass after their worlds set `laser_mark` instead of relying on a cast.
6. The bench delta is reported; `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `stepWorld` (physics test on a flat test map with two or three agents, laser held long enough to be warm): mark set on an aimed agent; empty for a solid between (a box structure), for open sky, for a cold laser (fewer than the warm-up ticks), for a dead owner; aimed at a teammate the mark names the teammate (the mark is raw); order independence (swap the agents' vector order, same marks).
- Serialization: round trip with a mark and without; lean and full sections.
- `laserTrackedAgents`: (a) a sensor's mark on a subject counts; a mark on a teammate of the side does not; a dead sensor's mark does not; a mark naming a dead or absent agent does not; (b) unchanged marker cases; no ray is needed (a world whose geometry would block the ray still reports the mark it carries).
- Net session test (`LoopbackLink`): joiner A lasers an enemy bot; joiner B (A's teammate) sees A's `laser_mark` in its applied snapshot.
- Smoke: the existing `replay_test` / kernel identity tests pass with the new versions.
- Do not test: ray geometry already covered by `laser_ray_test`, the range and step constants, bench numbers.

## Playtest steps

- P-KNOW-xx (shared laser tracking): `./play --host` with `game_mode = tdm`, `bots = 3`, `bot_team = 2`, and one `./play --connect 127.0.0.1` on team 1 beside the host. The host holds the laser key on a bot 150 m away (beyond sight's full range): within 100 ms the bot shows full information (name, bar, path tube) on BOTH screens. Wrong: only the host sees it, or the client's tracking flickers while the host's beam stays on the bot.

## Sequencing

1. `AgentLook::laser_mark` + `putLook`/`getLook` + snapshot version bump + kernel hash rewrite + the `stepWorld` cast and its Doxygen, with the physics and serialization tests (one commit: the versions change together).
2. `laserTrackedAgents` reads the mark; drop its `map` parameter; update `stepKnowledge`, `app/knowledge_worker`/`local_knowledge`, `tools/scene_viewer` callers and the knowledge tests.
3. Net session test; bench measurement.
Each step builds on its own. Lands before PLAN-match-stats (whose spotting reads `laser_mark`); independent of render work.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold: the cast is pure and deterministic over the step's own state; the mark is an id (no float state); time unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
