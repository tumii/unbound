# PLAN-laser-mark: The wrist laser's mark resolved in the sim and replicated, like the marker turret's

Status: ready (starts after PLAN-region-skip is done; continues on branch `worktree-agent-a4748a854db21e08a`)
Pair: normal
Backlog source: docs/backlog/game-modes-and-scoring.md (plan 1 of 5: laser-mark -> match-stats -> mode-scoring -> suit-limits -> match-summary-screen), CTF stat "Spotted carriers: marked enemies that later grabed the own flag"; the gap was found in planning: the server never learns what a wrist laser rests on. A first attempt was parked over its sim cost (bench `skatepark_laser` sim p99 2.9 -> 29.4 ms per tick: every lasering agent marched 1 km of 25 cm samples per tick). Decided with the developer: the mark's own query tests capsules first and marches only on a candidate hit, the march is made cheap by PLAN-clearance-skip, and the mark is still resolved every tick. The second attempt (after PLAN-clearance-skip) still added ~6.3 ms sim p99 on an idle machine (2.9 -> 9.3 ms, base-vs-base 0.06 ms). Its profile put the cost in region point-in-polygon tests (`pointInPlanShape` via `pointInSolidColumn`, 8.2 % of all samples under `laserRayAgent`), because skatepark's region index lists a solid stadium region in every cell. PLAN-region-skip removes that cost; this plan then only finishes and measures the kept branch.
Concept sources: guidance/unbound - core features.csv row ",""...being a spectator """"e-sport"""""",implies good observer/replay support" (marks must be the same for every viewer); guidance/unbound - netcode.csv (server-authoritative, snapshots are truth; TARGET.md "Server-authoritative multiplayer with snapshot correction"). No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

What an agent's wrist laser rests on becomes authoritative sim state, like the marker turret's `marked_agent`. Each tick, `stepWorld` asks for every shown wrist laser which agent the laser rests on, and stores the answer in `AgentLook::laser_mark`, which rides the snapshot. Today every client re-casts every teammate's laser from the replicated, quantized and interpolated aim against its own copy of the world, so teammates can disagree about who is tracked, and the server knows nothing. After this plan the team shares one answer, the laser owner's own client predicts the same mark from its true aim, and the server can credit spotting (PLAN-match-stats, ISSUE 26-10-28-11).

## Scope

- In:
  - `laserRayAgent` in `physics/laser_ray.hpp`: the agent a laser ray ends on, testing capsules first and marching solids only up to a candidate hit; always equal to `castLaserRay(...).agent_id`.
  - `AgentLook::laser_mark` (`std::optional<std::uint64_t>`), written by `stepWorld` in the marker pass with `laserRayAgent`, serialized; snapshot version, kernel hash and replay invalidation together.
  - `visibility::laserTrackedAgents` reads `laser_mark` instead of casting (its `map` parameter goes away).
  - The sim cost gate on the bench, measured with lasers that land (the bench aim from PLAN-clearance-skip).
- Out (non-goals and follow-ups):
  - Drawn beams (`app/world_overlays.cpp`, `app/preview_overlays.cpp`) and the heavy's ballistic aim (`physics/ballistic_aim.cpp`) keep calling `castLaserRay`: they need the end point and their own tick.
  - Crediting laser spotting in the match stats (ISSUE 26-10-28-11 becomes actionable; it stays open for PLAN-match-stats or its follow-up).
  - A resolve cadence (marks every N ticks): not wanted; if the gate fails, it goes back to the developer.
  - Moving knowledge itself to the server; changing the marker turret.
  - ISSUE 26-09-28-20 (laser end past a surface): unchanged, the march is the same.

## Current state

- PLAN-clearance-skip has landed: `clearanceAlong` skips provably empty samples with unchanged results, and the bench `aim_at` faces from the eye, so in `skatepark_laser` agents 1, 2, 3, 9, 10, 11 (wrist lasers) and the heavies 6, 7, 14, 15 (large-carrier lasers, always on) rest their lasers on their opposite 150 m away.
- PLAN-region-skip has landed: the region index lists a region only where its shape reaches, and a clear square tolerates void regions and solid regions whose span the sample is outside, so lower-floor skatepark rays skip their column tests.
- Branch `worktree-agent-a4748a854db21e08a` (worktree `.claude/worktrees/agent-a4748a854db21e08a`, kept by the orchestrator), HEAD `2af11d6`, already implements the Design below:
  - `2f18836` "Wrist laser mark: stepWorld casts each shown laser into AgentLook::laser_mark, replicated": `unbound/state/agent.hpp` field and Doxygen, `sync/serialization.cpp` `putLook`/`getLook` (presence byte + u64, a presence byte above 1 throws `deserialize: bad laser_mark`), `k_snapshot_format_version` 68 -> 69, `physics/kernel_identity_test.cc` hash `0x07b4a1fe8045f577`, `physics/world_state.hpp` `\detail` sentence.
  - `657af31` "laserRayAgent: capsules first, march only up to a candidate hit; stepWorld's marker pass uses it", with a capsule-first test.
  - `fda4e43` "Knowledge: laserTrackedAgents reads laser_mark, casts no ray, drops its map parameter": `visibility/knowledge.hpp/.cpp`, `visibility/BUILD.bazel` (drops `//src/unbound/physics:sim` and `//unbound/kinematics:wrist_laser`), `knowledge_test.cc` (sets `laser_mark` via `markWithLaser`).
  - `2af11d6`: a clean merge of main `007c1bf`. `tools/run_tests.sh` and the merge gates have not been run on it; there has been no tester pass, so the `stepWorld`, serialization, `laserRayAgent` class and net tests of the test contract are mostly missing.
  - Idle-machine bench of `2af11d6` vs `007c1bf` (its `.handover/bench3/`, untracked): `skatepark_laser` `sim.step_world` p99 2909 -> 9385 µs, `knowledge.step` p99 ~10.2 -> ~1.3-2.2 ms; `skatepark_knowledge` (no lasers) unchanged, so the marker pass costs nothing without a shown laser.
- `src/unbound/physics/laser_ray.hpp/.cpp` `castLaserRay(agents, map, excluded_agent, origin, dir, range_mm, solid_step_mm)`: capsules first (`capsuleEntry` per agent); with an entry at `t <= solid_step_mm` it returns that agent with no march; otherwise it marches `clearanceAlong` to `min(range_mm, nearest entry)`, so a miss marches the full range only to compute `end`. Constants `k_marker_laser_range_mm` (1 km), `k_marker_laser_solid_step_mm` (250 mm).
- `unbound/kinematics/wrist_laser.hpp` `laserShown(state)`; `eyePoint`, `aimDirFromViewAngles` in `unbound/kinematics/weapon_pose.hpp`.
- `src/unbound/physics/world_step.cpp` (~line 473): the marker pass steps every live marker turret over `next.agents` (this tick's post-step agents) before the projectile step.
- `src/unbound/visibility/knowledge.hpp/.cpp` on main: `laserTrackedAgents(world, map, side)` casts `castLaserRay` per sensor with `laserShown`; called by `stepKnowledge` and tests.
- Versions on main (STATUS): snapshot 68, kernel hash `0x22c65c65abb62f51`; the replay header stores the snapshot version.

## Design

- Continue in the kept worktree; merge current main (with PLAN-region-skip) into it. If main's snapshot version is no longer 68, set the branch's to main's + 1; recompute the kernel hash by running the kernel identity test and taking the reported hash (do not keep the branch's literal if main's sim changed since `007c1bf`). The bullets below describe what the branch already does; check it against them, do not rewrite it.
- `laserRayAgent` (new, `physics/laser_ray.cpp`): factor the capsule loop of `castLaserRay` into an anonymous-namespace helper returning the nearest entry `(t, agent_id)` within `range_mm`. `laserRayAgent` returns empty when there is none, the agent when `t <= solid_step_mm`, and otherwise the agent unless `clearanceAlong(map, origin_mm, dir, min(range_mm, t), solid_step_mm, solid_step_mm)` hits at `max(distance_mm, solid_step_mm) < t`. These are `castLaserRay`'s own rules, so the two always agree. `castLaserRay` uses the same helper; its results do not change.
- `stepWorld`'s marker pass (replacing the branch's `castLaserRay(...).agent_id`): for every agent of `next.agents` with `armor > 0` and `laserShown(agent)`, `laser_mark = laserRayAgent(next.agents, map, agent's id, eyePoint(agent), aimDirFromViewAngles(agent), k_marker_laser_range_mm, k_marker_laser_solid_step_mm)`. Every other agent's `laser_mark` is empty. All queries read the agents as the pass found them (write the marks after all queries), so agent order never matters. Every tick, no cadence.
- The mark is the raw first hit, of any team; consumers filter (knowledge keeps subjects of its side, stats keeps enemies of the owner).
- No new dependency: physics already reaches `kinematics:wrist_laser` and `laser_ray`; knowledge loses its `physics:sim` edge (MAP.md's visibility entry changes for the orchestrator).
- Kernel hash: `laserRayAgent` equals `castLaserRay(...).agent_id`, so the hash is the one the cast version gives on the same base.
- Cost gate (engineering bound from the first attempt): on `skatepark_laser` (16 agents, 10 lasers on targets 150 m away), the `sim` row's p99 with this plan minus main's p99 is at most 0.5 ms (`bazel build -c opt //tools/bench`, `tools/bench/compare.py main_out plan_out`). Over the bound, it goes back to the developer before merge. Also report `knowledge.step` (it no longer casts) in the same output.
- Versions: `k_snapshot_format_version` +1, `k_kernel_identity_hash` rewritten (the serialized layout changes), recorded replays invalidated, in one commit (STATUS "Non-obvious constraints").

### Public API sketch

`src/unbound/physics/laser_ray.hpp` (new, after `castLaserRay`):

```cpp
/// \brief The agent the laser ray origin + t * dir, 0 < t <= range_mm, ends on, or empty:
///   always `castLaserRay(agents, map, excluded_agent, origin, dir, range_mm,
///   solid_step_mm).agent_id`.
/// \pre `dir` is a unit vector; `range_mm > 0`; `solid_step_mm > 0`.
/// \detail Tests the capsules first (castLaserRay's candidates (a), `excluded_agent` skipped, a
///   ray starting inside or on a capsule not a hit on it). With no capsule entry within range it
///   returns empty without marching solids. With the nearest entry at distance t, it returns that
///   agent when t <= solid_step_mm; otherwise it marches solids only up to t (castLaserRay's (b)
///   with range min(range_mm, t)) and returns the agent unless a solid sample lies nearer than t
///   (an agent and a solid at equal distance give the agent). Deployables are not solid for the
///   ray. Pure; safe to call from several threads at once.
[[nodiscard]] std::optional<std::uint64_t> laserRayAgent(std::span<PlayerState const> agents,
                                                         GameMap const& map,
                                                         std::optional<std::uint64_t> excluded_agent,
                                                         Vec3<Length> const& origin,
                                                         Vec3<double> const& dir, double range_mm,
                                                         double solid_step_mm);
```

`unbound/state/agent.hpp` (`AgentLook`, after `laser_warmup_ns`; as on the branch):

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
///   laserShown, laserRayAgent(the pass's agents, map, its own id, eyePoint,
///   aimDirFromViewAngles, k_marker_laser_range_mm, k_marker_laser_solid_step_mm); empty for every
///   other agent. All queries read the agents as the pass found them. Then the marker turrets
///   step.
```

`src/unbound/visibility/knowledge.hpp` (as on the branch):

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

`stepKnowledge` keeps its signature (it still needs `map` for vision) and calls the new form. Wire: `putLook` appends after `laser_warmup_ns` a u8 presence (0 or 1) then, when 1, the u64 id; a presence byte above 1 is a decode error.

## Acceptance criteria

1. `laserRayAgent` equals `castLaserRay(...).agent_id` for every input class of the test contract.
2. With a shown wrist laser aimed at an agent, `stepWorld` sets the owner's `laser_mark` to that agent on the same tick. Aimed at a solid in front of an agent, at nothing, with the laser not warm, or with the owner dead, the mark is empty. For each suit (light, medium, heavy) as owner and as target, the mark holds on level ground at 6 m and at 150 m. A large carrier's always-on laser (not `large_laser_off`) marks the same way.
3. Two agents lasering each other in one tick both get their marks regardless of their order in `world.agents`.
4. The mark survives serialize/deserialize (full and lean snapshots both carry agents). A presence byte above 1 is rejected. The snapshot version is main's + 1, the kernel hash test passes with the new hash, and an old replay is refused with the existing version message.
5. A joined client's knowledge tracks the enemy a remote teammate's laser marks on the server, with no ray cast by the client for it; two clients on the same team agree on the tracked set.
6. Knowledge's other rules (spheres, vision, marker turrets, the 3 s track duration) are unchanged; the knowledge tests pass with their worlds setting `laser_mark`.
7. The commit message carries the `compare.py` output for `skatepark_laser` (main vs this plan); `sim` p99 delta is at most 0.5 ms.
8. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `laserRayAgent` vs `castLaserRay(...).agent_id` on the same arguments (physics test, flat test map and a box structure): a ray onto an agent with clear sight; an agent behind a box (solid nearer); an agent in front of a box; the agent entry within one solid step of the origin; nothing on the ray (open sky, and ground ahead); the excluded agent on the ray (ignored, the agent behind it counts); the origin inside a capsule (no hit on that capsule); two agents on the ray (the nearer); an agent beyond `range_mm`; a fan of directions around a capsule's silhouette (grazing). Equality in every case; the expected agent named where the class decides it.
- `stepWorld` (physics test, flat map, laser held long enough to be warm; warm-up from `nextLaserWarmup`, not a literal): mark set on an aimed agent; empty for a box between, for open sky, for a cold laser (one tick short of warm), for a dead owner. Aimed at a teammate, the mark names the teammate (the mark is raw). Order independence: swap the agents' vector order, same marks. Every suit as owner and target at 6 m and 150 m. A heavy with a large weapon current and `large_laser_off` false marks without `laser_held`.
- Serialization: round trip with a mark and without, in lean and full sections; a corrupted presence byte (2) throws.
- `laserTrackedAgents`: (a) a sensor's mark on a subject counts; a mark on a teammate of the side does not; a dead sensor's mark does not; a mark naming a dead or absent agent does not; (b) unchanged marker cases; a world whose geometry would block the ray still reports the mark it carries (no ray is cast).
- Net session test (`LoopbackLink`): joiner A lasers an enemy bot; joiner B (A's teammate) sees A's `laser_mark` in its applied snapshot.
- Smoke: `replay_test` and the kernel identity test pass with the new versions; `tools/run_tests.sh`.
- Do not test: ray geometry already covered by `laser_ray_test`, the range and step constants, the warm-up length, bench numbers.

## Playtest steps

- P-KNOW-xx (shared laser tracking): `./play --host` with `game_mode = tdm`, `bots = 3`, `bot_team = 2`, and one `./play --connect 127.0.0.1` on team 1 beside the host. The host holds the laser key on a bot 150 m away (beyond sight's full range): within 100 ms the bot shows full information (name, bar, path tube) on BOTH screens. Wrong: only the host sees it, or the client's tracking flickers while the host's beam stays on the bot.
- Same session, host on the heavy with the mortar out (laser always on): the bot it rests on is tracked on both screens; the host's frame time does not visibly change while lasering.

## Sequencing

1. Merge main into the kept branch; fix the snapshot version (main's + 1) and the kernel hash if main moved, in the merge commit; run `tools/run_tests.sh` and the three merge-gate scripts and fix what fails.
2. Tests the branch lacks, per the test contract: `laserRayAgent` classes, `stepWorld` marks (every suit, 6 m and 150 m, order independence), serialization round trip and corrupted presence byte.
3. Net session test; bench `skatepark_laser` (`-c opt`, base = main, new = this branch, quiet machine: no other agent building or testing, every run starting at loadavg <= 1), `compare.py` output in the commit message.

Each step builds on its own. Needs PLAN-clearance-skip (the bench aim) and PLAN-region-skip (the cheap column tests) landed. Lands before PLAN-match-stats (whose spotting can then read `laser_mark`); independent of render work.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (0.5 ms: engineering bound; 6 m / 150 m: the bench layout's distance and a near case; versions: STATUS).
- [x] No new dependency edge violates MAP.md; no include cycle (knowledge loses an edge; physics gains none).
- [x] Simulation invariants in GUIDELINES.md hold: the query is pure and deterministic over the step's own state; the mark is an id (no float state); time unchanged.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
