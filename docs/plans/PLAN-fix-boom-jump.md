# PLAN-fix-boom-jump: a late boom-blaster shot pushes along its catch-up path, so a lagged shooter's boom jump lifts

Status: draft
High pair: no (one extra input to one pass, one recorder in the catch-up loop; no state, wire or rule change)
Backlog source: none; issue 26-10-19-08 (high), quoted: "a lagged shooter's boom jump gets lost. Bounces during the network catch-up skip their pushes, so a joiner with about 3 or more ticks of lag gets the recoil but no lift."
Concept sources: `guidance/unbound - numbers - weapons.csv` ",boom blaster,l,expanding fast shockwave,250,medium,medium,special,energy,"heavy armor only, fades and grows with distance, exceptional knockback"" (through PLAN-boom-blaster's B10 boom jumping); `docs/GUIDELINES.md` "netcode: deterministic re-play, optimal zero-ping feel through user-authorative shot placement and local forward simulation". No `guidance/deviation-*.md` touches them beyond `deviation-boom-blaster-push-only.md`, which this plan leaves unchanged.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-boom-blaster merged into main (`weapon::Shockwave`, `ProjectileLive::shockwave_hits`, `applyShockwavePushes`, `physics/shockwave.hpp`). Names below are that plan's; where the merged code differs, the merged code's names win and the behaviour here stands.

## Developer decisions (2026-10-19)

- F1 **Every target, not only the owner.** The catch-up path of a late shockwave part pushes every agent and every loose or planted flag it reaches, under the same rules as an in-time part (PLAN-boom-blaster N5, N6, N7). The owner is pushed by a catch-up tick only once the part has bounced at least once by that tick (B10). So the late shot behaves as the same shot sent in time, and the existing "no agent is judged in the catch-up" rule gains this one exception for shockwave parts.

## Planner decisions

- D1 **When a catch-up push is felt: at the produced tick.** Every push found on the catch-up path adds its Δv at the produced tick, in the push pass, the same rule late dash and jump impulses follow ("every dash and jump impulse is applied at `now`", `physics_world.hpp` step()). Nothing earlier in the world is rewritten. (Open question Q1 asks the developer whether this stands.)
- D2 **Where a target stood on a catch-up tick.** The server keeps no history of agent positions, and the push pass sees agents as they stand at the produced tick `T`. A catch-up sweep flown at tick `τ < T` is tested against each target moved back along its own current velocity: capsule centre `c(T) − v(T) · (T − τ)` (agents), flag hit volume centre `p(T) − v(T) · (T − τ)` (free flag rounds), planted flags at their fixed position. Why: a skiing heavy at 30 m/s moves 0.3 m per tick, so with 5 ticks of lag its current capsule is 1.5 m from where the rebound passes and the jump would still miss. The linear estimate ignores gravity's curve over at most 20 ticks (`k_action_late_window_ticks`): 0.5 · 9.81 · 0.2² ≈ 0.2 m at the window's end, under 5 cm at the issue's 3 to 10 ticks. That is a stated engineering choice.
- D3 **Radius and push of a catch-up sweep read its own tick.** A sweep flown at `τ` uses `projectileRadius(p, τ)` and `shockwavePush(p, τ)`, exactly what the in-time pass would have used at `τ`. The owner rule reads the part's bounce count as it was after that tick's step.
- D4 **Order.** In the push pass, rounds go in ascending id order (unchanged). Within one round, its catch-up sweeps go first in ascending tick order, then its in-time sweep at `T`. Agents within one sweep go in ascending id order (unchanged). Every sweep shares the part's one hit list, so a target is still pushed at most once per part.
- D5 **No new state, no wire change.** The catch-up sweeps live only inside one `stepWorld` call. Snapshot format, replay format and `SimRulesData` are unchanged. The kernel hash is re-pinned only if `kernel_identity_test` actually changes (its scenario has no late action, so it should not).
- D6 **Other late rounds are untouched.** Discs, grenades, bullets and the rest keep "no agent judged in the catch-up". Extending lag handling to their direct hits is out of scope (see Scope).

## Goal

A joiner whose shots arrive a few ticks late gets the same boom jump as the host: aim at the floor, fire, and the rebound lifts you. Today the recoil lands and the lift is lost, so the boom blaster's signature move only works at low ping. That breaks the GUIDELINES promise of a zero-ping feel for the shooter. The same fix also stops a lagged heavy's point-blank shove from passing through an enemy without effect.

## Scope

- In:
  - Recording, per late shockwave part, one sweep per catch-up tick (segment, tick, bounce count after that tick).
  - `applyShockwavePushes` taking those sweeps and applying their pushes first, under D2 to D4, into the part's shared hit list.
  - `stepWorld` passing the recorded sweeps; its Doxygen's catch-up sentence stating the exception.
  - Closing issue 26-10-19-08 (deleting its file and every `ISSUE 26-10-19-08` link).
- Out (non-goals and follow-ups):
  - Back-propagating late impulses (dash, jump, recoil, pushes) into earlier ticks. That is Q1's subject and, if the developer wants it, its own plan.
  - Lag handling for any other late round's agent hits (D6).
  - Position history or rewind on the server.
  - Any change to the shockwave numbers, the hit list's capacity or the owner rule.
  - The client lead (issue 26-07-06-00 (b)), which makes late actions rarer but does not fix this.

## Current state

Assumes PLAN-boom-blaster has landed. Read its Design sections 2 to 4 first.

- `src/unbound/physics/world_step.cpp`: `catchUpLateRound(round, from, to, map, constraint, solids)` (anonymous namespace) steps a late fire or thrown round once per tick from `action.tick` up to but not including the produced tick, with no agent judged. It returns the round as it enters the produced tick, or nullopt when it expires. Called from the fire loop (one call per pellet, so per shockwave part) and the arm-throw loop.
- The main projectile pass then steps every round at the produced tick. `resolveProjectileCollisions` runs, then `applyShockwavePushes(projectiles, agents, flags, rules, now, damage_out)` sweeps each part's `prev_position → position` of that tick only.
- So for a part fired `k ≥ 1` ticks late, ticks `action.tick … T − 1` are flown with no push sweep. A boom jump's floor bounce and its rebound through the shooter take about 3 to 5 ticks at 69.4 m/s and 100 Hz (the floor 1.5 to 2 m below the muzzle at 60° down). That matches the issue's threshold of about 3 ticks of lag.
- Recoil is applied at the produced tick (PLAN-boom-blaster's spawn rule), so it survives. That is the "recoil but no lift".
- `src/unbound/physics/world_state.hpp` `stepWorld` Doxygen: "...against this tick's solids, before the protector pass; no agent is judged in the catch-up."
- Late actions in general (`physics_world.hpp` step() Doxygen): timers back-dated, "every dash and jump impulse is applied at `now`".
- Issue 26-10-19-08 (high). Its file is not on main when this plan is written. The coder deletes it if it is present when they start, along with every code link (`grep -rn 'ISSUE 26-10-19-08'`).
- Tests that drive late actions: `src/unbound/server/authored_agent_test.cc`, `src/unbound/client/client_actions_test.cc`, `src/unbound/net/client_actions_smoke_test.cc`.

## Design

- Modules touched: `src/unbound/physics` only (`shockwave.hpp/.cpp`, `world_step.cpp`, `world_state.hpp` Doxygen). No new file, no new BUILD dep, no new dependency edge.
- `world_step.cpp`:
  - `catchUpLateRound` gains an output `std::vector<LateShockwaveSweep>* sweeps_out`. For a round whose body is `k_shockwave`, after each `stepProjectile` it appends `{round.spawn.id, tick, round.live.prev_position, round.live.position, round.live.shockwave_hits.bounces}`. Other bodies append nothing. When the loop stops early (despawn), the sweep of the stopping tick is still appended; when it expires, nothing of that round is kept (the round is dropped, its sweeps too).
  - `stepWorld` holds one local `std::vector<LateShockwaveSweep> late_sweeps`, filled by both loops, and passes it to `applyShockwavePushes`. The vector is ordered by spawn and then tick. `applyShockwavePushes` orders by D4 itself, so the call site needs no sort.
- `shockwave.hpp/.cpp`: `applyShockwavePushes` gains `std::span<LateShockwaveSweep const> late_sweeps`, processed per D2 to D4. The in-time sweep code and the catch-up sweep code share one per-sweep helper (segment, radius tick, bounce count, displacement time). The in-time sweep is that helper with displacement time 0, so the two cannot drift.
- Determinism: positions in `ExactLength`, the back-move `v · (T − τ)` computed in the same unit math the in-time sweep uses; pure in its arguments, so the client replays it bit-identically.
- Threads: unchanged (sim thread only).
- Config, keys, wire: none.
- Numbers: none new. `k_action_late_window_ticks` (20) bounds the sweeps per part, at most 7 × 20 = 140 per shot.

### Public API sketch

```cpp
// src/unbound/physics/shockwave.hpp

/// \brief One tick of a late shockwave part's catch-up flight, recorded by stepWorld: the part
///   `round_id` moved from `from` to `to` during the step clocked `tick` (earlier than the tick
///   being produced), with `bounces` its bounce count after that step.
struct LateShockwaveSweep {
    std::uint64_t round_id = 0;
    TickPoint tick = tickFromNanos(0);
    Vec3Point<ExactLength> from;
    Vec3Point<ExactLength> to;
    U8 bounces = 0;
    constexpr bool operator==(LateShockwaveSweep const&) const = default;
};

/// \brief Every shockwave part's pushes this tick, its catch-up flight included. (Changed: gains
///   `late_sweeps`; every rule not named here is as before.)
/// \detail For each round with a `k_shockwave` body, not `should_despawn`, in ascending id order:
///   first every element of `late_sweeps` with that `round_id`, in ascending `tick` order, then
///   its own in-time sweep (`prev_position` to `position` at `now`). A late sweep at tick `τ`
///   is judged as the in-time sweep would have been at `τ`: radius `projectileRadius(p, τ)`,
///   push `shockwavePush(p, τ)`, the owner eligible iff the sweep's `bounces >= 1`, against each
///   agent's capsule centred at `c - v * (now - τ)` and each free flag round's hit volume
///   centred at `position - velocity * (now - τ)` (`c`, `v`, `position`, `velocity` as they stand
///   in `agents`/`projectiles` at the call), planted flags where they are. Every push of a late
///   sweep is added to the target's velocity now, with the direction computed from the
///   moved-back centre; damage (when `shockwave_damage_percent > 0`) and its `DamageEvent` are
///   stamped `now`. All sweeps of one part share its hit list: a target is pushed at most once per
///   part, by the first sweep in this order that reaches it. An element whose `round_id` names no
///   live `k_shockwave` round is ignored. Empty `late_sweeps` gives exactly the previous behaviour.
/// \pre every agent's mass > 0; `rules.shockwave_damage_percent <= 100`; `now` the tick being
///   stepped; every element's `tick < now` and `tick >= now - k_action_late_window_ticks ticks`.
void applyShockwavePushes(std::vector<ProjectileState>& projectiles,
                          std::vector<PlayerState>& agents, std::vector<FlagState>& flags,
                          SessionRules const& rules, TickPoint now,
                          std::span<LateShockwaveSweep const> late_sweeps,
                          std::vector<DamageEvent>& damage_out);

// src/unbound/physics/world_state.hpp, stepWorld Doxygen: (changed) "no agent is judged in the
//   catch-up" becomes "no agent is judged in the catch-up, except that a shockwave part's every
//   catch-up tick is swept for pushes in this tick's push pass (applyShockwavePushes'
//   late_sweeps), the pushes felt at the produced tick".
```

## Acceptance criteria

- A heavy with the boom blaster, standing on flat ground and firing 60° down, gets a positive upward velocity change beyond the recoil within 10 ticks, both when the fire is in time and when the same authored fire arrives 3, 5 and 10 ticks late.
- For a late shot, every target reached on the catch-up path is pushed once per part; no target is pushed twice by one part across catch-up and in-time sweeps.
- The owner is never pushed by a catch-up sweep whose `bounces` is 0.
- A moving target is tested at its moved-back position (D2): a target that the late path met at `τ` is pushed even though its current capsule is outside the segment, and one whose moved-back capsule is outside the segment is not pushed.
- A catch-up sweep's push and radius are those of its own tick (D3).
- With no late shockwave shot, `stepWorld` results are bit-identical to before (the kernel hash test passes unchanged, or its re-pin is justified in the commit by a late action in its scenario).
- No wire, snapshot or replay version change.
- `stepWorld`'s Doxygen states the exception; issue 26-10-19-08's file and links are gone.
- `bazel build //...`, `tools/run_tests.sh`, `scripts/unused_deps.py --check` and `scripts/check_docs_refs.py --check` pass.

## Test contract

`applyShockwavePushes` (unit, `src/unbound/physics/shockwave_test.cc`), one part built at a known spawn tick:
- Empty `late_sweeps`: identical results to the call before this plan (each existing case still passes).
- A late sweep that crosses a stationary non-owner agent: it is pushed once, along the documented direction, with magnitude `shockwavePush(p, τ) / mass`; the same agent also crossed by the in-time sweep is not pushed again.
- The owner crossed by a late sweep with `bounces = 0`: not pushed. With `bounces = 1`: pushed.
- A moving agent (velocity `v`): segment through `c − v · (now − τ)` pushes it; segment through `c` only (far from the moved-back centre) does not.
- Radius by tick: a segment passing at a distance between `projectileRadius(p, τ)` and `projectileRadius(p, now)` from a stationary agent: pushed when the sweep's tick is the later one, not when it is the earlier one (the radius grows with age).
- Two late sweeps of one part both crossing one agent: one push, at the earlier tick's magnitude.
- A late sweep naming an absent round id: no effect.
- Order: two parts crossing the same agent: pushed once by each.
- Damage: with `shockwave_damage_percent = 10`, a late push deals `0.1 · bluntHitpoints(J(τ))` and its `DamageEvent` is stamped `now`; at 0 none.
- A free flag round crossed by a late sweep at its moved-back position: pushed once.
- Do not test: `catchUpLateRound` (internal), exact velocities beyond the documented formula, the 3-tick threshold itself.

`stepWorld` (unit, `src/unbound/physics/` late-action test file the tester picks):
- A heavy with the boom blaster on flat ground, an authored fire 60° down with seq set, at lags 0 (in time), 3, 5, 10 ticks: by 10 ticks after the action, the heavy's z velocity exceeds what the recoil alone gives (compare with a run where the floor is absent, for example the same shot fired level). Assert only the inequality, not a value.
- A late point-blank shot at a light 1 m in front: the light is pushed by the produced tick.

Smoke (`src/unbound/net/client_actions_smoke_test.cc` or a sibling): a server and a joined client with the client's actions held back 5 ticks. The heavy boom-jumps, and its authoritative z velocity rises above the recoil-only case within 10 ticks of the action's arrival.

## Playtest steps

- P-NET-xx (boom jump with lag): host and a joiner on a LAN, the joiner on a heavy with the boom blaster, the host's `k_simulated_ping_ms` path off and the joiner's link delayed to about 60 ms RTT (or a real link with that ping). On flat ground, the joiner looks 60° down and fires ten times.
  - Correct: every shot lifts the joiner about as high as the same shot on the host, without a visible pull-down a moment later.
  - Wrong: the recoil kicks but no lift, or the lift appears and is then taken back.
  - Over-corrected: a higher lift than on the host, or a second push from one shot.
  - Also judge D1: the lift arrives a few ticks later than the joiner's own prediction (the push is felt at the produced tick). Is the small correction noticeable?

## Sequencing

1. `LateShockwaveSweep` and the new `applyShockwavePushes` parameter, with the shared per-sweep helper; the existing call site passes an empty span. Build and run the existing tests (they must pass unchanged).
2. `catchUpLateRound` records sweeps; `stepWorld` passes them; Doxygen of `stepWorld`.
3. Delete issue 26-10-19-08's file and links.
Disjoint from plans that do not touch `src/unbound/physics/shockwave.*` or `world_step.cpp`. Cannot run in parallel with PLAN-boom-blaster (it builds on it).

## Open questions

- Q1 (developer, asked 2026-10-19): late dash, jump, recoil and, under D1, these pushes are applied at the produced tick instead of back-propagated into the ticks they were authored for. Does that stand, or should late impulses be back-propagated (a separate plan)? The planner's answer to "why, and what is the harm in back-propagating" is in the session; D1 stands until the developer decides.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [ ] Open questions empty.
