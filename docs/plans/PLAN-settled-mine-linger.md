# PLAN-settled-mine-linger: a joiner's reconstructed mine round cannot outlive its settling for long

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-11-04.md: "mine was not cleared (only visible for one player, not the other (who initially placed it) -- mine was also inert)". Developer, planning session: A placed it; only B, a joiner on the dedicated server's machine, saw it. Decision: besides unique round ids (PLAN-unique-round-ids), the joiner ends a settled hover-mine round itself, mirroring the server's settle rule.
Concept sources: guidance/unbound - netcode.csv row "hit-dection,based on uncertainties; preliminary by client but ground-truth is the server's state". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The server turns a thrown hover mine into a mine deployable on the tick it settles and ends the round with a `k_despawn`. A joiner draws the round from its own reconstruction until that despawn arrives. If the despawn never matches, the round hovers forever as an inert ghost only that joiner sees. This plan bounds that ghost to one second after the round settles, using the server's own settle predicate. Normally the despawn still ends it, so the real deployable takes over without a blink.

## Scope

- In: one shared predicate for "a hover mine round has settled", used by `stepWorld`'s mine conversion and by `RemoteProjectileReconstructor`.
- In: the reconstructor removes a settled hover-mine round once it has been settled for `k_remote_settled_mine_linger` without a despawn.
- Out: ending the round at the settle tick itself. That would blank the mine for about a round trip plus a snapshot period, until the deployable arrives in a snapshot. Also out: unique round ids (PLAN-unique-round-ids) and any server change.

## Current state

- `src/unbound/physics/world_step.cpp` line 78, anonymous namespace: `bool settledMine(ProjectileState const& p) { return projectileBehavior(p) == weapon::ImpactBehavior::k_hover && p.live.motion == ProjectileMotion::k_hover; }`. It is used by `catchUpLateRound` (line 111), the step loop (line 500) and the conversion (line 540: a `DespawnEvent` per settled mine, `mineFromProjectile`, then `std::erase_if(next.projectiles, settledMine)` at line 548).
- `unbound/state/projectile.hpp` `ProjectileMotion::k_hover`: "a mine the tick it settles ... no `k_hover` projectile ever survives a `stepWorld` call or rides the wire".
- `unbound/kinematics/projectile.hpp` (`//unbound/kinematics:projectile`): "Pure queries over the projectile datum that the sim and presentation both read", including `projectileBehavior` (line 43).
- `src/unbound/client/remote_projectile_reconstructor.cpp` `step`: a tracked round is removed when `should_despawn` or `isProjectileExpired`. A settled hover round is neither, so it stays in `projectiles()`, stepped every tick in `k_hover`, until `ingest` gets its `k_despawn`. The private `Tracked` holds `stepped_to`, `despawn_requested`, `finished_at`, `muzzle`, `published` and `despawn_tick`.
- Event timing: game events go out on the snapshot cadence (`session/session_tuning.hpp` `k_snapshot_hz = 20`, every 50 ms) through the reliable stream, which resends every snapshot period (`GameHost::onHello`: `resend_interval_ticks = m_snapshot_period_ticks`).

## Design

Modules `kinematics` (one header), `physics` (one source) and `client` (one header, one source); no new dependency edge (`client:remote_projectile_reconstructor` already reaches `kinematics:projectile` through `physics:sim`; the coder adds the direct dep `//unbound/kinematics:projectile` to its BUILD since it includes the header), no wire, snapshot or kernel change (the predicate's logic moves unchanged).

- `unbound/kinematics/projectile.hpp`: `settledHoverMine(p)`, the body of `settledMine` (sketch).
- `world_step.cpp`: the local `settledMine` is deleted; its four uses call `settledHoverMine` (the `erase_if` takes a lambda or the function).
- `remote_projectile_reconstructor.hpp`: `inline constexpr NanosecondI64 k_remote_settled_mine_linger = 1'000'000'000 * ns;`. An engineering value: well above a despawn's normal arrival (at most one 50 ms snapshot period of batching plus a round trip, and several 50 ms reliable resends), well below anything a player reads as a placed mine.
- `remote_projectile_reconstructor.cpp`: `Tracked` gains `std::optional<TickPoint> settled_at`, set to `next` the first catch-up tick after which `settledHoverMine(t.state)`. In `step`'s erase pass, a round with `settled_at` and `now_tick - *settled_at >= k_remote_settled_mine_linger` is removed (reported in `unseenEnded()` if never published, like any other removal; not a detonation). A `k_despawn` still removes it at once, as today.

### Public API sketch

```cpp
// unbound/kinematics/projectile.hpp
/// \brief Whether `p` is a hover mine round that has settled: its behaviour
///   (`projectileBehavior`) is `weapon::ImpactBehavior::k_hover` and its motion is
///   `ProjectileMotion::k_hover`. stepWorld converts such a round into a mine deployable on the
///   tick it settles; a client reconstructing remote rounds reads the same rule.
/// \pre as `projectileBody` (violated: asserts in debug, returns false in release).
[[nodiscard]] constexpr bool settledHoverMine(ProjectileState const& p);

// src/unbound/client/remote_projectile_reconstructor.hpp
/// \brief How long a reconstructed hover mine round stays in `projectiles()` after it settled
///   (`settledHoverMine`) when no `k_despawn` or `k_explosion` for it arrives (engineering value:
///   above the server's despawn's normal arrival, below anything a player reads as a mine).
inline constexpr NanosecondI64 k_remote_settled_mine_linger = 1'000'000'000 * ns;

// RemoteProjectileReconstructor::step, \detail added:
///   A tracked round that becomes settledHoverMine at catch-up tick t stays in projectiles() at
///   its settled state while `now_tick - t < k_remote_settled_mine_linger`, and is removed by the
///   first step() with `now_tick - t >= k_remote_settled_mine_linger` (listed in unseenEnded() if
///   it was never published; not a detonation). A k_despawn or k_explosion for it removes it
///   earlier, as for any published round.
```

### Blast radius

- `//unbound/kinematics:projectile` (`unbound/kinematics/projectile.hpp`): 383 dependents, effectively the whole tree. Its edit is one added constexpr function and gets step 1 to itself.
- `//src/unbound/physics:sim`: only `world_step.cpp` changes (no header).
- `//src/unbound/client:remote_projectile_reconstructor` (header: one constant, Doxygen, a private field): 8 dependents.
- Size: 5 files (`kinematics/projectile.hpp`, `physics/world_step.cpp`, `client/remote_projectile_reconstructor.hpp/.cpp`, `client/BUILD.bazel`), 3 modules with one small edit each, about 30 coder turns.

### Derived data

None. The predicate's logic is unchanged, so the kernel identity hash (`physics/kernel_identity_test.cc`) stays; no snapshot or replay change.

## Acceptance criteria

- `world_step.cpp` has no function of its own for the settle rule; every former `settledMine` use calls `settledHoverMine` (`grep -n settledMine src/unbound/physics/world_step.cpp` is empty).
- `settledHoverMine` is true exactly for a hover-behaviour round in `ProjectileMotion::k_hover`. A hover-behaviour round in flight, and a non-hover round in any motion, give false.
- A reconstructed hover mine round with no despawn is in `projectiles()` while less than `k_remote_settled_mine_linger` has passed since its settle tick, and absent from the first `step()` at or past it.
- With a despawn arriving before that, it is gone at the next step, as today.
- Rounds of every other behaviour are removed exactly as before.
- `bazel test //unbound/kinematics/... //src/unbound/client/... //src/unbound/physics:kernel_identity_test` passes.

## Test contract

- `settledHoverMine`: hover-behaviour weapon with motion `k_hover` -> true; same weapon `k_free` -> false; a non-hover weapon (e.g. a sticky one) in `k_stuck` and in `k_hover` -> false.
- `RemoteProjectileReconstructor::step` with a remote `k_fire` of a hover mine thrown so it settles on the test map's floor within a few ticks, and no despawn. Settle tick t is the first step after which the published round is `settledHoverMine`. Assert at `now_tick = t + linger - 1 tick` still present, at `t + linger` absent. With a `k_despawn` ingested after it was published: absent at the next step. A mine that settles before it was ever published and is then removed by the linger appears in `unseenEnded()`.
- Non-mine rounds: a bouncy or impact round keeps its existing removal rules (no linger).

Smoke: a `GameHost` with two joiners on `LoopbackLink`; joiner A throws a hover mine. Joiner B's reconstructor, fed B's received game events, shows the round until the host's settle despawn arrives, and never more than `k_remote_settled_mine_linger` after its settle tick, even when the test withholds that one despawn event.

Do not test: the linger's value (only the relation at the boundary through the named constant), draw output.

## Playtest steps

P-NET-36 Remote mine settle (same setup as P-NET-35: dedicated server on B with B's client, A remote; `game_mode = tdm`, A with mines): A throws mines onto open ground and onto slopes. On B the thrown mine flies, settles and stays as the placed mine without blinking out, and blows up or vanishes when A sees it do so. Wrong: a mine on B's screen that A does not have, lasting more than a second; a mine that blinks off for a moment after it lands.

## Sequencing

1. `unbound/kinematics/projectile.hpp`: add `settledHoverMine` (own commit; rebuilds about 383 targets; API-additive).
2. `physics/world_step.cpp`: use it, delete `settledMine` (builds; kernel identity test passes).
3. `client/remote_projectile_reconstructor.*` and `client/BUILD.bazel`: the constant, `settled_at` and the linger removal.

Disjoint files from every other plan of this series. Land it after PLAN-unique-round-ids so P-NET-35 and P-NET-36 run on one build.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (none apply)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
