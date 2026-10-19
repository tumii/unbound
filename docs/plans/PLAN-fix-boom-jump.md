# PLAN-fix-boom-jump: a late boom-blaster shot sweeps every catch-up tick for pushes, bounces included, so a lagged shooter's boom jump lifts

Status: ready
High pair: no (one recorder in the catch-up loop, one extra input to one pass, one helper removed; no state, wire or rule change)
Backlog source: none; issue 26-10-19-08 (high), `docs/issues/high-26-10-19-08-boom-jump-lost-on-late-shots.md`: "Sweep each part's whole catch-up path, bounces included, against the agents (deterministic, once per target per part), and test a late steep shot. Done when a boom jump authored 3+ ticks late lifts the shooter as an in-time one does."
Concept sources: `guidance/unbound - numbers - weapons.csv` ",boom blaster,l,expanding fast shockwave,250,medium,medium,special,energy,"heavy armor only, fades and grows with distance, exceptional knockback""; `docs/GUIDELINES.md` "netcode: deterministic re-play, optimal zero-ping feel through user-authorative shot placement and local forward simulation". `guidance/deviation-boom-blaster-push-only.md` is unchanged by this plan.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Developer decisions (2026-10-19)

- F1 **Every target, not only the owner.** A late part's catch-up path pushes every agent, free flag round and planted flag it reaches, under the in-time rules of `applyShockwavePushes` (hit list, owner only after a bounce, damage share). The merged code already does this for the straight, unbounced part of the path. This plan extends it to the whole path.
- F2 **No back-dating in this plan.** Late impulses (dash, jump, recoil and these pushes) take effect at the produced tick, as today, and this plan back-propagates nothing into the ticks a late action was authored for. Back-dating is deferred, not rejected. It will be weighed together with its performance cost once the game is more complete: live server tick times (dt) on minimal hardware such as a Raspberry Pi, which information is withheld from clients that cannot see it yet (less bandwidth, less room to cheat), and whether far-away events can travel at lower fidelity.

## Planner decisions

- D1 **When a catch-up push is felt: at the produced tick.** Every push found on the catch-up path adds its velocity change at the produced tick `T`, in the push pass. That is the rule late dash and jump impulses follow ("every dash and jump impulse is applied at `now`", `physics_world.hpp` step()), and the one the merged widened sweep already uses. Nothing earlier is rewritten (F2).
- D2 **One sweep per catch-up tick, replacing the widened sweep.** `catchUpLateRound` records, for a shockwave part, each catch-up step's segment (`prev_position` to `position` after the step clocked `τ`), `τ` and the part's bounce count after that step. It records a step only while, after it, the part is `k_free`, not `should_despawn` and has no `left_map_at`, the same states the in-time pass accepts. `widenLatePartSweeps` and the `late_part_origins` list are deleted. Why: a straight muzzle-to-now segment cannot follow a bounce, which is the defect. Per-tick segments follow any path, and they make the bounced and unbounced cases one rule.
- D3 **A catch-up sweep is judged at its own tick.** Radius `projectileRadius(p, τ)`, push `shockwavePush(p, τ)`, the owner eligible iff that sweep's bounce count is at least 1. So a late shot pushes as hard, and reaches as far, as it would have in time. This is a deliberate change from the widened sweep, which used `T`'s radius and push for the whole path (larger reach, weaker push). The test `BoomBlasterCatchUpTest.ALateShotPushesAnAgentOnItsCaughtUpPath` asserts only "pushed and recorded", so it stays green.
- D4 **Where a target stood at `τ`.** The server keeps no position history, and the pass sees targets as they stand at `T`. A sweep at `τ` is tested against each agent's swept capsule (`prev_position` to `position`) and each free flag round's swept hit volume, both translated by `−v · (T − τ)`, with `v` the target's velocity at the call. Planted flags stay where they are. The push direction uses the translated capsule centre. Why: a skiing heavy at 30 m/s moves 0.3 m per tick, so with 5 ticks of lag its current capsule is 1.5 m from where the rebound passes. The linear estimate ignores gravity's curve: 0.5 · 9.81 m/s² · (T − τ)², which is 2 cm at 6 ticks and 0.2 m at the 20-tick window (`k_action_late_window_ticks`). This is a stated engineering choice.
- D5 **Order.** Rounds go in ascending `spawn.id` order, as today. For one round, its catch-up sweeps go first in ascending `τ`, then its in-time sweep at `T` (only when the round is in a state the in-time pass accepts). Within a sweep, targets go in today's order (agents by `agent_id`, free flag rounds by `spawn.id`, planted flags by index). Every sweep shares the part's one hit list, so a target is still pushed at most once per part, by the first sweep that reaches it. A part that left the map or despawned during the catch-up still gets the sweeps it recorded before that.
- D6 **No new state, no wire change.** The sweeps live only inside one `stepWorld` call. Snapshot, replay and `SimRulesData` formats are unchanged. The client re-simulating a late action runs the same `stepWorld`, so it agrees bit for bit. The kernel hash is re-pinned only if `kernel_identity_test` changes (its scenario has no late boom-blaster shot, so it should not).
- D7 **Other late rounds are untouched.** Discs, grenades, bullets and the rest keep "no agent judged in the catch-up".

## Goal

A joiner whose shots arrive a few ticks late gets the same boom jump as the host: look at your feet, fire, and the rebound lifts you. Today such a shot gets the recoil but no lift, and the client's predicted lift is taken back at reconciliation. That breaks the GUIDELINES promise of a zero-ping feel for the shooter. The same fix makes a late shot that bounces in a room push whoever its rebounds pass.

## Scope

- In:
  - `catchUpLateRound` recording per-tick sweeps for shockwave parts (D2).
  - `applyShockwavePushes` taking them and judging them per D3 to D5.
  - Removing `widenLatePartSweeps`, `late_part_origins` and their Doxygen; updating `stepWorld`'s shockwave paragraph.
  - Closing issue 26-10-19-08 (its file and the `\todo` link in `world_step.cpp`).
- Out (non-goals and follow-ups):
  - Back-propagating late impulses (dash, jump, recoil, pushes) into earlier ticks (F2: deferred until its performance cost can be judged).
  - Lag handling for any other late round's hits (D7).
  - Position history or rewind on the server.
  - Shockwave numbers, hit list capacity, the owner rule, the 85° geometry of the jump.
  - The client lead (issue 26-07-06-00 (b)), which makes late actions rarer but does not fix this.

## Current state

- `src/unbound/physics/world_step.cpp`:
  - `catchUpLateRound(round, from, to, map, constraint, solids)` (anonymous namespace, line ~85) steps a late round once per tick from `action.tick` to `T − 1` and returns it as it enters `T`, or nullopt on expiry. It stops early on despawn or a settled mine.
  - The fire loop (~line 300) calls it per pellet and, for a late shockwave part that survived, appends `(id, muzzle point)` to `late_part_origins`.
  - `widenLatePartSweeps(projectiles, late_part_origins)` (~line 107, carries `\todo ISSUE 26-10-19-08`) sets an unbounced, in-map late part's `prev_position` to its muzzle. A bounced part keeps its last-tick sweep. That is the defect.
  - After `resolveProjectileCollisions`: `widenLatePartSweeps(...)`, then `applyShockwavePushes(next.projectiles, next.agents, next.flags, next.rules, next.tick, *damage_out, shockwave_flag_pushes)`.
  - Recoil is applied at the produced tick in the fire loop (`applyShotRecoil`, pellet 0), so it survives: "recoil but no lift".
- `src/unbound/physics/shockwave.hpp/.cpp`: `applyShockwavePushes(projectiles, agents, std::span<FlagState const> flags, rules, now, damage_out, planted_out)`. Each part is judged by three helpers, `pushAgents`, `pushFlagRounds` and `pushPlantedFlags`. Each reads the segment from `part.live.prev_position` and `part.live.position`, plus `radius` and `impulse` computed at `now`. Agents are tested as swept capsules (`sweptSphereCapsuleOverlap`), free flags with `sweptSphereFlagHit`.
- `src/unbound/physics/world_state.hpp`, `stepWorld` Doxygen: the catch-up sentence "no agent is judged in the catch-up", and the shockwave `\detail` describing the widened sweep ("...enters this tick's push pass with `prev_position` set to its muzzle point...").
- Geometry (`shockwave.hpp` `\detail`): the rebound reaches the shooter only on a steep shot at the floor beside the feet, about 85° down on flat ground. At 60° it leaves forward. From about 1.5 m muzzle height at 69.4 m/s and 100 Hz, a part reaches the floor within about 2 ticks and comes back through the shooter within about 2 more. So lag of 3 or more ticks loses the jump.
- Tests: `src/unbound/physics/authored_actions_test.cc` (`boomWorld`, `decidedBoomShot`, `idleAll`, `stepAll`, `BoomBlasterCatchUpTest`), `src/unbound/physics/shockwave_test.cc`, `src/unbound/physics/boom_blaster_smoke_test.cc` (client re-simulation case). Playtest P-WPN-31 covers the in-time boom jump.

## Design

- Modules touched: `src/unbound/physics` only (`shockwave.hpp/.cpp`, `world_step.cpp`, `world_state.hpp` Doxygen). No new file, BUILD dep or dependency edge.
- `shockwave.hpp`: new `LateShockwaveSweep` (sketch below). `applyShockwavePushes` gains `std::span<LateShockwaveSweep const> late_sweeps` right after `now`.
- `shockwave.cpp`:
  - The three helpers take a `Sweep` value instead of reading the part: segment start and end, radius, impulse, bounce count for the owner rule, and the back-move time `T − τ` (0 for the in-time sweep). `pushAgents` translates the agent's two capsule centres and its push-direction centre by `−v · (T − τ)`. `pushFlagRounds` does the same for the flag round's two bases. `pushPlantedFlags` ignores the back-move.
  - The in-time sweep is that same call with back-move time 0 and the part's own state, so the two paths cannot drift.
  - In the round loop, per D5: gather the round's late sweeps (the span is small, at most 7 parts × 20 ticks per shot, so a linear scan per round is fine), run them in `τ` order, then the in-time sweep if the round qualifies. A round with late sweeps but not in an in-time state still runs its late sweeps, provided its body is `k_shockwave`.
- `world_step.cpp`:
  - `catchUpLateRound` gains `std::vector<LateShockwaveSweep>* sweeps_out`. For a `k_shockwave` body, after each step that leaves the part `k_free`, not `should_despawn` and without `left_map_at`, it appends `{id, τ, prev_position, position, bounces}`. When the round expires on the way, it appends nothing for it (sweeps are written to a local list and moved into `sweeps_out` only on a non-nullopt return).
  - The fire loop and the arm-throw loop pass one local `late_sweeps` vector. Arm throws never carry a shockwave, but the call stays uniform.
  - `widenLatePartSweeps` and `late_part_origins` are deleted, and `late_sweeps` is passed to `applyShockwavePushes`.
- Determinism: the helpers already work in `double` from exact millimetre state, round velocity changes to whole mm/s, and visit in a fixed order. The back-move adds one multiply-add per point in the same arithmetic. Pure in its arguments.
- Threads, config, keys, wire: none.
- Numbers: none new. `k_action_late_window_ticks` (20) bounds the sweeps per part.

### Public API sketch

```cpp
// src/unbound/physics/shockwave.hpp

/// \brief One tick of a late shockwave part's catch-up flight, recorded by stepWorld: part
///   `round_id` moved from `from` to `to` in the step clocked `tick` (before the tick being
///   produced) and had bounced `bounces` times after it. Recorded only for steps after which the
///   part was `k_free`, not `should_despawn` and inside the map.
struct LateShockwaveSweep {
    std::uint64_t round_id = 0;
    TickPoint tick = tickFromNanos(0);
    Vec3Point<ExactLength> from;
    Vec3Point<ExactLength> to;
    std::uint8_t bounces = 0;
    constexpr bool operator==(LateShockwaveSweep const&) const = default;
};

/// \brief Every shockwave part's pushes this tick, its catch-up flight included.
/// \detail (Changed.) For each round with a `k_shockwave` body, in ascending `spawn.id` order:
///   first every element of `late_sweeps` with its `round_id`, in ascending `tick` order, then
///   its in-time sweep (`prev_position` to `position` at `now`) when it is `k_free`, not
///   `should_despawn` and without `left_map_at`. The in-time sweep is judged exactly as before.
///   A late sweep at tick `τ` is judged as the in-time sweep would have been at `τ`: segment
///   `from` to `to`, `R = projectileRadius(p, τ)`, `J = shockwavePush(p, τ)`, the owner eligible
///   iff the sweep's `bounces >= 1`, and the push direction from `to` and `p`'s velocity at the
///   call. Agents and free flag rounds are tested, and agents pushed, as if each stood moved back
///   by `velocity * (now - τ)` (both ends of its swept volume and its capsule centre, with its
///   velocity at the call). Planted flags are tested where they are. Every push, late or in time,
///   changes velocities now; its damage (when `shockwave_damage_percent > 0`) is applied and its
///   `DamageEvent` built at `now`. All sweeps of a part share `p.live.shockwave_hits`, so a
///   target is pushed at most once per part, by the first sweep in this order that reaches it.
///   An element whose `round_id` names no `k_shockwave` round in `projectiles` is ignored. With
///   empty `late_sweeps` the result is exactly the previous behaviour. Every other rule (target
///   filters, list capacities, damage path) is as before.
/// \pre every agent's suit mass > 0; `rules.shockwave_damage_percent <= 100`; `now` the tick
///   being stepped (`>=` every part's `spawn_timestamp`); every element has
///   `spawn_timestamp of its round <= tick < now`.
void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::span<FlagState const> flags,
                          SessionRules const& rules, TickPoint now,
                          std::span<LateShockwaveSweep const> late_sweeps,
                          std::vector<DamageEvent>& damage_out,
                          std::vector<PlantedFlagPush>& planted_out);

// src/unbound/physics/world_state.hpp, stepWorld Doxygen (changed):
// - the catch-up sentence: "no agent is judged in the catch-up, except by a shockwave part (see
//   the shockwave paragraph)";
// - the shockwave paragraph's last sentence becomes: "A part of a shot authored before this tick
//   records every catch-up step after which it is free, not despawning and inside the map; this
//   tick's `applyShockwavePushes` judges those steps (each at its own tick's radius and push,
//   targets moved back along their velocity) before the part's own sweep, so the targets its
//   caught-up path met, bounces included, are pushed at the produced tick."
```

## Acceptance criteria

- A heavy with the boom blaster on flat ground, firing about 85° down at its feet, gains upward velocity beyond the recoil-only case within 10 ticks of the action, when the same authored fire is applied in time and 3, 5 and 10 ticks late.
- For the same shot, the 3-, 5- and 10-tick late runs push the shooter the same number of times as the in-time run (counted in the parts' hit lists).
- No target is pushed twice by one part across its catch-up and in-time sweeps.
- The owner is never pushed by a catch-up sweep whose bounce count is 0.
- A moving target is tested at its moved-back position (D4).
- A catch-up sweep's radius and push are those of its own tick (D3).
- `widenLatePartSweeps` and `late_part_origins` are gone. `BoomBlasterCatchUpTest.ALateShotPushesAnAgentOnItsCaughtUpPath` passes unchanged.
- With no late shockwave shot, `stepWorld` results are bit-identical to before: the kernel hash test passes unchanged, or its re-pin is justified in the commit.
- No wire, snapshot or replay version change.
- `stepWorld`'s Doxygen states the exception. Issue 26-10-19-08's file and its `\todo` link are gone.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

`applyShockwavePushes` (unit, `src/unbound/physics/shockwave_test.cc`), one part with a known `spawn_timestamp`, `now` a few ticks later:
- Empty `late_sweeps`: every existing case passes with the new argument empty.
- A late sweep crossing a stationary non-owner agent: pushed once, along `shockwavePushDirection(v, to, centre)`, by `shockwavePush(p, τ) / suit mass`; the part's list names it. The same agent also crossed by the in-time sweep: still one push.
- The owner crossed by a late sweep with `bounces = 0`: not pushed. With `bounces = 1`: pushed.
- A moving agent (velocity `v`, `now − τ` = 5 ticks): a segment through its moved-back capsule pushes it; a segment through its current capsule only (more than a capsule radius plus `R` from the moved-back one) does not.
- Radius by tick: a stationary agent at a distance between `projectileRadius(p, τ)` and `projectileRadius(p, now)` from the segment is not reached by the late sweep at `τ`, and is reached by an otherwise identical in-time sweep.
- Two late sweeps of one part crossing one agent: one push, at the earlier tick's magnitude.
- Two parts crossing one agent: one push from each.
- An element naming an absent round id, or a round of another body: no effect.
- A part that is `left_map_at` at the call but has a late sweep crossing an agent: the agent is pushed.
- Damage: with `shockwave_damage_percent = 10`, a late push deals `llround(0.1 · bluntHitpoints(shockwavePush(p, τ)))` through the shield first, and its `DamageEvent` is in `damage_out`; at 0 none.
- A free flag round crossed at its moved-back position: pushed once. A planted flag crossed by a late sweep: one `PlantedFlagPush`.
- Do not test: `catchUpLateRound` (internal), exact velocities beyond the documented formula, the 3-tick threshold, the 85° geometry beyond the scenario below.

`stepWorld` (unit, `src/unbound/physics/authored_actions_test.cc`, beside `BoomBlasterCatchUpTest`, reusing `boomWorld`, `idleAll`, `stepAll`):
- The boom jump: a heavy on `flatFloor()` with the boom blaster, an authored shot aimed at a point on the floor beside its feet (about 85° down; the tester derives the aim point from the public geometry, as P-WPN-31 does). Lags 0, 3, 5, 10: step to 10 ticks after the action tick. The heavy's z velocity exceeds a control run's, where the same shot is aimed level (recoil only), and its id is in at least one part's hit list. Assert the inequality and the membership, not a value.
- The same boom jump at lags 0 and 5: the number of parts whose list holds the owner is equal.

Smoke (`src/unbound/physics/boom_blaster_smoke_test.cc` or `src/unbound/net/client_actions_smoke_test.cc`): a server and a joined client, with the client's boom-blaster shot at its feet arriving 5 ticks late. Within 10 ticks of arrival, the authoritative heavy's z velocity rises above the recoil-only case, and the client's reconciled state agrees with the server's.

## Playtest steps

- P-WPN-31 gains a lagged variant (the orchestrator numbers it): a joiner on a heavy with the boom blaster over a real or delayed link of about 60 ms RTT or more. On flat ground, look about 85° down and fire ten times.
  - Correct: every shot lifts about as high as the same shot on the host.
  - Wrong: recoil without lift, or a lift that shows and is then pulled back.
  - Over-corrected: a higher lift than on the host.
  - Also judge D1: the lift's speed change lands a few ticks after the client's own prediction, so a small correction is eased in. Is it noticeable?

## Sequencing

1. `LateShockwaveSweep`; the helpers take a `Sweep`; `applyShockwavePushes` gains `late_sweeps` and the D5 order. The call site passes the empty span alongside the still-present `widenLatePartSweeps`. Build; existing tests pass.
2. `catchUpLateRound` records sweeps and `stepWorld` passes them. Delete `widenLatePartSweeps` and `late_part_origins`, and update `stepWorld`'s Doxygen. Existing tests pass.
3. Delete issue 26-10-19-08's file and its link.
4. Report to the orchestrator that F2's deferred back-dating needs an issue file (area netcode; 'Where:' the late-action catch-up in `world_step.cpp` and the at-`now` impulse rule in `physics_world.hpp`) whose done condition is a developer decision taken with server tick-time numbers on minimal hardware, the client visibility filtering and the distance-fidelity question. It is linked from the code like any open issue.
Disjoint from plans that do not touch `src/unbound/physics/shockwave.*`, `world_step.cpp` or `world_state.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
