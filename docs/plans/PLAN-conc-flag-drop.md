# PLAN-conc-flag-drop: a conc'd flag lands 5 m from where its carrier was hit

Status: ready
Pair: low (recommended: one sim function, two constants, every number measured; `normal` if the developer prefers a sim change to get the full pair)
Backlog source: docs/backlog/ZZZ-housekeeping.md ("leftovers: The open question of how far a concussion drops the flag.")
Concept sources: guidance/unbound - weapons - public summary.csv row "(kinetic), half damage, same knockback; can force flagdrop on direct hit (flies away (conced..))"; guidance/unbound - numbers - weapons.csv row "kinetic, half damage, double knockback, cause flagdrop". The damage halves of both rows are the subject of a deviation note the developer is writing (impulse payload); the flag-drop parts are what this plan implements.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A direct hit from a thrown impulse ("conc") grenade knocks the flag out of its carrier's hands. Today the flag leaves with the carrier's post-blast velocity plus 8 m/s along the grenade's flight. Grenades usually arrive descending, so the flag is driven into the ground at the carrier's feet, and the carrier takes it straight back. Developer decisions:
- On level ground the flag lands about 5 m from where the carrier was hit, the same for every suit.
- It flies 45 degrees up along the grenade's heading from the carrier's velocity before the hit.
- The flag's launcher cannot catch it for 1.1 s (all flag launches, throws included), which covers that flight.

## Scope

- In:
  - `applyForcedFlagDrops` (`physics/flag_step`): the `k_conc` launch velocity is the carrier's velocity at the start of the tick plus `k_flag_conc_speed_mm_s` at `k_flag_conc_elevation_deg` above the grenade's horizontal heading (the carrier's view heading when the grenade has none); the post-blast velocity is no longer used.
  - `k_flag_conc_speed_mm_s` 8000 -> 7200 and new `k_flag_conc_elevation_deg = 45` (`unbound/game/flag.hpp`).
  - `k_flag_owner_catch_grace_ns` 250 ms -> 1.1 s (`physics/flag_step.hpp`).
  - `stepWorld` passes the tick's start agents to `applyForcedFlagDrops`.
- Out:
  - The shock (`k_in_place`) drop, overcharge drops, which weapons force a drop, flag push shares, the explosion itself.
  - A per-launch or post-landing re-catch block (rejected: needs new state).
  - The deviation note (human-owned `guidance/`).

## Current state

- `src/unbound/physics/flag_step.hpp:204-226` / `.cpp:446-486` `applyForcedFlagDrops(WorldState* next, std::vector<DamageEvent> const& damage_events, WorldStepEvents* events_out)`: for `k_conc` the velocity is `normalize(event.velocity) * k_flag_conc_speed_mm_s + carrier.live.body.velocity`, or `(0, 0, 1) * k_flag_conc_speed_mm_s + velocity` for a zero event velocity. The flag is launched by `launchFlagProjectile` at pole base `carrier.live.body.position` (the feet, `unbound/state/agent.hpp:77`), owner the carrier.
- Call site `src/unbound/physics/world_step.cpp:760`, after every blast of the tick; `stepWorld(prev, ...)` has `prev` in scope (`world_step.cpp:150`).
- Only a landing, non-self direct hit by a thrown impulse grenade (`weapon::isArmThrowable` and `PayloadType::k_impulse`) on a non-spawn-held target sets `k_conc` (`physics/projectile.cpp:940-948`); `DamageEvent::velocity` is then the round's velocity (`state/events.hpp:62`).
- `unbound/game/flag.hpp:117-121` `k_flag_conc_speed_mm_s = 8000`.
- `src/unbound/physics/flag_step.hpp:102` `k_flag_owner_catch_grace_ns = 250'000'000 * ns`, read by `flyingFlagCatchable` (`flag_step.cpp:34-41`): a flying flag's projectile owner cannot take it before the grace has passed since the launch; a planted flag is not covered.
- Yaw: `yawFromQuantum` (`unbound/common/angle.hpp:33`), forward `(cos y, sin y)` (`unbound/kinematics/deployable.hpp:55-63`); `AgentLook::view_yaw` (`state/agent.hpp:41`).
- Tests naming the constants: `flag_step_test.cc` `ApplyForcedFlagDropsTest.ConcDropVelocityDeltaMatchesTheDocumentedConcSpeedAndDirection`, `ConcDropWithZeroEventVelocityGoesStraightUp`, `StepWorldFlagIntegrationTest.ThrownKineticHitOnACarrierConcsTheFlagAtTheDocumentedVelocity` (today's rule), and the grace tests at `flag_step_test.cc:3522-3839` (symbolic, they follow the constant).

## Measurements

Probe conc-flag-1 and conc-flag-2, `BASE 92e9d6d`, results in `generated/probe/conc-flag-1/` and `generated/probe/conc-flag-2/`.
- Sanity: a flag freed 5 m above `flatFloor()` plants at (0, 0, 0), as `AdvanceFlagsTest.FlyingFlagFallsAndSettlesOnTheFloor` states; today's conc tests pass with the probe patch switched off.
- Flight from the floor at 45 degrees (real flag body, drag included): 7000 mm/s lands 4749 mm, 7100 -> 4893, **7200 -> 5027 mm in 102 ticks**, 7300 -> 5152. Hence `k_flag_conc_speed_mm_s = 7200`, flight about 1.02 s.
- Direct thrown-impulse hit on a resting carrier on `wideFlatFloor()`, horizontal (-5000, 0, 0) and descending (-5000, 0, -3000) mm/s grenades:
  - With the 250 ms grace, every suit took its flag back at tick 25, when the grace ends. The hit barely moves a carrier: light 2.1 m, medium 0.43 m, heavy 0.08 m.
  - With a 1.1 s grace, every suit and both grenades: flag lands 5027 mm from the hit spot along the heading, 0 mm sideways, no re-grab in 400 ticks, smallest carrier-to-flag gap after the flight 2912 mm (light).
  - The whole `flag_step_test` passes with the 1.1 s grace.

## Design

Modules: `physics` (flag_step, world_step), `game` (flag.hpp constants). No new dependency edge (`flag_step.cpp` already includes `unbound/common/angle.hpp` through its deps' headers; add the include and the `//unbound/common:angle` dep if the include is new to the file).

Rule for `k_conc`, with `c` the carrier in `next` and `v0` its `live.body.velocity` in `prev_agents` (matched by `agent_id`; `c`'s own velocity in `next` when `prev_agents` has no such agent):
- `h` = the horizontal part `(event.velocity.x, event.velocity.y)` normalised; when its length is under 1 mm/s, `h = (cos y, sin y)` with `y = yawFromQuantum(c.live.look.view_yaw)`.
- `e = k_flag_conc_elevation_deg` in radians; `v = v0 + k_flag_conc_speed_mm_s * (cos e * h.x, cos e * h.y, sin e)`, rounded to whole mm/s with `toExactSpeedVecMm` as today.
- Pole base, owner, arm release, return timer and the `k_dropped` event are unchanged.

Since the launch uses `v0`, the tick's blasts move the carrier but not the flag; on level ground with a resting carrier the flag lands 5027 mm from the carrier's feet at the hit (measured). For a carrier moving before the hit, the flag carries that motion on top, so its flight lasts longer or shorter than 1.02 s. The grace still covers flights up to 1.1 s; a longer flight (a carrier hit while rising fast) can be caught by its dropper after 1.1 s. Accepted.

Constants:
- `unbound/game/flag.hpp`: `k_flag_conc_speed_mm_s = 7200` (probe conc-flag-1: 5027 mm at 45 degrees); new `k_flag_conc_elevation_deg = 45.0` (developer decision).
- `src/unbound/physics/flag_step.hpp`: `k_flag_owner_catch_grace_ns = 1'100'000'000 * ns` (developer decision; above the 1.02 s flight, measured in conc-flag-2).

Threads: sim only; the client's prediction runs the same `stepWorld`. No wire or snapshot change.

### Public API sketch

```cpp
// unbound/game/flag.hpp

/// \brief Speed a kinetic ("conc") direct hit adds to a carried flag on top of the carrier's
///   velocity before the hit, at `k_flag_conc_elevation_deg` above the grenade's heading: 7200 mm/s,
///   so on level ground the flag of a resting carrier lands about 5 m from where it was hit (probe
///   conc-flag-1: 5027 mm). See `physics/flag_step.hpp`'s `applyForcedFlagDrops`.
inline constexpr std::int64_t k_flag_conc_speed_mm_s = 7200;

/// \brief The conc kick's elevation above the horizontal, in degrees: 45.
inline constexpr double k_flag_conc_elevation_deg = 45.0;

// src/unbound/physics/flag_step.hpp

/// \brief How long after a flag's launch its launcher (the flying flag projectile's `spawn.owner`)
///   cannot catch or intercept it: 1.1 s. Every launch starts at the launcher's own position, and a
///   conc'd flag's flight on level ground lasts about 1.02 s next to a carrier the hit barely moved,
///   so a shorter grace hands the flag straight back. A planted flag is not covered.
inline constexpr NanosecondI64 k_flag_owner_catch_grace_ns = 1'100'000'000 * ns;

/// \brief Forces the flag out of every carrier named by a `damage_events` entry with `flag_drop
///   != k_none` (see `FlagDropKind`, state/events.hpp): the carrier's arm is released (as a
///   capture/throw/death does) and its flag is launched through `launchFlagProjectile` at pole
///   base `carrier.live.body.position`, owner the carrier, the return timer reset; a
///   `FlagEvent{k_dropped, carrier_id, flag_team, 0}` is emitted.
///   - `k_in_place`: velocity zero.
///   - `k_conc`: velocity `v0 + k_flag_conc_speed_mm_s * (cos e * h.x, cos e * h.y, sin e)`,
///     rounded to whole mm/s, with `e = k_flag_conc_elevation_deg` (radians), `v0` the carrier's
///     `live.body.velocity` in `prev_agents` (the agent with the same `agent_id`; the carrier's own
///     velocity in `*next` when `prev_agents` has none), and `h` the unit horizontal direction of
///     `event.velocity`'s x and y; when that horizontal part is shorter than 1 mm/s, `h = (cos y,
///     sin y)` with `y = yawFromQuantum(carrier.live.look.view_yaw)` of the carrier in `*next`.
///   The carrier's `armor` does not matter (a carrier the hit or a blast killed this tick still
///   drops the flag this way). An event naming an agent that is missing, does not have `arm_item ==
///   k_flag`, or is not the CURRENT holder of a `k_carried` flag (e.g. a second event on the same
///   carrier this tick) does nothing.
/// \pre `next->flags.size() < 2^30`.
/// \detail `events_out` may be null. Pure over its inputs. `stepWorld` passes `prev.agents`, the
///   agents at the start of the tick, and calls this after the explosion passes and before
///   `dropFlagsOfOverchargedCarriers`: no blast of the tick pushes the dropped flag, and the
///   blasts that move the carrier do not move the flag's launch either. The vertical part of the
///   event's velocity never matters. The flag projectile takes its first step on the next tick.
void applyForcedFlagDrops(WorldState* next, std::span<PlayerState const> prev_agents,
                          std::vector<DamageEvent> const& damage_events,
                          WorldStepEvents* events_out);
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/game/flag.hpp` | `//unbound/game:flag` | 640 |
| `src/unbound/physics/flag_step.hpp` | `//src/unbound/physics:types` | 284 |

`game/flag.hpp` is widely included, but the edit is one value and one new constant, API-stable, in a step of its own. Expected size: 4 files (`game/flag.hpp`, `physics/flag_step.hpp/.cpp`, `physics/world_step.cpp`) in 2 modules, about 20 to 35 coder turns.

### Derived data

- Kernel identity hash: may change (the longer grace changes any catch inside 1.1 s of a launch in the scenario). If `physics/kernel_identity_test` fails, re-pin `k_kernel_identity_hash` and `k_ski_lock_identity_hash` in the same commit and name the new values in the commit message.
- Snapshot version 81 and replay version 8: unchanged (no serialized field).
- STATUS "Weapons, projectiles, deployables" (forced flag drops) and the flag-throw grace in "Weapons" are the orchestrator's to rewrite.

## Acceptance criteria

- `k_flag_conc_speed_mm_s == 7200` and `k_flag_conc_elevation_deg == 45.0` in `unbound/game/flag.hpp`; `k_flag_owner_catch_grace_ns == 1'100'000'000 * ns` in `physics/flag_step.hpp`; each with the Doxygen above.
- `applyForcedFlagDrops` has the signature and Doxygen above; `world_step.cpp` passes `prev.agents`.
- For each suit (light, medium, heavy), a resting carrier on a flat floor hit directly by a thrown impulse grenade, flying horizontally and descending: the flag plants 5000 ± 500 mm from the carrier's feet at the hit, along the grenade's horizontal heading, within 50 mm sideways, and the carrier does not hold the flag again in the next 400 ticks (the stepWorld test below).
- `tools/run_tests.sh` and the merge gates pass; if the kernel hashes moved, the commit message names them.

## Test contract

- `applyForcedFlagDrops` (unit, `physics/flag_step_test.cc`):
  - `k_conc`, grenade with a horizontal part: `flag velocity - v0` has magnitude `k_flag_conc_speed_mm_s` (within 2 mm/s), elevation `k_flag_conc_elevation_deg` (within 0.1 degree) and horizontal direction equal to the grenade's (within 1e-3), where `v0` is the carrier's velocity in `prev_agents`. Classes: horizontal grenade, descending grenade (same result as horizontal: the vertical part does not matter), rising grenade.
  - The carrier's velocity in `*next` (after blasts) differs from `prev_agents`: the flag follows `prev_agents`.
  - Carrier absent from `prev_agents`: `v0` is the carrier's velocity in `*next`.
  - Grenade velocity straight down or zero (horizontal part under 1 mm/s): the horizontal direction is the carrier's view heading `(cos y, sin y)`.
  - `k_in_place`: velocity exactly zero. Missing carrier, carrier without the flag, second event on the same carrier: no effect, no event (unchanged classes).
  - Use the constants by name; do not assert their values.
- Grace (`resolveFlagTouches`): the launcher of a flying flag cannot take it at `launch + k_flag_owner_catch_grace_ns - one tick` and can at `launch + k_flag_owner_catch_grace_ns` (existing tests, symbolic); another agent can take it at once.
- Smoke (stepWorld, the probe's scenario as a test): `wideFlatFloor()`, a resting carrier of each suit with the flag, a thrown impulse grenade on a direct hit, horizontal and descending; assert the planted position within 5000 ± 500 mm of the hit spot along the heading, |sideways| <= 50 mm, and no re-grab for 400 ticks.
- Update, do not keep, the tests that pin today's rule (`ConcDropVelocityDeltaMatchesTheDocumentedConcSpeedAndDirection`, `ConcDropWithZeroEventVelocityGoesStraightUp`, `ThrownKineticHitOnACarrierConcsTheFlagAtTheDocumentedVelocity`): they describe the old direction and the post-blast velocity.

## Playtest steps

- P-WPN-80 Conc'd flag (`./play --host` plus a second client, `/force mode ctf`, a flat-ish map such as `drop`; the thrower carries impulse grenades):
  - The carrier stands, walks, then skis; hit them directly with a thrown impulse grenade from the side and from above.
  - Correct: the flag pops up and lands a few metres beyond the carrier in the grenade's direction; the carrier cannot snatch it back in flight but can run to it after it lands.
  - Wrong: the flag plants at the carrier's feet or the carrier keeps it.
  - Over-corrected: the flag sails far away (more than about 10 m from a standing carrier).
  - Also: throw the flag to a teammate and try to catch your own throw; it cannot be caught for a little over a second (expected now).

## Sequencing

1. `unbound/game/flag.hpp`: speed value, new elevation constant, Doxygen. Builds alone; the kernel hash may change here (re-pin if needed).
2. `physics/flag_step.hpp/.cpp` and `physics/world_step.cpp`: new grace, new signature and rule, call with `prev.agents`. Update the three rule tests named above (they no longer compile or no longer hold) so the tree stays green; run `kernel_identity_test` and re-pin if needed.

Disjoint from PLAN-blast-yield-rename's files (it does not touch `flag_step.*`, `world_step.cpp` is touched by both: the rename edits lines 637 and 692, this plan line 760; land one after the other).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] The flight and re-catch premises carry probe results (conc-flag-1, conc-flag-2, `BASE 92e9d6d`) with passed sanity lines.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, integer mm/s rounding at the launch, no wall clock).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
