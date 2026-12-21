# PLAN-spectating-round-knowledge: which enemy rounds, explosions and deployables a side knows

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md: "team-affiliated (e.g., just died, waiting for their turn on shootout,...) shall only be able to watch their team and even in free-fly mode, only see enemies (and their projectiles) if they are detected by the own team => at least one information bar; assume projectiles that go into the detection range or that are fired by somebody (partly) detected as known, others NOT"
Concept sources: guidance/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; runway `PLAN-RUNWAY-spectating.md` decisions D4, D5, D12.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A side (a team, or a teamless player) learns of enemy agents through `visibility::stepKnowledge`, but nothing decides whether it knows an enemy *round*, *explosion* or *deployable*: today all of them are drawn for everyone.
This plan adds the pure rule and its per-world update, so the next piece (K2, `PLAN-spectating-team-watcher.md`) can hide unknown ones from a team watcher.
Nothing is drawn differently after this plan; it only adds data, lookups and an update with no caller in the app.

## Scope

- In:
  - Data leaf `unbound/state/round_knowledge.hpp` (`ObjectKnowledge`, `RoundKnowledge`).
  - Lookups `unbound/kinematics/round_knowledge.hpp`: `isObjectSubject`, `roundShown`, `endedRoundShown`, `deployableShown`, `explosionShown`.
  - In `src/unbound/visibility/knowledge.hpp`: `PlacedSphere`, `detectionSpheres` and `segmentMeetsDetection`; `sphereQuarters` is re-expressed over `detectionSpheres` with unchanged behaviour.
  - New `src/unbound/visibility/round_knowledge.hpp/.cpp`: `k_round_knowledge_retention`, `stepRoundKnowledge`.
- Out:
  - Any caller in `app`, `shell`, `render`, `overview`, `session` or `audio` (K2 and K3).
  - Vision rays for rounds (a round is known through its owner or the detection spheres only, D5).
  - Server-side knowledge.
  - Changes to `TeamKnowledge`, `AgentKnowledge` or `stepKnowledge`.

## Current state

- `unbound/state/knowledge.hpp` (`//unbound/state:knowledge`): `KnowledgeSide{team_id, agent_id}`, `AgentKnowledge`, `TeamKnowledge{side, updated_at, agents, vision_cursor}`, `AgentInfo{quarters, tracked}`. Pure data.
- `unbound/kinematics/knowledge.hpp` (`//unbound/kinematics:knowledge`, 483 dependents): `knowledgeSideFor`, `isKnowledgeSubject(side, agent)` (numbered side: `agent.spawn.team_id != side.team_id`; teamless: `agent.spawn.agent_id != side.agent_id`), `infoFor(knowledge, agent)` (nullopt for a non-subject; `{0,false}` for a subject without an entry).
- `unbound/game/knowledge.hpp`: `k_info_quarters` = 4, `DetectionSphere{full_range, sparse_range}`, `k_flag_stand_detection` {100 m, 250 m}, `k_agent_detection` {10 m, 25 m}, `detectionQuarters(sphere, distance)`: positive exactly for `distance <= sparse_range`.
- `src/unbound/visibility/knowledge.cpp` `sphereQuarters` (line 99): spheres are `k_flag_stand_detection` at `flag.spawn.stand` of every `world.flags` entry with `spawn.team_id == side.team_id` (numbered side only), then `k_agent_detection` at `capsuleCentreMm(agent)` of every agent with `isSensor(side, agent)` (a non-subject with `armor > 0`). `toMm`, `capsuleCentreMm` and `isSensor` are file-local helpers there.
- `unbound/state/projectile.hpp` `ProjectileSpawn{id, owner, owner_team, spawn_timestamp, origin, weapon}`, `ProjectileLive{position, prev_position, ...}`. A beam (rail) round's `spawn.origin` is its fire point and `live.position` its end (`overview/overview.hpp` `buildOverviewFrame` doc: "start = `spawn.origin`, end = position").
- `unbound/state/deployable.hpp` `DeployableSpawn{id, owner, team_id, ...}`, `DeployableLive{center, hitpoints, ...}`.
- `unbound/state/events.hpp` `ExplosionEvent{tick, owner, projectile_id, weapon, position}`. `src/unbound/physics/world_step.cpp:905`: a round's blast carries `p.spawn.owner, p.spawn.id`. `:982`: a mine's carries `mine.spawn.owner, deployableProjectileId(mine.spawn.id, 0)`.
- `unbound/game/deployable.hpp`: `k_deployable_projectile_id_flag = 1ull << 63`, `deployableProjectileId(deployable_id, counter) = flag | (deployable_id << 32) | counter`. Turret rounds carry ids from this space (`physics/deployable_step.hpp:255`).
- `unbound/state/ended_round.hpp` `EndedRound{id, weapon, muzzle, spawn_tick, end_position, end_tick, owner, owner_team}`, `k_trail_history_retention_ns` = 1.5 s. `render/visuals.hpp` `k_explosion_visual_lifetime_ns` = 350 ms.
- `docs/status/presentation.md` "Enemy information": knowledge filters nameplates, markers and minimap agents only. Rounds, explosions and deployables are not filtered.

## Design

**Subjects.** An object (round, deployable, explosion) is a *subject* of a side when its owner is an enemy: numbered side, the object's team differs from `side.team_id`; teamless side (`team_id == 0`), the owner agent id differs from `side.agent_id`. The team is `ProjectileSpawn::owner_team` for a round and `DeployableSpawn::team_id` for a deployable. A non-subject is always shown.

**The rule (runway D5, D12).** Stepped once per world handed to it, not on the 100 ms knowledge period, because a fast round can cross a 25 m sphere between two knowledge periods.
1. Deployables, in `world.deployables` order. A subject is known when its previous entry was known, or its owner is known (below), or `live.center` lies within a detection sphere.
2. Rounds. A subject round is known when one of these holds:
   - its previous entry was known;
   - its owner is known;
   - its id carries `k_deployable_projectile_id_flag` and the deployable with id `(id & ~flag) >> 32` has a known entry (after step 1);
   - the segment from `from` to `live.position` meets a detection sphere, with `from` the previous entry's `last_position`, or `spawn.origin` for a round without one. A beam is thereby tested from its fire point to its end on first sight.
3. Explosions, from the `explosions` span, in its order. An explosion is known when one of these holds:
   - a round entry (after step 2) has id `projectile_id` and is a non-subject or known;
   - a deployable entry has `deployableProjectileId(entry.id, 0) == projectile_id` and is a non-subject or known;
   - `owner` names an agent of `world.agents` with `armor > 0` that is a non-subject or has `infoFor(...)->quarters >= 1`;
   - `position` lies within a detection sphere.
   Its team for the subject test: the linked round's or deployable's, else the owner agent's `spawn.team_id`. When none of these exists, the explosion counts as a subject (so only the sphere test can make it known).
- **Owner known:** `owner` names an agent of `world.agents` with `armor > 0`, and either it is not a subject (`!isKnowledgeSubject`) or `infoFor(agents, agent)` has `quarters >= 1` ("at least one information bar"). An owner that is absent or dead is not known.
- **Within a detection sphere:** distance to a sphere's centre `<= sparse_range` (where `detectionQuarters` is positive), for any sphere of `detectionSpheres(world, side)`.
- **Retention.** An entry whose object is absent from the world stays, with its last values, while `world.tick - last_seen < k_round_knowledge_retention` (= `k_trail_history_retention_ns`, 1.5 s). That keeps the verdict for an ended round's trail or beam (drawn up to 1.5 s) and for the explosion of a round or mine that left the world in the same tick. An explosion entry's `last_seen` is its event `tick` (its visual lasts 350 ms, inside the retention).
- **Start over** (empty entries) when `prev.side != agents.side` or `world.tick < prev.updated_at`. The result's side is always `agents.side`.

**Placement.**
- Data goes in a new `//unbound/state:round_knowledge` beside `state:knowledge`.
- The lookups K2 needs in `shell` go in a new `//unbound/kinematics:round_knowledge`, because shell, render and overview may not depend on `visibility` (MAP "visibility": "Only `app` ... and `tools/scene_viewer` depend on it").
- The update goes in a new `//src/unbound/visibility:round_knowledge`.
- The sphere list becomes public in `visibility/knowledge.hpp`, so the agent rule and the round rule share one definition of the spheres.
- No new package edge: `kinematics -> state`, `visibility -> state, kinematics, game` exist (`scripts/dependency_rules.txt`).

**Numbers.** `k_round_knowledge_retention` = `k_trail_history_retention_ns` (engineering choice: the longest an ended round is drawn). There are no other new constants; spheres and quarters are `unbound/game/knowledge.hpp`'s.

### Public API sketch

`unbound/state/round_knowledge.hpp` (new, target `//unbound/state:round_knowledge`, deps `:knowledge`, `//unbound/common:units`, `//unbound/common:vec3`):

```cpp
// What a side knows of enemy rounds, deployables and explosions, as pure data. The update is in
// src/unbound/visibility/round_knowledge.hpp, the lookups in unbound/kinematics/round_knowledge.hpp.
namespace unbound {

/// \brief What a side knows of one round, deployable or explosion.
/// \detail `id`: the round's `spawn.id`, the deployable's `spawn.id`, or the explosion's
///   `projectile_id`. `team_id`: the object's team as the subject test reads it (0 when unknown
///   for an explosion). `subject`: an enemy's object. `known`: a subject the side knows of (always
///   true for a non-subject). `last_position`: the round's `live.position`, the deployable's
///   `live.center` or the explosion's `position` when last seen. `last_seen`: the world tick it was
///   last present, or the explosion's event tick.
struct ObjectKnowledge {
    std::uint64_t id = 0;
    std::uint64_t owner = 0;
    std::uint8_t team_id = 0;
    bool subject = false;
    bool known = false;
    Vec3Point<ExactLength> last_position;
    TickPoint last_seen = tickFromNanos(0);
    friend bool operator==(ObjectKnowledge const&, ObjectKnowledge const&) = default;
};

/// \brief A side's knowledge of rounds, deployables and explosions, as of `updated_at`.
/// \detail Each vector is sorted by `id` ascending, one entry per id.
struct RoundKnowledge {
    KnowledgeSide side;
    TickPoint updated_at = tickFromNanos(0);
    std::vector<ObjectKnowledge> rounds;
    std::vector<ObjectKnowledge> deployables;
    std::vector<ObjectKnowledge> explosions;
    friend bool operator==(RoundKnowledge const&, RoundKnowledge const&) = default;
};

}  // namespace unbound
```

`unbound/kinematics/round_knowledge.hpp` (new, target `//unbound/kinematics:round_knowledge`, deps `//unbound/state:round_knowledge`, `//unbound/state:knowledge`, `//unbound/state:projectile`, `//unbound/state:deployable`, `//unbound/state:ended_round`):

```cpp
/// \brief Whether an object of `owner` on `team_id` is an enemy's for `side`.
/// \detail Numbered side (`side.team_id != 0`): `team_id != side.team_id`. Teamless side:
///   `owner != side.agent_id`. Pure.
[[nodiscard]] bool isObjectSubject(KnowledgeSide side, std::uint64_t owner, std::uint8_t team_id);

/// \brief Whether `knowledge` lets its side see `round`.
/// \detail true when `!isObjectSubject(knowledge.side, round.spawn.owner, round.spawn.owner_team)`;
///   otherwise the `known` of the `rounds` entry with `round.spawn.id`, false without one. Pure.
[[nodiscard]] bool roundShown(RoundKnowledge const& knowledge, ProjectileState const& round);

/// \brief `roundShown`'s twin for an ended round (`id`, `owner`, `owner_team`). Pure.
[[nodiscard]] bool endedRoundShown(RoundKnowledge const& knowledge, EndedRound const& round);

/// \brief Whether `knowledge` lets its side see `deployable`.
/// \detail true when `!isObjectSubject(knowledge.side, spawn.owner, spawn.team_id)`; otherwise
///   the `known` of the `deployables` entry with `spawn.id`, false without one. Pure.
[[nodiscard]] bool deployableShown(RoundKnowledge const& knowledge,
                                   DeployableState const& deployable);

/// \brief Whether `knowledge` lets its side see the explosion of `projectile_id`.
/// \detail The `known` of the `explosions` entry with that id (true for a non-subject entry);
///   false without an entry: an explosion the update never saw is not shown. Pure.
[[nodiscard]] bool explosionShown(RoundKnowledge const& knowledge, std::uint64_t projectile_id);
```

`src/unbound/visibility/knowledge.hpp` (changed, additions only):

```cpp
/// \brief One detection sphere of a side, placed in the world.
struct PlacedSphere {
    DetectionSphere sphere;
    Vec3<double> centre_mm;
};

/// \brief Every detection sphere of `side` in `world`.
/// \pre every agent's `spawn.suit_type` valid.
/// \detail Numbered side: first one `k_flag_stand_detection` at `flag.spawn.stand` per
///   `world.flags` entry with `spawn.team_id == side.team_id` (whatever its phase), in
///   `world.flags` order; then, for any side, one `k_agent_detection` at the capsule centre (feet
///   + suit height / 2) of every agent of `world.agents` with `armor > 0` that is not a subject of
///   `side`, in `world.agents` order. A teamless side has no stand sphere. Pure.
[[nodiscard]] std::vector<PlacedSphere> detectionSpheres(WorldState const& world,
                                                         KnowledgeSide side);

/// \brief Whether the segment `from_mm` -> `to_mm` comes within `sparse_range` of the centre of
///   any of `spheres` (closest point of the segment, inclusive). `from_mm == to_mm` tests the
///   point. False for empty `spheres`. Pure.
[[nodiscard]] bool segmentMeetsDetection(std::span<PlacedSphere const> spheres,
                                         Vec3<double> const& from_mm, Vec3<double> const& to_mm);
```

`sphereQuarters`'s doc stays as it is; its body becomes the maximum `detectionQuarters` over `detectionSpheres(world, side)`.

`src/unbound/visibility/round_knowledge.hpp` (new, target `//src/unbound/visibility:round_knowledge`, deps `:knowledge`, `//unbound/state:round_knowledge`, `//unbound/state:knowledge`, `//unbound/state:world`, `//unbound/state:events`, `//unbound/state:ended_round`, `//unbound/kinematics:knowledge`, `//unbound/kinematics:round_knowledge`, `//unbound/game:deployable`, `//unbound/common:units`, `//unbound/common:vec3`):

```cpp
/// \brief How long an entry outlives its object's absence from the world (and an explosion entry
///   its event tick): the longest an ended round is drawn, `k_trail_history_retention_ns`.
inline constexpr NanosecondI64 k_round_knowledge_retention =
    std::int64_t{k_trail_history_retention_ns} * ns;

/// \brief One update of what `agents.side` knows of enemy rounds, deployables and explosions in
///   `world`.
/// \pre `agents` is the side's agent knowledge for `world` (its `side` is the side stepped);
///   every agent's `spawn.suit_type` valid; `explosions` are the explosion events of the ticks
///   since the previous call, in event order (an event already passed is judged again and
///   replaces its entry).
/// \detail Start over (`prev` read as empty) when `prev.side != agents.side` or `world.tick <
///   prev.updated_at`. Result: `side = agents.side`, `updated_at = world.tick`. Spheres:
///   `detectionSpheres(world, side)`. Owner known: an agent of `world.agents` with that
///   `agent_id` and `armor > 0` that is not a subject (`isKnowledgeSubject`) or has
///   `infoFor(agents, agent)->quarters >= 1`; absent or dead is not known.
///   1. Deployables: one entry per `world.deployables` element: `id = spawn.id`, `owner`,
///      `team_id = spawn.team_id`, `subject = isObjectSubject(side, owner, team_id)`, `known =
///      !subject || prev entry known || owner known || segmentMeetsDetection(spheres,
///      live.center, live.center)`, `last_position = live.center`, `last_seen = world.tick`.
///   2. Rounds: one entry per `world.projectiles` element: `id = spawn.id`, `owner`, `team_id =
///      spawn.owner_team`, `subject` likewise, `known = !subject || prev entry known || owner
///      known || (id & k_deployable_projectile_id_flag and the step-1 deployable entry with id
///      `(id & ~k_deployable_projectile_id_flag) >> 32` is known) ||
///      segmentMeetsDetection(spheres, from, live.position)` with `from` the prev entry's
///      `last_position`, else `spawn.origin`; `last_position = live.position`, `last_seen =
///      world.tick`.
///   3. Kept: every prev round or deployable entry whose id is not in the world and with
///      `world.tick - last_seen < k_round_knowledge_retention`, unchanged; others are dropped.
///   4. Explosions: one entry per event, `id = projectile_id`, `owner`, `last_position =
///      position`, `last_seen = tick`. Linked object: the round entry (after 2 and 3) with that
///      id, else the deployable entry with `deployableProjectileId(entry.id, 0) == projectile_id`.
///      `team_id` = the linked entry's, else the owner agent's `spawn.team_id` when `owner` is in
///      `world.agents`, else 0. `subject` = the linked entry's `subject`, else
///      `isObjectSubject(side, owner, team_id)` with an owner in `world.agents`, else true.
///      `known = !subject || linked entry known || owner known ||
///      segmentMeetsDetection(spheres, position, position)`. Prev explosion entries whose id no
///      event names are kept while `world.tick - last_seen < k_round_knowledge_retention`.
///   Each vector is sorted by id. Pure; deterministic for equal inputs.
[[nodiscard]] RoundKnowledge stepRoundKnowledge(RoundKnowledge const& prev,
                                                WorldState const& world,
                                                TeamKnowledge const& agents,
                                                std::span<ExplosionEvent const> explosions);
```

### Blast radius

- `src/unbound/visibility/knowledge.hpp` (`//src/unbound/visibility:knowledge`): 25 dependents; additions only.
- New targets `//unbound/state:round_knowledge`, `//unbound/kinematics:round_knowledge` and `//src/unbound/visibility:round_knowledge` have no dependents yet.
- No shared header changes: `state:knowledge` and `kinematics:knowledge` are untouched.
- Size: 3 BUILD files, 2 changed and 5 new source files (plus the tester's tests); modules `state`, `kinematics`, `visibility`; about 40 to 60 coder turns.

### Derived data

None. No sim or wire change: the kernel hash and snapshot version are unchanged; there are no layouts or maps.

## Acceptance criteria

- `stepRoundKnowledge`, `detectionSpheres`, `segmentMeetsDetection` and the five lookups exist with the documented signatures in the named headers and targets.
- `sphereQuarters` is implemented over `detectionSpheres`; `//src/unbound/visibility:knowledge_test` passes unchanged.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass (no new package edge).
- No file outside `unbound/state`, `unbound/kinematics` and `src/unbound/visibility` changes, and no caller is added in `app`, `shell`, `render`, `overview`, `session` or `audio` (`git diff --stat` on the merge).
- `docs/MAP.md` sections `//unbound/state`, `//unbound/kinematics` and `visibility` name the new headers. MAP is the orchestrator's: the coder names them in the commit message; the orchestrator writes them at merge.

## Test contract

Fixtures: a flat map (`src/unbound/testing:map_fixtures`), a world built field by field; side team 1 unless a case says otherwise. Spheres are placed by their own constants (`k_agent_detection.sparse_range`, `k_flag_stand_detection.sparse_range`); never hard-code a range.

- `isObjectSubject`: numbered side, same team → false, other team → true, team 0 (MERC) object → true; teamless side, owner equal to `side.agent_id` → false, any other owner → true whatever `team_id`.
- `detectionSpheres`:
  - numbered side with two own flags and one enemy flag → two stand spheres first, in `world.flags` order;
  - teammates alive → one agent sphere each, in `world.agents` order; a dead teammate (`armor == 0`) and every enemy → none;
  - teamless side → no stand sphere, and its own agent sphere is the only agent sphere when it is alive;
  - an agent sphere's centre is the capsule centre (feet + suit height / 2) for each suit type.
- `segmentMeetsDetection`:
  - point exactly at `sparse_range` → true; 1 mm beyond → false;
  - a segment whose endpoints both lie outside but which passes within range (crossing) → true;
  - a segment parallel and 1 mm outside → false;
  - zero-length segment → the point test;
  - empty spheres → false.
- `stepRoundKnowledge`, one class per bullet:
  - **Own round** (owner on the side's team) → entry `subject == false`, `known == true`; `roundShown` true.
  - **Enemy round, owner known**: the owner's `infoFor` quarters ≥ 1 (place the owner within a teammate's sparse range so the floor gives quarters, and step `stepKnowledge` first) → known. Owner with 0 quarters and the round outside every sphere → not known.
  - **Enemy round entering a sphere**: first call outside, second call inside → known from the second call, and it stays known on a third call outside again (sticky).
  - **Crossing between calls**: prev entry outside on one side of a sphere, current position outside on the other side, the segment through the sphere → known.
  - **First sight from the origin**: no prev entry, `spawn.origin` inside a sphere, `live.position` outside → known. A beam (origin in range, end far) → known.
  - **Turret round**: id from `deployableProjectileId(d, n)`, owner unknown, round outside spheres, turret entry known → round known; turret unknown → round unknown.
  - **Deployable**: enemy mine inside a sphere → known; outside with an unknown owner → not known; known once stays known after the sphere's teammate leaves; own deployable → shown.
  - **Retention**: a known round absent from the next world stays (same values) while `world.tick - last_seen` is one tick below `k_round_knowledge_retention`, and is dropped when the difference equals it. `endedRoundShown` for that id follows the kept entry.
  - **Explosions**:
    - linked to a known round → known;
    - linked to an unknown round, outside spheres, owner unknown → not known;
    - mine blast (`deployableProjectileId(mine, 0)`) linked to a known mine → known;
    - unlinked, owner a living teammate → known (non-subject);
    - unlinked, owner absent, centre inside a sphere → known, outside → not known;
    - `explosionShown` of an id with no entry → false.
  - **Start over**: prev with another side → the result holds only this call's verdicts (a round known in prev but now outside and with an unknown owner → not known). `world.tick < prev.updated_at` → likewise.
  - **Order**: every vector sorted by id for worlds whose vectors are not sorted.
- Lookups: each lookup with no entry for a subject → false (`explosionShown` → false for any id without an entry); with a non-subject object → true without an entry.
- Smoke: a 2-vs-2 world on the flat map, one enemy firing a round that flies from far outside into a teammate's sparse range over several calls of `stepKnowledge` then `stepRoundKnowledge` (the order K2 will use). `roundShown` is false before the crossing and true from the call whose segment meets the sphere until the round has been gone for `k_round_knowledge_retention`.
- Not to be tested: the sphere constants' values, the retention's value, the internal order of evaluation beyond what the vectors show, and performance.

## Playtest steps

None: nothing is drawn differently until K2.

## Sequencing

1. `//unbound/state:round_knowledge` (data header and BUILD). Builds alone.
2. `//unbound/kinematics:round_knowledge` (header-only or with a `.cpp`; lookups and `isObjectSubject`). Builds on step 1.
3. `visibility/knowledge.hpp/.cpp`: `PlacedSphere`, `detectionSpheres`, `segmentMeetsDetection`; `sphereQuarters` over `detectionSpheres`. Run `bazel test //src/unbound/visibility/...`: the existing tests must pass unchanged.
4. `visibility/round_knowledge.hpp/.cpp` and its BUILD target: `stepRoundKnowledge`.

Disjoint from L1 and H1; runs in parallel with either.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: none beyond point-segment distance against the existing spheres; no probe needed (no tuning, no placement).
- [x] Playtest and issue IDs: none taken.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
