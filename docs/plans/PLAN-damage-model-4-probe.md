# PLAN-damage-model-4-probe: throwaway branch measuring the part 4 contact rule

Status: done (measured on branch `worktree-agent-a64e02b4157daf43d`, results `tools/course_dims/probe_results/part4.txt` there; branch kept until plan 4b is ready)
Pair: normal
Backlog source: the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 4). Developer: "Yes, do the extra (a and b)"; "everything goes contact rule".
Concept sources: none beyond the handover's part 4 rule.
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only. No tester, no reviewer, no art critic, no merge, and no docs updates.
- Hand the branch name and the path of the results file to the planner, then keep the branch until plan 4b is ready.
- `tools/run_tests.sh` is expected to fail on this branch. Its failures are data, not defects.

**Coder**
- Implement the rule below as faithfully as this plan says, run the measurements, commit the results file, and stop.
- Do not fix failing tests, re-pin hashes, write tests or edit docs.
- Production quality is welcome, because plan 4b may start from this diff, but it is not required.

## Goal

Measure what the decided part 4 rule does to landings, wall hits, terrain runs, the tutorial courses and the ski tests before it ships. Plan 4b takes its acceptance limits and its test retargeting from these numbers instead of from hand-derived ones.

## Scope

- In, on branch `probe/damage-model-4` from `main` after 4a landed:
  1. Agent surface contacts (`body_contacts.cpp`) use the contact rule: the normal speed is removed except a 5 % bounce, the tangential speed is kept, and each contact costs `contactHitpoints`.
  2. Agent-agent crashes deal `contactHitpoints` with the reduced mass to both bodies.
  3. Rounds off terrain and structures (`projectile.cpp` `bounced`) use the same velocity rule with their body restitution.
  4. The ski turn: while the ski field is engaged and the body moves into its surface, the velocity turns toward the surface plane by at most 30° per tick, keeping its speed.
  5. The ski lock's attach work reads the removed normal speed.
  6. Measurements committed as `tools/course_dims/probe_results/part4.txt`.
- Out: tests, docs, issue files, the kernel hash, cleanups, and deleting the old functions (dead code may stay).

## Current state

Read on main at `7ecd797`.

**`src/unbound/physics/body_contacts.cpp`**
- Lines 40-58: `resolve_wall` (`resolveLandingWallVelocity`, horizontal part) and `resolve_impact` (`resolveLandingVelocity`) each add their removed squared speed to `removed_speed_squared`. `rubber_contact` reflects instead (unchanged).
- `resolve_against_face` (around line 113) picks the wall form when `|n.z| < k_structure_wall_max_normal_z` (0.5).
- `BodyContacts{feet, velocity, removed_speed_squared, contact1, bounds}` (line 295; struct at `body_contacts.hpp:29`).

**`src/unbound/physics/physics_world.cpp`**
- `resolveLandingVelocity` (180-202) keeps the share `1 − s⁴` of the energy along the tangent; `resolveImpactVelocity` (125-166) redistributes energy.
- The agent step (around 555-760):
  - `skiTickStart` → `ski` (`SkiStart`: `engaged`, `surface.normal`, `heading`, `lock`);
  - accelerations;
  - `skiHold` → `new_v = ski_hold.velocity` (631);
  - jumps, dashes, flag load;
  - `resolveBodyContacts(start_feet, new_v, volume, …)` (646);
  - `attach_work_mm_s` from `edge_dv_mm_s + layer_dv_mm_s + impact_dv_mm_s`, with `impact_dv_mm_s = sqrt(removed_speed_squared)` (745-751).
- Lines 867-868: `output.impact_hitpoints = held ? 0 : landingHitpoints(suit_row.armor, contacts.removed_speed_squared)`.
- Crashes: `resolveAgentCollisions` computes `crashImpulse(...)` from the pre-exchange velocities, then `applyCrashDamage(a, b, crash, …)`, and `applyCrashDamage` (around 260-280) applies `impactHitpoints(mass, impulse)`, which uses `floor` and a per-body Δv dead zone.

**Elsewhere**
- `src/unbound/physics/projectile.cpp:293-302`: `bounced(v, n, wall)` → `resolveWallImpact(v, n, physics.restitution)` or `resolveImpactVelocity(v, n, physics.restitution)`. Shockwave and rubber branches come before it.
- `unbound/game/contact.hpp`: `k_contact_safe_speed` 15 m/s, `reducedMass(a, b)`, `contactImpulse(μ, e, w)`, `contactHitpoints(μ, e, w)` (unrounded; 0 for w ≤ 15 m/s).
- `src/unbound/physics/constants.hpp`: `k_impact_bounce_fraction` 0.05 (25), `k_structure_wall_max_normal_z` 0.5 (37).

## Design (the rule to implement)

**R1. Contact velocity.** For a contact with unit normal n (pointing away from the surface, toward the body) and restitution e, with w = −v·n:
- if w ≤ 0, v is unchanged;
- otherwise v' = v + (1 + e)·w·n.

The tangential part is unchanged. Put it in `physics_world.hpp/.cpp` as `Vec3<Speed> resolveContactVelocity(Vec3<Speed> const& velocity, Vec3<double> const& normal, double restitution)`. A wall normal is horizontal, so the vertical part stays untouched without a special case.

**R2. Agent surface contacts** (`body_contacts.cpp`):
- `resolve_wall` and `resolve_impact` both call `resolveContactVelocity(new_v, n, k_impact_bounce_fraction)`. Rubber patches stay first.
- Per resolved contact, with its w:
  - add `contactHitpoints(mass, k_impact_bounce_fraction, w)` to a new `double impact_demand`;
  - add w to a new `Speed removed_normal_speed`.
- `resolveBodyContacts` gains a `KilogramF64 mass` parameter (the suit mass; the terrain's mass is infinite, so μ = the suit mass). Update its callers.
- `BodyContacts` carries `impact_demand` and `removed_normal_speed` in place of `removed_speed_squared`.

**R3. Agent step** (`physics_world.cpp`):
- `output.impact_hitpoints = held ? 0 : static_cast<int32_t>(std::llround(contacts.impact_demand))`.
- `impact_dv_mm_s` = `contacts.removed_normal_speed` in mm/s.

**R4. Crashes:** in `resolveAgentCollisions`, compute w = −dot(v_a − v_b, n) from the pre-exchange velocities and the hitpoints `llround(contactHitpoints(reducedMass(m_a, m_b), k_impact_bounce_fraction, w))`. Both bodies take that same number via `applyArmorDamage` (pass the hitpoints into `applyCrashDamage` instead of the impulse). The velocity exchange is unchanged.

**R5. Rounds:** `bounced` in `projectile.cpp` returns `resolveContactVelocity(v, n, physics.restitution)` for both wall and ground. The shockwave and rubber branches are unchanged.

**R6. Ski turn:**
- New constant `inline constexpr double k_ski_turn_per_tick_rad = 30.0 * std::numbers::pi / 180.0;` in `physics/constants.hpp`.
- In the agent step, right after `new_v = ski_hold.velocity;`, when `ski.engaged` and `!ski.lock`, with n = `ski.surface.normal`, s = |new_v| and w = −new_v·n:
  - if w > 0 and s > 0: α = asin(min(1, w/s)) is the angle below the surface plane, and α' = max(0, α − k_ski_turn_per_tick_rad).
  - t̂ is the unit of new_v − (new_v·n)n. If that part is shorter than 1 mm/s, t̂ is `ski.heading` minus its n part, normalized. If that is also near zero, skip the turn.
  - new_v = s·(cos α'·t̂ − sin α'·n).
- No speed gate. The untouched part reaches R2 as usual.

## Measurements

Run on the branch, in this order. Write everything into `tools/course_dims/probe_results/part4.txt`:
1. `bazel run -c opt //tools/course_dims:contact_probe` → section `## contact_probe` with the full output.
2. `bazel test //src/unbound/tutorial:tutorial_map_test //src/unbound/physics/... //unbound/kinematics/... --keep_going --test_output=errors` → section `## physics and tutorial tests`, listing each failing target and each failing test case with its assertion line (expected vs actual). Truncate a single case's output at 20 lines.
3. `tools/run_tests.sh` (or `bazel test //... --keep_going`) → section `## all tests`, listing only the failing targets not already listed in step 2.
4. Section `## notes`: anything the coder saw that the numbers do not show, for example a test that times out, or a course that cannot be completed in the tutorial map test.

Expected run time: the probe takes under a minute with `-c opt`; the test runs take the usual full-suite time.

## Acceptance criteria

1. Branch `probe/damage-model-4` builds (`bazel build //...`).
2. R1-R6 are implemented as written.
3. `tools/course_dims/probe_results/part4.txt` is committed on the branch with the four sections.
4. Nothing is merged.

## Test contract

None. This branch is a measurement and is never merged.

## Playtest steps

None. The developer may play the branch (`./play` on it) if he wants a feel before 4b. That is optional and not a step.

## Sequencing

1. R1 plus R5 (the round bounce), building.
2. R2, R3 and R4 (agent contacts, attach work, crashes), building.
3. R6 (the ski turn), building.
4. The measurements and the results file. Commit "probe: part 4 contact rule measurements (not for merge)".

## Open questions

None for the probe. The questions it answers go into 4b:
- whether 30° per tick is the right turn;
- whether non-skiers over crests need anything;
- which ski, half pipe and tutorial tests move and why.

## Out of scope / follow-ups

- **4b**: the real change, with tests, docs, the issue closures (`low-26-10-01-09`, `low-26-10-03-02`, `low-26-09-23-00`, `low-26-09-23-03`, `low-26-10-28-02`, after re-reading them), the hash re-pin, and the deletion of `landingHitpoints`, `landingKeptEnergyFraction`, `resolveLandingVelocity`, `resolveLandingWallVelocity`, `resolveImpactVelocity`, `resolveWallImpact`, `impactHitpoints` and `k_landing_lethal_speed`. It is written by the planner from this branch's results file.

## Ready checklist (planner)

- [x] Every rule names its constant and its source (handover part 4, developer decisions).
- [x] Every "Current state" claim is cited from code read on `7ecd797`.
- [x] Not merged: no blast-radius or green-tree requirement beyond building.
- [x] No playtest or issue IDs. No "with tests".
- [x] Open questions empty for this plan.
