# PLAN-small-5-remote-rail-beam: a remote rail beam starts at the shooter's muzzle

Status: ready
Pair: normal
Backlog source: docs/backlog/list-of-small-changes.md, line 7: "when close to someone fireing a railgun, the rail beam does extend also to the back". Developer, this session: seen as a client joined to a host.
Concept sources: guidance/unbound - numbers - weapons.csv line 41 ","like in most modern shooter, grenades have their own slot and key. ... Also possible (planned): replace throwing arm with a) railgun (nigh-hitscan, only 3/4/5 shots) ..."" (the railgun as a near-hitscan beam). No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a joined client, another player's rail shot draws from that player's muzzle to where it ended, never behind them. Today a slug that ends within its first ticks draws a beam reaching tens of metres behind the shooter. It is most visible standing near the shooter or the hit, and it misreports where the shot came from.

## Scope

- In: `RemoteProjectileReconstructor::step` publishes every beam-kind round with `prev_position` on the spawn-tick convention for the tick it was stepped to, also while the round lingers frozen after its end, and after a catch-up that stepped it past `now_tick`. The class Doxygen states it.
- Out:
  - the renderers (`render/renderer3d_impl.cpp` `updateBeamTrail` stays as it is);
  - `render/visuals.hpp` (its `beamMuzzleFromFlight` `\pre` already names this class as the guarantor);
  - the round ledger (`session/round_ledger.hpp`);
  - railgun look issues (26-09-07-02, 26-09-19-09);
  - local and host views, whose rounds come from `stepWorld` and already obey the convention.

## Current state

- 3D beam drawing (`src/unbound/render/renderer3d_impl.cpp:1042-1061`, `updateBeamTrail`):
  - on the first frame a beam-kind round's id is seen, the muzzle is cached as `beamMuzzleFromFlight(p.live.prev_position, p.live.velocity, s.snapshot_ns - spawn_timestamp)`;
  - the drawn segment is `beamSegment(muzzle, position, velocity)`: from the muzzle along `normalize(velocity)` for `|position - muzzle|`;
  - the cache never moves its muzzle again.
- `beamMuzzleFromFlight` (`src/unbound/render/visuals.hpp:316-327`) returns `prev_position - velocity * n * 10 ms` with `n` the whole ticks of age. Its `\pre`: at age `n`, `prev_position` is `n` ticks of straight flight downrange of the muzzle (one step taken at age 0), guaranteed for remote rounds by `RemoteProjectileReconstructor`.
- The frame's `snapshot_ns` is `view.local.world_tick` (`shell/frame_assembly.cpp:110`). On a joined client the published world is `client->state()` (`session/client_session.cpp:1167`), and the reconstructor is stepped to `client->tick()` before it is published (`client_session.cpp:1110`, comment "stepped to this predicted tick").
- `RemoteProjectileReconstructor` (`src/unbound/client/remote_projectile_reconstructor.{hpp,cpp}`, target `//src/unbound/client:remote_projectile_reconstructor`):
  - `ingest`'s `k_fire` seeds `prev_position == position == e.position`, keeps `Tracked::muzzle = e.position`, and sets `stepped_to` one tick before `e.tick` (`.cpp:20-50`);
  - `step` catches each round up to `now_tick`. A beam kind with a recorded despawn keeps stepping past `now_tick` until it ends (`.cpp:125-127`, `beam && t.despawn_requested`);
  - when a beam ends, its state is frozen (`should_despawn` forced false, `finished_at = stepped_to`, `.cpp:158-161`) and published unchanged until `now_tick - finished_at >= k_remote_beam_linger` (200 ms, `.hpp:27`);
  - the output is a plain copy of each tracked state (`.cpp:166-172`).
- The defect: a frozen or over-stepped beam's `prev_position` belongs to its end tick `E`, not to `now_tick`. The renderer then puts the muzzle `(now_tick - E)` ticks of flight behind the true muzzle.
  - A slug that hits within its spawn tick is frozen at `E = fire tick` with `prev_position` = muzzle. It is first seen `n` ticks later (the fire event's delay plus the client's input lead, at least 2 ticks: `client:input_lead` adds 2 ticks), so the beam starts `n` ticks behind the shooter.
  - The rail slug's speed is `launch_speed = 5'000'000 mm/s` (`unbound/common/weapon/weapons.hpp:428`), i.e. 50 m per tick, so the beam starts at least 100 m behind the shooter on a loopback join, and more with real ping.
  - The existing test "present but frozen once its own flight ends" (`remote_projectile_reconstructor_test.cc:408-443`) pins that a finished beam's state stops moving while `now_tick` advances: the premise of the defect.
- Local play, the host and replays of host recordings draw `stepWorld` rounds. A local slug that ends in its spawn tick never reaches `s.projectiles` and is drawn from the ledger's `EndedRound` (exact muzzle). Not affected.
- The round ledger (`session/session_view.hpp:103-113`, `round_ledger.hpp`) records an ended round's muzzle as the `prev_position` of its first observed state; both renderers use it only for a round they never drew (`renderer3d_impl.cpp:1066`, `addEndedBeamTrail` returns when a cache exists; `visuals.hpp:819` `mergeEndedRound` seeds the muzzle only into an empty trail). A frozen remote beam is published for 200 ms (20 ticks), so the renderers always draw it before it ends.

## Design

- Module: client only (`remote_projectile_reconstructor.hpp` Doxygen, `.cpp`). No new dependency, no BUILD change.
- Rule, applied in `step` while rebuilding `m_output`, to the published copy only (the tracked state keeps stepping from its true state):
  - for every tracked round with `isBeamProjectile(projectileBody(state))`, let `n = max(0, (now_tick - state.spawn.spawn_timestamp) / k_physics_tick_ns)` (whole ticks, integer division as `beamMuzzleFromFlight`);
  - the copy's `live.prev_position` becomes `muzzle + live.velocity * (n * k_physics_tick_ns)`, each axis rounded to the nearest whole mm (`std::llround` of the double mm value);
  - `position`, `velocity`, `should_despawn` and every other field stay as stepped.
- For a beam stepped exactly to `now_tick` and still in flight, the rule reproduces its stepped `prev_position` up to the per-tick integer rounding of `stepProjectile`. For a frozen or over-stepped one it puts `prev_position` where the convention expects it, so `beamMuzzleFromFlight(prev_position, velocity, now_tick - spawn)` returns the muzzle within 0.5 mm per axis, for every `now_tick`.
- Non-beam rounds are published unchanged.
- Consumers of a remote beam's `prev_position` besides the 3D renderer:
  - the ledger's first-observed muzzle: used only for never-drawn rounds, see Current state;
  - the replay of a joiner's client world (`replay.clientWorld(render_world, ...)`, `client_session.cpp:1216`): records the same copies, so playback draws the same beam.
  - None needs a change.
- Threads: unchanged (the reconstructor runs on the client session thread).

### Public API sketch

Doxygen added to `RemoteProjectileReconstructor::step` and `projectiles()` in `src/unbound/client/remote_projectile_reconstructor.hpp` (signatures unchanged):

```cpp
    /// \detail Every beam-kind round (`isBeamProjectile`) in `projectiles()` after a step(now_tick)
    ///   is published on the spawn-tick convention `render/visuals.hpp`'s `beamMuzzleFromFlight`
    ///   inverts: its `prev_position` is its `k_fire` position plus `velocity * n` ticks,
    ///   `n = max(0, whole ticks of now_tick - spawn_timestamp)`, rounded to whole mm per axis; so
    ///   `beamMuzzleFromFlight(prev_position, velocity, now_tick - spawn_timestamp)` is the fire
    ///   position within 1 mm per axis. This holds while the round flies, while it lingers frozen
    ///   after its end, and after a catch-up stepped it past `now_tick`. Its `position` (the end
    ///   point once it has ended), `velocity` and every other field are the stepped state's.
    ///   Every other round is published exactly as stepped.
    void step(TickPoint now_tick, GameMap const& map, MovementConstraint const& constraint,
              std::vector<DeployableState> const& deployables,
              std::vector<PlayerState> const& agents,
              std::span<RubberPatch const> rubber_patches = {});
```

The `ingest` SPAWN-TICK CONVENTION paragraph gets one sentence pointing to this rule ("`step` keeps the convention for every published beam round, see its `\detail`").

### Blast radius

- `remote_projectile_reconstructor.hpp`, `//src/unbound/client:remote_projectile_reconstructor`: 10 dependents (doc-only header change).
- Size: 2 files; module client; about 25 coder turns.

### Derived data

- None.
- No sim, wire, snapshot, kernel hash or replay format change: the reconstructor is client presentation.
- Relation tests: none touch remote beams besides `remote_projectile_reconstructor_test` and `_smoke_test`.

## Acceptance criteria

- For a railgun `k_fire` at tick `F` toward a solid 1 m ahead (ends in its spawn tick), after `step(now)` for every `now` in `F`, `F+1`, `F+2`, `F+5`, `F+19`: the one published round's `beamMuzzleFromFlight(prev_position, velocity, now - F)` is within 1 mm per axis of the fire position, and its `position` is the same at every `now` (`client/remote_projectile_reconstructor_test.cc`).
- The same relation holds:
  - for a railgun round in open flight at `now = F+3`;
  - for one whose `k_despawn` was ingested for a tick after `now` (catch-up past `now`);
  - for one whose `k_fire` was ingested only when `now = F+4` (late event).
- A disc launcher round's published state equals its tracked `stepProjectile` result (existing oracle style), i.e. non-beam rounds are unchanged.
- `step`'s Doxygen carries the rule (diff).
- `tools/run_tests.sh` passes.

## Test contract

- `RemoteProjectileReconstructor::step` + `projectiles()` (public header), with `beamMuzzleFromFlight` and `beamSegment` from `render/visuals.hpp` (already linked by the test target). Classes for a beam kind (railgun):
  - ends in its spawn tick;
  - ends a few ticks downrange;
  - in flight at `now`;
  - a despawn recorded ahead of `now`;
  - fire event arriving late;
  - `now` before the fire tick: published `prev_position` equals the fire position, n clamped to 0.
- Boundaries:
  - `now == F` (n = 0: `prev_position` equals the fire position exactly);
  - the last tick inside `k_remote_beam_linger` after the end;
  - the first tick at it (the round is gone, existing test).
- Tolerances: the relation within 1 mm per axis (rounding to whole mm gives at most 0.5); assert `<= 1`, and do not assert equality of `prev_position` with a hand-computed literal.
- Non-beam (disc, chaingun bullet): published state equals the tracked `stepProjectile` oracle.
- Smoke (`remote_projectile_reconstructor_smoke_test` style, through the entry points the client uses):
  - ingest a railgun `k_fire` aimed at a wall on a map fixture and step for 20 ticks;
  - at every step, `beamSegment(beamMuzzleFromFlight(prev_position, velocity, age), position, velocity)` starts within 1 mm of the fire position, and its end is within 1 mm of the published `position`;
  - the segment's direction has a positive dot product with the fired velocity (never behind the muzzle).
- Do not test: the slug's speed, `k_remote_beam_linger`'s value, the renderer's private `BeamCache`.

## Playtest steps

- P-NET-37 Remote rail beam: `./play --host` and `./play --connect 127.0.0.1` on one machine, map `drop`, `game_mode = roam`, both with a railgun arm (loadout arm = Weapon, Railgun), 3D view.
  - With the joiner's window, stand 3 m beside the host. Have the host fire the railgun into a wall 2-5 m ahead of it, then into open sky.
  - Correct: on the joiner, each beam starts at the host's arm muzzle and runs forward only.
  - Wrong: a beam segment behind the host (the reported defect).
  - Over-corrected: the beam starts downrange of the host, leaving a gap at the muzzle.
  - Repeat with the joiner standing at the wall where the shot lands.

## Sequencing

1. `remote_projectile_reconstructor.cpp`: apply the rule while rebuilding `m_output`; `.hpp`: the Doxygen above. One commit; builds alone.

Runs in parallel with every other `small-*` plan (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (The premise is a code path, pinned by the existing frozen-beam test; no pose geometry.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
