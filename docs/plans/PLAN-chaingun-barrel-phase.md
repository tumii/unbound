# PLAN-chaingun-barrel-phase: a drawn barrel sits at the muzzle on every chaingun shot

Status: ready
Pair: low
Backlog source: docs/backlog/fix-muzzle-and-aim-line.md (part 3 of 3; independent of parts 1 and 2)
Concept sources: guidance/unbound - numbers - weapons.csv, the chaingun rows (rate of fire). Read, not changed: the cadence comes from `weapon::describe(w).cooldown`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A chaingun round leaves from the top of the barrel ring (`weaponMuzzles`), but the drawn ring turns by the wall clock, at a cadence that is not the shot cadence. So the tracer usually starts in the gap between two barrels.

This plan anchors the drawn ring's phase at full spin to the slot's cooldown, so a barrel is at the top on every shot tick. Barrels are identical, so the ring looks the same after any whole barrel step and only the phase within one step matters. Presentation only: the sim, the wire and the kernel hash do not change.

## Scope

- In:
  - `chaingunSpinAngle`'s full-spin branch reads the slot's cooldown instead of the wall clock; its Doxygen states the new rule.
  - `weaponMuzzles`' doc names the drawn relation.
  - The `\todo ISSUE 26-10-18-14` link is removed and the issue deleted.
- Out (do not add):
  - The spin-up and wind-down branches (their one-frame phase jumps stay as documented).
  - Moving the sim muzzle to a rotating barrel.
  - A last-shot stamp in `AgentPresentation`: rejected by the developer, because it would mean snapshot 77 and invalidated replays.
  - Any renderer change.

## Current state

Verified on `main` at `60cbfb8`.

- **The spin angle.** `src/unbound/animation/weapon_motion.hpp:297-336` `chaingunSpinAngle(state, presentation, slot, now)`.
  - Full spin (`presentation.spin_rising` and `spin_ns >= weaponSpinup(w)`): `2*pi * ((toNanos(now) mod period) / period)` with `period = chaingunBarrelCount(w) * cooldown`, i.e. one barrel step per `cooldown` of wall clock.
  - Callers: `render/entity_effects.cpp:758` (3D `addWeaponBoxes`) and `render/renderer.cpp:1454` (2D), both adding `crossbowSpinAngle` (0 for chainguns). Tests: `animation/weapon_motion_test.cc` (`ChaingunSpinAngleTest`, :736-860) and `app/weapon_presentation_snapshot_test.cc`.
- **Barrels.** `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `chaingunParts` (:514-556) puts barrel `k` at angle `2*pi*k/n` from `+up`, the first at the top, `n = chaingunBarrelCount` = 3 / 5 / 4 (S/M/L, :88-101); the L has two clusters.
  - `weaponMuzzleSet` (:1131-1167, link `\todo ISSUE 26-10-18-14` at :1132) puts each muzzle at its cluster's top barrel.
  - `weaponPartPoses` (weapon_motion.hpp:126, :160) rolls every `spins` part by `spin_rad` about its own cluster axis.
  - So any angle that is a whole multiple of `2*pi/n` has a barrel on every muzzle.
- **Shot cadence.**
  - `step()` decays the current slot's cooldown by one tick, then on a shot sets it to `firingPropertiesForWeapon(w).fire_cooldown` (physics_world.cpp:1534-1541, :1685-1688), which is `weapon::describe(w).cooldown` (kinematics/weapon.hpp:29). There is no carry-over.
  - So held fire shoots every `ceil(cooldown / 10 ms)` ticks, and the state of a shot tick holds `cooldown_remaining[slot] == cooldown`.
  - Cooldowns: S 66.667 ms, M 50 ms, L 40 ms (common/weapon/weapons.hpp:163, :178, :193).
- **Probe.** scene_trace, medium, chaingun S held 2 s: shots at 250, 320, 390, 460, 530, 600, 670 and 740 ms, i.e. every 70 ms. With today's rule the phase at those shots is 0.75, 0.80, 0.85, … of a barrel step (`t mod 66.667 ms`), drifting by 0.05 per shot: between barrels, as the issue says.
- **Sub-tick.** `subTickPoseState` (animation/sub_tick.hpp:12-20) shrinks every `slots.cooldown_remaining[i]` by the sub-tick offset, floored at 0. Renderers pass that state to `chaingunSpinAngle`, so a cooldown-based angle moves smoothly between ticks.
- **Remote agents on a joined client.** `projectiles_spawned` and slot cooldowns travel in snapshots (STATUS "Netcode": expiry ticks for running countdowns). Remotes are predicted without actions, so between snapshots their cooldown runs out and does not restart until the next snapshot.

## Design

- **Full-spin rule** (replaces the wall-clock rule; every other branch unchanged). With `n = chaingunBarrelCount(w)`, `C = toNanos(weapon::describe(w).cooldown)` and `r = toNanos(state.live.slots.cooldown_remaining[slot])`:

  `angle = (2*pi / n) * clamp((C - r) / C, 0, 1)`.

  - On a shot tick (`r == C`, sub-tick 0) the angle is 0: a barrel on every muzzle.
  - As the cooldown runs out the ring turns one barrel step.
  - When it reaches 0 before the next shot, the ring rests at a whole step, which also has a barrel on every muzzle. This happens when `C` is not a whole number of ticks: the S rests about 3.3 ms of its 70 ms interval. It also happens when a held, spun-up chaingun cannot fire (melee lock, overcharge).
  - The return to 0 at the next shot is invisible, since the ring is the same after a whole step.
  - The angle no longer depends on `now` at full spin.
- **Remote viewers** (developer's decision, judged in playtest). On a joined client a remote's ring turns after each snapshot and rests when its predicted cooldown runs out, so it re-phases at the 20 Hz snapshot rate. On the host and in local play every agent's ring is exact.
- **Kept.** Spin-up `omega * s^2 / (2 S)` and wind-down `-omega * s^2 / (2 S)`, with `omega = 2*pi / (n * C)`, and their documented one-frame jumps.
- **Dependency edges, threads, wire, hash.** None.

### Public API sketch

`src/unbound/animation/weapon_motion.hpp`; the signature is unchanged, the Doxygen replaces today's:

```cpp
/// \brief Barrel spin angle in radians for the weapon in `slot`, in [0, 2*pi).
/// \detail 0 unless the weapon `w` is a chaingun (`chaingunBarrelCount(w) > 0`), `slot` is
///   `state.live.slots.current` and `state.live.slots.spin_ns > 0`. Then, with `n =
///   chaingunBarrelCount(w)`, `S = weaponSpinup(w)`, `s = spin_ns`, `C =
///   toNanos(weapon::describe(w).cooldown)` and `omega = 2*pi / (n * C)`:
///   - `s >= S` and `presentation.spin_rising` (full spin): `(2*pi / n) * clamp((C - r) / C, 0,
///     1)` with `r = toNanos(state.live.slots.cooldown_remaining[slot])`. A state whose
///     cooldown is `C` (the tick a shot is fired: step() sets the slot's cooldown to the
///     weapon's cooldown on a shot) gives 0, so a drawn barrel lies on every muzzle of
///     `weaponMuzzles(w)`. The ring then turns one barrel step as the cooldown runs out, and
///     rests at `2*pi / n` (again a barrel on every muzzle) while it is 0. `now` is not read in
///     this branch.
///   - `spin_rising`, `s < S`: `omega * s^2 / (2 S)` reduced mod 2*pi (accelerating from rest);
///   - not `spin_rising`: `-omega * s^2 / (2 S)` reduced mod 2*pi into [0, 2*pi) (decelerating
///     to rest, still turning the same way).
///   The angle is 0 at `s = 0` on both lower branches. The phase may jump on the tick full spin
///   is reached and on the tick the fire level drops (one frame). Because barrels are identical,
///   the ring drawn at `a` and at `a + 2*pi / n` look the same. Pure.
/// \pre `slot < k_inventory_slot_count`.
[[nodiscard]] inline double chaingunSpinAngle(PlayerState const& state,
                                              AgentPresentation const& presentation,
                                              InventorySlot slot, TickPoint now);
```

`unbound/modelling/weapon/weapon_geometry.hpp` `weaponMuzzles` `\detail`: append "The drawn chaingun ring has a barrel on each of these at every shot (animation `chaingunSpinAngle`)." Delete the `\todo ISSUE 26-10-18-14` line on `weaponMuzzleSet`.

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `src/unbound/animation/weapon_motion.hpp` | `//src/unbound/animation:weapon` | 83 |
| `src/unbound/animation/weapon_motion_test.cc`, `src/unbound/app/weapon_presentation_snapshot_test.cc` | tests (follow the behaviour change) | – |
| `unbound/modelling/weapon/weapon_geometry.hpp` (doc only) | `//unbound/modelling:weapon` | 424 |

- 2 to 4 files. The modelling header is doc-only and goes in a last step of its own, because 424 targets include it.
- Expected 15-30 coder turns.
- Pair `low`: one function body, the rule fully written down, no sim, wire or thread change.

### Derived data

None: no sim, wire, kernel hash, layout or map change.

Existing tests that pin the wall-clock rule follow the behaviour change, and the coder lists them under "Tests I rewrote or deleted": `ChaingunSpinAngleTest.AdvancingByOneFireCooldownAdvancesByTwoPiOverBarrelsForEverySize` (:770), `ChaingunSpinAngleTest.TimestampAtAMultipleOfThePeriodIsZero` (:793), and any expectation in `app/weapon_presentation_snapshot_test.cc` that depends on `now` at full spin.

## Acceptance criteria

1. `chaingunSpinAngle`'s full-spin branch computes `(2*pi / n) * clamp((C - r) / C, 0, 1)` and reads no `now`. The spin-up and wind-down branches are byte-identical in the diff. The Doxygen is the sketch's.
2. `weaponMuzzles`' doc has the added sentence. The `\todo ISSUE 26-10-18-14` line is gone; `grep -rn 'ISSUE 26-10-18-14' src unbound tools tests` is empty.
3. `docs/issues/low-26-10-18-14-chaingun-rounds-between-barrels.md` is deleted.
4. `tools/run_tests.sh` and the four merge-gate scripts pass.

## Test contract

**`chaingunSpinAngle`, full spin** (`spin_rising` true, `spin_ns = weaponSpinup(w)`, slot current), for each of S, M and L:
- `r == C` gives exactly 0; `r == 0` gives `2*pi/n` within 1e-12; `r == C/2` gives `pi/n` within 1e-12; `r > C` (a switch-raised cooldown) gives 0.
- Monotone non-increasing in `r` over [0, C].
- Two calls differing only in `now` are equal.

**Unchanged branches.** Spin-up and wind-down results equal the documented formulas. The non-chaingun, non-current-slot and `spin_ns == 0` cases give 0 (existing tests stand).

**Barrel on the muzzle** (animation; kinematics is reachable). For each chaingun on a suit and carrier that holds it, at full spin with `r == C`:
- the barrel part poses `weaponPartPoses(firingWeaponPose(state, aim, slot), w, chaingunSpinAngle(...), …)` contain, for each muzzle index `i`, a `spins` part whose axis line (centre along `forward`) passes within 1 mm of `muzzlePoint(state, aim, spawned_before)`, with `spawned_before` giving index `i` (`muzzleIndexForShot`);
- that point's projection lies within the part's half length of its centre;
- the same holds at `r == 0`;
- at `r == C/2` no barrel axis passes within the barrel draw radius of the muzzle (non-vacuous; skip the L if its geometry makes this ambiguous, and say so in the test).

**Smoke** (`src/unbound/app`, beside the other animation tests that step the world). Through `stepWorld`: a medium suit holding fire on chaingun S for 1 s from rest, and a heavy on chaingun L. Take the presentation from `foldWorldPresentation` over the run. On every tick that emits a `FireEvent` for the shooter, the produced agent's drawn ring (`chaingunSpinAngle` at that tick) has a barrel axis within 1 mm of `muzzlePoint(A, weaponAimOf(A), id & 0xFFFFFFFF)`. At least 10 shots for S.

**Do not test.** The cooldown values, the 3.3 ms rest, the wall clock, pixel output.

## Playtest steps

The orchestrator files this as **P-WPN-59** (next free once `PLAN-muzzle-origin.md`'s P-WPN-58 is filed; renumber if taken).

- P-WPN-59 Chaingun barrels (`./play --host`, medium with chaingun S, then heavy with chaingun L in the large slot; first person; then the same in a recorded replay at 25 % speed):
  - Hold fire at a wall 10 m off for 2 s.
    - Correct: every tracer starts at the tip of the top barrel (the L: the top barrel of each cluster, alternating); the ring turns one barrel per shot.
    - Wrong: tracers start in the gap between barrels.
    - Over-corrected: the ring visibly stops and starts with every shot at normal speed.
  - Second instance as a joiner (`./play --connect 127.0.0.1`), standing 5 m beside the host, while the host holds fire with chaingun M. Judge: does the host's barrel ring spin smoothly or visibly stutter? A small re-phase 20 times a second is expected and accepted if hard to see. Report if it reads as stutter.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. `weapon_motion.hpp`: the new full-spin branch and Doxygen. Rewrite the existing tests that pinned the wall-clock rule, keeping their intent where one remains (for example "advancing by one cooldown advances by one barrel step" becomes "a cooldown run from C to 0 turns one barrel step"), and list them in the report.
2. `weapon_geometry.hpp` (doc only, alone: 424 rdeps): remove the issue link and add the `weaponMuzzles` sentence. Delete the issue file. Run `python3 scripts/check_docs_refs.py --check`.

May run beside `PLAN-muzzle-origin.md`, `PLAN-side-view-aim-sim.md` and `PLAN-side-view-aim-draw.md` (disjoint files).

## Out of scope / follow-ups

- If the joiner judges the remote ring as stuttering: the developer's fallback is a last-shot stamp derived in the presentation fold (`kinematics/presentation_fold.hpp`). It makes remote rings exact and smooth, but `AgentPresentation` is serialized (`sync/serialization.hpp` presentation section), so it costs a snapshot version bump and invalidates replays.
- Spin-up continuity: the spin-up angle could end on a whole barrel step so reaching full spin does not jump. Not asked for.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source (cooldowns from weapons.hpp; barrel counts from weapon_geometry.hpp); the 3.3 ms rest and 70 ms cadence recomputed (ceil(66.667 / 10) * 10 = 70; 70 − 66.667).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe: the scene_trace shot cadence and today's phase drift.
- [x] P-WPN-59 next free after part 1's; issue ID exists (26-10-18-14); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the tree-wide doc edit is its own step.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
