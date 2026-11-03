# PLAN-flag-physics-1-plant-normal: a planted flag remembers the surface it landed on

Status: ready
Pair: normal (a snapshot layout change: wire, kernel hash, replays)
Backlog source: docs/backlog/improve-the-flags.md, "flag physics":
> - planted flag shall have a flat inertia cancellation for any force component that goes INTO the plane where it sticks in.

Developer decisions (planning session): the plane is the **landing surface's normal, stored in the flag's state** (not the horizontal plane, not a map query). This plan stores the normal only; part 2 (`PLAN-flag-physics-2-push-shares.md`) uses it.
Concept sources: none. The flag rows of `guidance/` (gunplay "(vft) take the flag from me", weapons public summary "grappling hook ... this includes players and flags") say nothing about how a flag rests; no deviation file touches flags' physics.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

When a free flag comes to rest, its state records the outward normal of the surface it came to rest on, and the normal rides the snapshot. Part 2 cancels pushes into that plane. Without the stored normal the rule could only use the horizontal plane, which is wrong on slopes and wedge tops.

## Scope

- In:
  1. `ProjectileScratch::rest_normal`: `stepProjectile` reports the floor normal that brought a landing round (the flag) to rest this tick.
  2. `FlagLive::plant_normal`: `advanceFlags` stores that normal on the `k_dropped` transition, on the ski normal's fixed-point grid.
  3. The snapshot carries `plant_normal`; `k_snapshot_format_version` 74 -> 75; kernel identity hash re-pinned.
- Out:
  - Any use of the normal (part 2).
  - The drawn flag stays upright on any surface (render reads `position` only).
  - Grapple pulls, carried and home flags: untouched.

## Current state

- `unbound/state/flag.hpp`: `FlagLive { phase, position, velocity, holder, return_remaining_ns, launches }`; target `//unbound/state:flag`.
- `unbound/state/projectile.hpp`: `ProjectileScratch { impact_solid, stuck_this_tick, bounced_this_tick, struck_agent, ... }` (transient, never serialized); target `//unbound/state:projectile`.
- `src/unbound/physics/projectile.cpp` `stepProjectile`:
  - It resets the scratch at lines 192-193 and 262-263.
  - It routes every surface contact through the lambda `note_contact_normal` (line 337): map-edge walls at 393, region boundaries at 429, ground at 507, ceiling at 522, structures and deployables at 558.
  - That lambda sets `landed = true` when `rule.lands && normal.z >= k_walk_support_cos`. `k_walk_support_cos` = 0.5 (`unbound/kinematics/tuning.hpp:48`).
  - The containment backstop (around line 535) sets `landed = rule.lands` with no face normal.
  - `landed` turns the round `k_stuck` at line 631.
- `src/unbound/physics/flag_step.cpp` `mirrorFlyingFlag` (line 122): a flag projectile that is no longer `k_free` makes the flag `k_dropped`, sets `position = flagPoleBaseOf(...)` and zeroes `velocity`, then erases the projectile. This is the only place a flag becomes `k_dropped`.
- `src/unbound/physics/world_step.cpp`: `stepProjectile` runs at line 498, `advanceFlags` at 758. The projectile's scratch is still in `next.projectiles` when `advanceFlags` runs.
- Grid precedent: `AgentBody::ski_normal` is a `Vec3<double>` rounded to `k_attach_normal_scale` = 10000 (`unbound/state/agent.hpp:363`) by the file-local `toStoredNormal` (`physics/physics_world.cpp:82`). On the wire it is three `i16` (`putNormal`/`getNormal`, `sync/serialization.cpp:378`), decoded as `i16 / k_attach_normal_scale` with no range check.
- `sync/serialization.cpp` `putFlag`/`getFlag` (line 1033): team, phase, stand, position, velocity, holder, return timer, launches. `k_snapshot_format_version = 74` (`sync/serialization.hpp:37`).
- `src/unbound/physics/kernel_identity_test.cc:50`: `k_kernel_identity_hash = 0x9742bf7e1e1533fe`. The scenario has two flag stands; the hash folds every tick's full serialized state. (STATUS's version block still names an older hash; the orchestrator corrects it at merge.)

## Design

Modules: `unbound/state` (two fields), `src/unbound/physics` (record and store), `src/unbound/sync` (wire). This is the plan size limit: the field must be declared in state, written in physics and carried in sync, so it cannot shrink. No new dependency edge: `:sim` already depends on `//unbound/state:agent` (for `k_attach_normal_scale`).

- `stepProjectile` keeps a local "best rest normal": every floor-facing normal passed to `note_contact_normal` that sets `landed` replaces it when its z is strictly greater. On a tie the first found stays.
  - The containment backstop sets the result to `(0, 0, 1)` whatever was noted before (it holds the round at its tick start; no face applies).
  - `out.scratch.rest_normal` is that normal when the call turned a `k_landing` round `k_stuck` (`motion_out == k_stuck` through `landed`), else the zero vector.
- `mirrorFlyingFlag`'s planting branch sets `flag.live.plant_normal = storedPlantNormal(it->scratch.rest_normal)` before erasing the projectile.
  - `storedPlantNormal` is a file-local helper in `flag_step.cpp`: each component rounded to the `k_attach_normal_scale` grid (`std::round(c * k_attach_normal_scale) / k_attach_normal_scale`, the same rule as `toStoredNormal`).
  - A zero `rest_normal` gives `(0, 0, 1)`. That happens for a projectile at rest whose rest tick was not stepped here, e.g. a world rebuilt from a snapshot.
- Nothing else writes `plant_normal`: launches, grabs, returns and captures leave it as it is. Only a `k_dropped` flag's value means anything.
- Wire: `putFlag` appends `putNormal(b, f.live.plant_normal)` after `launches`; `getFlag` reads it with `getNormal`, no range check (as `ski_normal`). `k_snapshot_format_version` = 75. The `\detail` above it that lists per-record layouts gains the flag record's new tail if that block lists the flag record; otherwise no doc change there.
- Numbers: the grid `k_attach_normal_scale` (existing). The floor test `k_walk_support_cos` (existing). The default `(0, 0, 1)` (engineering: a flag that never landed counts as planted on level ground).

### Public API sketch

`unbound/state/projectile.hpp`, in `ProjectileScratch`:

```cpp
    /// Transient, never serialized: when the stepProjectile call that produced this state brought
    /// a landing round (`k_landing`, the flag) to rest (`stuck_this_tick` set through a floor
    /// contact), the outward unit normal of the floor-facing contact (normal z >=
    /// `k_walk_support_cos`) that landed it -- of several such contacts in the tick, the one with
    /// the greatest z, the first found on a tie; `(0, 0, 1)` when it came to rest through the
    /// containment backstop (no face normal). The zero vector after every other call (a round
    /// that did not come to rest this tick, a non-landing round, a round already at rest) and by
    /// default.
    Vec3<double> rest_normal{};
```

`unbound/state/flag.hpp`, in `FlagLive`:

```cpp
    /// The outward unit normal of the surface this flag last came to rest on, each component on
    /// the `k_attach_normal_scale` grid (state/agent.hpp; the grid of `AgentBody::ski_normal`).
    /// `(0, 0, 1)` until its first plant. Written only by `advanceFlags` when the flag becomes
    /// `k_dropped`; meaningful only while `k_dropped`. Rides the wire.
    Vec3<double> plant_normal{0.0, 0.0, 1.0};
```

`src/unbound/physics/projectile.hpp`, `stepProjectile` `\detail`, after the `rule.lands` sentence ("... comes to rest: `motion = k_stuck` ..."):

```cpp
///   Such a round's `scratch.rest_normal` is the floor-facing contact normal that landed it (the
///   greatest z of the tick's floor-facing contacts, the first on a tie), `(0, 0, 1)` for the
///   containment backstop; every other result leaves `rest_normal` the zero vector.
```

`src/unbound/physics/flag_step.hpp`, `advanceFlags` `\brief`, the "Found and not `k_free`" clause becomes:

```cpp
///   Found and not `k_free` (it has come to rest): `phase = k_dropped`, `position` = its centre
///   minus `(0, 0, r)`, velocity zero, `plant_normal` = its `scratch.rest_normal` with each
///   component rounded to the `k_attach_normal_scale` grid, or `(0, 0, 1)` when `rest_normal` is
///   the zero vector; the projectile is erased.
```

`src/unbound/sync/serialization.hpp`: `k_snapshot_format_version = 75`. A flag record ends with `plant_normal` as three `i16` (component times `k_attach_normal_scale`, rounded), decoded as `i16 / k_attach_normal_scale`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/state/flag.hpp` | `//unbound/state:flag` | 366 |
| `unbound/state/projectile.hpp` | `//unbound/state:projectile` | 356 |
| `src/unbound/physics/projectile.hpp`, `flag_step.hpp` | `//src/unbound/physics:sim` | 183 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 112 |

(Of 1116 targets in `//...`.) Both state edits are additive fields with defaults, in step 1 alone. Expected size: 9 changed files (2 state headers, `projectile.hpp/.cpp`, `flag_step.hpp/.cpp`, `serialization.hpp/.cpp`, `kernel_identity_test.cc`), 3 modules, about 40 coder turns.

### Derived data

- Snapshot version 74 -> 75 (in this plan). Every recorded replay becomes unreadable (its header stores the snapshot version; no replay version bump, no checked-in replay fixtures).
- Kernel identity hash: re-pinned in step 3; the commit message names "snapshot layout: flag plant normal".
- STATUS "Current versions" (snapshot 75, the new hash): orchestrator at merge.
- No map, layout, hold table or relation test is touched.

## Acceptance criteria

1. `ProjectileScratch::rest_normal` and `FlagLive::plant_normal` exist with the Doxygen above.
2. A flag projectile that comes to rest on a floor face, in `stepProjectile`, has `scratch.rest_normal` equal to that face's outward normal. A non-landing round, and a round that does not come to rest that tick, has the zero vector.
3. `advanceFlags` planting a flag sets `plant_normal` to the grid-rounded `rest_normal`, or `(0, 0, 1)` for a zero one. No other function writes `plant_normal` (`grep -n plant_normal src/unbound/physics` shows writes only in `flag_step.cpp`'s planting branch).
4. `serializeWorldState` / `deserializeWorldState` round-trips every flag's `plant_normal` exactly for grid values; `k_snapshot_format_version` is 75.
5. `kernel_identity_test` passes with the re-pinned hash; the commit message names the layout change.
6. `tools/run_tests.sh`, `scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

- `stepProjectile`, the flag body (`weapon = k_flag_throw`):
  - Falling onto flat ground (`flatFloor`): on the rest tick `rest_normal == (0, 0, 1)`; on the ticks before it, the zero vector.
  - Falling onto a wedge structure top whose outward normal has z >= `k_walk_support_cos` (e.g. a wedge 4 m long rising 1 m): `rest_normal` equals that top's outward normal (1e-9 per component).
  - Flying into a face with normal z below `k_walk_support_cos` (a vertical structure wall) does not rest the round: `rest_normal` is zero that tick.
  - A round already `k_stuck` at the start of the call: zero.
  - The containment backstop (a flag round whose settled centre is inside rock): `(0, 0, 1)`.
- `stepProjectile`, other rounds: a sticky round sticking to the ground has `rest_normal` zero (it is not `k_landing`).
- `advanceFlags`:
  - A `k_flying` flag whose projectile is `k_stuck` with `rest_normal` n plants with `plant_normal` = n rounded per component to multiples of `1 / k_attach_normal_scale`. Example: n = (0.6, 0, 0.8) stays (0.6, 0, 0.8); n with a component like 0.123456 becomes 0.1235.
  - A zero `rest_normal` plants with `(0, 0, 1)`.
  - A flag that does not plant this tick (home, carried, still flying) keeps its `plant_normal` unchanged. This includes a value left over from an earlier plant.
- Serialization: a world whose flag has `plant_normal` on the grid (e.g. (0.6, 0, 0.8), (0, -0.5, 0.866)) round-trips bit-identically; the default `(0, 0, 1)` too.
- Smoke (`stepWorld`):
  - Setup: a map with a wedge whose top normal has z >= 0.5, and a flag launched by `launchFlagProjectile` above it.
  - Step until the flag is `k_dropped`.
  - Expect `plant_normal` equal to the wedge top's normal on the grid. A snapshot round trip of that world keeps it.
- Must not be tested: the grid scale's value, the default as a tuning choice (assert it as `(0, 0, 1)` only where the contract says "until its first plant"), the snapshot version number beyond "changed".

## Playtest steps

None of its own: nothing visible changes. Part 2's P-WPN-54 exercises the stored normal.

## Sequencing

1. `unbound/state/projectile.hpp` (`rest_normal`) and `unbound/state/flag.hpp` (`plant_normal`): declarations with the Doxygen above, unused. Builds and tests green on their own (the fields are not serialized, so the kernel hash does not move). Commit.
2. `physics/projectile.cpp` (+ the `projectile.hpp` sentence): record the rest normal. `physics/flag_step.cpp` (+ the `advanceFlags` clause): `storedPlantNormal` and the planting assignment. Builds alone; the hash still does not move. Commit.
3. `sync/serialization.cpp`: put/get after `launches`. `serialization.hpp`: version 75 and the record note. `kernel_identity_test.cc`: re-pin the hash, naming the layout change in the commit message. Commit.

Disjoint from every other ready plan except part 2, which runs after this one. It shares no file with `PLAN-flag-faction-models.md`.

## Out of scope / follow-ups

- Part 2 (`PLAN-flag-physics-2-push-shares.md`): the push shares, half the air drag, the centre of mass and the planted 10 degree rule that reads this normal.
- A flag planted on a deployable's top stays planted when the deployable is destroyed (unchanged behaviour; not filed, no report of it).

## Open questions

None.
