# PLAN-beam-fire-origin: a beam round's recorded muzzle is its fire origin

Status: ready (after PLAN-ended-round-state lands)
Pair: normal
Backlog source: docs/backlog/playtest-findings-12-02.md, line "rail shall have a minimap visualization matching its beam nature (staying for the same time, giving higher minimap visibility for snipe positions)". Second of three plans: PLAN-ended-round-state, this plan, PLAN-minimap-rail-beam.
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ..."; guidance/unbound - netcode.csv is not touched (no wire change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every reader of a rail shot's origin (the 3D beam today, the minimap next) should get the position the shot was fired from. The fire event (`NetGameEvent::position` of the `k_fire`) carries that position, and every published beam round encodes it in its flight state.
Today the rule that recovers it lives in render (`render/visuals.hpp` `beamMuzzleFromFlight`). `RoundLedger` does not apply it, so a remote rail slug the client first publishes after its fire tick is recorded with a muzzle up to tens of metres downrange.
This plan moves the rule into kinematics as one fixed-point pair (forward travel and its inverse), shared by the reconstructor that encodes it and the ledger that decodes it. `EndedRound::muzzle` is then the fire origin for every beam round, and readers need no per-frame state of their own.

## Scope

- In:
  - New header-only `//unbound/kinematics:beam_origin` with `beamTravel` and `beamFireOrigin`.
  - `RemoteProjectileReconstructor` builds a published beam round's `prev_position` with `beamTravel`. The output is byte-identical to today's.
  - `RoundLedger::observe` records `beamFireOrigin(...)` as the muzzle of a beam-kind round on its first observation; other kinds are unchanged.
- Out (non-goals and follow-ups):
  - No wire, snapshot or `ProjectileSpawn` change (no origin field).
  - Non-beam remote rounds keep the first-observed `prev_position` as muzzle. Gravity and drag make the inverse non-linear; that is `docs/backlog/improve-recordings.md`'s "back propagate the projectiles" item.
  - The 3D renderer keeps its `BeamCache` and `render/visuals.hpp` `beamMuzzleFromFlight`. Follow-up: make the 3D beam stateless (live rounds through `beamFireOrigin`, ended rounds through `EndedRound::muzzle`) and delete `BeamCache`, `updateBeamTrail` and `beamMuzzleFromFlight`. Left out because it changes 3D drawing and the double-precision tests of `visuals_test.cc`.
  - The minimap: PLAN-minimap-rail-beam.

## Current state

- `RoundLedger::observe` (`session/round_ledger.cpp:13`): on a round's first observation `muzzle = p.live.prev_position` (line 33). For every kind, the doc says "A round first observed later than its spawn tick (a remote round reconstructed late) keeps the `prev_position` of that first observation as its muzzle" (`session/round_ledger.hpp`).
- `RemoteProjectileReconstructor` (`client/remote_projectile_reconstructor.{hpp,cpp}`) does the forward half.
  - `ingest` records `Tracked::muzzle = e.position` of the `k_fire` event (`.cpp` around line 76).
  - `step` publishes every beam-kind round with `prev_position = beamPublishedPrevPosition(t.state, t.muzzle, now_tick)` (`.cpp:205`). That function (`.cpp:23`) is `muzzle + llround(speed_mm_per_s * elapsed_s)` per axis, with `elapsed_s = n * k_physics_tick_ns * 1e-9` and `n = max(0, (now_tick - spawn_timestamp) / k_physics_tick_ns)`.
  - Its header doc (lines 95–102, 142–149) names `render/visuals.hpp`'s `beamMuzzleFromFlight` as the inverse.
  - A beam round lingers frozen `k_remote_beam_linger = 200 ms` after its end.
- The client feeds the ledger the reconstructor's rounds stepped to the same tick: `client_session.cpp:1126–1147` steps to `client->tick()` and observes a world whose `tick = predicted_world.tick`.
- So a remote slug first published at age n ticks is recorded n × 50 m downrange today. Rail: `launch_speed 5'000'000 mm/s` (`unbound/common/weapon/weapons.hpp` railgun row), `k_physics_tick = 10 ms` (`unbound/kinematics/tuning.hpp`).
- Local rounds (`stepWorld`, host, server, the client's own predicted rounds) are first observed in their spawn tick, where `prev_position` is the muzzle. For them the new rule gives n = 0 and the same muzzle.
- `isBeamProjectile` (`unbound/common/weapon/projectile_properties.hpp`, target `//unbound/common:weapon`) is the one beam-kind list.
- `Vec3Point + Vec3` exists in `unbound/common/vec3.hpp:154`; `Vec3Point - Vec3` does not, so subtract by adding the negated `Vec3` (`operator-(Vec3)`, line 50).

## Design

- New `unbound/kinematics/beam_origin.hpp`, target `//unbound/kinematics:beam_origin`, header-only, deps `//unbound/common:units`, `//unbound/common:vec3`, `:tuning`. It is a leaf; package-level rules already allow `client -> kinematics` and `session -> kinematics`.
- `remote_projectile_reconstructor.cpp`: `beamPublishedPrevPosition` returns `muzzle + beamTravel(state.live.velocity, n)`, with `n` computed as today. The `llround` lambda goes. `client/BUILD.bazel` `:remote_projectile_reconstructor` adds `//unbound/kinematics:beam_origin`. Header doc lines 95–102 and 142–149 name `kinematics/beam_origin.hpp` `beamFireOrigin` as the inverse, in place of `render/visuals.hpp`'s function.
- `round_ledger.cpp`: on first observation, `muzzle = isBeamProjectile(projectileBody(p)) ? beamFireOrigin(p.live.prev_position, p.live.velocity, p.spawn.spawn_timestamp, world.tick) : p.live.prev_position`. `session/BUILD.bazel` `:round_ledger` adds `//unbound/kinematics:beam_origin`. Doc as sketched below.
- The float formula is spelled out in `beamTravel`'s doc so the reconstructor's output does not change by a millimetre (its tests pin it).

### Public API sketch

`unbound/kinematics/beam_origin.hpp` (namespace `unbound`):

```cpp
/// \brief How far a beam-kind round (isBeamProjectile: no gravity, no drag) flies in `ticks`
///   whole ticks at `velocity`.
/// \detail Per axis `llround(static_cast<double>(v_mm_per_s) * (static_cast<double>(n) *
///   static_cast<double>(k_physics_tick_ns) * 1e-9))` mm, with `n = max(ticks, 0)`. So 0 ticks or
///   fewer, or a zero velocity, give a zero vector; each axis is rounded on its own. Pure.
[[nodiscard]] Vec3<ExactLength> beamTravel(Vec3<ExactSpeed> const& velocity, std::int64_t ticks);

/// \brief The position a beam-kind round was fired from, recovered from its state as published
///   at tick `at`.
/// \detail `prev_position - beamTravel(velocity, n)` with `n = max(0, (toNanos(at) -
///   toNanos(spawn_tick)) / k_physics_tick_ns)` (integer division: whole ticks; an `at` before
///   `spawn_tick` gives n = 0). The inverse of RemoteProjectileReconstructor's publishing: a
///   round fired at F and published at age n with `prev_position = F + beamTravel(velocity, n)`
///   gives exactly F. A round stepped by stepWorld is first published at age 0, where
///   `prev_position` is F. Pure.
/// \pre The round's kind is a beam kind (its velocity is constant since the fire), and
///   `prev_position` follows the spawn-tick convention (one step taken in the spawn tick), as
///   every stepWorld and RemoteProjectileReconstructor round does. Otherwise the result is a
///   point on the round's line, not its origin (no throw).
[[nodiscard]] Vec3Point<ExactLength> beamFireOrigin(Vec3Point<ExactLength> const& prev_position,
                                                    Vec3<ExactSpeed> const& velocity,
                                                    TickPoint spawn_tick, TickPoint at);
```

`session/round_ledger.hpp`, `observe`'s `\detail`: replace "A round first observed later than its spawn tick (a remote round reconstructed late) keeps the `prev_position` of that first observation as its muzzle." with:

```
///   A beam-kind round's (isBeamProjectile of its body) muzzle is instead
///   `beamFireOrigin(prev_position, velocity, spawn_timestamp, world.tick)` of that first state:
///   its fire origin, also when it is first observed later than its spawn tick (a remote round
///   reconstructed late). Any other round first observed later than its spawn tick keeps the
///   `prev_position` of that first observation as its muzzle.
```

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `unbound/kinematics/beam_origin.hpp` (new) | `//unbound/kinematics:beam_origin` | 0 today |
| `session/round_ledger.hpp` (doc) | `//src/unbound/session:round_ledger` | 50 |
| `client/remote_projectile_reconstructor.hpp` (doc) | `//src/unbound/client:remote_projectile_reconstructor` | 15 |

No header the whole tree includes changes.
Files: 2 new (header + BUILD block), `round_ledger.{hpp,cpp}`, `remote_projectile_reconstructor.{hpp,cpp}`, `session/BUILD.bazel`, `client/BUILD.bazel`, `unbound/kinematics/BUILD.bazel`: 8 files. Modules: kinematics, client, session. About 30–40 coder turns.

### Derived data

None. No wire, snapshot, kernel-hash or replay-format change. The ledger is presentation-side; replays re-derive it on playback.

## Acceptance criteria

- `unbound/kinematics/beam_origin.hpp` declares `beamTravel` and `beamFireOrigin` as sketched.
- `remote_projectile_reconstructor.cpp` builds the published `prev_position` through `beamTravel`. The existing reconstructor tests pass unchanged, so the published states are identical.
- `RoundLedger` records `beamFireOrigin(...)` for a beam round's first observation (test); a non-beam round's muzzle is unchanged (test).
- `grep -n 'render/visuals.hpp' src/unbound/client/remote_projectile_reconstructor.hpp` prints nothing.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`beamTravel` (kinematics/beam_origin_test):
- 0 ticks and negative ticks give a zero vector. A zero velocity gives a zero vector for any ticks.
- Linear for whole-mm results: with a velocity whose per-tick travel is whole mm on each axis, `beamTravel(v, n)` equals n times `beamTravel(v, 1)`.
- Per-axis rounding: a 1 mm/s axis over 1 tick rounds to 0; mixed-sign axes keep their signs.

`beamFireOrigin`:
- `at == spawn_tick` returns `prev_position`.
- `at` before `spawn_tick` returns `prev_position`.
- Sub-tick age: `at = spawn + k_physics_tick_ns - 1 ns` returns `prev_position`, and `at = spawn + k_physics_tick_ns` subtracts one tick.
- Exact inverse: for n in {1, 3, 10} and a rail-speed velocity in a non-axis direction (from the railgun row's `launch_speed`), `beamFireOrigin(F + beamTravel(v, n), v, S, S + n ticks) == F` exactly.

`RoundLedger` (session/round_ledger_test):
- A beam-kind round first observed at age 0: muzzle is its `prev_position`.
- A beam-kind round first observed at age n (n ≥ 1) with `prev_position = F + beamTravel(v, n)`: after it leaves the world, `ended()`'s entry has `muzzle == F`.
- A non-beam round (disc) first observed at age n: muzzle is its first `prev_position`, as before.
- A beam round reappearing after ending: the new entry's muzzle also follows the rule.

Smoke (client/ or session/ test, through the classes the client uses):
- `RemoteProjectileReconstructor::ingest` a railgun `k_fire` at tick T, position F.
- First `step` at T + 3 ticks. Build a `WorldState` with `tick` equal to the step tick and `projectiles = projectiles()`; `RoundLedger::observe` it.
- Keep stepping and observing until the round is gone (past `k_remote_beam_linger`).
- The ended entry's `muzzle == F` exactly, and its `end_position` equals the reconstructed round's last published `position`.

Do not test: rail speed, tick length or linger values as literals. Derive them from `weapon::describe` / the weapon row and `k_physics_tick_ns`.

## Playtest steps

None of its own. The visible effect (a remote rail beam starts at the shooter on the host's minimap) is P-HUD-60 in PLAN-minimap-rail-beam.

## Sequencing

1. New `beam_origin.hpp` and its BUILD target. Builds alone.
2. Reconstructor: `beamPublishedPrevPosition` through `beamTravel`, BUILD dep, header doc. Builds alone; behaviour identical.
3. Ledger: the beam rule in `observe`, BUILD dep, header doc.

Requires PLAN-ended-round-state merged (`round_ledger.hpp` include path). Disjoint from render and overview, so it can run in parallel with plans that leave `session/round_ledger.*` and `client/remote_projectile_reconstructor.*` alone.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (rail speed and tick from the weapon row and `tuning.hpp`).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Premise "remote beams are recorded downrange today" is read from `round_ledger.cpp:33` and `client_session.cpp:1126–1147`; not measured by a probe. The fix is a no-op for rounds first observed at age 0.
- [x] No playtest of its own; no issue IDs.
- [x] No new dependency edge (client, session -> kinematics exist).
- [x] Blast radius filled in; no tree-wide header.
- [x] Simulation invariants: no sim change; fixed-point throughout.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
